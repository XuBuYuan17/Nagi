#pragma once
#include <windows.h>
#include "i18n.h"
#include <string>
#include <vector>
#include <utility>
#include "visual_theme.h"

namespace nagi::settings_ui {
inline constexpr UINT commandMessage=WM_APP+25;
struct Row { UINT command; std::wstring label,detail; bool enabled=true; };
using Page=std::vector<Row>;
inline std::vector<Page> pages;
inline HWND window=nullptr,host=nullptr,nav=nullptr,title=nullptr;
inline HFONT font=nullptr,heading=nullptr;
inline HBRUSH background=nullptr;
inline int selected=0;
inline constexpr int first=1000,maxRows=7,navId=900;
inline HWND buttons[maxRows]{},details[maxRows]{};
inline int D(int x){return MulDiv(x,window?GetDpiForWindow(window):96,96);}
inline constexpr const wchar_t* categories[]={L"常规",L"音乐与歌词",L"桌面布局",L"个性化",L"系统活动",L"通知与隐私",L"关于与诊断"};
inline void Populate(){
    if(!window||!title||selected<0||selected>=static_cast<int>(pages.size()))return;
    SetWindowTextW(title,nagi::i18n::T(categories[selected]));
    const auto& page=pages[selected];
    for(int i=0;i<maxRows;++i){
        const bool show=i<static_cast<int>(page.size());
        if(show){
            SetWindowTextW(buttons[i],page[i].label.c_str());
            SetWindowTextW(details[i],page[i].detail.c_str());
            EnableWindow(buttons[i],page[i].enabled);
        }
        ShowWindow(buttons[i],show?SW_SHOW:SW_HIDE);
        ShowWindow(details[i],show?SW_SHOW:SW_HIDE);
    }
    InvalidateRect(window,nullptr,TRUE);
}
inline void RefreshLanguage(){
    if(!window)return;
    SetWindowTextW(window,nagi::i18n::T(L"Nagi · 设置"));
    SendMessageW(nav,LB_RESETCONTENT,0,0);
    for(auto category:categories)SendMessageW(nav,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(nagi::i18n::T(category)));
    SendMessageW(nav,LB_SETCURSEL,selected,0);
    Populate();
}
inline void SetPages(std::vector<Page> value){pages=std::move(value);if(window&&IsWindowVisible(window))Populate();}
inline void Layout(){
    RECT r{};GetClientRect(window,&r);
    const int left=D(184), width=std::max(D(180),static_cast<int>(r.right)-left-D(18));
    HFONT old=font,oldHeading=heading;
    font=CreateFontW(-D(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    heading=CreateFontW(-D(22),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    MoveWindow(nav,D(12),D(12),D(158),std::max(D(100),static_cast<int>(r.bottom)-D(24)),TRUE);
    SendMessageW(nav,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
    MoveWindow(title,left,D(12),width,D(32),TRUE);
    SendMessageW(title,WM_SETFONT,reinterpret_cast<WPARAM>(heading),TRUE);
    for(int i=0;i<maxRows;++i){
        const int y=54+i*54;
        MoveWindow(buttons[i],left,D(y),width,D(29),TRUE);
        MoveWindow(details[i],left+D(3),D(y+30),width-D(3),D(20),TRUE);
        SendMessageW(buttons[i],WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
        SendMessageW(details[i],WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
    }
    if(old)DeleteObject(old);if(oldHeading)DeleteObject(oldHeading);
}
inline void Theme(){
    if(!window)return;
    if(background)DeleteObject(background);
    background=CreateSolidBrush(visual::palette.bg);
    visual::ApplyWindow(window);
    InvalidateRect(window,nullptr,TRUE);
}
inline LRESULT CALLBACK Proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l){
    switch(msg){
    case WM_CREATE:{
        window=hwnd;
        auto make=[&](const wchar_t* cls,const wchar_t* label,DWORD style,int id){
            return CreateWindowExW(0,cls,label,WS_CHILD|style,0,0,0,0,hwnd,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
        };
        nav=make(L"LISTBOX",L"",WS_VISIBLE|WS_TABSTOP|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,navId);
        title=make(L"STATIC",L"",WS_VISIBLE,901);
        for(auto category:categories)SendMessageW(nav,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(nagi::i18n::T(category)));
        SendMessageW(nav,LB_SETCURSEL,selected,0);
        for(int i=0;i<maxRows;++i){
            buttons[i]=make(L"BUTTON",L"",WS_TABSTOP|BS_OWNERDRAW,first+i);
            details[i]=make(L"STATIC",L"",SS_ENDELLIPSIS,first+maxRows+i);
        }
        Theme();Layout();Populate();return 0;
    }
    case WM_COMMAND:{
        const int id=LOWORD(w);
        if(id==navId&&HIWORD(w)==LBN_SELCHANGE){selected=static_cast<int>(SendMessageW(nav,LB_GETCURSEL,0,0));Populate();}
        else if(id>=first&&id<first+maxRows&&HIWORD(w)==BN_CLICKED&&selected>=0&&selected<static_cast<int>(pages.size())){
            const auto& page=pages[selected];const size_t index=id-first;
            if(index<page.size()&&page[index].enabled)PostMessageW(host,commandMessage,page[index].command,0);
        }
        return 0;
    }
    case WM_DRAWITEM:{
        const auto* item=reinterpret_cast<const DRAWITEMSTRUCT*>(l);
        if(!item||item->CtlType!=ODT_BUTTON)return FALSE;
        const auto& p=visual::palette;
        HBRUSH fill=CreateSolidBrush((item->itemState&ODS_SELECTED)?p.track:p.tile);
        HPEN pen=CreatePen(PS_SOLID,1,p.border);
        auto oldBrush=SelectObject(item->hDC,fill);auto oldPen=SelectObject(item->hDC,pen);
        const RECT r=item->rcItem;
        RoundRect(item->hDC,r.left,r.top,r.right,r.bottom,D(8),D(8));
        SelectObject(item->hDC,oldPen);SelectObject(item->hDC,oldBrush);DeleteObject(pen);DeleteObject(fill);
        wchar_t label[512]{};GetWindowTextW(item->hwndItem,label,512);
        RECT text=r;text.left+=D(12);text.right-=D(10);
        auto oldFont=SelectObject(item->hDC,font);SetBkMode(item->hDC,TRANSPARENT);
        SetTextColor(item->hDC,(item->itemState&ODS_DISABLED)?p.muted:p.fg);
        DrawTextW(item->hDC,label,-1,&text,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
        SelectObject(item->hDC,oldFont);
        if(item->itemState&ODS_FOCUS){RECT focus=r;InflateRect(&focus,-D(3),-D(3));DrawFocusRect(item->hDC,&focus);}
        return TRUE;
    }
    case WM_CTLCOLORSTATIC:case WM_CTLCOLORLISTBOX:{
        auto dc=reinterpret_cast<HDC>(w);SetTextColor(dc,visual::palette.fg);SetBkColor(dc,visual::palette.bg);
        return reinterpret_cast<LRESULT>(background?background:GetSysColorBrush(COLOR_WINDOW));
    }
    case WM_ERASEBKGND:{RECT r{};GetClientRect(hwnd,&r);FillRect(reinterpret_cast<HDC>(w),&r,background?background:GetSysColorBrush(COLOR_WINDOW));return 1;}
    case WM_DPICHANGED:{
        const auto* r=reinterpret_cast<const RECT*>(l);
        SetWindowPos(hwnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
        Layout();return 0;
    }
    case WM_SIZE:if(nav)Layout();return 0;
    case WM_CLOSE:ShowWindow(hwnd,SW_HIDE);return 0;
    case WM_DESTROY:
        if(font)DeleteObject(font);if(heading)DeleteObject(heading);if(background)DeleteObject(background);
        font=heading=nullptr;background=nullptr;window=nav=title=nullptr;return 0;
    }
    return DefWindowProcW(hwnd,msg,w,l);
}
inline void Open(HWND owner){
    host=owner;
    if(!window){
        WNDCLASSW wc{};wc.lpfnWndProc=Proc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"NagiSettings";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        RegisterClassW(&wc);
        RECT r{0,0,640,440};
        const DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
        const UINT dpi=GetDpiForWindow(owner);
        r.right=MulDiv(r.right,dpi,96);r.bottom=MulDiv(r.bottom,dpi,96);
        AdjustWindowRectExForDpi(&r,style,FALSE,0,dpi);
        window=CreateWindowExW(0,wc.lpszClassName,nagi::i18n::T(L"Nagi · 设置"),style,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,nullptr,nullptr,wc.hInstance,nullptr);
        if(!window)return;
    }
    Populate();ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);SetFocus(nav);
}
inline bool Translate(MSG& msg){
    if(!window||!IsWindowVisible(window)||(msg.hwnd!=window&&!IsChild(window,msg.hwnd)))return false;
    if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){ShowWindow(window,SW_HIDE);return true;}
    return IsDialogMessageW(window,&msg)!=FALSE;
}
inline void Destroy(){if(window)DestroyWindow(window);}
}
