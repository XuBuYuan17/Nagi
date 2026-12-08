#pragma once
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <algorithm>
#include <string>
#include <cmath>
#include <utility>

namespace nagi::tray {
inline constexpr UINT actionMessage=WM_APP+20;
inline constexpr int musicAction=10,audioAction=11,powerAction=12,brightnessAction=15,
    fullscreenAction=7,bridgeAction=9,pauseAction=16,startupAction=20,advancedAction=30,exitAction=4;
struct State {
    bool light=false,contrast=false,music=true,audio=true,power=true,brightness=true,fullscreen=true,bridge=false;
    std::wstring track;
    bool paused=false,startup=false;
};
inline State state;
inline HWND panel=nullptr,owner=nullptr;
inline HFONT font=nullptr,titleFont=nullptr,smallFont=nullptr;
inline ULONGLONG deactivated=0;
inline UINT dpi=96;
inline constexpr int ids[]={musicAction,audioAction,powerAction,brightnessAction,fullscreenAction,bridgeAction,pauseAction,startupAction,advancedAction,exitAction};
inline constexpr const wchar_t* labels[]={L"音乐与歌词",L"音量提示",L"电源提示",L"亮度提示",L"全屏避让",L"哲听联动",L"暂停展示",L"开机启动",L"更多设置",L"退出 Nagi"};
inline int D(int x){return MulDiv(x,dpi,96);}
inline COLORREF Bg(){return state.contrast?GetSysColor(COLOR_WINDOW):state.light?RGB(249,249,249):RGB(38,38,38);}
inline COLORREF Fg(){return state.contrast?GetSysColor(COLOR_WINDOWTEXT):state.light?RGB(30,30,30):RGB(245,245,245);}
inline COLORREF Muted(){return state.contrast?Fg():state.light?RGB(96,96,96):RGB(177,177,177);}
inline COLORREF Accent(){return state.contrast?GetSysColor(COLOR_HIGHLIGHT):state.light?RGB(0,103,192):RGB(153,200,255);}
inline bool Enabled(int id){
    switch(id){case musicAction:return state.music;case audioAction:return state.audio;case powerAction:return state.power;
    case brightnessAction:return state.brightness;case fullscreenAction:return state.fullscreen;case bridgeAction:return state.bridge;case pauseAction:return state.paused;case startupAction:return state.startup;default:return false;}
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
inline void UpdateLabels(){
    if(!panel)return;
    for(size_t i=0;i<10;++i) {
        HWND child=GetDlgItem(panel,ids[i]);
        std::wstring name=labels[i];
        if(i<8) name+=Enabled(ids[i])?L" · 开启":L" · 关闭";
        SetWindowTextW(child,name.c_str());InvalidateRect(child,nullptr,FALSE);
    }
    InvalidateRect(panel,nullptr,FALSE);
}
inline void SetState(State value){state=std::move(value);if(panel && IsWindowVisible(panel))UpdateLabels();}
inline void Layout(){
    dpi=GetDpiForWindow(panel);
    if(!dpi)dpi=96;
    HFONT oldFont=font,oldTitle=titleFont,oldSmall=smallFont;
    font=CreateFontW(-D(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    titleFont=CreateFontW(-D(21),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    smallFont=CreateFontW(-D(12),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    for(int i=0;i<10;++i){
        HWND child=GetDlgItem(panel,ids[i]);
        if(child) {
            const int x=16+(i%2)*148,y=i<8?112+(i/2)*52:334;
            MoveWindow(child,D(x),D(y),D(140),D(i<8?44:36),TRUE);
            SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
        }
    }
    if(oldFont)DeleteObject(oldFont);if(oldTitle)DeleteObject(oldTitle);if(oldSmall)DeleteObject(oldSmall);
    InvalidateRect(panel,nullptr,FALSE);
}
inline void Hide(){if(panel)ShowWindow(panel,SW_HIDE);}
inline LRESULT CALLBACK Proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l){
    switch(msg){
    case WM_CREATE:
        for(int i=0;i<10;++i)CreateWindowExW(0,L"BUTTON",labels[i],WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
            0,0,0,0,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(ids[i])),GetModuleHandleW(nullptr),nullptr);
        return 0;
    case WM_ACTIVATE:
        if(LOWORD(w)==WA_INACTIVE && IsWindowVisible(hwnd)){deactivated=GetTickCount64();Hide();}
        return 0;
    case WM_CLOSE:Hide();return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);RECT r{};GetClientRect(hwnd,&r);
        HBRUSH bg=CreateSolidBrush(Bg());FillRect(dc,&r,bg);DeleteObject(bg);
        Text(dc,L"Nagi",RECT{D(16),D(12),D(210),D(42)},titleFont,Fg(),DT_SINGLELINE|DT_VCENTER);
        Text(dc,state.paused?L"展示已暂停":L"后台运行中",RECT{D(200),D(16),D(304),D(38)},smallFont,Muted(),DT_SINGLELINE|DT_RIGHT|DT_VCENTER);
        const COLORREF tile=state.contrast?Bg():state.light?RGB(239,239,239):RGB(47,47,47);
        Rounded(dc,RECT{D(16),D(50),D(304),D(98)},tile,state.contrast?Fg():tile,8);
        Text(dc,L"当前音乐",RECT{D(28),D(53),D(292),D(71)},smallFont,Muted(),DT_SINGLELINE|DT_VCENTER);
        Text(dc,state.track.empty()?L"暂无媒体活动":state.track,RECT{D(28),D(72),D(292),D(94)},font,Fg(),DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
        Text(dc,L"系统活动 · 独立开关",RECT{D(16),D(316),D(304),D(331)},smallFont,Muted(),DT_SINGLELINE|DT_VCENTER);
        EndPaint(hwnd,&ps);return 0;
    }
    case WM_DRAWITEM:{
        auto* item=reinterpret_cast<DRAWITEMSTRUCT*>(l);
        if(!item||item->CtlType!=ODT_BUTTON)return FALSE;
        const int id=static_cast<int>(item->CtlID);
        int idx=0;while(idx<10&&ids[idx]!=id)++idx;if(idx==10)return FALSE;
        HDC dc=item->hDC;RECT r=item->rcItem;
        HBRUSH back=CreateSolidBrush(Bg());FillRect(dc,&r,back);DeleteObject(back);
        const bool active=idx<8&&Enabled(id),pressed=(item->itemState&ODS_SELECTED)!=0;
        COLORREF fill=state.contrast?Bg():state.light?RGB(255,255,255):RGB(49,49,49);
        COLORREF edge=state.contrast?Fg():state.light?RGB(222,222,222):RGB(69,69,69);
        if(pressed)fill=state.contrast?GetSysColor(COLOR_BTNFACE):state.light?RGB(230,230,230):RGB(62,62,62);
        Rounded(dc,r,fill,active?Accent():edge,8);
        if(idx<8){
            Text(dc,labels[idx],RECT{D(10),D(3),r.right-D(8),D(25)},font,Fg(),DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
            Text(dc,active?L"开启":L"关闭",RECT{D(10),D(24),r.right-D(8),r.bottom-D(3)},smallFont,active&&!state.contrast?Accent():Muted(),DT_SINGLELINE|DT_VCENTER);
        }else Text(dc,labels[idx],r,font,Fg(),DT_SINGLELINE|DT_CENTER|DT_VCENTER);
        if(item->itemState&ODS_FOCUS){InflateRect(&r,-D(3),-D(3));DrawFocusRect(dc,&r);}
        return TRUE;
    }
    case WM_COMMAND:
        if(HIWORD(w)==BN_CLICKED){
            const int id=LOWORD(w);
            if(id==advancedAction||id==exitAction)Hide();
            PostMessageW(owner,actionMessage,id,0);
        }return 0;
    case WM_KEYDOWN:if(w==VK_ESCAPE){Hide();return 0;}break;
    case WM_DPICHANGED:
        Layout();
        {auto r=reinterpret_cast<const RECT*>(l);SetWindowPos(hwnd,nullptr,r->left,r->top,D(320),D(386),SWP_NOZORDER|SWP_NOACTIVATE);}
        return 0;
    case WM_DESTROY:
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
        panel=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_CONTROLPARENT,wc.lpszClassName,L"Nagi settings",
            WS_POPUP|WS_CLIPCHILDREN,center.x,center.y,320,386,nullptr,nullptr,wc.hInstance,nullptr);
        if(!panel)return;
    }
    SetWindowPos(panel,HWND_TOPMOST,center.x,center.y,320,386,SWP_NOACTIVATE);
    Layout();
    const auto& work=monitor.rcWork;
    const int width=D(320),height=D(386),gap=D(8);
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
    UpdateLabels();ShowWindow(panel,SW_SHOW);SetForegroundWindow(panel);SetFocus(GetDlgItem(panel,musicAction));
}
inline bool Translate(MSG& msg){
    if(!panel||!IsWindowVisible(panel))return false;
    if(msg.hwnd!=panel&&!IsChild(panel,msg.hwnd))return false;
    if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){Hide();return true;}
    return IsDialogMessageW(panel,&msg)!=FALSE;
}
inline void Destroy(){if(panel){DestroyWindow(panel);panel=nullptr;}}
}
