#include <windows.h>
#include "i18n.h"
#include <windowsx.h>
#include <shellapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <dwmapi.h>
#include <wrl/client.h>
#include <algorithm>
#include <cwchar>
#include <fstream>
#include <dbt.h>
#include <cstring>
#include <cstddef>
#include "audio_provider.h"
#include "media_provider.h"
#include "visual_theme.h"
#include "tray_panel.h"
#include "settings_window.h"
#include "background.h"
#include "brightness_control.h"
#include "notification_provider.h"
#include "bluetooth_provider.h"
#include <wtsapi32.h>

using Microsoft::WRL::ComPtr;
static ComPtr<ID2D1Factory> factory;
static ComPtr<IDWriteFactory> writeFactory;
static ComPtr<IDWriteTextFormat> textFormat, titleFormat, captionFormat, iconFormat;
static ComPtr<ID2D1HwndRenderTarget> target;
static ComPtr<ID2D1SolidColorBrush> brush;
static ComPtr<IWICImagingFactory> wic;
static ComPtr<ID2D1Bitmap> artworkBitmap;
static std::shared_ptr<const std::vector<uint8_t>> artworkSource;
static bool nativeRoundedCorners = false;
static const wchar_t* d2dIconFamily = L"Segoe MDL2 Assets";
static void ResetTarget() { artworkBitmap.Reset(); artworkSource.reset(); brush.Reset(); target.Reset(); }
static nagi::AudioProvider audio;
static nagi::BrightnessControl brightnessControl;
static nagi::NotificationProvider notifications;
static nagi::BluetoothProvider bluetooth;
static bool bluetoothHints=true,internalBrightnessRequest=false;
enum class Overlay { none, volume, power, brightness, activity, notification };
static Overlay overlay=Overlay::none;
static bool notificationEnabled=false, notificationPreview=false, sessionLocked=false, sessionEvents=false;
static nagi::NotificationProvider::Item notificationItem;
struct ActivityCard {
    nagi::visual::Glyph glyph=nagi::visual::Glyph::bell;
    std::wstring title,subtitle,badge;
    bool accentBadge=false;
    int progress=-1;
};
static ActivityCard activityCard;
static std::wstring excludedNotificationApp,lastNotificationApp,lastNotificationAppId;
static void SetOverlay(Overlay value){
    overlay=value;
    if(value!=Overlay::notification)notificationItem={};
    if(value!=Overlay::activity)activityCard={};
}
static bool HasOverlay(){return overlay!=Overlay::none;}
static std::wstring audioName;
static bool lockHints=true, usbHints=false, rawRegistered=false;
static HDEVNOTIFY usbNotify=nullptr;
static constexpr GUID usbInterface={0xa5dcbf10,0x6530,0x11d2,{0x90,0x1f,0x00,0xc0,0x4f,0xb9,0x51,0xed}};
static nagi::MediaProvider media;
static nagi::MediaState music;
static bool expanded = false;
static SYSTEM_POWER_STATUS powerStatus{};
static bool powerKnown=false;
static bool avoidFullscreen=true, suppressed=false;
static bool showMusicEnabled=true, showAudioEnabled=true, showPowerEnabled=true, bottomAnchor=false, primaryMonitor=false, showBrightnessEnabled=true;
static bool brightnessKnown=false;
static DWORD brightness=0;
static HPOWERNOTIFY brightnessNotify=nullptr;
// GUID_VIDEO_CURRENT_MONITOR_BRIGHTNESS
static constexpr GUID brightnessGuid={0x8ffee2c6,0x2d01,0x46be,{0xad,0xb9,0x39,0x8a,0xdd,0xc5,0xb4,0xff}};
static HANDLE instanceMutex=nullptr;
static bool MusicVisible() { return showMusicEnabled && !HasOverlay() && !music.title.empty(); }
static float volume = 0;
static bool muted = false, hasAudio = false, trayReady = false, hotkeys = false;
static UINT taskbarCreated;
static HICON trayIcon=nullptr;
static bool trayV4=false;
static HWINEVENTHOOK takeoverHook=nullptr;
constexpr UINT takeoverCheck=WM_APP+24;
static bool paused=false, panelShortcut=false;
static std::wstring selectedPlayer;
static bool startupEnabled=false;
static ULONGLONG pauseDeadline=0, overlayDeadline=0;
static bool progressArmed=false,desktopArmed=false;
static bool draggingVolume=false,draggingSeek=false;
static ULONGLONG resizeStart=0;
static RECT resizeFrom{},resizeTo{};
static bool animateResize=false;
static int hoverPart=0, pressedPart=0;
static float hoverAmount=0,hoverFrom=0,hoverTo=0;
static ULONGLONG hoverStart=0;
static ULONGLONG lyricStart=0, trackBannerUntil=0;
static std::wstring lyricBefore,lyricCurrent,lastMusicKey;
static bool trackingPointer=false;
static float seekFraction=0;
static std::wstring seekTrack;
static int islandWidth=340,islandMargin=10,lyricSize=13;
static bool reduceMotion=false, acrylicEnabled=false, acrylicActive=false;
static ComPtr<IDWriteTextFormat> lyricFormat;
constexpr UINT trayMessage = WM_APP + 3;
constexpr UINT_PTR hideTimer = 1, progressTimer = 2, desktopTimer = 3, pauseTimer = 4, resizeTimer=5, interactionTimer=6, trackBannerTimer=7;
constexpr int showId = 1, muteId = 2, replaceId = 3, exitId = 4, powerId = 5, lyricsId = 6, fullscreenId = 7, autoPlayerId = 8, ztBridgeId = 9, musicSettingId=10, audioSettingId=11, powerSettingId=12, bottomSettingId=13, primarySettingId=14, brightnessSettingId=15, pauseId=16, pause15Id=17, pause30Id=18, pause60Id=19, startupId=20, shortcutId=21, diagnosticsId=22, lockId=23, usbId=24, soundSettingsId=25, brightnessUpId=26, brightnessDownId=27, displaySettingsId=28, bluetoothSettingsId=29, outputsId=31, notificationId=32, previewId=33, notificationSettingsId=34, notificationDemoId=35, systemAudioId=36, mirrorAudioId=37, openPanelId=38, settingsId=39, widthId=40, marginId=41, fontId=42, motionId=43, bluetoothHintsId=44, bluetoothListId=45, internalUpId=46, internalDownId=47, excludeAppId=48, clearFilterId=49, languageId=50, acrylicId=51, playerBaseId = 200;
constexpr int upKey = 101, downKey = 102, muteKey = 103, panelKey=104;

static std::filesystem::path SettingsPath() {
    auto dir=nagi::LocalLyrics::Directory();
    return dir.empty()?std::filesystem::path{}:dir.parent_path()/L"settings.ini";
}
static bool ReadSetting(const wchar_t* name,bool fallback) {
    const auto path=SettingsPath();
    return path.empty()?fallback:GetPrivateProfileIntW(L"Nagi",name,fallback?1:0,path.c_str())!=0;
}
static void SaveNumber(HWND hwnd,const wchar_t* name,int value) {
    const auto path=SettingsPath();
    std::error_code ec;
    if (!path.empty()) std::filesystem::create_directories(path.parent_path(),ec);
    if (path.empty() || ec || !WritePrivateProfileStringW(L"Nagi",name,std::to_wstring(value).c_str(),path.c_str()))
        MessageBoxW(hwnd,nagi::i18n::T(L"配置保存失败，本次运行仍然有效。"),L"Nagi",MB_OK|MB_ICONWARNING);
}
static void SaveSetting(HWND hwnd,const wchar_t* name,bool value){SaveNumber(hwnd,name,value?1:0);}
static void SaveExcludedApp(HWND hwnd,const std::wstring& name){
    const auto path=SettingsPath();std::error_code ec;
    if(!path.empty())std::filesystem::create_directories(path.parent_path(),ec);
    if(path.empty()||ec||!WritePrivateProfileStringW(L"Nagi",L"excluded_notification_app",name.c_str(),path.c_str())){
        MessageBoxW(hwnd,nagi::i18n::T(L"通知过滤设置保存失败。"),L"Nagi",MB_OK|MB_ICONWARNING);return;
    }
    excludedNotificationApp=name;
}
static void SavePlayer(HWND hwnd,const std::wstring& app) {
    selectedPlayer=app;
    const auto path=SettingsPath();
    std::error_code ec;
    if(!path.empty())std::filesystem::create_directories(path.parent_path(),ec);
    if(path.empty()||ec||!WritePrivateProfileStringW(L"Nagi",L"preferred_player",app.c_str(),path.c_str()))
        MessageBoxW(hwnd,nagi::i18n::T(L"无法保存播放器偏好。"),L"Nagi",MB_OK|MB_ICONWARNING);
    media.Select(app);
}
static void LoadSettings() {
    nagi::i18n::english.store(ReadSetting(L"english_ui",false));
    avoidFullscreen=ReadSetting(L"avoid_fullscreen",true);
    showMusicEnabled=ReadSetting(L"music",true);
    showAudioEnabled=ReadSetting(L"audio",true);
    showPowerEnabled=ReadSetting(L"power",true);
    showBrightnessEnabled=ReadSetting(L"brightness",true);
    bottomAnchor=ReadSetting(L"bottom_anchor",false);
    primaryMonitor=ReadSetting(L"primary_monitor",false);
    lockHints=ReadSetting(L"lock_key_hints",true);usbHints=ReadSetting(L"usb_hints",false);
    bluetoothHints=ReadSetting(L"bluetooth_hints",true);
    notificationEnabled=ReadSetting(L"notifications",false);notificationPreview=ReadSetting(L"notification_preview",false);
    const auto path=SettingsPath();
    wchar_t app[1024]{};
    if(!path.empty())GetPrivateProfileStringW(L"Nagi",L"preferred_player",L"",app,1024,path.c_str());
    selectedPlayer=app;startupEnabled=nagi::background::StartupEnabled();
    wchar_t excluded[1024]{};
    if(!path.empty())GetPrivateProfileStringW(L"Nagi",L"excluded_notification_app",L"",excluded,1024,path.c_str());
    excludedNotificationApp=excluded;
    if(!path.empty()){
        islandWidth=std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Nagi",L"island_width",340,path.c_str())),300,460);
        islandMargin=std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Nagi",L"island_margin",10,path.c_str())),4,24);
        lyricSize=std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Nagi",L"lyric_size",13,path.c_str())),12,17);
    }
    reduceMotion=ReadSetting(L"reduce_motion",false);
    acrylicEnabled=ReadSetting(L"acrylic",false);
}
static bool LightTheme() { return nagi::visual::palette.light; }
static D2D1_COLOR_F Color(COLORREF c,float alpha=1.f) {
    return D2D1::ColorF(GetRValue(c)/255.f,GetGValue(c)/255.f,GetBValue(c)/255.f,alpha);
}
static void Icon(nagi::visual::Glyph glyph,float x,float y,float size,D2D1_COLOR_F color) {
    brush->SetColor(color);
    if(iconFormat && writeFactory){
        const wchar_t ch=nagi::visual::GlyphChar(glyph);
        ComPtr<IDWriteTextLayout> layout;
        if(SUCCEEDED(writeFactory->CreateTextLayout(&ch,1,iconFormat.Get(),size,size,layout.GetAddressOf())) && layout){
            layout->SetFontSize(size,DWRITE_TEXT_RANGE{0,1});
            target->DrawTextLayout(D2D1::Point2F(x,y),layout.Get(),brush.Get());
            return;
        }
    }
    const float scale=size/24.f;
    nagi::visual::DrawGlyph(glyph,[&](float a,float b,float d,float e){
        target->DrawLine(D2D1::Point2F(x+a*scale,y+b*scale),D2D1::Point2F(x+d*scale,y+e*scale),brush.Get(),1.6f);
    });
}
static void DrawIconBadge(nagi::visual::Glyph glyph,float x,float y,float boxSize,D2D1_COLOR_F tint,D2D1_COLOR_F iconColor) {
    brush->SetColor(tint);
    target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x,y,x+boxSize,y+boxSize),7.f,7.f),brush.Get());
    const float iconSize=std::round(boxSize*0.56f);
    Icon(glyph,x+(boxSize-iconSize)*0.5f,y+(boxSize-iconSize)*0.5f,iconSize,iconColor);
}
static void DrawPillBadge(const std::wstring& text,float rightX,float centerY,D2D1_COLOR_F bgColor,D2D1_COLOR_F textColor) {
    if(text.empty()||!captionFormat||!writeFactory)return;
    ComPtr<IDWriteTextLayout> layout;
    float w=44.f;
    if(SUCCEEDED(writeFactory->CreateTextLayout(text.c_str(),static_cast<UINT32>(text.size()),
            captionFormat.Get(),160.f,22.f,layout.GetAddressOf())) && layout){
        DWRITE_TEXT_METRICS metrics{};
        if(SUCCEEDED(layout->GetMetrics(&metrics)))
            w=std::clamp(metrics.widthIncludingTrailingWhitespace+14.f,38.f,94.f);
    }
    const float h=22.f,left=rightX-w,top=centerY-h*0.5f;
    brush->SetColor(bgColor);
    target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(left,top,rightX,top+h),6.f,6.f),brush.Get());
    captionFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    brush->SetColor(textColor);
    target->DrawText(text.c_str(),static_cast<UINT32>(text.size()),captionFormat.Get(),
        D2D1::RectF(left+2.f,top,rightX-2.f,top+h),brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
static void ApplyBounds(HWND hwnd,const RECT& bounds){
    const int x=bounds.left,y=bounds.top,width=bounds.right-bounds.left,height=bounds.bottom-bounds.top;
    RECT old{}; GetWindowRect(hwnd,&old);
    if (old.left!=x || old.top!=y || old.right-old.left!=width || old.bottom-old.top!=height)
        SetWindowPos(hwnd,HWND_TOPMOST,x,y,width,height,SWP_NOACTIVATE);
    static int regionW=-1,regionH=-1,regionD=-1;
    if(nativeRoundedCorners){
        if(regionW!=0){SetWindowRgn(hwnd,nullptr,TRUE);regionW=regionH=regionD=0;}
        return;
    }
    RECT rc{}; GetClientRect(hwnd,&rc);
    const int diameter=MulDiv(20,GetDpiForWindow(hwnd),96);
    if (regionW!=rc.right || regionH!=rc.bottom || regionD!=diameter) {
        HRGN region=CreateRoundRectRgn(0,0,rc.right+1,rc.bottom+1,diameter,diameter);
        if (region) {
            if (SetWindowRgn(hwnd,region,TRUE)) { regionW=rc.right; regionH=rc.bottom; regionD=diameter; }
            else DeleteObject(region);
        }
    }
}
static void StopResize(HWND hwnd,bool finish){
    if(!resizeStart)return;
    KillTimer(hwnd,resizeTimer);resizeStart=0;
    if(finish)ApplyBounds(hwnd,resizeTo);
}
static void UpdateMaterial(HWND hwnd) {
    // Only transient cards use the experimental system backdrop; music stays opaque.
    DWORD transparency=0, size=sizeof(transparency);
    if(acrylicEnabled && HasOverlay() && !nagi::visual::palette.contrast)
        RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"EnableTransparency",RRF_RT_REG_DWORD,nullptr,&transparency,&size);
    const bool want=transparency!=0;
    if(want==acrylicActive)return;
    bool applied=false;
    if(want){
        const DWM_SYSTEMBACKDROP_TYPE backdrop=DWMSBT_TRANSIENTWINDOW;
        const MARGINS glass{-1,-1,-1,-1};
        applied=SUCCEEDED(DwmSetWindowAttribute(hwnd,DWMWA_SYSTEMBACKDROP_TYPE,&backdrop,sizeof(backdrop))) &&
                SUCCEEDED(DwmExtendFrameIntoClientArea(hwnd,&glass));
    }
    if(!applied){
        const DWM_SYSTEMBACKDROP_TYPE none=DWMSBT_NONE;
        const MARGINS plain{0,0,0,0};
        DwmSetWindowAttribute(hwnd,DWMWA_SYSTEMBACKDROP_TYPE,&none,sizeof(none));
        DwmExtendFrameIntoClientArea(hwnd,&plain);
    }
    if(acrylicActive!=applied){acrylicActive=applied;ResetTarget();}
}
static void Position(HWND hwnd) {
    UpdateMaterial(hwnd);
    POINT cursor{};
    GetCursorPos(&cursor);
    HMONITOR monitor = primaryMonitor ? MonitorFromPoint(POINT{0,0},MONITOR_DEFAULTTOPRIMARY)
        : IsWindowVisible(hwnd) ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) : MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(MONITORINFO)};
    if (!GetMonitorInfoW(monitor, &info)) return;
    const UINT dpi = GetDpiForWindow(hwnd);
    RECT work = info.rcWork;
    APPBARDATA bar{sizeof(APPBARDATA)};
    bar.rc=info.rcMonitor; bar.uEdge=bottomAnchor?ABE_BOTTOM:ABE_TOP;
    if (SHAppBarMessage(ABM_GETAUTOHIDEBAREX,&bar)) {
        if (bottomAnchor && work.bottom==info.rcMonitor.bottom) work.bottom-=MulDiv(12,dpi,96);
        if (!bottomAnchor && work.top==info.rcMonitor.top) work.top+=MulDiv(12,dpi,96);
    }
    const int widthDip = (MusicVisible() || (overlay==Overlay::notification)) ? islandWidth : 300;
    const int heightDip = MusicVisible() ? (expanded ? 216 : 42) : (overlay==Overlay::notification) ? 88 : 58;
    const int width = std::min(MulDiv(widthDip, dpi, 96), static_cast<int>(work.right - work.left));
    const int height = std::min(MulDiv(heightDip, dpi, 96), static_cast<int>(work.bottom - work.top));
    const int margin = MulDiv(islandMargin, dpi, 96);
    if (width<=0 || height<=0) return;
    const int x=work.left+(work.right-work.left-width)/2;
    const int inset=std::min(margin,static_cast<int>(work.bottom-work.top-height));
    const int y=bottomAnchor?work.bottom-height-inset:work.top+inset;
    const RECT desired{x,y,x+width,y+height};
    if(resizeStart && nagi::visual::palette.motion && EqualRect(&desired,&resizeTo))return;
    StopResize(hwnd,false);
    RECT current{};GetWindowRect(hwnd,&current);
    if(animateResize && nagi::visual::palette.motion && IsWindowVisible(hwnd) && current.right-current.left==width && !EqualRect(&current,&desired)){
        resizeFrom=current;resizeTo=desired;resizeStart=GetTickCount64();
        if(SetTimer(hwnd,resizeTimer,15,nullptr))return;
        resizeStart=0;
    }
    ApplyBounds(hwnd,desired);
}

static void SetupTextFormat(IDWriteTextFormat* fmt,DWRITE_TEXT_ALIGNMENT align=DWRITE_TEXT_ALIGNMENT_LEADING) {
    if(!fmt)return;
    fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    fmt->SetTextAlignment(align);
    fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
    ComPtr<IDWriteInlineObject> sign;
    if(writeFactory && SUCCEEDED(writeFactory->CreateEllipsisTrimmingSign(fmt,sign.GetAddressOf())))
        fmt->SetTrimming(&trim,sign.Get());
}
static bool InitGraphics() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()))
        || FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(writeFactory.GetAddressOf()))))
        return false;
    if (FAILED(writeFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.5f, L"zh-CN", textFormat.GetAddressOf())))
        return false;
    if (FAILED(writeFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13.5f, L"zh-CN", titleFormat.GetAddressOf())))
        return false;
    if (FAILED(writeFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.5f, L"zh-CN", captionFormat.GetAddressOf())))
        return false;
    SetupTextFormat(textFormat.Get(),DWRITE_TEXT_ALIGNMENT_CENTER);
    SetupTextFormat(titleFormat.Get(),DWRITE_TEXT_ALIGNMENT_LEADING);
    SetupTextFormat(captionFormat.Get(),DWRITE_TEXT_ALIGNMENT_LEADING);
    ComPtr<IDWriteFontCollection> fonts;
    d2dIconFamily = nullptr;
    if (SUCCEEDED(writeFactory->GetSystemFontCollection(fonts.GetAddressOf())) && fonts) {
        UINT32 idx = 0; BOOL exists = FALSE;
        if (SUCCEEDED(fonts->FindFamilyName(L"Segoe Fluent Icons", &idx, &exists)) && exists)
            d2dIconFamily = L"Segoe Fluent Icons";
        else if (SUCCEEDED(fonts->FindFamilyName(L"Segoe MDL2 Assets", &idx, &exists)) && exists)
            d2dIconFamily = L"Segoe MDL2 Assets";
    }
    if (d2dIconFamily && SUCCEEDED(writeFactory->CreateTextFormat(d2dIconFamily, nullptr, DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 16.f, L"en-US", iconFormat.GetAddressOf()))) {
        iconFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        iconFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        iconFormat->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    return true;
}
static void RefreshLyricFormat() {
    lyricFormat.Reset();
    if(SUCCEEDED(writeFactory->CreateTextFormat(L"Segoe UI",nullptr,DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,
        static_cast<float>(lyricSize),L"zh-CN",lyricFormat.GetAddressOf()))){
        SetupTextFormat(lyricFormat.Get(),DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}
static void RefreshVisuals(HWND hwnd) {
    nagi::visual::Refresh();
    if(reduceMotion)nagi::visual::palette.motion=false;
    nagi::visual::ApplyWindow(hwnd);
    nativeRoundedCorners = nagi::visual::ApplyCornerPreference(hwnd);
    nagi::tray::RefreshTheme();nagi::settings_ui::Theme();
}
static void LoadArtwork() {
    if (artworkSource==music.artwork) return;
    artworkBitmap.Reset();
    artworkSource=music.artwork;
    if (!artworkSource || artworkSource->empty() || !wic || !target) return;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> converter;
    if (FAILED(wic->CreateStream(stream.GetAddressOf())) ||
        FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(artworkSource->data()),static_cast<DWORD>(artworkSource->size()))) ||
        FAILED(wic->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,decoder.GetAddressOf())) ||
        FAILED(decoder->GetFrame(0,frame.GetAddressOf()))) return;
    UINT width=0,height=0;
    if (FAILED(frame->GetSize(&width,&height)) || !width || !height || width>4096 || height>4096) return;
    const double ratio=std::min(1.0,128.0/std::max(width,height));
    if (FAILED(wic->CreateBitmapScaler(scaler.GetAddressOf())) ||
        FAILED(scaler->Initialize(frame.Get(),std::max(1u,static_cast<UINT>(width*ratio)),std::max(1u,static_cast<UINT>(height*ratio)),WICBitmapInterpolationModeFant)) ||
        FAILED(wic->CreateFormatConverter(converter.GetAddressOf())) ||
        FAILED(converter->Initialize(scaler.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))) return;
    target->CreateBitmapFromWicBitmap(converter.Get(),artworkBitmap.GetAddressOf());
}
static std::wstring PlayerLabel(const std::wstring& app);
static int HitPart(HWND hwnd,int x,int y){
    if(resizeStart)return 0;
    const float scale=GetDpiForWindow(hwnd)/96.f;
    RECT r{};GetClientRect(hwnd,&r);const float width=r.right/scale,height=r.bottom/scale;
    const float dx=x/scale,dy=y/scale;
    if(dx<0||dy<0||dx>=width||dy>=height)return 0;
    if(MusicVisible()){
        if(!expanded)return 1;
        if(dx>=width-44&&dy<56)return 2;
        if(dy>=60&&dy<=98&&dx>=14&&dx<width-14&&width>28){
            const float third=(width-28)/3;
            const int i=std::clamp(static_cast<int>((dx-14)/third),0,2);
            if(std::abs(dx-(14+(i+.5f)*third))>26)return 0;
            const bool valid[]={music.previous,music.toggle,music.skip};return valid[i]?3+i:0;
        }
        if(dy>=98&&dy<=116&&dx>=14&&dx<=width-14&&music.timelineValid&&music.seek)return 6;
        return 0;
    }
    if(overlay==Overlay::volume && hasAudio && dx>=50.f&&dx<=width-10.f && std::abs(dy-41.f)<=13.f)return 7;
    if(HasOverlay()&&overlay!=Overlay::volume)return 8;
    return 0;
}
static void StopInteraction(HWND hwnd){
    KillTimer(hwnd,interactionTimer);KillTimer(hwnd,trackBannerTimer);
    hoverPart=pressedPart=0;hoverStart=lyricStart=trackBannerUntil=0;
    hoverAmount=hoverFrom=hoverTo=0;trackingPointer=false;lyricBefore.clear();lyricCurrent.clear();
}
static void AnimateHover(HWND hwnd,int part){
    const float goal=part?1.f:0.f;
    if(goal==hoverTo&&(!part||part==hoverPart))return;
    if(part && part!=hoverPart){hoverAmount=0;hoverPart=part;}
    hoverFrom=hoverAmount;hoverTo=goal;
    if(nagi::visual::palette.motion&&IsWindowVisible(hwnd)){hoverStart=GetTickCount64();if(!SetTimer(hwnd,interactionTimer,15,nullptr)){hoverStart=0;hoverAmount=goal;}}
    else{hoverStart=0;hoverAmount=goal;}
    if(!hoverStart&&!goal)hoverPart=0;
    InvalidateRect(hwnd,nullptr,FALSE);
}
static std::wstring CollapsedMusicLine(){
    const std::wstring trackLine=music.title+(music.artist.empty()?L"":L" · "+music.artist);
    if(!music.playing||music.lyric.empty())return trackLine;
    if(trackBannerUntil && GetTickCount64()<trackBannerUntil)return L"♪ "+trackLine;
    return music.lyric;
}
static void SyncLyric(HWND hwnd){
    if(!MusicVisible()||expanded||!IsWindowVisible(hwnd)){lyricStart=0;lyricBefore.clear();lyricCurrent.clear();return;}
    const auto line=CollapsedMusicLine();
    if(line==lyricCurrent)return;
    lyricBefore=std::move(lyricCurrent);lyricCurrent=line;lyricStart=0;
    if(!lyricBefore.empty()&&nagi::visual::palette.motion){
        lyricStart=GetTickCount64();if(!SetTimer(hwnd,interactionTimer,15,nullptr))lyricStart=0;
    }
}
static std::wstring FormatTimeMs(long long ms){
    const long long total=std::max(0LL,ms/1000LL);
    const long long mins=total/60LL,secs=total%60LL;
    wchar_t buf[24]{};
    swprintf_s(buf,L"%lld:%02lld",mins,secs);
    return buf;
}
static void Paint(HWND hwnd) {
    PAINTSTRUCT ps{}; BeginPaint(hwnd, &ps);
    RECT rc{}; GetClientRect(hwnd, &rc);
    const float dpi = static_cast<float>(GetDpiForWindow(hwnd));
    if (!target && rc.right > 0 && rc.bottom > 0) {
        auto props = D2D1::RenderTargetProperties();
        if(acrylicActive)props.pixelFormat=D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED);
        props.dpiX = props.dpiY = dpi;
        if (SUCCEEDED(factory->CreateHwndRenderTarget(props,
            D2D1::HwndRenderTargetProperties(hwnd, D2D1::SizeU(rc.right, rc.bottom)), target.GetAddressOf()))) {
            if (FAILED(target->CreateSolidColorBrush(D2D1::ColorF(0xffffff), brush.GetAddressOf())))
                target.Reset();
            else if(acrylicActive)target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        }
        if(!target && acrylicActive){
            acrylicActive=false;acrylicEnabled=false;
            const DWM_SYSTEMBACKDROP_TYPE none=DWMSBT_NONE;const MARGINS plain{0,0,0,0};
            DwmSetWindowAttribute(hwnd,DWMWA_SYSTEMBACKDROP_TYPE,&none,sizeof(none));DwmExtendFrameIntoClientArea(hwnd,&plain);
            InvalidateRect(hwnd,nullptr,FALSE);
        }
    }
    if (target && brush) {
        const auto& theme=nagi::visual::palette;
        const auto bg=Color(theme.bg),fg=Color(theme.fg),accent=Color(theme.accent),track=Color(theme.track),mutedColor=Color(theme.muted),edge=Color(theme.border);
        const auto accentTint=theme.contrast?Color(theme.tile):Color(theme.accent,theme.light?.14f:.18f);
        const auto mutedTint=theme.contrast?Color(theme.tile):Color(theme.fg,.08f);
        const auto warnColor=theme.contrast?fg:D2D1::ColorF(0.91f,0.36f,0.29f);
        const auto warnTint=theme.contrast?Color(theme.tile):D2D1::ColorF(0.91f,0.36f,0.29f,.16f);
        using G=nagi::visual::Glyph;
        const auto s = target->GetSize();
        if (MusicVisible() && expanded) LoadArtwork();
        target->BeginDraw();
        if(acrylicActive){auto tint=bg;tint.a=.45f;target->Clear(tint);}else target->Clear(bg);
        const float cornerRadius=nativeRoundedCorners?8.f:9.f;
        brush->SetColor(edge);
        if(s.width>2 && s.height>2)target->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(.5f,.5f,s.width-.5f,s.height-.5f),cornerRadius,cornerRadius),brush.Get());
        auto drawFmt = [&](IDWriteTextFormat* fmt,const std::wstring& text,float left,float top,float right,float bottom,D2D1_COLOR_F color,DWRITE_TEXT_ALIGNMENT align=DWRITE_TEXT_ALIGNMENT_LEADING) {
            if (!fmt || right<=left || bottom<=top) return;
            fmt->SetTextAlignment(align);
            brush->SetColor(color);
            target->DrawText(text.c_str(),static_cast<UINT32>(text.size()),fmt,
                D2D1::RectF(left,top,right,bottom),brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
        };
        if(overlay==Overlay::notification) {
            DrawIconBadge(G::bell,12,14,34,accentTint,accent);
            DrawPillBadge(nagi::i18n::T(L"通知"),s.width-12,21.f,accentTint,accent);
            drawFmt(captionFormat.Get(),notificationItem.app,56,10,s.width-76,30,accent);
            const auto title=notificationItem.title.empty()?std::wstring(nagi::i18n::T(L"收到新通知")):notificationItem.title;
            drawFmt(titleFormat.Get(),title,56,30,s.width-14,54,fg);
            const auto body=notificationItem.body.empty()?std::wstring(nagi::i18n::T(L"点击关闭 · 系统通知仍会保留")):notificationItem.body;
            drawFmt(textFormat.Get(),body,56,54,s.width-14,78,mutedColor);
        } else if(overlay==Overlay::activity) {
            const bool lowBar=activityCard.progress>=0 && activityCard.progress<=20;
            const auto iconTint=lowBar?warnTint:(activityCard.accentBadge||activityCard.progress>=0?accentTint:mutedTint);
            const auto iconColor=lowBar?warnColor:(activityCard.accentBadge||activityCard.progress>=0?accent:fg);
            DrawIconBadge(activityCard.glyph,12,12,34,iconTint,iconColor);
            const bool hasBadge=!activityCard.badge.empty();
            if(hasBadge){
                const auto badgeBg=lowBar?warnTint:(activityCard.accentBadge?accentTint:mutedTint);
                const auto badgeFg=lowBar?warnColor:(activityCard.accentBadge?accent:mutedColor);
                DrawPillBadge(activityCard.badge,s.width-12,activityCard.progress>=0?21.f:29.f,badgeBg,badgeFg);
            }
            const float textRight=hasBadge?std::max(100.f,s.width-96.f):(s.width-14.f);
            if(activityCard.progress>=0){
                drawFmt(titleFormat.Get(),activityCard.title,56,8,textRight,28,fg);
                if(!activityCard.subtitle.empty())drawFmt(textFormat.Get(),activityCard.subtitle,56,27,textRight,43,mutedColor);
                const float left=56.f,right=s.width-14.f,y=49.f;
                brush->SetColor(track);
                target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(left,y-1.5f,right,y+1.5f),1.5f,1.5f),brush.Get());
                if(activityCard.progress>0 && right>left){
                    brush->SetColor(lowBar?warnColor:accent);
                    target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(left,y-1.5f,left+(right-left)*std::min(100,activityCard.progress)/100.f,y+1.5f),1.5f,1.5f),brush.Get());
                }
            }else{
                drawFmt(titleFormat.Get(),activityCard.title,56,10,textRight,30,fg);
                if(!activityCard.subtitle.empty())drawFmt(textFormat.Get(),activityCard.subtitle,56,30,textRight,48,mutedColor);
            }
        } else if (overlay==Overlay::brightness) {
            DrawIconBadge(G::sun,12,12,34,accentTint,accent);
            DrawPillBadge(std::to_wstring(static_cast<unsigned>(brightness))+L"%",s.width-12,21.f,accentTint,accent);
            drawFmt(titleFormat.Get(),nagi::i18n::T(L"屏幕亮度"),56,10,s.width-80,31,fg);
            const float left=56.f,right=s.width-14.f,y=42.f;
            brush->SetColor(track);
            target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(left,y-2.f,right,y+2.f),2.f,2.f),brush.Get());
            brush->SetColor(accent);
            if (brightness>0 && right>left) target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(left,y-2.f,left+(right-left)*brightness/100.f,y+2.f),2.f,2.f),brush.Get());
        } else if (overlay==Overlay::power) {
            const bool battery=(powerStatus.BatteryFlag & 128)==0 && powerStatus.BatteryFlag!=255;
            const bool percent=battery && powerStatus.BatteryLifePercent<=100;
            const bool ac=powerStatus.ACLineStatus==1;
            const bool low=battery && !ac && percent && powerStatus.BatteryLifePercent<=20;
            const wchar_t* title=ac?nagi::i18n::T(L"已连接电源"):powerStatus.ACLineStatus==0?nagi::i18n::T(L"电池供电"):nagi::i18n::T(L"电源状态");
            const wchar_t* subtitle=ac?(percent&&powerStatus.BatteryLifePercent==100?nagi::i18n::T(L"电量已充满"):nagi::i18n::T(L"正在充电或外接供电")):(low?nagi::i18n::T(L"电量偏低，建议连接电源"):nagi::i18n::T(L"正在使用电池供电"));
            DrawIconBadge(G::battery,12,12,34,low?warnTint:accentTint,low?warnColor:accent);
            if(percent){
                DrawPillBadge(std::to_wstring(static_cast<unsigned>(powerStatus.BatteryLifePercent))+L"%",s.width-12,21.f,low?warnTint:accentTint,low?warnColor:accent);
                drawFmt(titleFormat.Get(),title,56,8,s.width-80,28,fg);
                drawFmt(textFormat.Get(),subtitle,56,27,s.width-80,43,mutedColor);
                const float left=56.f,right=s.width-14.f,y=49.f;
                brush->SetColor(track);
                target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(left,y-1.5f,right,y+1.5f),1.5f,1.5f),brush.Get());
                if(powerStatus.BatteryLifePercent>0 && right>left){
                    brush->SetColor(low?warnColor:accent);
                    target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(left,y-1.5f,left+(right-left)*powerStatus.BatteryLifePercent/100.f,y+1.5f),1.5f,1.5f),brush.Get());
                }
            }else{
                drawFmt(titleFormat.Get(),title,56,10,s.width-14,30,fg);
                drawFmt(textFormat.Get(),subtitle,56,30,s.width-14,48,mutedColor);
            }
        } else if (MusicVisible()) {
            if (!expanded) {
                if(hoverPart==1&&hoverAmount>0){
                    auto color=fg;color.a=(pressedPart==1?.12f:.055f)*hoverAmount;
                    brush->SetColor(color);target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(4,4,s.width-4,s.height-4),7,7),brush.Get());
                }
                const auto line=CollapsedMusicLine();
                DrawIconBadge(music.playing?G::music:G::pause,8,8,26,accentTint,accent);
                if(lyricFormat){
                    float t=lyricStart?nagi::controls::Ease(static_cast<float>(GetTickCount64()-lyricStart)/160.f):1.f;
                    if(t<1.f&&!lyricBefore.empty()){
                        auto old=fg;old.a=1.f-t;brush->SetColor(old);
                        target->DrawText(lyricBefore.c_str(),static_cast<UINT32>(lyricBefore.size()),lyricFormat.Get(),D2D1::RectF(42,-3*t,s.width-34,s.height-3*t),brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
                    }
                    auto ink=fg;ink.a=t;brush->SetColor(ink);
                    target->DrawText(line.c_str(),static_cast<UINT32>(line.size()),lyricFormat.Get(),D2D1::RectF(42,3*(1-t),s.width-34,s.height+3*(1-t)),brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
                }else drawFmt(textFormat.Get(),line,42,0,s.width-34,s.height,fg,DWRITE_TEXT_ALIGNMENT_CENTER);
                Icon(G::down,s.width-26,(s.height-16)/2,16,mutedColor);
            } else {
                if (artworkBitmap) {
                    const auto a=artworkBitmap->GetSize();
                    if (a.width>0 && a.height>0) {
                        brush->SetColor(track);
                        target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(14,12,58,56),7.f,7.f),brush.Get());
                        ComPtr<ID2D1BitmapBrush> artBrush;
                        D2D1_BITMAP_BRUSH_PROPERTIES bbp{D2D1_EXTEND_MODE_CLAMP,D2D1_EXTEND_MODE_CLAMP,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR};
                        if (SUCCEEDED(target->CreateBitmapBrush(artworkBitmap.Get(),&bbp,nullptr,artBrush.GetAddressOf())) && artBrush) {
                            const float scale=std::max(44.f/a.width,44.f/a.height);
                            const float ox=14.f+(44.f-a.width*scale)*0.5f;
                            const float oy=12.f+(44.f-a.height*scale)*0.5f;
                            artBrush->SetTransform(D2D1::Matrix3x2F::Scale(scale,scale)*D2D1::Matrix3x2F::Translation(ox,oy));
                            target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(14,12,58,56),7.f,7.f),artBrush.Get());
                        } else {
                            const float scale=44.f/std::max(a.width,a.height);
                            const float w=a.width*scale,h=a.height*scale;
                            target->DrawBitmap(artworkBitmap.Get(),D2D1::RectF(14+(44-w)/2,12+(44-h)/2,14+(44+w)/2,12+(44+h)/2));
                        }
                        brush->SetColor(edge);
                        target->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(14.5f,12.5f,57.5f,55.5f),7.f,7.f),brush.Get());
                    }
                } else {
                    DrawIconBadge(G::music,14,12,44,accentTint,accent);
                }
                drawFmt(titleFormat.Get(),music.title,68,12,s.width-44,35,fg);
                drawFmt(textFormat.Get(),music.artist.empty()?PlayerLabel(music.app):music.artist,68,35,s.width-44,54,mutedColor);
                if(hoverPart==2&&hoverAmount>0){
                    auto c=fg;c.a=(pressedPart==2?.14f:.07f)*hoverAmount;
                    brush->SetColor(c);target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(s.width-38,12,s.width-12,38),6.f,6.f),brush.Get());
                }
                Icon(G::up,s.width-33,17,16,mutedColor);
                const float third=(s.width-28)/3;
                const G glyphs[]={G::previous,music.playing?G::pause:G::play,G::next};
                const bool enabled[]={music.previous,music.toggle,music.skip};
                for (int i=0;i<3;++i) {
                    const float x=14+i*third, center=x+third/2;
                    const bool hovered=hoverPart==3+i, pressed=pressedPart==3+i;
                    const float inset=pressed&&theme.motion?1.5f:0;
                    const auto base=i==1?theme.accent:theme.tile;
                    auto fill=Color(nagi::controls::Mix(base,theme.fg,pressed?.16f:hovered?.10f*hoverAmount:0.f));
                    if(i!=1&&!hovered&&!pressed)fill.a=.65f;
                    if(!enabled[i])fill.a=.35f;
                    brush->SetColor(fill);
                    target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(center-24+inset,64+inset,center+24-inset,94-inset),7,7),brush.Get());
                    const auto ink=i==1&&enabled[i]?Color(nagi::visual::Luminance(theme.accent)>.42?RGB(24,24,24):RGB(255,255,255)):enabled[i]?fg:mutedColor;
                    Icon(glyphs[i],center-9+inset*.5f,70+inset*.5f,18-inset,ink);
                }
                brush->SetColor(track);
                target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(14,104.5f,s.width-14,107.5f),1.5f,1.5f),brush.Get());
                if (music.timelineValid && music.durationMs>0) {
                    const long long posMs=draggingSeek?static_cast<long long>(music.durationMs*seekFraction):music.PositionMs();
                    const float ratio=draggingSeek?seekFraction:std::clamp(static_cast<float>(posMs)/static_cast<float>(music.durationMs),0.f,1.f);
                    brush->SetColor(accent);
                    if(ratio>0)target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(14,104.5f,14+(s.width-28)*ratio,107.5f),1.5f,1.5f),brush.Get());
                    if(music.seek){const float radius=draggingSeek?5.5f:3.5f+(hoverPart==6?1.5f*hoverAmount:0.f);target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(14+(s.width-28)*ratio,106.f),radius,radius),brush.Get());}
                    drawFmt(captionFormat.Get(),FormatTimeMs(posMs),14,112,s.width*0.5f,129,mutedColor,DWRITE_TEXT_ALIGNMENT_LEADING);
                    drawFmt(captionFormat.Get(),FormatTimeMs(music.durationMs),s.width*0.5f,112,s.width-14,129,mutedColor,DWRITE_TEXT_ALIGNMENT_TRAILING);
                }
                drawFmt(captionFormat.Get(),nagi::i18n::T(L"接下来播放"),14,134,s.width-14,152,accent);
                if (music.next.empty()) drawFmt(textFormat.Get(),nagi::i18n::T(L"当前播放器未提供待播队列"),14,154,s.width-14,176,mutedColor);
                else for (size_t i=0;i<music.next.size();++i)
                    drawFmt(textFormat.Get(),std::to_wstring(i+1)+L"  "+music.next[i],14,154+static_cast<float>(i)*20.f,s.width-14,174+static_cast<float>(i)*20.f,fg);
            }
        } else if (hasAudio && s.width >= 180) {
            const int pct=static_cast<int>(volume * 100 + .5f);
            DrawIconBadge(muted?G::mute:G::volume,12,12,34,muted?mutedTint:accentTint,muted?mutedColor:accent);
            const std::wstring badgeText=muted?std::wstring(nagi::i18n::T(L"已静音")):(std::to_wstring(pct)+L"%");
            DrawPillBadge(badgeText,s.width-12,21.f,muted?mutedTint:accentTint,muted?mutedColor:accent);
            drawFmt(titleFormat.Get(),audioName.empty()?std::wstring(nagi::i18n::T(L"系统音量")):audioName,56,9,s.width-86,30,fg);
            const float left = 56.f, right = s.width - 16.f, y = 41.f;
            brush->SetColor(track);
            target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(left,y-2,right,y+2),2,2),brush.Get());
            const float amount = muted ? 0.f : volume;
            brush->SetColor(accent);
            if (amount > 0 && right > left) target->FillRoundedRectangle(D2D1::RoundedRect(
                D2D1::RectF(left,y-2,left+(right-left)*amount,y+2),2,2),brush.Get());
            const float radius=draggingVolume?6.f:4.5f+(hoverPart==7?1.5f*hoverAmount:0.f);
            target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(left+(right-left)*amount,y),radius,radius),brush.Get());
        } else {
            drawFmt(titleFormat.Get(),L"Nagi",0,0,s.width,s.height,fg,DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        if (FAILED(target->EndDraw())) { ResetTarget(); InvalidateRect(hwnd,nullptr,FALSE); }
    }
    EndPaint(hwnd,&ps);
}
static bool IsFullscreen(HWND hwnd,bool anyMonitor=false) {
    if (!avoidFullscreen) return false;
    const HWND front=GetForegroundWindow();
    if (!front || front==hwnd || front==GetShellWindow() || front==GetDesktopWindow() || IsIconic(front)) return false;
    if (!anyMonitor && MonitorFromWindow(front,MONITOR_DEFAULTTONEAREST)!=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST)) return false;
    wchar_t cls[64]{};
    GetClassNameW(front,cls,64);
    if (wcscmp(cls,L"Shell_TrayWnd")==0 || wcscmp(cls,L"Shell_SecondaryTrayWnd")==0 || wcscmp(cls,L"Progman")==0 || wcscmp(cls,L"WorkerW")==0) return false;
    MONITORINFO mi{sizeof(mi)};
    if (!GetMonitorInfoW(MonitorFromWindow(front,MONITOR_DEFAULTTONEAREST),&mi)) return false;
    RECT bounds{};
    if (FAILED(DwmGetWindowAttribute(front,DWMWA_EXTENDED_FRAME_BOUNDS,&bounds,sizeof(bounds))) && !GetWindowRect(front,&bounds)) return false;
    const auto& screen=mi.rcMonitor;
    // Maximized captioned apps are not exclusive/fullscreen activities.
    if (IsZoomed(front) && (GetWindowLongPtrW(front,GWL_STYLE)&WS_CAPTION)==WS_CAPTION) return false;
    return bounds.left<=screen.left+2 && bounds.top<=screen.top+2 && bounds.right>=screen.right-2 && bounds.bottom>=screen.bottom-2;
}
static void DisableHotkeys(HWND hwnd);
static void ProgressTimer(HWND hwnd,bool enable) {
    if(enable==progressArmed)return;
    if(enable)progressArmed=SetTimer(hwnd,progressTimer,1000,nullptr)!=0;
    else {KillTimer(hwnd,progressTimer);progressArmed=false;}
}
static void DesktopTimer(HWND hwnd,bool enable) {
    if(enable==desktopArmed)return;
    if(enable)desktopArmed=SetTimer(hwnd,desktopTimer,500,nullptr)!=0;
    else {KillTimer(hwnd,desktopTimer);desktopArmed=false;}
}
static void CancelOverlayTimer(HWND hwnd){KillTimer(hwnd,hideTimer);overlayDeadline=0;}
static void Reveal(HWND hwnd) {
    if ((paused || sessionLocked) && trayReady) { if(sessionLocked)DisableHotkeys(hwnd);ShowWindow(hwnd,SW_HIDE);return; }
    if (trayReady) {
        DesktopTimer(hwnd,avoidFullscreen || hotkeys);
        if (IsFullscreen(hwnd)) { suppressed=true; ShowWindow(hwnd,SW_HIDE); return; }
    }
    suppressed=false;
    if (!IsWindowVisible(hwnd)) ShowWindow(hwnd,SW_SHOWNOACTIVATE);
}
static void ShowMusic(HWND hwnd) {
    if ((paused || sessionLocked) && trayReady) {ProgressTimer(hwnd,false);return;}
    if (HasOverlay()) {ProgressTimer(hwnd,false);return;}
    if (!showMusicEnabled || music.title.empty()) {
        StopResize(hwnd,false);StopInteraction(hwnd);expanded=false;ProgressTimer(hwnd,false);
        if (trayReady) { DesktopTimer(hwnd,false); suppressed=false; ShowWindow(hwnd,SW_HIDE); }
        else { Position(hwnd); InvalidateRect(hwnd,nullptr,FALSE); }
        return;
    }
    Position(hwnd);
    Reveal(hwnd);SyncLyric(hwnd);
    ProgressTimer(hwnd,!suppressed && expanded && music.playing && music.timelineValid);
    InvalidateRect(hwnd,nullptr,FALSE);
}
static void StopDrag(HWND hwnd);
static void PresentOverlay(HWND hwnd,UINT duration) {
    if(overlay!=Overlay::volume||!draggingVolume)StopInteraction(hwnd);
    if(draggingSeek || (draggingVolume && overlay!=Overlay::volume))StopDrag(hwnd);
    ProgressTimer(hwnd,false);
    Position(hwnd);Reveal(hwnd);InvalidateRect(hwnd,nullptr,FALSE);
    if(trayReady){
        overlayDeadline=GetTickCount64()+duration;
        if(!SetTimer(hwnd,hideTimer,duration,nullptr)){CancelOverlayTimer(hwnd);SetOverlay(Overlay::none);ShowMusic(hwnd);}
    }
}
static void ShowFlyout(HWND hwnd) {
    if((paused || sessionLocked) && trayReady)return;
    SetOverlay(Overlay::volume);
    hasAudio = audio.Read(volume, muted);
    PresentOverlay(hwnd,2200);
}
static void ShowPower(HWND hwnd) {
    if((paused || sessionLocked) && trayReady)return;
    if (!GetSystemPowerStatus(&powerStatus)) return;
    powerKnown=true;SetOverlay(Overlay::power);
    PresentOverlay(hwnd,2800);
}
static void ObservePower(HWND hwnd) {
    SYSTEM_POWER_STATUS next{};
    if (!GetSystemPowerStatus(&next)) return;
    const bool hasBattery=next.BatteryFlag!=255 && !(next.BatteryFlag & 128);
    const bool acChanged=powerKnown && next.ACLineStatus!=255 && powerStatus.ACLineStatus!=255 && next.ACLineStatus!=powerStatus.ACLineStatus;
    const bool low=powerKnown && next.ACLineStatus==0 && hasBattery && next.BatteryLifePercent<=20 && powerStatus.BatteryLifePercent>20 && powerStatus.BatteryLifePercent<=100;
    powerStatus=next; powerKnown=true;
    if (showPowerEnabled && !(overlay==Overlay::volume) && (acChanged || low)) ShowPower(hwnd);
}
static void ObserveBrightness(HWND hwnd, LPARAM param) {
    if (!param) return;
    const auto* change=reinterpret_cast<const POWERBROADCAST_SETTING*>(param);
    if (!IsEqualGUID(change->PowerSetting,brightnessGuid) || change->DataLength!=sizeof(DWORD)) return;
    DWORD value=0; std::memcpy(&value,change->Data,sizeof(value));
    if (value>100) return;
    const bool changed=brightnessKnown && value!=brightness;
    brightness=value; brightnessKnown=true;
    if (!changed || paused || sessionLocked || !showBrightnessEnabled || (overlay==Overlay::volume) || (overlay==Overlay::power)) return;
    SetOverlay(Overlay::brightness);
    PresentOverlay(hwnd,2200);
}
static void ShowActivity(HWND hwnd,ActivityCard card,UINT duration=2200) {
    if(paused || sessionLocked || !trayReady || (overlay==Overlay::volume) || (overlay==Overlay::power) || (overlay==Overlay::brightness))return;
    if((overlay==Overlay::notification))return;
    activityCard=std::move(card);SetOverlay(Overlay::activity);
    PresentOverlay(hwnd,duration);
}
static void ShowBluetoothEvent(HWND hwnd,const nagi::BluetoothProvider::Event& ev) {
    std::wstring subtitle;
    if(ev.lowBattery)subtitle=nagi::i18n::T(L"无线设备电量低，请及时充电");
    else subtitle=ev.connected?nagi::i18n::T(L"无线设备已连接"):nagi::i18n::T(L"无线设备已断开");
    std::wstring badge;
    if(ev.battery)badge=std::to_wstring(*ev.battery)+L"%";
    else badge=ev.connected?nagi::i18n::T(L"已连接"):nagi::i18n::T(L"已断开");
    ShowActivity(hwnd,{
        ev.glyph,
        ev.name,
        subtitle,
        badge,
        ev.connected && !ev.lowBattery,
        ev.battery?static_cast<int>(*ev.battery):-1
    },ev.lowBattery?3000:2200);
}
static void ShowNotification(HWND hwnd,nagi::NotificationProvider::Item item) {
    if(paused||sessionLocked||!trayReady||(overlay==Overlay::volume)||(overlay==Overlay::power)||(overlay==Overlay::brightness))return;
    QUERY_USER_NOTIFICATION_STATE quiet{};
    if(FAILED(SHQueryUserNotificationState(&quiet))||quiet!=QUNS_ACCEPTS_NOTIFICATIONS)return;
    if(IsFullscreen(hwnd))return;
    notificationItem=std::move(item);SetOverlay(Overlay::notification);
    PresentOverlay(hwnd,4500);
    if(suppressed){CancelOverlayTimer(hwnd);SetOverlay(Overlay::none);ShowMusic(hwnd);}
}
static bool ConfigureLockHints(HWND hwnd,bool enabled) {
    RAWINPUTDEVICE device{1,6,static_cast<DWORD>(enabled?RIDEV_INPUTSINK:RIDEV_REMOVE),enabled?hwnd:nullptr};
    if(!RegisterRawInputDevices(&device,1,sizeof(device)))return false;
    rawRegistered=enabled;return true;
}
static bool ReadLockToggleState(USHORT vkey) {
    const HWND fg=GetForegroundWindow();
    const DWORD fgTid=fg?GetWindowThreadProcessId(fg,nullptr):0;
    const DWORD curTid=GetCurrentThreadId();
    const bool attached=fgTid && fgTid!=curTid && AttachThreadInput(curTid,fgTid,TRUE);
    const bool isOn=(GetKeyState(vkey)&1)!=0;
    if(attached)AttachThreadInput(curTid,fgTid,FALSE);
    return isOn;
}
static void OnRawInput(HWND hwnd,HRAWINPUT handle) {
    if(!rawRegistered || !lockHints || paused)return;
    RAWINPUT input{};UINT bytes=sizeof(input);
    const UINT read=GetRawInputData(handle,RID_INPUT,&input,&bytes,sizeof(RAWINPUTHEADER));
    if(read==static_cast<UINT>(-1) || read<offsetof(RAWINPUT,data)+sizeof(RAWKEYBOARD) ||
       input.header.dwType!=RIM_TYPEKEYBOARD || !(input.data.keyboard.Flags&RI_KEY_BREAK))return;
    // Only show key-release events for three lock keys; never retain or transmit input.
    const USHORT vk=input.data.keyboard.VKey;
    const wchar_t* title=nullptr;
    switch(vk) {
    case VK_CAPITAL: title=nagi::i18n::T(L"Caps Lock · 大写锁定");break;
    case VK_NUMLOCK: title=nagi::i18n::T(L"Num Lock · 数字锁定");break;
    case VK_SCROLL: title=nagi::i18n::T(L"Scroll Lock · 滚动锁定");break;
    }
    if(title){
        const bool isOn=ReadLockToggleState(vk);
        ShowActivity(hwnd,{
            nagi::visual::Glyph::lock,
            title,
            nagi::i18n::T(L"键盘锁定状态"),
            nagi::i18n::T(isOn?L"已开启":L"已关闭"),
            isOn,
            -1
        },1800);
    }
}
static bool ConfigureUsbHints(HWND hwnd,bool enabled) {
    if(!enabled){if(usbNotify&&!UnregisterDeviceNotification(usbNotify))return false;usbNotify=nullptr;return true;}
    if(usbNotify)return true;
    DEV_BROADCAST_DEVICEINTERFACE_W filter{};filter.dbcc_size=sizeof(filter);
    filter.dbcc_devicetype=DBT_DEVTYP_DEVICEINTERFACE;filter.dbcc_classguid=usbInterface;
    usbNotify=RegisterDeviceNotificationW(hwnd,&filter,DEVICE_NOTIFY_WINDOW_HANDLE);
    return usbNotify!=nullptr;
}
static void OpenSystemSettings(HWND hwnd,const wchar_t* uri) {
    if(reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd,L"open",uri,nullptr,nullptr,SW_SHOWNORMAL))<=32)
        MessageBoxW(hwnd,nagi::i18n::T(L"无法打开 Windows 设置。"),L"Nagi",MB_OK|MB_ICONINFORMATION);
}
static void ShowOutputs(HWND hwnd) {
    std::wstring list=nagi::i18n::T(L"可用音频输出设备\n\n");
    auto outputs=audio.Outputs();
    if(outputs.empty())list+=nagi::i18n::T(L"未找到可用设备。");
    for(const auto& item:outputs)list+=(item.current?L"● ":L"○ ")+item.name+L"\n";
    list+=nagi::i18n::T(L"\n前往 Windows 声音设置切换默认设备？");
    if(MessageBoxW(hwnd,list.c_str(),nagi::i18n::T(L"Nagi · 音频输出"),MB_YESNO|MB_ICONINFORMATION)==IDYES)
        OpenSystemSettings(hwnd,L"ms-settings:sound");
}
static void OpenLyricsFolder(HWND hwnd) {
    auto path=nagi::LocalLyrics::Directory();
    if (path.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(path,ec);
    if (!ec) ShellExecuteW(hwnd,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
}
static HICON CreateTrayIcon() {
    const int n=std::clamp(GetSystemMetrics(SM_CXSMICON),16,64);
    return static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1),IMAGE_ICON,n,n,0));
}
static void Tray(HWND hwnd, bool add) {
    NOTIFYICONDATAW data{sizeof(data)};
    data.hWnd = hwnd; data.uID = 1;
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    data.uCallbackMessage = trayMessage;
    if(add&&!trayIcon)trayIcon=CreateTrayIcon();
    data.hIcon = trayIcon?trayIcon:LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(data.szTip, nagi::i18n::T(L"Nagi · 后台运行"));
    trayReady = add && Shell_NotifyIconW(NIM_ADD, &data);
    trayV4=false;
    if(trayReady){data.uVersion=NOTIFYICON_VERSION_4;trayV4=Shell_NotifyIconW(NIM_SETVERSION,&data)!=FALSE;}
    if (!add) {Shell_NotifyIconW(NIM_DELETE, &data);if(trayIcon)DestroyIcon(trayIcon);trayIcon=nullptr;}
}
static void DisableHotkeys(HWND hwnd) {
    UnregisterHotKey(hwnd, upKey); UnregisterHotKey(hwnd, downKey); UnregisterHotKey(hwnd, muteKey);
    if(takeoverHook){UnhookWinEvent(takeoverHook);takeoverHook=nullptr;}
    hotkeys = false;
}
static HWND takeoverHost=nullptr;
static void CALLBACK ForegroundChanged(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD) {
    if(takeoverHost)PostMessageW(takeoverHost,takeoverCheck,0,0);
}
static bool CanTakeOver(HWND hwnd) {
    return trayReady && sessionEvents && !sessionLocked && !paused && !IsFullscreen(hwnd,true)
        && audio.Read(volume,muted);
}
static bool EnableHotkeys(HWND hwnd) {
    if(hotkeys)return true;
    if(!CanTakeOver(hwnd))return false;
    takeoverHost=hwnd;
    takeoverHook=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,
        ForegroundChanged,0,0,WINEVENT_OUTOFCONTEXT);
    if(takeoverHook && RegisterHotKey(hwnd,upKey,0,VK_VOLUME_UP)
        && RegisterHotKey(hwnd,downKey,0,VK_VOLUME_DOWN)
        && RegisterHotKey(hwnd,muteKey,0,VK_VOLUME_MUTE)) {
        hotkeys=true;return true;
    }
    DisableHotkeys(hwnd);return false;
}
static void SetAudioMode(HWND hwnd,int mode) {
    // 0: Windows only; 1: mirror; 2: experimental session-only volume key takeover.
    if(mode==2) {
        if(hotkeys)return;
        if(MessageBoxW(hwnd,nagi::i18n::T(L"临时接管三个音量按键？此功能不保证隐藏系统原生浮窗。暂停、锁屏、全屏避让或音频故障时会解除接管。"),L"Nagi",MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
        if(!EnableHotkeys(hwnd)){
            MessageBoxW(hwnd,nagi::i18n::T(L"无法接管音量键，已保留原来的音量模式。"),L"Nagi",MB_OK|MB_ICONINFORMATION);
            return;
        }
        showAudioEnabled=true;
        // Store mirror only; never re-arm key takeover automatically on restart.
    }else{
        DisableHotkeys(hwnd);showAudioEnabled=mode==1;
    }
    SaveSetting(hwnd,L"audio",showAudioEnabled);
    if(!showAudioEnabled && (overlay==Overlay::volume)){StopDrag(hwnd);SetOverlay(Overlay::none);CancelOverlayTimer(hwnd);ShowMusic(hwnd);}
}
static std::filesystem::path ZTMarker() {
    auto dir=nagi::LocalLyrics::Directory();
    return dir.empty()?std::filesystem::path{}:dir.parent_path()/L"enable_ztmusic";
}
static bool ZTEnabled() {
    std::error_code ec; auto marker=ZTMarker();
    return !marker.empty() && std::filesystem::is_regular_file(marker,ec);
}
static void ToggleZTBridge(HWND hwnd) {
    auto marker=ZTMarker();
    if (marker.empty()) return;
    std::error_code ec;
    if (ZTEnabled()) {
        std::filesystem::remove(marker,ec);
        if (!ec) {
            std::filesystem::remove(marker.parent_path()/L"media_com.zheting.music.json",ec);
            ec.clear();
            std::filesystem::remove(marker.parent_path()/L"media_com.zheting.music.dev.json",ec);
        }
    } else {
        std::filesystem::create_directories(marker.parent_path(),ec);
        if (!ec) {
            std::ofstream file(marker,std::ios::binary);
            if (file) file<<"1";
            else MessageBoxW(hwnd,nagi::i18n::T(L"无法启用哲听本地联动。"),L"Nagi",MB_OK|MB_ICONWARNING);
        }
    }
    media.Refresh();
}
static void SetPaused(HWND hwnd,bool value,unsigned minutes=0) {
    if(value && !trayReady)return;
    paused=value;pauseDeadline=0;StopInteraction(hwnd);StopDrag(hwnd);StopResize(hwnd,false);
    KillTimer(hwnd,pauseTimer);CancelOverlayTimer(hwnd);ProgressTimer(hwnd,false);DesktopTimer(hwnd,false);
    SetOverlay(Overlay::none);suppressed=false;
    if(paused) {
        // Never intercept hardware volume keys while the island is hidden.
        DisableHotkeys(hwnd);
        ShowWindow(hwnd,SW_HIDE);
        if(minutes) {
            pauseDeadline=GetTickCount64()+minutes*60000ULL;
            if(!SetTimer(hwnd,pauseTimer,minutes*60000U,nullptr)) {
                pauseDeadline=0;
                MessageBoxW(hwnd,nagi::i18n::T(L"定时暂停不可用，请通过托盘手动恢复展示。"),L"Nagi",MB_OK|MB_ICONWARNING);
            }
        }
    } else ShowMusic(hwnd);
}
static void SetPanelShortcut(HWND hwnd,bool enabled,bool persist) {
    if(panelShortcut){UnregisterHotKey(hwnd,panelKey);panelShortcut=false;}
    if(enabled) {
        panelShortcut=RegisterHotKey(hwnd,panelKey,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,'N')!=FALSE;
        if(!panelShortcut && persist)MessageBoxW(hwnd,nagi::i18n::T(L"无法注册 Ctrl+Alt+N，请使用托盘图标。"),L"Nagi",MB_OK|MB_ICONINFORMATION);
    }
    if(persist)SaveSetting(hwnd,L"panel_shortcut",panelShortcut);
}
static void DismissNotification(HWND hwnd) {
    if(!(overlay==Overlay::notification))return;
    SetOverlay(Overlay::none);CancelOverlayTimer(hwnd);ShowMusic(hwnd);
}
static void NotificationResult(HWND hwnd,nagi::NotificationProvider::Result result,bool interactive) {
    using R=nagi::NotificationProvider::Result;
    if(result==R::pending)return;
    notificationEnabled=result==R::active;
    if(interactive)SaveSetting(hwnd,L"notifications",notificationEnabled);
    if(!notificationEnabled)DismissNotification(hwnd);
    if(!interactive||notificationEnabled)return;
    const wchar_t* message=result==R::unavailable
        ? nagi::i18n::T(L"通知镜像需要应用包身份，当前普通 EXE 暂不支持。")
        : result==R::denied?nagi::i18n::T(L"未获得通知读取权限，可在 Windows 设置中检查通知隐私权限。")
        : nagi::i18n::T(L"当前安装方式不支持通知监听。");
    MessageBoxW(hwnd,message,nagi::i18n::T(L"Nagi · 通知"),MB_OK|MB_ICONINFORMATION);
}
static void ShowDiagnostics(HWND hwnd) {
    const auto yes=[](bool v){return v?nagi::i18n::T(L"是"):nagi::i18n::T(L"否");};
    std::wstring report=L"Nagi v0.17.0\n\n";
    report+=nagi::i18n::T(L"托盘已注册：");report+=yes(trayReady);
    report+=nagi::i18n::T(L"\n媒体会话可用：");report+=yes(!music.title.empty());
    report+=nagi::i18n::T(L"\n音频端点可用：");report+=yes(audio.Read(volume,muted));
    report+=nagi::i18n::T(L"\n音量模式：");report+=hotkeys?nagi::i18n::T(L"实验性按键接管"):showAudioEnabled?nagi::i18n::T(L"镜像"):nagi::i18n::T(L"仅 Windows");
    report+=nagi::i18n::T(L"\n音量键已接管：");report+=yes(hotkeys);
    report+=nagi::i18n::T(L"\n已收到亮度事件：");report+=yes(brightnessKnown);
    report+=nagi::i18n::T(L"\n哲听联动已启用：");report+=yes(ZTEnabled());
    report+=nagi::i18n::T(L"\n展示已暂停：");report+=yes(paused);
    report+=nagi::i18n::T(L"\n当前程序已注册开机启动：");report+=yes(nagi::background::StartupEnabled());
    report+=nagi::i18n::T(L"\nCtrl+Alt+N 已注册：");report+=yes(panelShortcut);
    report+=L"\nDPI: "+std::to_wstring(GetDpiForWindow(hwnd));
    report+=nagi::i18n::T(L"\nAcrylic 已启用：");report+=yes(acrylicEnabled);
    report+=nagi::i18n::T(L"\n锁定键事件已注册：");report+=yes(rawRegistered);
    report+=nagi::i18n::T(L"\nUSB 事件已注册：");report+=yes(usbNotify!=nullptr);
    report+=nagi::i18n::T(L"\n蓝牙监听可用：");report+=yes(bluetooth.Active());
    report+=nagi::i18n::T(L"\n已连接无线设备：");report+=std::to_wstring(bluetooth.ConnectedDevices().size());
    report+=nagi::i18n::T(L"\n应用包身份可用：");report+=yes(nagi::NotificationProvider::HasIdentity());
    report+=nagi::i18n::T(L"\n通知监听已启用：");report+=yes(notifications.Active());
    report+=nagi::i18n::T(L"\n会话隐私事件已注册：");report+=yes(sessionEvents);
    report+=nagi::i18n::T(L"\n\n仅显示本地状态，不记录历史，不上传数据。");
    MessageBoxW(hwnd,report.c_str(),nagi::i18n::T(L"Nagi · 诊断"),MB_OK|MB_ICONINFORMATION);
}
static nagi::tray::State BuildTrayState() {
    HIGHCONTRASTW hc{sizeof(hc)};
    const bool contrast=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0) && (hc.dwFlags&HCF_HIGHCONTRASTON);
    auto devs=bluetooth.ConnectedDevices();
    std::wstring summary;
    nagi::visual::Glyph devGlyph=nagi::visual::Glyph::bluetooth;
    if(!devs.empty()){
        devGlyph=devs.front().glyph;
        for(size_t i=0;i<devs.size()&&i<2;++i){
            if(i>0)summary+=L"  ·  ";
            summary+=devs[i].name;
            if(devs[i].battery)summary+=L" "+std::to_wstring(*devs[i].battery)+L"%";
        }
        if(devs.size()>2)summary+=L" +"+std::to_wstring(devs.size()-2);
    }
    return {LightTheme(),contrast,showMusicEnabled,showAudioEnabled,showPowerEnabled,showBrightnessEnabled,avoidFullscreen,ZTEnabled(),
        music.title.empty()?L"":music.title+(music.artist.empty()?L"":L" · "+music.artist),paused,startupEnabled,
        summary,static_cast<int>(devs.size()),devGlyph};
}
static void UpdateTrayPanel() {
    if (!nagi::tray::panel || !IsWindowVisible(nagi::tray::panel)) return;
    nagi::tray::SetState(BuildTrayState());
}
static void OpenTrayPanel(HWND hwnd) {
    startupEnabled=nagi::background::StartupEnabled();
    if(bluetoothHints)bluetooth.Refresh();
    nagi::tray::SetState(BuildTrayState());
    nagi::tray::Open(hwnd);
}
static void UpdateSettings(bool force=false) {
    using nagi::settings_ui::Row;
    if(!force&&(!nagi::settings_ui::window||!IsWindowVisible(nagi::settings_ui::window)))return;
    const auto toggle=[](UINT id,const wchar_t* label,bool on,const wchar_t* detail)->Row{
        return {id,label,detail,true,on};
    };
    nagi::settings_ui::SetPages({
        {toggle(startupId,nagi::i18n::T(L"开机启动"),startupEnabled,nagi::i18n::T(L"登录 Windows 后运行")),toggle(shortcutId,nagi::i18n::T(L"全局快捷键"),panelShortcut,nagi::i18n::T(L"Ctrl+Alt+N 打开管理面板")),{pauseId,paused?nagi::i18n::T(L"恢复展示"):nagi::i18n::T(L"暂停展示"),nagi::i18n::T(L"后台继续运行")},{pause30Id,nagi::i18n::T(L"暂停 30 分钟"),nagi::i18n::T(L"到期自动恢复")},{languageId,nagi::i18n::english.load()?L"Language · English":L"语言 · 简体中文",nagi::i18n::T(L"点击切换界面语言")}},
        {toggle(musicSettingId,nagi::i18n::T(L"音乐与歌词"),showMusicEnabled,nagi::i18n::T(L"显示当前音乐及可用歌词")),toggle(ztBridgeId,nagi::i18n::T(L"哲听联动"),ZTEnabled(),nagi::i18n::T(L"需要哲听发布端支持")),{autoPlayerId,nagi::i18n::T(L"自动选择播放器"),nagi::i18n::T(L"优先已联动的哲听")},{lyricsId,nagi::i18n::T(L"打开歌词目录"),nagi::i18n::T(L"本地 LRC 回退")}},
        {toggle(fullscreenId,nagi::i18n::T(L"全屏避让"),avoidFullscreen,nagi::i18n::T(L"全屏应用出现时隐藏浮窗")),toggle(bottomSettingId,nagi::i18n::T(L"底部显示"),bottomAnchor,nagi::i18n::T(L"关闭时使用工作区顶部")),toggle(primarySettingId,nagi::i18n::T(L"固定主显示器"),primaryMonitor,nagi::i18n::T(L"关闭时使用当前浮窗或鼠标所在屏幕"))},
        {{widthId,nagi::i18n::T(L"音乐岛宽度 · ")+std::to_wstring(islandWidth)+L" DIP",nagi::i18n::T(L"点击切换宽度预设")},{marginId,nagi::i18n::T(L"边缘间距 · ")+std::to_wstring(islandMargin)+L" DIP",nagi::i18n::T(L"点击切换间距预设")},{fontId,nagi::i18n::T(L"歌词字号 · ")+std::to_wstring(lyricSize)+L" DIP",nagi::i18n::T(L"点击切换字号预设")},toggle(motionId,nagi::i18n::T(L"减少动画"),reduceMotion,nagi::i18n::T(L"额外关闭 Nagi 动画，仍遵循系统辅助功能")),toggle(acrylicId,nagi::i18n::T(L"实验性 Acrylic"),acrylicEnabled,nagi::i18n::T(L"仅临时浮窗，依赖 Windows 11 与透明效果设置"))},
        {toggle(audioSettingId,nagi::i18n::T(L"自动音量提示"),showAudioEnabled,nagi::i18n::T(L"关闭后保留 Windows 原生行为")),toggle(powerSettingId,nagi::i18n::T(L"电源提示"),showPowerEnabled,nagi::i18n::T(L"电源与低电量变化")),toggle(brightnessSettingId,nagi::i18n::T(L"亮度提示"),showBrightnessEnabled,nagi::i18n::T(L"依赖系统亮度事件")),toggle(lockId,nagi::i18n::T(L"锁定键提示"),lockHints,nagi::i18n::T(L"显示 Caps/Num/Scroll Lock 开启状态")),toggle(usbId,nagi::i18n::T(L"USB 插拔提示"),usbHints,nagi::i18n::T(L"仅显示连接状态")),{outputsId,nagi::i18n::T(L"查看音频输出设备"),nagi::i18n::T(L"在 Windows 设置中切换设备")},toggle(bluetoothHintsId,nagi::i18n::T(L"蓝牙与无线设备提示"),bluetoothHints,nagi::i18n::T(L"监听已配对蓝牙及无线外设连接与电量"))},
        {toggle(notificationId,nagi::i18n::T(L"通知镜像"),notifications.Active(),nagi::i18n::T(L"需要包身份与 Windows 授权")),toggle(previewId,nagi::i18n::T(L"通知正文"),notificationPreview&&sessionEvents,nagi::i18n::T(L"可能包含敏感内容，默认关闭")),{notificationDemoId,nagi::i18n::T(L"预览通知样式"),nagi::i18n::T(L"仅显示示例消息")},{notificationSettingsId,nagi::i18n::T(L"Windows 通知设置"),nagi::i18n::T(L"管理系统通知权限")},{excludeAppId,nagi::i18n::T(L"屏蔽最近通知应用"),nagi::i18n::T(L"仅影响 Nagi，不删除系统通知"),!lastNotificationAppId.empty()},{clearFilterId,nagi::i18n::T(L"清除应用过滤"),excludedNotificationApp.empty()?nagi::i18n::T(L"未设置"):excludedNotificationApp,!excludedNotificationApp.empty()}},
        {{diagnosticsId,nagi::i18n::T(L"运行诊断"),nagi::i18n::T(L"仅显示本地运行状态")},{displaySettingsId,nagi::i18n::T(L"Windows 显示设置"),nagi::i18n::T(L"管理显示器与内屏亮度")},{bluetoothSettingsId,nagi::i18n::T(L"Windows 蓝牙设置"),nagi::i18n::T(L"管理蓝牙设备")},{bluetoothListId,nagi::i18n::T(L"查看无线与蓝牙设备"),nagi::i18n::T(L"已连接设备的实时电量与状态")},{internalUpId,nagi::i18n::T(L"内屏亮度 +10%"),nagi::i18n::T(L"仅单一活动 WMI 屏幕")},{internalDownId,nagi::i18n::T(L"内屏亮度 -10%"),nagi::i18n::T(L"仅单一活动 WMI 屏幕")},{0,nagi::i18n::T(L"Nagi · 凪  v0.17.0"),nagi::i18n::T(L"安静存在，恰时响应。"),false}}
    });
}
static void OpenSettings(HWND hwnd){
    nagi::tray::Hide();startupEnabled=nagi::background::StartupEnabled();UpdateSettings(true);nagi::settings_ui::Open(hwnd);
}
static void ExecuteCommand(HWND hwnd,UINT command) {
    switch (command) {
    case autoPlayerId: SavePlayer(hwnd,L""); break;
    case pauseId: SetPaused(hwnd,!paused); break;
    case pause15Id: SetPaused(hwnd,true,15); break;
    case pause30Id: SetPaused(hwnd,true,30); break;
    case pause60Id: SetPaused(hwnd,true,60); break;
    case startupId:
        if(!nagi::background::SetStartup(!nagi::background::StartupEnabled()))
            MessageBoxW(hwnd,nagi::i18n::T(L"无法更新开机启动设置。"),L"Nagi",MB_OK|MB_ICONWARNING);
        startupEnabled=nagi::background::StartupEnabled();break;
    case shortcutId: SetPanelShortcut(hwnd,!panelShortcut,true);break;
    case diagnosticsId: ShowDiagnostics(hwnd);break;
    case openPanelId: OpenTrayPanel(hwnd);break;
    case settingsId: OpenSettings(hwnd);break;
    case languageId:{
        const bool english=!nagi::i18n::english.load();
        nagi::i18n::english.store(english);SaveSetting(hwnd,L"english_ui",english);
        NOTIFYICONDATAW data{sizeof(data)};data.hWnd=hwnd;data.uID=1;data.uFlags=NIF_TIP|NIF_SHOWTIP;
        wcscpy_s(data.szTip,nagi::i18n::T(L"Nagi · 后台运行"));
        if(trayReady)Shell_NotifyIconW(NIM_MODIFY,&data);
        nagi::tray::RefreshTheme();nagi::settings_ui::RefreshLanguage();
        // Discard transient strings already composed in the previous language.
        if(overlay==Overlay::activity || overlay==Overlay::notification){CancelOverlayTimer(hwnd);SetOverlay(Overlay::none);ShowMusic(hwnd);}
        InvalidateRect(hwnd,nullptr,FALSE);break;
    }
    case widthId: islandWidth=islandWidth<340?340:islandWidth<400?400:islandWidth<460?460:300;SaveNumber(hwnd,L"island_width",islandWidth);Position(hwnd);InvalidateRect(hwnd,nullptr,FALSE);break;
    case marginId: islandMargin=islandMargin<10?10:islandMargin<16?16:islandMargin<24?24:4;SaveNumber(hwnd,L"island_margin",islandMargin);Position(hwnd);break;
    case fontId: lyricSize=lyricSize<13?13:lyricSize<15?15:lyricSize<17?17:12;SaveNumber(hwnd,L"lyric_size",lyricSize);RefreshLyricFormat();InvalidateRect(hwnd,nullptr,FALSE);break;
    case acrylicId: acrylicEnabled=!acrylicEnabled;SaveSetting(hwnd,L"acrylic",acrylicEnabled);UpdateMaterial(hwnd);InvalidateRect(hwnd,nullptr,FALSE);break;
    case motionId: reduceMotion=!reduceMotion;SaveSetting(hwnd,L"reduce_motion",reduceMotion);RefreshVisuals(hwnd);break;
    case notificationId:
        if(notifications.Active()||notifications.Pending()) {
            notifications.Stop();lastNotificationApp.clear();lastNotificationAppId.clear();notificationEnabled=false;SaveSetting(hwnd,L"notifications",false);DismissNotification(hwnd);
        } else if(MessageBoxW(hwnd,nagi::i18n::T(L"允许 Nagi 在本地展示 Windows 新通知？默认只显示应用名称，不改变系统通知。"),L"Nagi",MB_YESNO|MB_ICONQUESTION)==IDYES)
            NotificationResult(hwnd,notifications.Start(hwnd,true),true);
        break;
    case previewId:
        if(!notificationPreview && !sessionEvents){MessageBoxW(hwnd,nagi::i18n::T(L"会话隐私事件不可用，正文预览保持关闭。"),L"Nagi",MB_OK|MB_ICONINFORMATION);break;}
        if(!notificationPreview && MessageBoxW(hwnd,nagi::i18n::T(L"通知可能包含私人消息或验证码。确定在桌面显示正文？"),L"Nagi",MB_YESNO|MB_ICONWARNING)!=IDYES)break;
        notificationPreview=!notificationPreview;SaveSetting(hwnd,L"notification_preview",notificationPreview);DismissNotification(hwnd);break;
    case excludeAppId:
        if(!lastNotificationAppId.empty()){
            const auto name=lastNotificationApp;const auto id=lastNotificationAppId;
            const auto prompt=nagi::i18n::T(L"隐藏来自「")+name+nagi::i18n::T(L"」的后续通知？此设置仅影响 Nagi。");
            if(MessageBoxW(hwnd,prompt.c_str(),nagi::i18n::T(L"Nagi · 通知过滤"),MB_YESNO|MB_ICONQUESTION)==IDYES){SaveExcludedApp(hwnd,id);DismissNotification(hwnd);}
        }break;
    case clearFilterId: SaveExcludedApp(hwnd,L"");break;
    case notificationSettingsId: OpenSystemSettings(hwnd,L"ms-settings:notifications");break;
    case notificationDemoId: ShowNotification(hwnd,{nagi::i18n::T(L"Nagi · 示例"),nagi::i18n::T(L"通知预览"),nagi::i18n::T(L"仅为示例，并非真实系统消息")});break;
    case lockId:
        if(ConfigureLockHints(hwnd,!lockHints)){lockHints=!lockHints;SaveSetting(hwnd,L"lock_key_hints",lockHints);}
        else MessageBoxW(hwnd,nagi::i18n::T(L"锁定键事件注册失败。"),L"Nagi",MB_OK|MB_ICONWARNING);
        break;
    case usbId:
        if(ConfigureUsbHints(hwnd,!usbHints)){usbHints=!usbHints;SaveSetting(hwnd,L"usb_hints",usbHints);}
        else MessageBoxW(hwnd,nagi::i18n::T(L"USB 事件注册失败。"),L"Nagi",MB_OK|MB_ICONWARNING);
        break;
    case soundSettingsId: OpenSystemSettings(hwnd,L"ms-settings:sound");break;
    case bluetoothSettingsId: OpenSystemSettings(hwnd,L"ms-settings:bluetooth");break;
    case bluetoothHintsId:
        if(bluetoothHints){bluetooth.Stop();bluetoothHints=false;}
        else {bluetoothHints=bluetooth.Start(hwnd);if(!bluetoothHints)MessageBoxW(hwnd,nagi::i18n::T(L"蓝牙设备监听不可用。"),L"Nagi",MB_OK|MB_ICONINFORMATION);}
        SaveSetting(hwnd,L"bluetooth_hints",bluetoothHints);break;
    case bluetoothListId:{
        std::wstring list;
        if(!bluetooth.Active())list=nagi::i18n::T(L"请先开启蓝牙连接提示。");
        else {for(const auto& name:bluetooth.Connected())list+=name+L"\n";if(list.empty())list=nagi::i18n::T(L"暂未检测到已连接的配对设备。");}
        MessageBoxW(hwnd,list.c_str(),nagi::i18n::T(L"Nagi · 蓝牙设备"),MB_OK|MB_ICONINFORMATION);break;
    }
    case internalUpId: case internalDownId:
        if(brightnessControl.Start(hwnd,nullptr,command==internalUpId?1:-1,true))internalBrightnessRequest=true;
        else MessageBoxW(hwnd,nagi::i18n::T(L"亮度调节正忙或不可用。"),L"Nagi",MB_OK|MB_ICONINFORMATION);
        break;
    case displaySettingsId: OpenSystemSettings(hwnd,L"ms-settings:display");break;
    case outputsId: ShowOutputs(hwnd);break;
    case brightnessUpId: case brightnessDownId: {
        POINT p{};GetCursorPos(&p);
        HMONITOR monitor=primaryMonitor?MonitorFromPoint(POINT{0,0},MONITOR_DEFAULTTOPRIMARY):MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST);
        if(brightnessControl.Start(hwnd,monitor,command==brightnessUpId?1:-1))internalBrightnessRequest=false;
        else
            MessageBoxW(hwnd,nagi::i18n::T(L"亮度调节正忙或不可用。"),L"Nagi",MB_OK|MB_ICONINFORMATION);
        break;
    }
    case fullscreenId: avoidFullscreen=!avoidFullscreen; SaveSetting(hwnd,L"avoid_fullscreen",avoidFullscreen); if (HasOverlay()) Reveal(hwnd); else ShowMusic(hwnd); break;
    case musicSettingId: StopDrag(hwnd);showMusicEnabled=!showMusicEnabled; SaveSetting(hwnd,L"music",showMusicEnabled); ShowMusic(hwnd); break;
    case audioSettingId: SetAudioMode(hwnd,showAudioEnabled?0:1);break;
    case systemAudioId: SetAudioMode(hwnd,0);break;
    case mirrorAudioId: SetAudioMode(hwnd,1);break;
    case powerSettingId: showPowerEnabled=!showPowerEnabled; SaveSetting(hwnd,L"power",showPowerEnabled); if (!showPowerEnabled && (overlay==Overlay::power)) {SetOverlay(Overlay::none); CancelOverlayTimer(hwnd); ShowMusic(hwnd);} break;
    case brightnessSettingId: showBrightnessEnabled=!showBrightnessEnabled; SaveSetting(hwnd,L"brightness",showBrightnessEnabled); if (!showBrightnessEnabled && (overlay==Overlay::brightness)) {SetOverlay(Overlay::none); CancelOverlayTimer(hwnd); ShowMusic(hwnd);} break;
    case bottomSettingId: bottomAnchor=!bottomAnchor; SaveSetting(hwnd,L"bottom_anchor",bottomAnchor); Position(hwnd); break;
    case primarySettingId: primaryMonitor=!primaryMonitor; SaveSetting(hwnd,L"primary_monitor",primaryMonitor); Position(hwnd); break;
    case showId: ShowFlyout(hwnd); break;
    case muteId: audio.ToggleMute(); ShowFlyout(hwnd); break;
    case replaceId: SetAudioMode(hwnd,2);break;
    case powerId: ShowPower(hwnd); break;
    case lyricsId: OpenLyricsFolder(hwnd); break;
    case ztBridgeId: ToggleZTBridge(hwnd); break;
    case exitId: DestroyWindow(hwnd); return;
    }
    UpdateTrayPanel();UpdateSettings();
}
static std::wstring PlayerLabel(const std::wstring& app) {
    if(app==L"com.zheting.music")return nagi::i18n::T(L"哲听");
    if(app==L"com.zheting.music.dev")return nagi::i18n::T(L"哲听（开发版）");
    return app;
}
static void Menu(HWND hwnd) {
    nagi::tray::Hide();
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu,MF_STRING,openPanelId,nagi::i18n::T(L"打开管理面板"));
    SetMenuDefaultItem(menu,openPanelId,FALSE);
    AppendMenuW(menu,MF_STRING,settingsId,nagi::i18n::T(L"打开设置"));
    AppendMenuW(menu,MF_STRING,languageId,nagi::i18n::english.load()?L"语言 · 简体中文":L"Language · English");
    AppendMenuW(menu, MF_STRING | (paused?MF_CHECKED:MF_UNCHECKED),pauseId,paused?nagi::i18n::T(L"恢复展示"):nagi::i18n::T(L"暂停展示"));
    HMENU pauses=CreatePopupMenu();
    if(pauses){
        AppendMenuW(pauses,MF_STRING,pause15Id,nagi::i18n::T(L"15 分钟"));
        AppendMenuW(pauses,MF_STRING,pause30Id,nagi::i18n::T(L"30 分钟"));
        AppendMenuW(pauses,MF_STRING,pause60Id,nagi::i18n::T(L"1 小时"));
        if(!AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(pauses),nagi::i18n::T(L"定时暂停")))DestroyMenu(pauses);
    }
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    HMENU notificationMenu=CreatePopupMenu();
    if(notificationMenu){
        AppendMenuW(notificationMenu,MF_STRING|(notifications.Active()||notifications.Pending()?MF_CHECKED:MF_UNCHECKED),notificationId,nagi::i18n::T(L"通知镜像（需应用包身份）"));
        AppendMenuW(notificationMenu,MF_STRING|(notificationPreview&&sessionEvents?MF_CHECKED:MF_UNCHECKED),previewId,nagi::i18n::T(L"显示通知正文（涉及隐私）"));
        AppendMenuW(notificationMenu,MF_STRING,notificationDemoId,nagi::i18n::T(L"预览通知样式"));
        AppendMenuW(notificationMenu,MF_STRING|(!lastNotificationAppId.empty()?MF_ENABLED:MF_GRAYED),excludeAppId,nagi::i18n::T(L"屏蔽最近通知应用"));
        AppendMenuW(notificationMenu,MF_STRING|(!excludedNotificationApp.empty()?MF_ENABLED:MF_GRAYED),clearFilterId,nagi::i18n::T(L"清除应用过滤"));
        AppendMenuW(notificationMenu,MF_STRING,notificationSettingsId,nagi::i18n::T(L"Windows 通知设置"));
        if(!AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(notificationMenu),nagi::i18n::T(L"通知")))DestroyMenu(notificationMenu);
    }
    HMENU devices=CreatePopupMenu();
    if(devices){
        AppendMenuW(devices,MF_STRING,showId,nagi::i18n::T(L"查看音量"));
        AppendMenuW(devices,MF_STRING,muteId,nagi::i18n::T(L"切换静音"));
        AppendMenuW(devices,MF_STRING,powerId,nagi::i18n::T(L"查看电源状态"));
        AppendMenuW(devices,MF_SEPARATOR,0,nullptr);
        AppendMenuW(devices,MF_STRING,outputsId,nagi::i18n::T(L"查看音频输出设备"));
        AppendMenuW(devices,MF_STRING,soundSettingsId,nagi::i18n::T(L"Windows 声音设置"));
        AppendMenuW(devices,MF_STRING,bluetoothSettingsId,nagi::i18n::T(L"Windows 蓝牙设置"));
        AppendMenuW(devices,MF_STRING|(bluetoothHints?MF_CHECKED:MF_UNCHECKED),bluetoothHintsId,nagi::i18n::T(L"蓝牙连接提示"));
        AppendMenuW(devices,MF_STRING,bluetoothListId,nagi::i18n::T(L"查看已连接蓝牙设备"));
        AppendMenuW(devices,MF_SEPARATOR,0,nullptr);
        AppendMenuW(devices,MF_STRING|(brightnessControl.Busy()?MF_GRAYED:MF_ENABLED),brightnessUpId,nagi::i18n::T(L"显示器亮度 +10%（DDC/CI）"));
        AppendMenuW(devices,MF_STRING|(brightnessControl.Busy()?MF_GRAYED:MF_ENABLED),brightnessDownId,nagi::i18n::T(L"显示器亮度 -10%（DDC/CI）"));
        AppendMenuW(devices,MF_STRING|(brightnessControl.Busy()?MF_GRAYED:MF_ENABLED),internalUpId,nagi::i18n::T(L"内置屏幕亮度 +10%（WMI）"));
        AppendMenuW(devices,MF_STRING|(brightnessControl.Busy()?MF_GRAYED:MF_ENABLED),internalDownId,nagi::i18n::T(L"内置屏幕亮度 -10%（WMI）"));
        AppendMenuW(devices,MF_STRING,displaySettingsId,nagi::i18n::T(L"Windows 显示设置"));
        if(!AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(devices),nagi::i18n::T(L"设备与显示")))DestroyMenu(devices);
    }

    HMENU audioModes=CreatePopupMenu();
    if(audioModes) {
        AppendMenuW(audioModes,MF_STRING,systemAudioId,nagi::i18n::T(L"仅 Windows"));
        AppendMenuW(audioModes,MF_STRING,mirrorAudioId,nagi::i18n::T(L"镜像系统音量"));
        AppendMenuW(audioModes,MF_STRING,replaceId,nagi::i18n::T(L"实验性音量键接管（仅本次运行）"));
        CheckMenuItem(audioModes,systemAudioId,MF_BYCOMMAND|(!showAudioEnabled&&!hotkeys?MF_CHECKED:MF_UNCHECKED));
        CheckMenuItem(audioModes,mirrorAudioId,MF_BYCOMMAND|(showAudioEnabled&&!hotkeys?MF_CHECKED:MF_UNCHECKED));
        CheckMenuItem(audioModes,replaceId,MF_BYCOMMAND|(hotkeys?MF_CHECKED:MF_UNCHECKED));
        if(!AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(audioModes),nagi::i18n::T(L"音量浮窗模式")))DestroyMenu(audioModes);
    }
    HMENU settings=CreatePopupMenu();
    if (settings) {
        auto option=[&](UINT id,const wchar_t* label,bool enabled){AppendMenuW(settings,MF_STRING | (enabled?MF_CHECKED:MF_UNCHECKED),id,label);};
        option(fullscreenId,nagi::i18n::T(L"全屏应用自动避让"),avoidFullscreen);
        option(musicSettingId,nagi::i18n::T(L"音乐与歌词"),showMusicEnabled);
        option(audioSettingId,nagi::i18n::T(L"自动音量提示"),showAudioEnabled);
        option(powerSettingId,nagi::i18n::T(L"自动电源提示"),showPowerEnabled);
        option(brightnessSettingId,nagi::i18n::T(L"自动亮度提示"),showBrightnessEnabled);
        option(lockId,nagi::i18n::T(L"锁定键按下提示（实验性）"),lockHints);
        option(usbId,nagi::i18n::T(L"USB 插拔提示"),usbHints);
        AppendMenuW(settings,MF_SEPARATOR,0,nullptr);
        option(bottomSettingId,nagi::i18n::T(L"显示于工作区底部"),bottomAnchor);
        option(primarySettingId,nagi::i18n::T(L"固定在主显示器"),primaryMonitor);
        if (!AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(settings),nagi::i18n::T(L"显示与活动设置"))) DestroyMenu(settings);
    }
    HMENU players=CreatePopupMenu();
    const auto playerList=music.players;
    if (players) {
        AppendMenuW(players,MF_STRING|(ZTEnabled()?MF_CHECKED:MF_UNCHECKED),ztBridgeId,nagi::i18n::T(L"哲听歌词与待播队列"));
        AppendMenuW(players,MF_STRING,lyricsId,nagi::i18n::T(L"打开本地歌词目录"));
        AppendMenuW(players,MF_SEPARATOR,0,nullptr);
        AppendMenuW(players,MF_STRING | (music.selectedApp.empty()?MF_CHECKED:MF_UNCHECKED),autoPlayerId,nagi::i18n::T(L"自动选择（优先已联动的哲听）"));
        for (size_t i=0;i<playerList.size() && i<32;++i)
            AppendMenuW(players,MF_STRING | (music.selectedApp==playerList[i]?MF_CHECKED:MF_UNCHECKED),playerBaseId+i,PlayerLabel(playerList[i]).c_str());
        if (!AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(players),nagi::i18n::T(L"音乐播放器"))) DestroyMenu(players);
    }
    HMENU backgroundMenu=CreatePopupMenu();
    if(backgroundMenu){
        startupEnabled=nagi::background::StartupEnabled();
        AppendMenuW(backgroundMenu,MF_STRING|(startupEnabled?MF_CHECKED:MF_UNCHECKED),startupId,nagi::i18n::T(L"开机启动"));
        AppendMenuW(backgroundMenu,MF_STRING|(panelShortcut?MF_CHECKED:MF_UNCHECKED),shortcutId,nagi::i18n::T(L"管理面板快捷键（Ctrl+Alt+N）"));
        AppendMenuW(backgroundMenu,MF_STRING,diagnosticsId,nagi::i18n::T(L"运行诊断"));
        if(!AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(backgroundMenu),nagi::i18n::T(L"后台与诊断")))DestroyMenu(backgroundMenu);
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, exitId, nagi::i18n::T(L"退出 Nagi"));
    POINT p{}; GetCursorPos(&p);
    NOTIFYICONIDENTIFIER ni{sizeof(ni)};ni.hWnd=hwnd;ni.uID=1;
    RECT trayRect{};
    if(SUCCEEDED(Shell_NotifyIconGetRect(&ni,&trayRect)))p={(trayRect.left+trayRect.right)/2,(trayRect.top+trayRect.bottom)/2};
    SetForegroundWindow(hwnd);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
        p.x,p.y,0,hwnd,nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (command>=playerBaseId && command<playerBaseId+32 && command-playerBaseId<playerList.size()) {
        SavePlayer(hwnd,playerList[command-playerBaseId]); return;
    }
    ExecuteCommand(hwnd,command);
}

static std::wstring TrackKey(){return music.app+L"\n"+music.title+L"\n"+music.artist;}
static void StopDrag(HWND hwnd) {
    draggingVolume=draggingSeek=false;
    if(GetCapture()==hwnd)ReleaseCapture();
}
static float PointerFraction(HWND hwnd,int x,float left,float rightInset){
    const float scale=GetDpiForWindow(hwnd)/96.f;
    RECT rc{};GetClientRect(hwnd,&rc);
    const float right=rc.right/scale-rightInset;
    return right>left?std::clamp((x/scale-left)/(right-left),0.f,1.f):0.f;
}
static void SetFromPointer(HWND hwnd, int x) {
    const float scale = GetDpiForWindow(hwnd)/96.f;
    RECT rc{}; GetClientRect(hwnd,&rc);
    const float left = 56.f, right = rc.right/scale - 16.f;
    if (right > left && hasAudio) {
        const float requested=std::clamp((x/scale-left)/(right-left),0.f,1.f);
        if(std::abs(requested-volume)>.005f && audio.Set(requested))audio.Read(volume,muted);
        InvalidateRect(hwnd,nullptr,FALSE);
    }
}
static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    if (taskbarCreated && message == taskbarCreated) {
        Tray(hwnd,true);
        if (!trayReady) { DisableHotkeys(hwnd); SetPaused(hwnd,false); ShowFlyout(hwnd); }
        return 0;
    }
    switch (message) {
    case nagi::media_changed: {
        music=media.Read();
        const auto key=TrackKey();
        const bool trackSwitched=!music.title.empty() && key!=lastMusicKey;
        if(trackSwitched){
            lastMusicKey=key;
            trackBannerUntil=GetTickCount64()+2500ULL;
            SetTimer(hwnd,trackBannerTimer,2500,nullptr);
        }else if(music.title.empty()){
            lastMusicKey.clear();
            trackBannerUntil=0;
            KillTimer(hwnd,trackBannerTimer);
        }
        if(draggingSeek && (seekTrack!=key || !music.seek || !music.timelineValid))StopDrag(hwnd);
        UpdateTrayPanel();
        if (music.title.empty()) expanded=false;
        ShowMusic(hwnd);
        return 0;
    }
    case nagi::audio_changed:
        if(hotkeys&&!CanTakeOver(hwnd)){DisableHotkeys(hwnd);UpdateTrayPanel();}
        if (showAudioEnabled || (overlay==Overlay::volume)) ShowFlyout(hwnd); return 0;
    case nagi::audio_device_changed:
        audio.Rebind();audioName=audio.DefaultName();
        if(hotkeys) {DisableHotkeys(hwnd);UpdateTrayPanel();}
        if (showAudioEnabled || (overlay==Overlay::volume)) ShowFlyout(hwnd); return 0;
    case takeoverCheck:
        if(hotkeys&&!CanTakeOver(hwnd)){DisableHotkeys(hwnd);UpdateTrayPanel();}
        return 0;
    case WM_HOTKEY:
        if(w==panelKey && panelShortcut){OpenTrayPanel(hwnd);return 0;}
        if(!hotkeys || (w!=upKey && w!=downKey && w!=muteKey))return 0;
        if(!CanTakeOver(hwnd)){DisableHotkeys(hwnd);UpdateTrayPanel();return 0;}
        if(!(w==muteKey?audio.ToggleMute():audio.Step(w==upKey))){
            DisableHotkeys(hwnd);UpdateTrayPanel();return 0;
        }
        ShowFlyout(hwnd);return 0;
    case nagi::notification_access:
        if(notifications.Current(static_cast<unsigned>(l)))NotificationResult(hwnd,notifications.Finish(hwnd,w!=0,static_cast<unsigned>(l)),true);
        UpdateSettings();
        return 0;
    case nagi::notification_added: {
        if(!notifications.CheckAccess()){notificationEnabled=false;lastNotificationApp.clear();lastNotificationAppId.clear();DismissNotification(hwnd);UpdateSettings();return 0;}
        if(paused||sessionLocked||(overlay==Overlay::volume)||(overlay==Overlay::power)||(overlay==Overlay::brightness))return 0;
        QUERY_USER_NOTIFICATION_STATE quiet{};
        if(FAILED(SHQueryUserNotificationState(&quiet))||quiet!=QUNS_ACCEPTS_NOTIFICATIONS||IsFullscreen(hwnd))return 0;
        nagi::NotificationProvider::Item item;
        if(notifications.Read(static_cast<unsigned>(w),static_cast<unsigned>(l),notificationPreview&&sessionEvents,item,excludedNotificationApp)){
            lastNotificationApp=item.app;lastNotificationAppId=item.appId;ShowNotification(hwnd,std::move(item));UpdateSettings();
        }
        return 0;
    }
    case WM_WTSSESSION_CHANGE:
        if(w==WTS_SESSION_LOCK||w==WTS_SESSION_LOGOFF||w==WTS_CONSOLE_DISCONNECT||w==WTS_REMOTE_DISCONNECT){
            sessionLocked=true;lastNotificationApp.clear();lastNotificationAppId.clear();StopInteraction(hwnd);StopDrag(hwnd);StopResize(hwnd,false);DisableHotkeys(hwnd);
            SetOverlay(Overlay::none);
            CancelOverlayTimer(hwnd);ProgressTimer(hwnd,false);DesktopTimer(hwnd,false);
            ShowWindow(hwnd,SW_HIDE);nagi::tray::Hide();if(nagi::settings_ui::window)ShowWindow(nagi::settings_ui::window,SW_HIDE);
        } else if(w==WTS_SESSION_UNLOCK){sessionLocked=false;ShowMusic(hwnd);}
        return 0;
    case nagi::bluetooth_changed:{
        if(!bluetooth.Active()){bluetoothHints=false;bluetooth.Stop();UpdateTrayPanel();UpdateSettings();return 0;}
        while(auto ev=bluetooth.TakeEvent()){
            if(bluetoothHints)ShowBluetoothEvent(hwnd,*ev);
        }
        UpdateTrayPanel();
        return 0;
    }
    case nagi::brightness_result:
        brightnessControl.Complete();
        if(w) {
            brightness=static_cast<DWORD>(l);brightnessKnown=true;
            if(!paused&&!sessionLocked){SetOverlay(Overlay::brightness);PresentOverlay(hwnd,2200);}
        } else if(!paused)MessageBoxW(hwnd,internalBrightnessRequest?nagi::i18n::T(L"未找到唯一可调的内置屏幕，或 WMI 控制不可用。请使用 Windows 显示设置。"):nagi::i18n::T(L"此显示器不支持可用的 DDC/CI 亮度控制，请使用 Windows 显示设置。"),L"Nagi",MB_OK|MB_ICONINFORMATION);
        return 0;
    case WM_INPUT:
        OnRawInput(hwnd,reinterpret_cast<HRAWINPUT>(l));
        return DefWindowProcW(hwnd,message,w,l);
    case WM_DEVICECHANGE:
        if(usbHints && l && (w==DBT_DEVICEARRIVAL||w==DBT_DEVICEREMOVECOMPLETE)) {
            const auto* h=reinterpret_cast<const DEV_BROADCAST_HDR*>(l);
            if(h->dbch_devicetype==DBT_DEVTYP_DEVICEINTERFACE && h->dbch_size>=sizeof(DEV_BROADCAST_DEVICEINTERFACE_W)){
                const auto* d=reinterpret_cast<const DEV_BROADCAST_DEVICEINTERFACE_W*>(h);
                if(IsEqualGUID(d->dbcc_classguid,usbInterface)){
                    const bool arrived=w==DBT_DEVICEARRIVAL;
                    ShowActivity(hwnd,{
                        nagi::visual::Glyph::usb,
                        nagi::i18n::T(L"USB 外设"),
                        nagi::i18n::T(arrived?L"外部设备已接入系统":L"外部设备已安全移除"),
                        nagi::i18n::T(arrived?L"已连接":L"已断开"),
                        arrived,
                        -1
                    },2000);
                }
            }
        }
        return TRUE;
    case WM_POWERBROADCAST:
        if(w==PBT_APMSUSPEND){DisableHotkeys(hwnd);UpdateTrayPanel();}
        if(w==PBT_APMRESUMEAUTOMATIC && paused && pauseDeadline && GetTickCount64()>=pauseDeadline){SetPaused(hwnd,false);UpdateTrayPanel();UpdateSettings();}
        if (w==PBT_APMPOWERSTATUSCHANGE || w==PBT_APMRESUMEAUTOMATIC) ObservePower(hwnd);
        if (w==PBT_POWERSETTINGCHANGE) ObserveBrightness(hwnd,l);
        return TRUE;
    case WM_PAINT: Paint(hwnd); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SIZE:
        if (target && FAILED(target->Resize(D2D1::SizeU(LOWORD(l), HIWORD(l))))) {
            ResetTarget();
        }
        InvalidateRect(hwnd,nullptr,FALSE); return 0;
    case WM_DPICHANGED:
        StopResize(hwnd,false);ResetTarget(); Position(hwnd);
        InvalidateRect(hwnd,nullptr,FALSE); return 0;
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
    case WM_DWMCOLORIZATIONCOLORCHANGED:
    case WM_DWMCOMPOSITIONCHANGED:
        RefreshVisuals(hwnd);UpdateMaterial(hwnd);
        UpdateTrayPanel();
        if (IsWindowVisible(hwnd)) Position(hwnd);
        InvalidateRect(hwnd,nullptr,FALSE); return 0;
    case WM_TIMER:
        if(w==interactionTimer){
            if(!IsWindowVisible(hwnd)||!nagi::visual::palette.motion){StopInteraction(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
            const auto now=GetTickCount64();
            if(hoverStart){const float t=std::min(1.f,static_cast<float>(now-hoverStart)/110.f);hoverAmount=hoverFrom+(hoverTo-hoverFrom)*nagi::controls::Ease(t);if(t>=1.f){hoverStart=0;if(!hoverTo)hoverPart=0;}}
            if(lyricStart&&now-lyricStart>=160){lyricStart=0;lyricBefore.clear();}
            if(!hoverStart&&!lyricStart)KillTimer(hwnd,interactionTimer);
            InvalidateRect(hwnd,nullptr,FALSE);return 0;
        }
        if(w==trackBannerTimer){
            KillTimer(hwnd,trackBannerTimer);
            trackBannerUntil=0;
            SyncLyric(hwnd);
            InvalidateRect(hwnd,nullptr,FALSE);
            return 0;
        }
        if(w==resizeTimer){
            if(!resizeStart)return 0;
            if(!IsWindowVisible(hwnd)||!MusicVisible()||!nagi::visual::palette.motion){StopResize(hwnd,true);return 0;}
            const double t=std::min(1.,(GetTickCount64()-resizeStart)/200.);
            const double e=nagi::controls::Ease(static_cast<float>(t));
            auto lerp=[&](LONG a,LONG b){return static_cast<LONG>(std::lround(a+(b-a)*e));};
            const RECT step{lerp(resizeFrom.left,resizeTo.left),lerp(resizeFrom.top,resizeTo.top),lerp(resizeFrom.right,resizeTo.right),lerp(resizeFrom.bottom,resizeTo.bottom)};
            ApplyBounds(hwnd,step);if(t>=1.)StopResize(hwnd,true);return 0;
        }
        if(w==pauseTimer) {
            const auto now=GetTickCount64();
            if(paused && pauseDeadline) {
                if(now>=pauseDeadline){SetPaused(hwnd,false);UpdateTrayPanel();UpdateSettings();}
                else SetTimer(hwnd,pauseTimer,static_cast<UINT>(pauseDeadline-now),nullptr);
            } else KillTimer(hwnd,pauseTimer);
            return 0;
        }
        if (w == hideTimer) {
            if(!overlayDeadline || !HasOverlay()){CancelOverlayTimer(hwnd);return 0;}
            const auto now=GetTickCount64();
            if(draggingVolume){overlayDeadline=now+2200;return 0;}
            if(now<overlayDeadline && SetTimer(hwnd,hideTimer,static_cast<UINT>(overlayDeadline-now),nullptr))return 0;
            CancelOverlayTimer(hwnd);SetOverlay(Overlay::none);ShowMusic(hwnd);
        }
        else if (w == progressTimer && MusicVisible() && expanded && !suppressed) InvalidateRect(hwnd,nullptr,FALSE);
        else if (w == desktopTimer) {
            const bool hide=IsFullscreen(hwnd);
            if(hotkeys&&!CanTakeOver(hwnd)){DisableHotkeys(hwnd);UpdateTrayPanel();}
            if (hide && !suppressed) {
                StopInteraction(hwnd);StopDrag(hwnd);StopResize(hwnd,true);
                if((overlay==Overlay::notification)){DismissNotification(hwnd);}
                suppressed=true; ProgressTimer(hwnd,false); ShowWindow(hwnd,SW_HIDE);
            }
            else if (!hide && suppressed) {
                suppressed=false;
                if (HasOverlay()) Reveal(hwnd); else ShowMusic(hwnd);
            }
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (MusicVisible() || (overlay==Overlay::power) || (overlay==Overlay::brightness) || (overlay==Overlay::activity || overlay==Overlay::notification)) return 0;
        audio.Step(GET_WHEEL_DELTA_WPARAM(w)>0); ShowFlyout(hwnd); return 0;
    case WM_LBUTTONDOWN:{
        if(resizeStart)return 0;
        pressedPart=HitPart(hwnd,GET_X_LPARAM(l),GET_Y_LPARAM(l));AnimateHover(hwnd,pressedPart);InvalidateRect(hwnd,nullptr,FALSE);
        const float scale=GetDpiForWindow(hwnd)/96.f;
        const int x=GET_X_LPARAM(l);const float dx=x/scale,dy=GET_Y_LPARAM(l)/scale;
        RECT rc{};GetClientRect(hwnd,&rc);const float width=rc.right/scale;
        if(overlay==Overlay::volume && hasAudio && dx>=50.f && dx<=width-10.f && std::abs(dy-41.f)<=13.f){
            draggingVolume=true;SetCapture(hwnd);SetFromPointer(hwnd,x);return 0;
        }
        if(MusicVisible()&&expanded&&music.timelineValid&&music.seek&&dy>=98&&dy<=116&&dx>=14&&dx<=width-14){
            draggingSeek=true;seekTrack=TrackKey();seekFraction=PointerFraction(hwnd,x,14,14);
            SetCapture(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;
        }
        break;
    }
    case WM_MOUSEMOVE:
        if(!trackingPointer){TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,hwnd,0};trackingPointer=TrackMouseEvent(&t)!=FALSE;}
        AnimateHover(hwnd,HitPart(hwnd,GET_X_LPARAM(l),GET_Y_LPARAM(l)));
        if(draggingVolume){if(overlay!=Overlay::volume){StopDrag(hwnd);return 0;}SetFromPointer(hwnd,GET_X_LPARAM(l));return 0;}
        if(draggingSeek){if(!MusicVisible()||!expanded||seekTrack!=TrackKey()){StopDrag(hwnd);return 0;}seekFraction=PointerFraction(hwnd,GET_X_LPARAM(l),14,14);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
        break;
    case WM_MOUSELEAVE:trackingPointer=false;pressedPart=0;AnimateHover(hwnd,0);return 0;
    case WM_CAPTURECHANGED:
    case WM_CANCELMODE:
        pressedPart=0;StopDrag(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;
    case WM_LBUTTONUP: {
        if(resizeStart)return 0;
        const int clicked=pressedPart;pressedPart=0;InvalidateRect(hwnd,nullptr,FALSE);
        const int x = GET_X_LPARAM(l);
        if(draggingVolume){if(overlay==Overlay::volume){SetFromPointer(hwnd,x);StopDrag(hwnd);ShowFlyout(hwnd);}else StopDrag(hwnd);return 0;}
        if(draggingSeek){
            const bool valid=MusicVisible()&&expanded&&music.timelineValid&&music.seek&&seekTrack==TrackKey();
            const auto fraction=PointerFraction(hwnd,x,14,14);StopDrag(hwnd);
            if(valid)media.Command(nagi::MediaAction::seek,static_cast<long long>(music.durationMs*fraction));
            InvalidateRect(hwnd,nullptr,FALSE);return 0;
        }
        if(!clicked||clicked!=HitPart(hwnd,x,GET_Y_LPARAM(l)))return 0;
        if ((overlay==Overlay::power) || (overlay==Overlay::brightness) || (overlay==Overlay::activity || overlay==Overlay::notification)) { SetOverlay(Overlay::none); CancelOverlayTimer(hwnd); ShowMusic(hwnd); return 0; }
        if (MusicVisible()) {
            const float scale=GetDpiForWindow(hwnd)/96.f;
            const float dx=x/scale, dy=GET_Y_LPARAM(l)/scale;
            RECT bounds{}; GetClientRect(hwnd,&bounds);
            const float width=bounds.right/scale;
            if (!expanded) { expanded=true; animateResize=true;ShowMusic(hwnd);animateResize=false; }
            else if (dy<56 && dx>width-44) { expanded=false;animateResize=true;ShowMusic(hwnd);animateResize=false; }
            else if (dy>=98 && dy<=116 && dx>=14 && dx<=width-14 && width>28 && music.timelineValid && music.seek) {
                const auto fraction=std::clamp((dx-14)/(width-28),0.f,1.f);
                media.Command(nagi::MediaAction::seek,static_cast<long long>(music.durationMs*fraction));
            }
            else if (clicked>=3 && clicked<=5) {
                const int i=clicked-3;
                if (i==0 && music.previous) media.Command(nagi::MediaAction::previous);
                if (i==1 && music.toggle) media.Command(nagi::MediaAction::toggle);
                if (i==2 && music.skip) media.Command(nagi::MediaAction::next);
            }
            return 0;
        }
        const float scale = GetDpiForWindow(hwnd)/96.f;
        RECT rc{}; GetClientRect(hwnd,&rc);
        if (x/scale >= 50.f && x/scale <= rc.right/scale-10.f && std::abs(GET_Y_LPARAM(l)/scale-41.f)<=13.f) SetFromPointer(hwnd,x);
        ShowFlyout(hwnd); return 0;
    }
    case WM_RBUTTONUP: Menu(hwnd); return 0;
    case nagi::settings_ui::commandMessage: ExecuteCommand(hwnd,static_cast<UINT>(w));return 0;
    case nagi::tray::actionMessage:
        if(w==nagi::tray::advancedAction)OpenSettings(hwnd);
        else ExecuteCommand(hwnd,static_cast<UINT>(w));
        return 0;
    case trayMessage: {
        const UINT event=trayV4?LOWORD(l):static_cast<UINT>(l);
        if((trayV4&&event==WM_CONTEXTMENU)||(!trayV4&&event==WM_RBUTTONUP))Menu(hwnd);
        else if((trayV4&&(event==NIN_SELECT||event==NIN_KEYSELECT))||(!trayV4&&event==WM_LBUTTONUP))OpenTrayPanel(hwnd);
        return 0;
    }
    case WM_DESTROY:
        StopInteraction(hwnd);StopDrag(hwnd);StopResize(hwnd,false);
        DisableHotkeys(hwnd);takeoverHost=nullptr;
        nagi::settings_ui::Destroy();nagi::tray::Destroy();notifications.Stop();SetOverlay(Overlay::none);
        if(sessionEvents)WTSUnRegisterSessionNotification(hwnd);
        KillTimer(hwnd,pauseTimer);UnregisterHotKey(hwnd,panelKey);
        if(rawRegistered)ConfigureLockHints(hwnd,false);
        if(usbNotify)ConfigureUsbHints(hwnd,false);
        bluetooth.Stop();brightnessControl.Stop();
        if (brightnessNotify) UnregisterPowerSettingNotification(brightnessNotify);
        CancelOverlayTimer(hwnd); ProgressTimer(hwnd,false); DesktopTimer(hwnd,false); DisableHotkeys(hwnd); media.Stop(); audio.Stop(); Tray(hwnd,false);
        PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd,message,w,l);
}
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (!InitGraphics()) return 1;
    if (std::wcsstr(command,L"--smoke-test")) {
        nagi::i18n::english.store(true);
        if(wcscmp(nagi::i18n::T(L"打开设置"),L"Open settings")!=0)return 13;
        if(wcscmp(nagi::i18n::T(L"无线与蓝牙设备"),L"Wireless & Bluetooth")!=0)return 15;
        if(wcscmp(nagi::i18n::T(L"已开启"),L"On")!=0)return 16;
        nagi::i18n::english.store(false);if(wcscmp(nagi::i18n::T(L"打开设置"),L"打开设置")!=0)return 14;
        if(nagi::visual::GlyphChar(nagi::visual::Glyph::bluetooth)!=L'\xE702')return 17;
        SetOverlay(Overlay::volume);if(!HasOverlay())return 10;
        notificationItem.title=L"test";SetOverlay(Overlay::notification);
        if(notificationItem.title!=L"test")return 11;
        activityCard.title=L"bt";SetOverlay(Overlay::activity);
        if(activityCard.title!=L"bt")return 18;
        SetOverlay(Overlay::none);if(HasOverlay()||!notificationItem.title.empty()||!activityCard.title.empty())return 12;
        return 0;
    }
    instanceMutex=CreateMutexW(nullptr,FALSE,L"Local\\Nagi.Native.Windows");
    if (!instanceMutex) return 6;
    if (GetLastError()==ERROR_ALREADY_EXISTS) { CloseHandle(instanceMutex); return 0; }
    const HRESULT com = CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if (FAILED(com)) { CloseHandle(instanceMutex); return 5; }
    CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(wic.GetAddressOf()));
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc{};
    wc.lpfnWndProc=WindowProc; wc.hInstance=instance; wc.lpszClassName=L"NagiWindow";
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
    if (!RegisterClassW(&wc)) { CoUninitialize(); return 2; }
    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        wc.lpszClassName,L"Nagi",WS_POPUP,0,0,300,58,nullptr,nullptr,instance,nullptr);
    if (!hwnd) { CoUninitialize(); return 3; }
    LoadSettings();RefreshVisuals(hwnd);RefreshLyricFormat();
    sessionEvents=WTSRegisterSessionNotification(hwnd,NOTIFY_FOR_THIS_SESSION)!=FALSE;
    if(notificationEnabled)NotificationResult(hwnd,notifications.Start(hwnd,false),false);
    brightnessNotify=RegisterPowerSettingNotification(hwnd,&brightnessGuid,DEVICE_NOTIFY_WINDOW_HANDLE);
    powerKnown=GetSystemPowerStatus(&powerStatus)!=FALSE;
    audio.Start(hwnd);audioName=audio.DefaultName();
    if(lockHints && !ConfigureLockHints(hwnd,true))lockHints=false;
    if(usbHints && !ConfigureUsbHints(hwnd,true))usbHints=false;
    if(bluetoothHints && !bluetooth.Start(hwnd))bluetoothHints=false;
    media.Select(selectedPlayer); media.Start(hwnd); Tray(hwnd,true);
    if(ReadSetting(L"panel_shortcut",false))SetPanelShortcut(hwnd,true,false);
    if (!trayReady) ShowFlyout(hwnd);
    MSG message{}; BOOL result;
    while ((result=GetMessageW(&message,nullptr,0,0))>0) {
        if (!nagi::settings_ui::Translate(message) && !nagi::tray::Translate(message)) { TranslateMessage(&message); DispatchMessageW(&message); }
    }
    if (IsWindow(hwnd)) DestroyWindow(hwnd);
    ResetTarget(); wic.Reset(); CoUninitialize(); CloseHandle(instanceMutex);
    return result<0 ? 4 : static_cast<int>(message.wParam);
}
