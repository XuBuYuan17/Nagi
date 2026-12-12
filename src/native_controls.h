#pragma once
#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <cmath>
#include <new>
#include <string>
#include "visual_theme.h"

namespace nagi::controls {
inline constexpr UINT_PTR hoverTimer=71;
inline float Ease(float t){t=std::clamp(t,0.f,1.f);return 1.f-(1.f-t)*(1.f-t)*(1.f-t);}
inline COLORREF Mix(COLORREF a,COLORREF b,float t){
    t=std::clamp(t,0.f,1.f);
    auto c=[&](int x,int y){return static_cast<BYTE>(std::lround(x+(y-x)*t));};
    return RGB(c(GetRValue(a),GetRValue(b)),c(GetGValue(a),GetGValue(b)),c(GetBValue(a),GetBValue(b)));
}
struct Motion {float from=0,to=0,value=0;ULONGLONG start=0;};
struct ControlState {Motion hover,sw;bool switchKnown=false;};
inline constexpr UINT_PTR subclassId=17;
inline void Advance(Motion& m){
    if(!m.start)return;
    const float t=std::min(1.f,static_cast<float>(GetTickCount64()-m.start)/120.f);
    m.value=m.from+(m.to-m.from)*Ease(t);
    if(t>=1)m.start=0;
}
inline void Target(HWND hwnd,Motion& m,float value){
    if(m.to==value)return;
    Advance(m);m.from=m.value;m.to=value;
    if(visual::palette.motion&&IsWindowVisible(hwnd)){
        m.start=GetTickCount64();if(!SetTimer(hwnd,hoverTimer,15,nullptr)){m.start=0;m.value=value;}
    }else{m.value=value;m.start=0;KillTimer(hwnd,hoverTimer);}
    InvalidateRect(hwnd,nullptr,FALSE);
}
inline LRESULT CALLBACK Subclass(HWND hwnd,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data){
    auto& state=*reinterpret_cast<ControlState*>(data);auto& m=state.hover;
    switch(msg){
    case WM_MOUSEMOVE:{TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,hwnd,0};TrackMouseEvent(&t);Target(hwnd,m,1);break;}
    case WM_MOUSELEAVE:Target(hwnd,m,0);break;
    case WM_SHOWWINDOW:if(!w){KillTimer(hwnd,hoverTimer);state={};}break;
    case WM_TIMER:if(w==hoverTimer){
        if(!visual::palette.motion||!IsWindowVisible(hwnd)){m.value=m.to;m.start=0;state.sw.value=state.sw.to;state.sw.start=0;}else {Advance(m);Advance(state.sw);}
        if(!m.start&&!state.sw.start)KillTimer(hwnd,hoverTimer);
        InvalidateRect(hwnd,nullptr,FALSE);return 0;
    }break;
    case WM_MOUSEWHEEL: return SendMessageW(GetParent(hwnd),msg,w,l);
    case WM_NCDESTROY:
        KillTimer(hwnd,hoverTimer);RemoveWindowSubclass(hwnd,Subclass,id);delete &state;break;
    }
    return DefSubclassProc(hwnd,msg,w,l);
}
inline void Attach(HWND hwnd){
    if(!hwnd)return;
    auto* m=new(std::nothrow) ControlState;
    if(m&&!SetWindowSubclass(hwnd,Subclass,subclassId,reinterpret_cast<DWORD_PTR>(m)))delete m;
}
inline float Hover(HWND hwnd){
    DWORD_PTR data=0;
    if(!GetWindowSubclass(hwnd,Subclass,subclassId,&data))return 0;
    auto& m=reinterpret_cast<ControlState*>(data)->hover;
    if(!visual::palette.motion)return m.to;
    return m.value;
}
inline void ResetSwitch(HWND hwnd){
    DWORD_PTR data=0;
    if(GetWindowSubclass(hwnd,Subclass,subclassId,&data)){auto& s=*reinterpret_cast<ControlState*>(data);s.switchKnown=false;s.sw={};}
}
inline float SwitchProgress(HWND hwnd,bool on){
    DWORD_PTR data=0;if(!GetWindowSubclass(hwnd,Subclass,subclassId,&data))return on?1.f:0.f;
    auto& s=*reinterpret_cast<ControlState*>(data);
    const float value=on?1.f:0.f;
    if(!s.switchKnown){s.switchKnown=true;s.sw={value,value,value,0};}
    if(s.sw.to!=value)Target(hwnd,s.sw,value);
    return visual::palette.motion?s.sw.value:value;
}
inline COLORREF Surface(HWND hwnd,bool pressed,bool active=false){
    const auto& p=visual::palette;
    if(p.contrast)return pressed?GetSysColor(COLOR_BTNFACE):p.bg;
    const auto base=active?Mix(p.tile,p.accent,p.light?.12f:.19f):p.tile;
    const auto over=Mix(base,p.fg,p.light?.065f:.08f);
    return pressed?Mix(base,p.fg,.13f):Mix(base,over,Hover(hwnd));
}
inline void Fill(HDC dc,RECT r,COLORREF color){auto b=CreateSolidBrush(color);if(b){FillRect(dc,&r,b);DeleteObject(b);}}
inline void Round(HDC dc,RECT r,COLORREF fill,COLORREF border,int radius){
    HBRUSH b=CreateSolidBrush(fill);HPEN p=CreatePen(PS_SOLID,1,border);
    if(b&&p){auto ob=SelectObject(dc,b);auto op=SelectObject(dc,p);RoundRect(dc,r.left,r.top,r.right,r.bottom,radius,radius);SelectObject(dc,op);SelectObject(dc,ob);}
    if(p)DeleteObject(p);if(b)DeleteObject(b);
}
inline void Card(HDC dc,RECT r,int radius=12){
    const auto& p=visual::palette;
    Round(dc,r,p.surface,p.border,radius);
}
inline void Text(HDC dc,const std::wstring& text,RECT r,HFONT font,COLORREF color,UINT flags){
    auto old=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
    DrawTextW(dc,text.c_str(),static_cast<int>(text.size()),&r,flags|DT_NOPREFIX);SelectObject(dc,old);
}
inline void Icon(HDC dc,visual::Glyph glyph,int x,int y,int size,COLORREF color){
    bool drew=false;
    if(HFONT iconFont=visual::CreateIconFont(size)){
        auto old=SelectObject(dc,iconFont);
        wchar_t ch=visual::GlyphChar(glyph);
        WORD idx=0xFFFF;
        if(GetGlyphIndicesW(dc,&ch,1,&idx,GGI_MARK_NONEXISTING_GLYPHS)==1 && idx!=0xFFFF){
            SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
            RECT r{x,y,x+size,y+size};
            DrawTextW(dc,&ch,1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
            drew=true;
        }
        SelectObject(dc,old);DeleteObject(iconFont);
    }
    if(drew)return;
    HPEN pen=CreatePen(PS_SOLID,std::max(1,size/16),color);if(!pen)return;
    auto old=SelectObject(dc,pen);
    visual::DrawGlyph(glyph,[&](float a,float b,float c,float d){
        MoveToEx(dc,x+static_cast<int>(std::lround(a*size/24)),y+static_cast<int>(std::lround(b*size/24)),nullptr);
        LineTo(dc,x+static_cast<int>(std::lround(c*size/24)),y+static_cast<int>(std::lround(d*size/24)));
    });SelectObject(dc,old);DeleteObject(pen);
}
// Borderless icon action: the surface appears only while hovered or pressed.
inline void GhostButton(HDC dc,RECT r,visual::Glyph glyph,COLORREF ink,float hover,bool pressed=false){
    const auto& p=visual::palette;
    if(pressed||hover>0.f){
        COLORREF fill=p.contrast?GetSysColor(COLOR_BTNFACE):Mix(p.surface,p.primary,pressed?.10f:.055f*std::clamp(hover,0.f,1.f));
        HBRUSH b=CreateSolidBrush(fill);
        if(b){auto old=SelectObject(dc,b);auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
            RoundRect(dc,r.left,r.top,r.right,r.bottom,8,8);
            SelectObject(dc,pen);SelectObject(dc,old);DeleteObject(b);}
    }
    const int size=std::min(r.right-r.left,r.bottom-r.top);
    Icon(dc,glyph,r.left+(r.right-r.left-size)/2,r.top+(r.bottom-r.top-size)/2,size,ink);
}
inline void Badge(HDC dc,RECT r,const std::wstring& text,HFONT font,COLORREF bg,COLORREF fg,int radius){
    Round(dc,r,bg,bg,radius);
    Text(dc,text,r,font,fg,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_END_ELLIPSIS);
}
inline void StatusPill(HDC dc,RECT r,const std::wstring& text,HFONT font,COLORREF tint,COLORREF ink){
    const int height=static_cast<int>(r.bottom-r.top);
    Round(dc,r,tint,tint,height/2);
    const int d=std::max(4,height/5);
    const int x=static_cast<int>(r.left)+8,y=static_cast<int>((r.top+r.bottom-d)/2);
    HBRUSH b=CreateSolidBrush(ink);
    if(b){auto old=SelectObject(dc,b);auto pen=SelectObject(dc,GetStockObject(NULL_PEN));Ellipse(dc,x,y,x+d,y+d);SelectObject(dc,pen);SelectObject(dc,old);DeleteObject(b);}
    RECT label{r.left+8+d+5,r.top,r.right-7,r.bottom};
    Text(dc,text,label,font,ink,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
}
inline COLORREF BatteryColor(unsigned percent){
    const auto& p=visual::palette;
    return percent<=10?p.batteryCritical:percent<=20?p.warning:p.success;
}
// Compact ring for cards and HUDs. GDI fallback remains DPI-aware; D2D callers
// can use the same semantic BatteryColor() with their own antialiased arc.
inline void BatteryRing(HDC dc,RECT r,unsigned percent,COLORREF track,int width=2,bool charging=false){
    percent=std::min(100u,percent);
    const int w=std::max(1,width),inset=w/2+1;
    RECT arc{r.left+inset,r.top+inset,r.right-inset,r.bottom-inset};
    HPEN trackPen=CreatePen(PS_SOLID,w,track);
    if(trackPen){auto old=SelectObject(dc,trackPen);auto brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
        Ellipse(dc,arc.left,arc.top,arc.right,arc.bottom);
        SelectObject(dc,brush);SelectObject(dc,old);DeleteObject(trackPen);}
    if(percent){
        const double a=percent*6.283185307179586/100.0;
        const int cx=(arc.left+arc.right)/2,cy=(arc.top+arc.bottom)/2;
        const int rx=(arc.right-arc.left)/2,ry=(arc.bottom-arc.top)/2;
        POINT start{cx,cy-ry};
        POINT end{cx+static_cast<int>(std::lround(rx*std::sin(a))),cy-static_cast<int>(std::lround(ry*std::cos(a)))};
        HPEN valuePen=CreatePen(PS_SOLID,w,BatteryColor(percent));
        if(valuePen){auto old=SelectObject(dc,valuePen);auto brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
            const int oldDirection=SetArcDirection(dc,AD_CLOCKWISE);
            Arc(dc,arc.left,arc.top,arc.right,arc.bottom,start.x,start.y,end.x,end.y);
            SetArcDirection(dc,oldDirection);
            SelectObject(dc,brush);SelectObject(dc,old);DeleteObject(valuePen);}
    }
    if(charging){
        const int cx=(r.left+r.right)/2,cy=(r.top+r.bottom)/2;
        HPEN pen=CreatePen(PS_SOLID,std::max(1,w),BatteryColor(percent));
        if(pen){auto old=SelectObject(dc,pen);MoveToEx(dc,cx+1,cy-5,nullptr);LineTo(dc,cx-2,cy);LineTo(dc,cx+1,cy);LineTo(dc,cx-1,cy+5);SelectObject(dc,old);DeleteObject(pen);}
    }
}
inline void Toggle(HDC dc,RECT r,bool on,int dpi,float phase){
    (void)on; // Phase carries the animated visual state; retain the legacy signature.
    const auto& p=visual::palette;
    phase=std::clamp(phase,0.f,1.f);
    const int h=r.bottom-r.top,w=r.right-r.left;
    const int pad=std::max(2,MulDiv(3,dpi,96)),d=std::max(1,h-2*pad);
    COLORREF fill=p.contrast?(on?GetSysColor(COLOR_HIGHLIGHT):GetSysColor(COLOR_BTNFACE)):Mix(p.track,p.accent,phase);
    HBRUSH b=CreateSolidBrush(fill);
    if(b){auto old=SelectObject(dc,b);auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
        RoundRect(dc,r.left,r.top,r.right,r.bottom,h,h);
        SelectObject(dc,pen);SelectObject(dc,old);DeleteObject(b);}
    const int x=r.left+pad+static_cast<int>(std::lround((w-2*pad-d)*phase));
    // A tiny offset gives the white thumb separation without a heavy shadow.
    HBRUSH shadow=CreateSolidBrush(Mix(p.surface,p.primary,.14f));
    if(shadow){auto old=SelectObject(dc,shadow);auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
        SetBkMode(dc,TRANSPARENT);Ellipse(dc,x,r.top+pad+1,x+d,r.bottom-pad+1);
        SelectObject(dc,pen);SelectObject(dc,old);DeleteObject(shadow);}
    HBRUSH dot=CreateSolidBrush(RGB(255,255,255));
    if(dot){auto old=SelectObject(dc,dot);auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
        Ellipse(dc,x,r.top+pad,x+d,r.bottom-pad);
        SelectObject(dc,pen);SelectObject(dc,old);DeleteObject(dot);}
}
inline void FocusRing(HDC dc,RECT r,COLORREF color,int radius=7){
    HPEN pen=CreatePen(PS_SOLID,1,color);if(!pen)return;
    auto old=SelectObject(dc,pen);auto brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
    RoundRect(dc,r.left,r.top,r.right,r.bottom,radius,radius);
    SelectObject(dc,brush);SelectObject(dc,old);DeleteObject(pen);
}
// Buffer only dirty control paints; no permanent bitmap or render loop.
struct Buffer {
    HDC dest,dc;RECT rect;HBITMAP bitmap=nullptr;HGDIOBJ old=nullptr;
    Buffer(HDC target,RECT r):dest(target),dc(target),rect(r){
        if(r.right<=r.left||r.bottom<=r.top)return;
        HDC mem=CreateCompatibleDC(target);if(!mem)return;
        bitmap=CreateCompatibleBitmap(target,r.right-r.left,r.bottom-r.top);
        if(!bitmap){DeleteDC(mem);return;}
        old=SelectObject(mem,bitmap);dc=mem;SetViewportOrgEx(dc,-r.left,-r.top,nullptr);
    }
    ~Buffer(){if(dc!=dest){BitBlt(dest,rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top,dc,rect.left,rect.top,SRCCOPY);SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);}}
    Buffer(const Buffer&)=delete;Buffer& operator=(const Buffer&)=delete;
};
}
