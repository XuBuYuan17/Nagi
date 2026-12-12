#pragma once
#include <windows.h>
#include <physicalmonitorenumerationapi.h>
#include <highlevelmonitorconfigurationapi.h>
#include <algorithm>
#include <thread>
#include "internal_brightness.h"

namespace nagi {
inline constexpr UINT brightness_result=WM_APP+21;
class BrightnessControl {
    std::thread worker_;
    bool busy_=false;
public:
    ~BrightnessControl(){Stop();}
    bool Busy()const{return busy_;}
    bool Start(HWND hwnd,HMONITOR monitor,int delta,bool internal=false) {
        if(busy_||(!monitor&&!internal))return false;
        if(worker_.joinable())worker_.join();
        busy_=true;
        try {
            worker_=std::thread([hwnd,monitor,delta,internal]{
                if(internal){DWORD percent=0;const bool ok=internal_display::Adjust(delta,percent);PostMessageW(hwnd,brightness_result,ok?1:0,percent);return;}
                DWORD count=0;
                // Avoid changing an ambiguous group of physical displays.
                if(!GetNumberOfPhysicalMonitorsFromHMONITOR(monitor,&count)||count!=1){
                    PostMessageW(hwnd,brightness_result,0,0);return;
                }
                PHYSICAL_MONITOR physical{};
                if(!GetPhysicalMonitorsFromHMONITOR(monitor,1,&physical)){
                    PostMessageW(hwnd,brightness_result,0,0);return;
                }
                DWORD caps=0,temperatures=0,min=0,current=0,max=0;
                bool ok=GetMonitorCapabilities(physical.hPhysicalMonitor,&caps,&temperatures)
                    && (caps&MC_CAPS_BRIGHTNESS)
                    && GetMonitorBrightness(physical.hPhysicalMonitor,&min,&current,&max)
                    && max>min && current>=min && current<=max;
                DWORD percent=0;
                if(ok){
                    const auto range=static_cast<long long>(max)-min;
                    const auto step=std::max(1LL,range/10);
                    const auto target=std::clamp(static_cast<long long>(current)+(delta>0?step:-step),
                        static_cast<long long>(min),static_cast<long long>(max));
                    ok=SetMonitorBrightness(physical.hPhysicalMonitor,static_cast<DWORD>(target))!=FALSE;
                    if(ok)ok=GetMonitorBrightness(physical.hPhysicalMonitor,&min,&current,&max)!=FALSE
                        && max>min && current>=min && current<=max;
                    if(ok)percent=static_cast<DWORD>((static_cast<long long>(current)-min)*100/(max-min));
                }
                DestroyPhysicalMonitor(physical.hPhysicalMonitor);
                PostMessageW(hwnd,brightness_result,ok?1:0,percent);
            });
        }catch(...){busy_=false;return false;}
        return true;
    }
    void Complete(){if(worker_.joinable())worker_.join();busy_=false;}
    void Stop(){Complete();}
};
}
