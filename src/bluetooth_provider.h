#pragma once
#include <windows.h>
#include "i18n.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <memory>
#include <mutex>
#include <map>
#include <string>
#include <vector>
#include <optional>

namespace nagi {
inline constexpr UINT bluetooth_changed=WM_APP+26;
class BluetoothProvider {
    using Watcher=winrt::Windows::Devices::Enumeration::DeviceWatcher;
    struct Device {std::wstring name;std::optional<bool> connected;std::optional<unsigned> battery;};
    struct Shared {
        std::mutex mutex; HWND hwnd=nullptr;
        bool active=true,ready=false,failed=false;
        std::map<std::wstring,Device> devices;
        std::wstring pending;
        void Changed(Device& d,std::optional<bool> value){
            if(!value)return;
            if(ready && d.connected && *d.connected!=*value) {
                pending=(d.name.empty()?std::wstring(nagi::i18n::T(L"蓝牙设备")):d.name)+(*value?nagi::i18n::T(L" · 已连接"):nagi::i18n::T(L" · 已断开"));
                PostMessageW(hwnd,bluetooth_changed,0,0);
            }
            d.connected=value;
        }
    };
    std::shared_ptr<Shared> shared_;
    Watcher watcher_{nullptr};
    Watcher::Added_revoker added_;
    Watcher::Updated_revoker updated_;
    Watcher::Removed_revoker removed_;
    Watcher::EnumerationCompleted_revoker completed_;
    Watcher::Stopped_revoker stopped_;
    static void ReadBattery(Device& device,const winrt::Windows::Foundation::Collections::IMapView<winrt::hstring,winrt::Windows::Foundation::IInspectable>& p){
        try{
            constexpr wchar_t key[]=L"System.Devices.BatteryLife";
            if(!p.HasKey(key))return;
            auto value=p.Lookup(key).try_as<winrt::Windows::Foundation::IPropertyValue>();
            unsigned n=101;
            if(value && value.Type()==winrt::Windows::Foundation::PropertyType::UInt8)n=value.GetUInt8();
            if(value && value.Type()==winrt::Windows::Foundation::PropertyType::UInt32)n=value.GetUInt32();
            device.battery=n<=100?std::optional<unsigned>(n):std::nullopt;
        }catch(...){device.battery.reset();}
    }
    static std::optional<bool> Connection(const winrt::Windows::Foundation::Collections::IMapView<winrt::hstring,winrt::Windows::Foundation::IInspectable>& p){
        constexpr wchar_t key[]=L"System.Devices.Aep.IsConnected";
        try{if(p.HasKey(key))return winrt::unbox_value<bool>(p.Lookup(key));}catch(...){}
        return {};
    }
public:
    bool Active()const {
        if(!shared_)return false;
        std::lock_guard lock(shared_->mutex);return shared_->active&&!shared_->failed;
    }
    bool Start(HWND hwnd){
        Stop();
        try{
            using namespace winrt::Windows::Devices::Enumeration;
            using namespace winrt::Windows::Devices::Bluetooth;
            const auto classic=BluetoothDevice::GetDeviceSelectorFromPairingState(true);
            const auto le=BluetoothLEDevice::GetDeviceSelectorFromPairingState(true);
            const winrt::hstring selector{std::wstring(L"(")+classic.c_str()+L") OR ("+le.c_str()+L")"};
            std::vector<winrt::hstring> props{L"System.Devices.Aep.IsConnected",L"System.Devices.BatteryLife"};
            watcher_=DeviceInformation::CreateWatcher(selector,props,DeviceInformationKind::AssociationEndpoint);
            shared_=std::make_shared<Shared>();shared_->hwnd=hwnd;
            auto s=shared_;
            added_=watcher_.Added(winrt::auto_revoke,[s](auto const&,DeviceInformation const& d){
                try{std::lock_guard lock(s->mutex);if(!s->active)return;
                    auto& item=s->devices[d.Id().c_str()];item.name=d.Name().c_str();ReadBattery(item,d.Properties());s->Changed(item,Connection(d.Properties()));
                }catch(...){}
            });
            updated_=watcher_.Updated(winrt::auto_revoke,[s](auto const&,DeviceInformationUpdate const& d){
                try{std::lock_guard lock(s->mutex);if(!s->active)return;
                    auto it=s->devices.find(d.Id().c_str());if(it!=s->devices.end()){ReadBattery(it->second,d.Properties());s->Changed(it->second,Connection(d.Properties()));}
                }catch(...){}
            });
            removed_=watcher_.Removed(winrt::auto_revoke,[s](auto const&,DeviceInformationUpdate const& d){
                try{std::lock_guard lock(s->mutex);if(!s->active)return;s->devices.erase(d.Id().c_str());}catch(...){}
            });
            completed_=watcher_.EnumerationCompleted(winrt::auto_revoke,[s](auto const&,auto const&){
                std::lock_guard lock(s->mutex);s->ready=true;
            });
            stopped_=watcher_.Stopped(winrt::auto_revoke,[s](auto const&,auto const&){
                std::lock_guard lock(s->mutex);if(s->active){s->failed=true;PostMessageW(s->hwnd,bluetooth_changed,0,0);}
            });
            watcher_.Start();return true;
        }catch(...){Stop();return false;}
    }
    std::wstring Take(){
        if(!shared_)return {};
        std::lock_guard lock(shared_->mutex);std::wstring result;result.swap(shared_->pending);
        if(result.size()>100)result.resize(100);return result;
    }
    std::vector<std::wstring> Connected()const {
        std::vector<std::wstring> result;if(!shared_)return result;
        std::lock_guard lock(shared_->mutex);
        for(const auto& [id,d]:shared_->devices)if(d.connected.value_or(false)&&!d.name.empty()&&result.size()<32)result.push_back(d.name+(d.battery?nagi::i18n::T(L" · 电量 ")+std::to_wstring(*d.battery)+L"%":nagi::i18n::T(L" · 电量未知")));
        return result;
    }
    void Stop(){
        if(shared_){std::lock_guard lock(shared_->mutex);shared_->active=false;}
        added_.revoke();updated_.revoke();removed_.revoke();completed_.revoke();stopped_.revoke();
        if(watcher_){try{watcher_.Stop();}catch(...){}watcher_=nullptr;}
        shared_.reset();
    }
    ~BluetoothProvider(){Stop();}
};
}
