#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <algorithm>
#include <cmath>

namespace nagi::visual {

// Semantic design tokens. The legacy names (bg/fg/muted/tile/border) remain
// available while existing windows are migrated incrementally.
struct Palette {
    bool light=false,contrast=false,motion=false;

    // Semantic surfaces and text hierarchy.
    COLORREF canvas=RGB(28,28,30);
    COLORREF surface=RGB(44,44,46);
    COLORREF primary=RGB(245,245,247);
    COLORREF secondary=RGB(174,174,178);
    COLORREF tertiary=RGB(124,124,128);
    COLORREF separator=RGB(58,58,60);
    COLORREF danger=RGB(255,69,58);
    COLORREF success=RGB(52,199,89);
    COLORREF warning=RGB(255,159,10);
    COLORREF batteryCritical=RGB(255,59,48);

    // Compatibility tokens used by the existing renderers.
    COLORREF bg=RGB(28,28,30);
    COLORREF fg=RGB(245,245,247);
    COLORREF muted=RGB(174,174,178);
    COLORREF accent=RGB(10,132,255);
    COLORREF track=RGB(72,72,74);
    COLORREF tile=RGB(44,44,46);
    COLORREF border=RGB(58,58,60);
};
inline Palette palette;

inline double Luminance(COLORREF color) {
    const auto linear=[](double x){x/=255.;return x<=.04045?x/12.92:std::pow((x+.055)/1.055,2.4);};
    return .2126*linear(GetRValue(color))+.7152*linear(GetGValue(color))+.0722*linear(GetBValue(color));
}
inline COLORREF ReadAccent(bool light,COLORREF bg,COLORREF fallback) {
    try{
        using namespace winrt::Windows::UI::ViewManagement;
        UISettings settings;
        auto c=settings.GetColorValue(light?UIColorType::AccentDark2:UIColorType::AccentLight2);
        COLORREF value=RGB(c.R,c.G,c.B);
        const double a=Luminance(value),b=Luminance(bg);
        if((std::max(a,b)+.05)/(std::min(a,b)+.05)>=4.5)return value;
    }catch(...){}
    return fallback;
}
inline void Refresh() {
    DWORD value=0,size=sizeof(value);
    RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"SystemUsesLightTheme",RRF_RT_REG_DWORD,nullptr,&value,&size);
    Palette p;p.light=value!=0;
    HIGHCONTRASTW hc{sizeof(hc)};
    p.contrast=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON);
    BOOL animation=FALSE;
    p.motion=!p.contrast && SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animation,0) && animation;
    if(p.contrast){
        p.canvas=GetSysColor(COLOR_WINDOW);p.surface=GetSysColor(COLOR_BTNFACE);
        p.primary=GetSysColor(COLOR_WINDOWTEXT);p.secondary=p.primary;p.tertiary=GetSysColor(COLOR_GRAYTEXT);
        p.separator=p.primary;p.danger=p.primary;p.success=p.primary;p.warning=p.primary;p.batteryCritical=p.primary;
        p.bg=p.canvas;p.fg=p.primary;p.muted=p.secondary;p.accent=GetSysColor(COLOR_HIGHLIGHT);
        p.track=GetSysColor(COLOR_GRAYTEXT);p.tile=p.surface;p.border=p.separator;
    }else{
        if(p.light){
            p.canvas=RGB(248,248,250);p.surface=RGB(255,255,255);
            p.primary=RGB(29,29,31);p.secondary=RGB(99,99,102);p.tertiary=RGB(142,142,147);
            p.separator=RGB(220,220,224);p.track=RGB(220,220,224);
            p.accent=ReadAccent(true,p.canvas,RGB(0,122,255));
        }else{
            p.canvas=RGB(28,28,30);p.surface=RGB(44,44,46);
            p.primary=RGB(245,245,247);p.secondary=RGB(174,174,178);p.tertiary=RGB(124,124,128);
            p.separator=RGB(58,58,60);p.track=RGB(72,72,74);
            p.accent=ReadAccent(false,p.canvas,RGB(10,132,255));
        }
        p.danger=RGB(255,69,58);p.success=RGB(52,199,89);p.warning=RGB(255,159,10);
        p.batteryCritical=RGB(255,59,48);
        p.bg=p.canvas;p.fg=p.primary;p.muted=p.secondary;p.tile=p.surface;p.border=p.separator;
    }
    palette=p;
}

// All public layout dimensions are authored in DIPs and converted at the edge.
inline int DpiScale(int dip,UINT dpi) { return MulDiv(dip,static_cast<int>(dpi?dpi:96),96); }
inline float Dip(float value,UINT dpi) { return value*static_cast<float>(dpi?dpi:96)/96.f; }
inline UINT WindowDpi(HWND hwnd) { const UINT dpi=hwnd?GetDpiForWindow(hwnd):96;return dpi?dpi:96; }

// Prefer Segoe UI Variable; Windows font fallback supplies appropriate CJK glyphs.
// Microsoft YaHei UI is a final explicit CJK-capable fallback for older systems.
inline const wchar_t* UIFontFamily() {
    static const wchar_t* family=[]() -> const wchar_t* {
        HDC dc=GetDC(nullptr);
        if(!dc)return L"Segoe UI";
        const wchar_t* candidates[]={L"Segoe UI Variable",L"Segoe UI",L"Microsoft YaHei UI"};
        const wchar_t* chosen=L"Segoe UI";
        LOGFONTW lf{};lf.lfHeight=-16;lf.lfWeight=FW_NORMAL;
        for(const wchar_t* name:candidates){
            wcscpy_s(lf.lfFaceName,name);
            HFONT font=CreateFontIndirectW(&lf);
            if(!font)continue;
            auto old=SelectObject(dc,font);
            wchar_t sample[]=L"Ag";
            WORD glyphs[2]{};
            const DWORD count=GetGlyphIndicesW(dc,sample,2,glyphs,GGI_MARK_NONEXISTING_GLYPHS);
            SelectObject(dc,old);DeleteObject(font);
            if(count==2 && glyphs[0]!=0xFFFF && glyphs[1]!=0xFFFF){chosen=name;break;}
        }
        ReleaseDC(nullptr,dc);
        return chosen;
    }();
    return family;
}
inline HFONT CreateUIFont(int pixelHeight,int weight=FW_NORMAL) {
    LOGFONTW lf{};lf.lfHeight=-std::max(8,pixelHeight);lf.lfWeight=weight;
    lf.lfQuality=CLEARTYPE_QUALITY;wcscpy_s(lf.lfFaceName,UIFontFamily());
    return CreateFontIndirectW(&lf);
}
inline HFONT CreateDpiFont(int dip,UINT dpi,int weight=FW_NORMAL) {
    return CreateUIFont(DpiScale(dip,dpi),weight);
}

inline bool ApplyCornerPreference(HWND hwnd) {
    const DWM_WINDOW_CORNER_PREFERENCE corner=DWMWCP_ROUND;
    return SUCCEEDED(DwmSetWindowAttribute(hwnd,DWMWA_WINDOW_CORNER_PREFERENCE,&corner,sizeof(corner)));
}
inline void ApplyWindow(HWND hwnd) {
    BOOL dark=!palette.light&&!palette.contrast;
    DwmSetWindowAttribute(hwnd,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof(dark));
    ApplyCornerPreference(hwnd);
}
// Optional Windows 11 system backdrop. Callers must retain an opaque fallback
// and must not assume this attribute is supported on older Windows releases.
inline bool ApplyBackdrop(HWND hwnd,DWM_SYSTEMBACKDROP_TYPE type) {
    return hwnd && SUCCEEDED(DwmSetWindowAttribute(hwnd,DWMWA_SYSTEMBACKDROP_TYPE,&type,sizeof(type)));
}
inline void ClearBackdrop(HWND hwnd) {
    if(!hwnd)return;
    const DWM_SYSTEMBACKDROP_TYPE none=DWMSBT_NONE;
    DwmSetWindowAttribute(hwnd,DWMWA_SYSTEMBACKDROP_TYPE,&none,sizeof(none));
}

enum class Glyph { music,play,pause,previous,next,up,down,volume,mute,sun,battery,bell,usb,keyboard,headphones,monitor,power,settings,exit,bluetooth,mouse,gamepad,lock,check };
inline constexpr wchar_t GlyphChar(Glyph glyph) {
    switch(glyph){
    case Glyph::music: return L'\xEC4F';
    case Glyph::play: return L'\xE768';
    case Glyph::pause: return L'\xE769';
    case Glyph::previous: return L'\xE892';
    case Glyph::next: return L'\xE893';
    case Glyph::up: return L'\xE70E';
    case Glyph::down: return L'\xE70D';
    case Glyph::volume: return L'\xE767';
    case Glyph::mute: return L'\xE74F';
    case Glyph::sun: return L'\xE706';
    case Glyph::battery: return L'\xE83F';
    case Glyph::bell: return L'\xEA8F';
    case Glyph::usb: return L'\xECF0';
    case Glyph::keyboard: return L'\xE92E';
    case Glyph::headphones: return L'\xE7F6';
    case Glyph::monitor: return L'\xE7F4';
    case Glyph::power: return L'\xE7E8';
    case Glyph::settings: return L'\xE713';
    case Glyph::exit: return L'\xE8BB';
    case Glyph::bluetooth: return L'\xE702';
    case Glyph::mouse: return L'\xE962';
    case Glyph::gamepad: return L'\xE7FC';
    case Glyph::lock: return L'\xE72E';
    case Glyph::check: return L'\xE73E';
    }
    return L'\xE713';
}
inline const wchar_t* IconFontFamily() {
    static const wchar_t* family = []() -> const wchar_t* {
        HDC screen = GetDC(nullptr);
        if (!screen) return L"Segoe MDL2 Assets";
        const wchar_t* candidates[] = {L"Segoe Fluent Icons", L"Segoe MDL2 Assets"};
        const wchar_t* chosen = L"Segoe MDL2 Assets";
        for (const wchar_t* name : candidates) {
            HFONT f = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH, name);
            if (f) {
                auto old = SelectObject(screen, f);
                wchar_t ch = L'\xE768';
                WORD idx = 0xFFFF;
                const DWORD n = GetGlyphIndicesW(screen, &ch, 1, &idx, GGI_MARK_NONEXISTING_GLYPHS);
                SelectObject(screen, old);DeleteObject(f);
                if (n == 1 && idx != 0xFFFF) { chosen = name; break; }
            }
        }
        ReleaseDC(nullptr, screen);
        return chosen;
    }();
    return family;
}
inline HFONT CreateIconFont(int pixelSize) {
    return CreateFontW(-std::max(8, pixelSize), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH, IconFontFamily());
}
template<class Line> void DrawGlyph(Glyph glyph,Line line) {
    auto l=[&](float x,float y,float a,float b){line(x,y,a,b);};
    auto rect=[&](float x,float y,float a,float b){l(x,y,a,y);l(a,y,a,b);l(a,b,x,b);l(x,b,x,y);};
    auto triangle=[&](float x,float y,float a,float b,float c,float d){l(x,y,a,b);l(a,b,c,d);l(c,d,x,y);};
    switch(glyph){
    case Glyph::music:l(10,15,10,4);l(10,4,20,2);l(20,2,20,13);l(10,7,20,5);rect(5,15,10,19);rect(15,13,20,17);break;
    case Glyph::play:triangle(8,4,20,12,8,20);break;
    case Glyph::pause:rect(7,5,9,19);rect(15,5,17,19);break;
    case Glyph::previous:l(5,5,5,19);triangle(18,5,8,12,18,19);break;
    case Glyph::next:l(19,5,19,19);triangle(6,5,16,12,6,19);break;
    case Glyph::up:l(6,15,12,9);l(12,9,18,15);break;
    case Glyph::down:l(6,9,12,15);l(12,15,18,9);break;
    case Glyph::volume:case Glyph::mute:
        l(3,9,7,9);l(7,9,13,4);l(13,4,13,20);l(13,20,7,15);l(7,15,3,15);l(3,15,3,9);
        if(glyph==Glyph::mute){l(16,9,21,15);l(21,9,16,15);}else{l(16,8,18,12);l(18,12,16,16);l(19,5,22,12);l(22,12,19,19);}break;
    case Glyph::sun:
        for(int i=0;i<8;++i){const float a=i*3.14159265f/4;const float b=(i+1)*3.14159265f/4;
            l(12+5*std::cos(a),12+5*std::sin(a),12+5*std::cos(b),12+5*std::sin(b));
            l(12+8*std::cos(a),12+8*std::sin(a),12+10*std::cos(a),12+10*std::sin(a));}break;
    case Glyph::battery:rect(2,7,20,17);rect(20,10,22,14);l(5,10,12,10);l(5,14,12,14);break;
    case Glyph::bell:l(5,17,19,17);l(5,17,7,13);l(7,13,7,8);l(7,8,12,4);l(12,4,17,8);l(17,8,17,13);l(17,13,19,17);l(10,20,14,20);break;
    case Glyph::usb:l(12,21,12,3);l(9,6,12,3);l(12,3,15,6);l(12,15,6,10);l(6,10,6,7);l(12,12,18,8);rect(17,5,20,8);break;
    case Glyph::keyboard:rect(3,6,21,18);for(int x=6;x<20;x+=4){l(static_cast<float>(x),9,static_cast<float>(x+1),9);l(static_cast<float>(x),12,static_cast<float>(x+1),12);}l(7,15,17,15);break;
    case Glyph::headphones:l(4,14,4,9);l(4,9,8,4);l(8,4,16,4);l(16,4,20,9);l(20,9,20,14);rect(4,12,8,20);rect(16,12,20,20);break;
    case Glyph::monitor:rect(3,4,21,16);l(12,16,12,20);l(7,20,17,20);break;
    case Glyph::power:l(12,2,12,12);l(7,5,3,10);l(3,10,3,16);l(3,16,8,21);l(8,21,16,21);l(16,21,21,16);l(21,16,21,10);l(21,10,17,5);break;
    case Glyph::settings:rect(6,6,18,18);rect(10,10,14,14);l(12,2,12,6);l(12,18,12,22);l(2,12,6,12);l(18,12,22,12);break;
    case Glyph::exit:l(10,4,4,4);l(4,4,4,20);l(4,20,10,20);l(9,12,21,12);l(16,7,21,12);l(21,12,16,17);break;
    case Glyph::bluetooth:l(12,3,12,21);l(12,3,18,8);l(18,8,7,16);l(12,21,18,16);l(18,16,7,8);break;
    case Glyph::mouse:rect(7,4,17,20);l(12,7,12,11);break;
    case Glyph::gamepad:rect(3,8,21,17);l(7,11,7,14);l(5.5f,12.5f,8.5f,12.5f);l(16,11,17,11);l(17,13,18,13);break;
    case Glyph::lock:l(8,11,8,7);l(8,7,12,4);l(12,4,16,7);l(16,7,16,11);rect(5,11,19,20);break;
    case Glyph::check:l(5,13,10,18);l(10,18,19,7);break;
    }
}
}
