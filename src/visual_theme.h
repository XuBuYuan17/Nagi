#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <algorithm>
#include <cmath>

namespace nagi::visual {
struct Palette {
    bool light=false,contrast=false,motion=false;
    COLORREF bg=RGB(38,38,38),fg=RGB(245,245,245),muted=RGB(174,174,174),
        accent=RGB(153,200,255),track=RGB(85,85,85),tile=RGB(49,49,49),border=RGB(70,70,70);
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
        p.bg=GetSysColor(COLOR_WINDOW);p.fg=GetSysColor(COLOR_WINDOWTEXT);
        p.muted=p.fg;p.accent=GetSysColor(COLOR_HIGHLIGHT);p.track=GetSysColor(COLOR_GRAYTEXT);
        p.tile=p.bg;p.border=p.fg;
    }else{
        if(p.light){
            p.bg=RGB(249,249,249);p.fg=RGB(30,30,30);p.muted=RGB(96,96,96);
            p.track=RGB(193,193,193);p.tile=RGB(255,255,255);p.border=RGB(218,218,218);
        }
        p.accent=ReadAccent(p.light,p.bg,p.light?RGB(0,90,158):RGB(153,200,255));
    }
    palette=p;
}
inline void ApplyWindow(HWND hwnd) {
    BOOL dark=!palette.light&&!palette.contrast;
    DwmSetWindowAttribute(hwnd,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof(dark));
    const DWM_WINDOW_CORNER_PREFERENCE corner=DWMWCP_ROUND;
    DwmSetWindowAttribute(hwnd,DWMWA_WINDOW_CORNER_PREFERENCE,&corner,sizeof(corner));
}
// Fluent-style vector glyphs; no font or external image dependencies.
enum class Glyph { music,play,pause,previous,next,up,down,volume,mute,sun,battery,bell,usb,keyboard,headphones,monitor,power,settings,exit };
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
    }
}
}
