#pragma once
#include <windows.h>
#include "i18n.h"
#include <windowsx.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <algorithm>
#include <string>
#include <cmath>
#include <utility>
#include "native_controls.h"

namespace nagi::tray {
inline constexpr UINT actionMessage=WM_APP+20;
inline constexpr int musicAction=10,audioAction=11,powerAction=12,brightnessAction=15,
    fullscreenAction=7,bridgeAction=9,pauseAction=16,startupAction=20,advancedAction=30,exitAction=4,devicesAction=45;
struct State {
    bool light=false,contrast=false,music=true,audio=true,power=true,brightness=true,fullscreen=true,bridge=false;
    std::wstring track;
    bool paused=false,startup=false;
    std::wstring devicesSummary;
    int connectedCount=0;
    visual::Glyph deviceGlyph=visual::Glyph::bluetooth;
    bool operator==(const State&) const = default;
};
inline State state;
inline HWND panel=nullptr,owner=nullptr;
inline HFONT font=nullptr,titleFont=nullptr,smallFont=nullptr;
inline ULONGLONG deactivated=0;
inline UINT dpi=96;
inline int availableW=0,availableH=0;
inline constexpr int panelW=368,panelH=488;
inline constexpr int ids[]={musicAction,audioAction,powerAction,brightnessAction,fullscreenAction,bridgeAction,pauseAction,startupAction,advancedAction,exitAction,devicesAction};
inline constexpr const wchar_t* labels[]={L"音乐与歌词",L"音量提示",L"电源提示",L"亮度提示",L"全屏避让",L"哲听联动",L"暂停展示",L"开机启动",L"更多设置",L"退出 Nagi",L"无线与蓝牙设备"};
inline int D(int x){return MulDiv(x,dpi,96);}
inline COLORREF Bg(){return visual::palette.bg;}
inline COLORREF Fg(){return visual::palette.fg;}
inline COLORREF Muted(){return visual::palette.muted;}
inline COLORREF Accent(){return visual::palette.accent;}
inline constexpr visual::Glyph glyphs[]={visual::Glyph::music,visual::Glyph::volume,visual::Glyph::battery,visual::Glyph::sun,
    visual::Glyph::monitor,visual::Glyph::headphones,visual::Glyph::pause,visual::Glyph::power,visual::Glyph::settings,visual::Glyph::exit,visual::Glyph::bluetooth};
inline void Icon(HDC dc,visual::Glyph glyph,int x,int y,int size,COLORREF color){
    controls::Icon(dc,glyph,x,y,size,color);
}
inline constexpr UINT_PTR entranceTimer=1;
inline ULONGLONG entranceStart=0;
inline int finalX=0,finalY=0,offsetX=0,offsetY=0;
inline void StopEntrance(bool finish){
    if(!panel)return;
    KillTimer(panel,entranceTimer);
    if(entranceStart&&finish)SetWindowPos(panel,nullptr,finalX,finalY,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    entranceStart=0;
}
inline bool Enabled(int id){
    switch(id){case musicAction:return state.music;case audioAction:return state.audio;case powerAction:return state.power;
    case brightnessAction:return state.brightness;case fullscreenAction:return state.fullscreen;case bridgeAction:return state.bridge;case pauseAction:return state.paused;case startupAction:return state.startup;case devicesAction:return state.connectedCount>0;default:return false;}
}
inline void Text(HDC dc,const std::wstring& s,RECT r,HFONT f,COLORREF color,UINT flags){
    auto old=SelectObject(dc,f);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
    DrawTextW(dc,s.c_str(),static_cast<int>(s.size()),&r,flags|DT_NOPREFIX);SelectObject(dc,old);
}
inline void Rounded(HDC dc,RECT r,COLORREF fill,COLORREF border,int radius){
    HBRUSH b=CreateSolidBrush(fill);HPEN p=CreatePen(PS_SOLID,1,border);
    auto ob=SelectObject(dc,b);auto op=SelectObject(dc,p);
    RoundRect(dc,r.left,r.top,r.right,r.bottom,D(radius),D(radius));
    SelectObject(dc,op);SelectObject(dc,ob);DeleteObject(p);DeleteObject(b);
}
inline const wchar_t* Label(int i){return ids[i]==pauseAction && state.paused?nagi::i18n::T(L"恢复展示"):nagi::i18n::T(labels[i]);}
inline void UpdateLabels(){
    if(!panel)return;
    for(size_t i=0;i<11;++i) {
        HWND child=GetDlgItem(panel,ids[i]);
        if(!child)continue;
        std::wstring name=Label(static_cast<int>(i));
        if(ids[i]==pauseAction)name+=state.paused?nagi::i18n::T(L" · 已暂停"):nagi::i18n::T(L" · 展示中");
        else if(ids[i]==devicesAction)name+=L" — "+(state.devicesSummary.empty()?std::wstring(nagi::i18n::T(L"暂未检测到已连接外设")):state.devicesSummary);
        else if(i<8)name+=Enabled(ids[i])?nagi::i18n::T(L" · 开启"):nagi::i18n::T(L" · 关闭");
        SetWindowTextW(child,name.c_str());InvalidateRect(child,nullptr,FALSE);
    }
    InvalidateRect(panel,nullptr,FALSE);
}
inline void SetState(State value){
    const bool changed=!(state==value);
    state=std::move(value);
    if(panel && IsWindowVisible(panel) && changed)UpdateLabels();
}
inline void RefreshTheme(){if(panel && IsWindowVisible(panel)){if(!visual::palette.motion)StopEntrance(true);visual::ApplyWindow(panel);UpdateLabels();}}
inline void Layout(){
    dpi=GetDpiForWindow(panel);
    if(!dpi)dpi=96;
    if(availableW>0&&availableH>0)dpi=std::max(48u,std::min({dpi,static_cast<UINT>(MulDiv(availableW,96,panelW)),static_cast<UINT>(MulDiv(availableH,96,panelH))}));
    HFONT oldFont=font,oldTitle=titleFont,oldSmall=smallFont;
    font=CreateFontW(-D(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI Variable");
    titleFont=CreateFontW(-D(21),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI Variable");
    smallFont=CreateFontW(-D(12),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI Variable");
    for(int i=0;i<11;++i){
        HWND child=GetDlgItem(panel,ids[i]);
        if(child) {
            if(ids[i]==devicesAction){
                MoveWindow(child,D(16),D(108),D(336),D(50),TRUE);
            }else{
                const int x=16+(i%2)*172,y=i<8?168+(i/2)*58:432;
                MoveWindow(child,D(x),D(y),D(164),D(i<8?50:38),TRUE);
            }
            SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
        }
    }
    if(oldFont)DeleteObject(oldFont);if(oldTitle)DeleteObject(oldTitle);if(oldSmall)DeleteObject(oldSmall);
    InvalidateRect(panel,nullptr,FALSE);
}
inline void Hide(){if(panel){StopEntrance(false);ShowWindow(panel,SW_HIDE);}}
inline LRESULT CALLBACK Proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l){
    switch(msg){
    case WM_CREATE:
        for(int i=0;i<11;++i){
            HWND h=CreateWindowExW(0,L"BUTTON",nagi::i18n::T(labels[i]),WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
                0,0,0,0,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(ids[i])),GetModuleHandleW(nullptr),nullptr);
            controls::Attach(h);
        }
        if(HWND dev=GetDlgItem(hwnd,devicesAction))SetWindowPos(dev,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE);
        return 0;
    case WM_ACTIVATE:
        if(LOWORD(w)==WA_INACTIVE && IsWindowVisible(hwnd)){deactivated=GetTickCount64();Hide();}
        return 0;
    case WM_CLOSE:Hide();return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);RECT r{};GetClientRect(hwnd,&r);
        HBRUSH bg=CreateSolidBrush(Bg());FillRect(dc,&r,bg);DeleteObject(bg);
        Text(dc,L"Nagi",RECT{D(20),D(12),D(190),D(42)},titleFont,Fg(),DT_SINGLELINE|DT_VCENTER);
        const COLORREF badgeBg=state.paused?visual::palette.tile:controls::Mix(visual::palette.tile,Accent(),visual::palette.light?.16f:.22f);
        const COLORREF badgeFg=state.paused?Muted():(state.contrast?Fg():Accent());
        controls::Badge(dc,RECT{D(260),D(15),D(352),D(39)},state.paused?nagi::i18n::T(L"展示已暂停"):nagi::i18n::T(L"后台运行中"),smallFont,badgeBg,badgeFg,D(10));
        const COLORREF tile=visual::palette.tile;
        Rounded(dc,RECT{D(16),D(48),D(352),D(100)},tile,visual::palette.border,10);
        controls::Round(dc,RECT{D(26),D(56),D(62),D(92)},controls::Mix(tile,Accent(),.14f),tile,D(8));
        Icon(dc,visual::Glyph::music,D(35),D(65),D(18),Accent());
        Text(dc,nagi::i18n::T(L"当前音乐"),RECT{D(74),D(53),D(340),D(71)},smallFont,Muted(),DT_SINGLELINE|DT_VCENTER);
        Text(dc,state.track.empty()?nagi::i18n::T(L"暂无媒体活动"):state.track,RECT{D(74),D(71),D(340),D(95)},font,Fg(),DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
        Text(dc,nagi::i18n::T(L"管理"),RECT{D(20),D(406),D(348),D(424)},smallFont,Muted(),DT_SINGLELINE|DT_VCENTER);
        EndPaint(hwnd,&ps);return 0;
    }
    case WM_DRAWITEM:{
        auto* item=reinterpret_cast<DRAWITEMSTRUCT*>(l);
        if(!item||item->CtlType!=ODT_BUTTON)return FALSE;
        const int id=static_cast<int>(item->CtlID);
        int idx=0;while(idx<11&&ids[idx]!=id)++idx;if(idx==11)return FALSE;
        controls::Buffer buffer(item->hDC,item->rcItem);HDC dc=buffer.dc;RECT r=item->rcItem;
        HBRUSH back=CreateSolidBrush(Bg());FillRect(dc,&r,back);DeleteObject(back);
        const bool active=(idx<8||id==devicesAction)&&Enabled(id),pressed=(item->itemState&ODS_SELECTED)!=0;
        COLORREF fill=controls::Surface(item->hwndItem,pressed,active);
        COLORREF edge=visual::palette.border;
        if(pressed&&visual::palette.motion)InflateRect(&r,-D(2),-D(1));
        Rounded(dc,r,fill,active?controls::Mix(edge,Accent(),.45f):edge,10);
        if(id==devicesAction){
            const COLORREF badgeTint=controls::Mix(fill,active?Accent():Muted(),.15f);
            controls::Round(dc,RECT{r.left+D(10),r.top+D(7),r.left+D(46),r.top+D(43)},badgeTint,badgeTint,D(8));
            Icon(dc,state.deviceGlyph,r.left+D(19),r.top+D(16),D(18),active?Accent():Muted());
            Text(dc,nagi::i18n::T(L"无线与蓝牙设备"),RECT{r.left+D(58),r.top+D(5),r.right-D(78),r.top+D(23)},smallFont,Muted(),DT_SINGLELINE|DT_VCENTER);
            Text(dc,state.devicesSummary.empty()?nagi::i18n::T(L"暂未检测到已连接外设"):state.devicesSummary,RECT{r.left+D(58),r.top+D(23),r.right-D(78),r.bottom-D(6)},font,Fg(),DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
            const std::wstring countLabel=state.connectedCount>0?(std::to_wstring(state.connectedCount)+nagi::i18n::T(L" 台已连")):nagi::i18n::T(L"未连接");
            const COLORREF pillBg=active?controls::Mix(fill,Accent(),visual::palette.light?.16f:.24f):controls::Mix(fill,visual::palette.track,.65f);
            const COLORREF pillFg=active&&!state.contrast?Accent():Muted();
            controls::Badge(dc,RECT{r.right-D(72),r.top+D(13),r.right-D(10),r.top+D(37)},countLabel,smallFont,pillBg,pillFg,D(10));
        }else if(idx<8){
            const COLORREF iconBg=controls::Mix(fill,active?Accent():Fg(),active?.16f:.06f);
            controls::Round(dc,RECT{r.left+D(10),r.top+D(10),r.left+D(40),r.top+D(40)},iconBg,iconBg,D(8));
            Icon(dc,glyphs[idx],r.left+D(16),r.top+D(16),D(18),active?Accent():Fg());
            Text(dc,Label(idx),RECT{r.left+D(48),r.top+D(4),r.right-D(8),r.top+D(27)},font,Fg(),DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
            Text(dc,id==pauseAction?(state.paused?nagi::i18n::T(L"已暂停"):nagi::i18n::T(L"展示中")):(active?nagi::i18n::T(L"开启"):nagi::i18n::T(L"关闭")),RECT{r.left+D(48),r.top+D(26),r.right-D(8),r.bottom-D(4)},smallFont,active&&!state.contrast?Accent():Muted(),DT_SINGLELINE|DT_VCENTER);
        }else {
            Icon(dc,glyphs[idx],r.left+D(14),r.top+D(10),D(18),Fg());
            r.left+=D(26);
            Text(dc,nagi::i18n::T(labels[idx]),r,font,Fg(),DT_SINGLELINE|DT_CENTER|DT_VCENTER);
        }
        if(item->itemState&ODS_FOCUS){InflateRect(&r,-D(3),-D(3));DrawFocusRect(dc,&r);}
        return TRUE;
    }
    case WM_COMMAND:
        if(HIWORD(w)==BN_CLICKED){
            const int id=LOWORD(w);
            if(id==advancedAction||id==exitAction||id==devicesAction)Hide();
            PostMessageW(owner,actionMessage,id,0);
        }return 0;
    case WM_KEYDOWN:if(w==VK_ESCAPE){Hide();return 0;}break;
    case WM_TIMER:
        if(w==entranceTimer){
            if(!entranceStart||!IsWindowVisible(hwnd)){StopEntrance(false);return 0;}
            const double t=std::min(1.,(GetTickCount64()-entranceStart)/180.);
            const double rest=1.-controls::Ease(static_cast<float>(t));
            if(!visual::palette.motion){StopEntrance(true);return 0;}
            SetWindowPos(hwnd,nullptr,finalX+static_cast<int>(std::lround(offsetX*rest)),finalY+static_cast<int>(std::lround(offsetY*rest)),0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
            if(t>=1.)StopEntrance(true);
            return 0;
        }break;
    case WM_DPICHANGED:
        StopEntrance(false);Layout();
        {auto r=reinterpret_cast<const RECT*>(l);SetWindowPos(hwnd,nullptr,r->left,r->top,D(panelW),D(panelH),SWP_NOZORDER|SWP_NOACTIVATE);}
        return 0;
    case WM_DESTROY:
        StopEntrance(false);
        if(font)DeleteObject(font);if(titleFont)DeleteObject(titleFont);if(smallFont)DeleteObject(smallFont);
        font=titleFont=smallFont=nullptr;return 0;
    }
    return DefWindowProcW(hwnd,msg,w,l);
}
inline void Open(HWND host){
    if(panel&&IsWindowVisible(panel)){Hide();return;}
    if(GetTickCount64()-deactivated<180)return;
    owner=host;
    RECT icon{};NOTIFYICONIDENTIFIER ni{sizeof(ni)};ni.hWnd=host;ni.uID=1;
    if(FAILED(Shell_NotifyIconGetRect(&ni,&icon))){POINT p{};GetCursorPos(&p);icon={p.x,p.y,p.x+1,p.y+1};}
    POINT center{(icon.left+icon.right)/2,(icon.top+icon.bottom)/2};
    MONITORINFO monitor{sizeof(monitor)};
    if(!GetMonitorInfoW(MonitorFromPoint(center,MONITOR_DEFAULTTONEAREST),&monitor))return;
    if(!panel){
        WNDCLASSW wc{};wc.lpfnWndProc=Proc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"NagiTrayPanel";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        RegisterClassW(&wc);
        panel=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_CONTROLPARENT,wc.lpszClassName,nagi::i18n::T(L"Nagi 管理面板"),
            WS_POPUP|WS_CLIPCHILDREN,center.x,center.y,panelW,panelH,nullptr,nullptr,wc.hInstance,nullptr);
        if(!panel)return;
    }
    availableW=static_cast<int>(monitor.rcWork.right-monitor.rcWork.left);
    availableH=static_cast<int>(monitor.rcWork.bottom-monitor.rcWork.top);
    SetWindowPos(panel,HWND_TOPMOST,center.x,center.y,panelW,panelH,SWP_NOACTIVATE);
    Layout();
    const auto& work=monitor.rcWork;
    const int width=D(panelW),height=D(panelH),gap=D(8);
    const int distTop=std::abs(center.y-work.top),distBottom=std::abs(center.y-work.bottom);
    const int distLeft=std::abs(center.x-work.left),distRight=std::abs(center.x-work.right);
    int x=center.x-width/2,y=icon.bottom+gap;
    int edge=0;
    if(center.y<work.top)edge=0;
    else if(center.y>=work.bottom)edge=1;
    else if(center.x<work.left)edge=2;
    else if(center.x>=work.right)edge=3;
    else if(work.top>monitor.rcMonitor.top)edge=0;
    else if(work.bottom<monitor.rcMonitor.bottom)edge=1;
    else if(work.left>monitor.rcMonitor.left)edge=2;
    else if(work.right<monitor.rcMonitor.right)edge=3;
    else {const int nearest=std::min({distTop,distBottom,distLeft,distRight});edge=nearest==distTop?0:nearest==distBottom?1:nearest==distLeft?2:3;}
    if(edge==1)y=icon.top-height-gap;
    else if(edge==2){x=icon.right+gap;y=center.y-height/2;}
    else if(edge==3){x=icon.left-width-gap;y=center.y-height/2;}
    x=std::clamp(x,static_cast<int>(work.left),std::max(static_cast<int>(work.left),static_cast<int>(work.right)-width));
    y=std::clamp(y,static_cast<int>(work.top),std::max(static_cast<int>(work.top),static_cast<int>(work.bottom)-height));
    BOOL dark=!state.light;DwmSetWindowAttribute(panel,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof(dark));
    DWM_WINDOW_CORNER_PREFERENCE corners=DWMWCP_ROUND;
    const HRESULT rounded=DwmSetWindowAttribute(panel,DWMWA_WINDOW_CORNER_PREFERENCE,&corners,sizeof(corners));
    SetWindowPos(panel,HWND_TOPMOST,x,y,width,height,SWP_NOACTIVATE);
    if(FAILED(rounded)){HRGN region=CreateRoundRectRgn(0,0,width+1,height+1,D(16),D(16));if(region&&!SetWindowRgn(panel,region,TRUE))DeleteObject(region);}
    UpdateLabels();
    finalX=x;finalY=y;offsetX=0;offsetY=0;
    if(visual::palette.motion){
        // Slide a few DIP from the tray edge, with no perpetual animation or layered surface.
        offsetX=edge==2?-D(12):edge==3?D(12):0;
        offsetY=edge==0?-D(12):edge==1?D(12):0;
        offsetX=std::clamp(x+offsetX,static_cast<int>(work.left),std::max(static_cast<int>(work.left),static_cast<int>(work.right)-width))-x;
        offsetY=std::clamp(y+offsetY,static_cast<int>(work.top),std::max(static_cast<int>(work.top),static_cast<int>(work.bottom)-height))-y;
        if((offsetX||offsetY)&&SetTimer(panel,entranceTimer,15,nullptr)){
            entranceStart=GetTickCount64();
            SetWindowPos(panel,nullptr,x+offsetX,y+offsetY,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        }
    }
    ShowWindow(panel,SW_SHOW);SetForegroundWindow(panel);SetFocus(GetDlgItem(panel,musicAction));
}
inline bool Translate(MSG& msg){
    if(!panel||!IsWindowVisible(panel))return false;
    if(msg.hwnd!=panel&&!IsChild(panel,msg.hwnd))return false;
    if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){Hide();return true;}
    return IsDialogMessageW(panel,&msg)!=FALSE;
}
inline void Destroy(){if(panel){DestroyWindow(panel);panel=nullptr;}}
}
