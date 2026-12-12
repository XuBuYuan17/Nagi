#pragma once
#include <windows.h>
#include "i18n.h"
#include <string>
#include <vector>
#include <utility>
#include <optional>
#include "native_controls.h"

namespace nagi::settings_ui {
inline constexpr UINT commandMessage=WM_APP+25;
struct Row {UINT command;std::wstring label,detail;bool enabled=true;std::optional<bool> checked{};};
using Page=std::vector<Row>;
inline std::vector<Page> pages;
inline HWND window=nullptr,host=nullptr;
inline HFONT font=nullptr,heading=nullptr,detailFont=nullptr,brand=nullptr;
inline int selected=0,scroll=0,scrollMax=0;
inline constexpr int first=1000,maxRows=7,navId=900,categoryCount=7;
inline constexpr UINT_PTR pageTimer=72;
inline ULONGLONG pageStart=0;
inline HWND buttons[maxRows]{},nav[categoryCount]{};
inline UINT dpi=96;
inline int D(int x){return MulDiv(x,dpi,96);}
inline constexpr const wchar_t* categories[]={L"常规",L"音乐与歌词",L"桌面布局",L"个性化",L"系统活动",L"通知与隐私",L"关于与诊断"};
inline constexpr visual::Glyph icons[]={visual::Glyph::settings,visual::Glyph::music,visual::Glyph::monitor,visual::Glyph::sun,visual::Glyph::volume,visual::Glyph::bell,visual::Glyph::headphones};
inline HFONT Font(int size,int weight){return CreateFontW(-D(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI Variable");}
inline void StopPage(){if(window)KillTimer(window,pageTimer);pageStart=0;}
inline int Sidebar(){RECT r{};GetClientRect(window,&r);return D(r.right<D(700)?166:204);}
inline void Layout(){
    if(!window)return;
    const UINT next=GetDpiForWindow(window);
    if(!font||next!=dpi){
        dpi=next?next:96;
        HFONT a=font,b=heading,c=detailFont,d=brand;
        font=Font(14,FW_NORMAL);heading=Font(27,FW_SEMIBOLD);detailFont=Font(12,FW_NORMAL);brand=Font(20,FW_SEMIBOLD);
        for(auto child:buttons)if(child)SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
        for(auto child:nav)if(child)SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
        if(a)DeleteObject(a);if(b)DeleteObject(b);if(c)DeleteObject(c);if(d)DeleteObject(d);
    }
    RECT r{};GetClientRect(window,&r);
    const int side=Sidebar(),left=side+D(20),width=std::max(1,static_cast<int>(r.right)-left-D(24));
    for(int i=0;i<categoryCount;++i)MoveWindow(nav[i],D(8),D(63+i*42),side-D(16),D(38),TRUE);
    const int count=selected>=0&&selected<static_cast<int>(pages.size())?std::min(maxRows,static_cast<int>(pages[selected].size())):0;
    const int top=D(77),height=std::max(1,static_cast<int>(r.bottom)-top-D(12));
    scrollMax=std::max(0,count*D(66)-D(6)-height);scroll=std::clamp(scroll,0,scrollMax);
    SCROLLINFO si{sizeof(si),SIF_RANGE|SIF_PAGE|SIF_POS,0,std::max(0,count*D(66)-D(7)),static_cast<UINT>(height),scroll,0};
    SetScrollInfo(window,SB_VERT,&si,TRUE);
    for(int i=0;i<maxRows;++i){
        const int y=top+i*D(66)-scroll;
        const int bottom=y+D(60);
        const bool visible=i<count&&bottom>top&&y<r.bottom-D(4);
        MoveWindow(buttons[i],left,y,width,D(60),TRUE);
        if(visible){
            const int clipTop=std::max(0,top-y),clipBottom=std::min(D(60),static_cast<int>(r.bottom)-D(4)-y);
            if(clipTop>0||clipBottom<D(60)){
                HRGN clip=CreateRectRgn(0,clipTop,width,clipBottom);
                if(clip&&!SetWindowRgn(buttons[i],clip,TRUE))DeleteObject(clip);
            }else if(GetWindowLongPtrW(buttons[i],GWL_STYLE)&WS_VISIBLE)SetWindowRgn(buttons[i],nullptr,TRUE);
            else SetWindowRgn(buttons[i],nullptr,FALSE);
        }
        ShowWindow(buttons[i],visible?SW_SHOWNA:SW_HIDE);
    }
    InvalidateRect(window,nullptr,FALSE);
}
inline void Populate(){
    if(!window||selected<0||selected>=static_cast<int>(pages.size()))return;
    const auto& page=pages[selected];
    for(int i=0;i<maxRows;++i){
        if(i<static_cast<int>(page.size())){
            std::wstring accessible=page[i].label;
            if(page[i].checked)accessible+=*page[i].checked?i18n::T(L" · 开启"):i18n::T(L" · 关闭");
            accessible+=L" — "+page[i].detail;
            SetWindowTextW(buttons[i],accessible.c_str());EnableWindow(buttons[i],page[i].enabled);
        }
        InvalidateRect(buttons[i],nullptr,FALSE);
    }
    Layout();
}
inline void RefreshLanguage(){
    if(!window)return;
    SetWindowTextW(window,i18n::T(L"Nagi · 设置"));
    for(int i=0;i<categoryCount;++i){SetWindowTextW(nav[i],i18n::T(categories[i]));InvalidateRect(nav[i],nullptr,FALSE);}
    Populate();
}
inline void SetPages(std::vector<Page> value){pages=std::move(value);if(window&&IsWindowVisible(window))Populate();}
inline void Theme(){
    if(!window)return;
    if(!visual::palette.motion)StopPage();
    visual::ApplyWindow(window);InvalidateRect(window,nullptr,FALSE);
    for(auto h:nav)InvalidateRect(h,nullptr,FALSE);for(auto h:buttons)InvalidateRect(h,nullptr,FALSE);
}
inline void Choose(int index){
    if(index<0||index>=categoryCount||index==selected)return;
    const int old=selected;selected=index;scroll=0;
    for(auto child:buttons)controls::ResetSwitch(child);
    StopPage();
    if(visual::palette.motion){pageStart=GetTickCount64();if(!SetTimer(window,pageTimer,15,nullptr))pageStart=0;}
    InvalidateRect(nav[old],nullptr,FALSE);InvalidateRect(nav[selected],nullptr,FALSE);Populate();
}
inline void Scroll(int next){const int old=scroll;scroll=std::clamp(next,0,scrollMax);if(old!=scroll)Layout();}
inline LRESULT CALLBACK Proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l){
    switch(msg){
    case WM_CREATE:{
        window=hwnd;
        auto make=[&](const wchar_t* label,int id){
            HWND h=CreateWindowExW(0,L"BUTTON",label,WS_CHILD|WS_TABSTOP|BS_OWNERDRAW,0,0,0,0,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
            controls::Attach(h);return h;
        };
        for(int i=0;i<categoryCount;++i){nav[i]=make(i18n::T(categories[i]),navId+i);if(!nav[i])return -1;ShowWindow(nav[i],SW_SHOWNA);}
        for(int i=0;i<maxRows;++i){buttons[i]=make(L"",first+i);if(!buttons[i])return -1;}
        Theme();Populate();return 0;
    }
    case WM_COMMAND:{
        const int id=LOWORD(w);
        if(HIWORD(w)!=BN_CLICKED)return 0;
        if(id>=navId&&id<navId+categoryCount)Choose(id-navId);
        else if(id>=first&&id<first+maxRows&&selected>=0&&selected<static_cast<int>(pages.size())){
            const auto& page=pages[selected];const size_t index=id-first;
            if(index<page.size()&&page[index].enabled)PostMessageW(host,commandMessage,page[index].command,0);
        }return 0;
    }
    case WM_DRAWITEM:{
        const auto* item=reinterpret_cast<const DRAWITEMSTRUCT*>(l);
        if(!item||item->CtlType!=ODT_BUTTON)return FALSE;
        const auto& p=visual::palette;const int id=static_cast<int>(item->CtlID);
        const bool pressed=(item->itemState&ODS_SELECTED)!=0,disabled=(item->itemState&ODS_DISABLED)!=0;
        controls::Buffer buffer(item->hDC,item->rcItem);HDC dc=buffer.dc;
        RECT r=item->rcItem;controls::Fill(dc,r,p.bg);
        if(id>=navId&&id<navId+categoryCount){
            const int index=id-navId;const bool active=index==selected;
            const COLORREF fill=active?controls::Surface(item->hwndItem,pressed,true):controls::Mix(p.bg,p.tile,pressed?1.f:controls::Hover(item->hwndItem));
            controls::Round(dc,r,fill,p.contrast?p.fg:fill,D(8));
            if(active)controls::Round(dc,RECT{D(1),D(9),D(4),r.bottom-D(9)},p.accent,p.accent,D(3));
            controls::Icon(dc,icons[index],D(12),D(10),D(18),active?p.accent:p.fg);
            controls::Text(dc,i18n::T(categories[index]),RECT{D(40),0,r.right-D(6),r.bottom},font,p.fg,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
        }else if(id>=first&&id<first+maxRows&&selected>=0&&selected<static_cast<int>(pages.size())&&static_cast<size_t>(id-first)<pages[selected].size()){
            const auto& row=pages[selected][id-first];
            if(pressed&&p.motion)InflateRect(&r,-D(2),-D(1));
            const auto fill=controls::Surface(item->hwndItem,pressed);
            controls::Round(dc,r,fill,p.border,D(10));
            const float phase=pageStart?controls::Ease(static_cast<float>(GetTickCount64()-pageStart)/150.f):1.f;
            const int slide=D(static_cast<int>(6*(1-phase)));
            const auto primary=controls::Mix(fill,disabled?p.muted:p.fg,.65f+.35f*phase);
            const auto secondary=controls::Mix(fill,p.muted,.65f+.35f*phase);
            const int reserve=D(row.checked?68:34);
            controls::Text(dc,row.label,RECT{r.left+D(16)+slide,r.top+D(8),r.right-reserve,r.top+D(30)},font,primary,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
            controls::Text(dc,row.detail,RECT{r.left+D(16)+slide,r.top+D(31),r.right-reserve,r.bottom-D(7)},detailFont,secondary,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
            if(row.checked)controls::Toggle(dc,RECT{r.right-D(58),r.top+D(19),r.right-D(16),r.top+D(41)},*row.checked,dpi,controls::SwitchProgress(item->hwndItem,*row.checked));
            else if(!disabled){
                HPEN pen=CreatePen(PS_SOLID,std::max(1,D(1)),p.muted);
                auto old=SelectObject(dc,pen);
                MoveToEx(dc,r.right-D(24),r.top+D(24),nullptr);LineTo(dc,r.right-D(18),r.top+D(30));LineTo(dc,r.right-D(24),r.top+D(36));SelectObject(dc,old);DeleteObject(pen);
            }
        }
        if(item->itemState&ODS_FOCUS){RECT focus=r;InflateRect(&focus,-D(3),-D(3));DrawFocusRect(dc,&focus);}
        return TRUE;
    }
    case WM_PAINT:{
        PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);RECT r{};GetClientRect(hwnd,&r);
        const auto& p=visual::palette;controls::Fill(dc,r,p.bg);
        const int side=Sidebar();
        controls::Text(dc,L"Nagi",RECT{D(20),D(12),side-D(12),D(46)},brand,p.fg,DT_SINGLELINE|DT_VCENTER);
        controls::Fill(dc,RECT{side,D(8),side+1,r.bottom-D(8)},p.border);
        controls::Text(dc,i18n::T(categories[selected]),RECT{side+D(20),D(15),r.right-D(24),D(58)},heading,p.fg,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
        EndPaint(hwnd,&ps);return 0;
    }
    case WM_ERASEBKGND:return 1;
    case WM_SIZE:if(nav[0])Layout();return 0;
    case WM_GETMINMAXINFO:{auto* m=reinterpret_cast<MINMAXINFO*>(l);m->ptMinTrackSize={D(540),D(440)};return 0;}
    case WM_DPICHANGED:{
        auto* r=reinterpret_cast<const RECT*>(l);
        SetWindowPos(hwnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);Layout();return 0;
    }
    case WM_VSCROLL:{
        SCROLLINFO si{sizeof(si),SIF_TRACKPOS};GetScrollInfo(hwnd,SB_VERT,&si);
        switch(LOWORD(w)){case SB_THUMBTRACK:case SB_THUMBPOSITION:Scroll(si.nTrackPos);break;case SB_LINEUP:Scroll(scroll-D(66));break;case SB_LINEDOWN:Scroll(scroll+D(66));break;case SB_PAGEUP:Scroll(scroll-D(198));break;case SB_PAGEDOWN:Scroll(scroll+D(198));break;case SB_TOP:Scroll(0);break;case SB_BOTTOM:Scroll(scrollMax);break;}return 0;
    }
    case WM_MOUSEWHEEL:Scroll(scroll-GET_WHEEL_DELTA_WPARAM(w)*D(66)/WHEEL_DELTA);return 0;
    case WM_TIMER:if(w==pageTimer){
        if(!IsWindowVisible(hwnd)||!visual::palette.motion||GetTickCount64()-pageStart>=150)StopPage();
        for(auto h:buttons)if(IsWindowVisible(h))InvalidateRect(h,nullptr,FALSE);
        return 0;
    }break;
    case WM_SHOWWINDOW:if(!w)StopPage();break;
    case WM_CLOSE:DestroyWindow(hwnd);return 0;
    case WM_DESTROY:
        StopPage();
        for(auto h:{font,heading,detailFont,brand})if(h)DeleteObject(h);
        font=heading=detailFont=brand=nullptr;window=nullptr;
        for(auto& h:buttons)h=nullptr;for(auto& h:nav)h=nullptr;return 0;
    }
    return DefWindowProcW(hwnd,msg,w,l);
}
inline void Open(HWND owner){
    host=owner;
    if(!window){
        WNDCLASSW wc{};wc.lpfnWndProc=Proc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"NagiSettings";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(wc.hInstance,MAKEINTRESOURCEW(1));
        RegisterClassW(&wc);
        UINT d=GetDpiForWindow(owner);if(!d)d=96;
        RECT r{0,0,MulDiv(800,d,96),MulDiv(566,d,96)};
        const DWORD style=WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN|WS_VSCROLL;
        AdjustWindowRectExForDpi(&r,style,FALSE,WS_EX_CONTROLPARENT,d);
        MONITORINFO mi{sizeof(mi)};if(!GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&mi))mi.rcWork={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
        const int width=std::min(static_cast<int>(r.right-r.left),static_cast<int>(mi.rcWork.right-mi.rcWork.left));
        const int height=std::min(static_cast<int>(r.bottom-r.top),static_cast<int>(mi.rcWork.bottom-mi.rcWork.top));
        window=CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,i18n::T(L"Nagi · 设置"),style,mi.rcWork.left+(mi.rcWork.right-mi.rcWork.left-width)/2,mi.rcWork.top+(mi.rcWork.bottom-mi.rcWork.top-height)/2,width,height,nullptr,nullptr,wc.hInstance,nullptr);
        if(!window)return;
    }
    Populate();ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);SetFocus(nav[selected]);
}
inline bool Translate(MSG& msg){
    if(!window||!IsWindowVisible(window)||(msg.hwnd!=window&&!IsChild(window,msg.hwnd)))return false;
    if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){DestroyWindow(window);return true;}
    return IsDialogMessageW(window,&msg)!=FALSE;
}
inline void Destroy(){if(window)DestroyWindow(window);}
}
