#pragma once
#include <windows.h>
#include "i18n.h"
#include "visual_theme.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>
#include <winrt/Windows.Devices.Power.h>
#include <winrt/Windows.Storage.Streams.h>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cwctype>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace nagi {
inline constexpr UINT bluetooth_changed=WM_APP+26;
class BluetoothProvider {
    using Watcher=winrt::Windows::Devices::Enumeration::DeviceWatcher;
    using Props=winrt::Windows::Foundation::Collections::IMapView<winrt::hstring,winrt::Windows::Foundation::IInspectable>;
public:
    struct DeviceInfo {
        std::wstring id;
        std::wstring containerId;
        std::wstring name;
        bool connected=false;
        std::optional<unsigned> battery;
        bool lowAlerted=false;
        visual::Glyph glyph=visual::Glyph::bluetooth;
        bool operator==(const DeviceInfo&) const = default;
    };
    struct Event {
        std::wstring name;
        bool connected=false;
        std::optional<unsigned> battery;
        bool lowBattery=false;
        visual::Glyph glyph=visual::Glyph::bluetooth;
    };
private:
    struct Endpoint {
        std::wstring id;
        std::wstring containerId;
        std::wstring name;
        bool isBle=false;
        std::optional<bool> connected;
        std::optional<unsigned> battery;
        visual::Glyph glyph=visual::Glyph::bluetooth;
    };
    struct Shared {
        std::mutex mutex;
        std::condition_variable cv;
        HWND hwnd=nullptr;
        bool active=true,ready=false,failed=false,stop=false,probeDirty=false;
        std::map<std::wstring,Endpoint> endpoints;
        std::map<std::wstring,DeviceInfo> devices;
        std::map<std::wstring,DeviceInfo> externalDevices;
        std::vector<Event> pendingEvents;

        static std::wstring NormalizeKey(const std::wstring& s){
            std::wstring out;out.reserve(s.size());
            for(wchar_t c:s)if(!std::iswspace(c))out.push_back(static_cast<wchar_t>(std::towlower(c)));
            return out;
        }
        static std::wstring LogicalKey(const std::wstring& containerId,const std::wstring& name){
            if(!containerId.empty())return containerId;
            auto norm=NormalizeKey(name);
            return norm.empty()?L"":(L"name:"+norm);
        }
        static int GlyphRank(visual::Glyph g){
            switch(g){
            case visual::Glyph::headphones:return 4;
            case visual::Glyph::mouse:case visual::Glyph::keyboard:case visual::Glyph::gamepad:return 3;
            case visual::Glyph::bluetooth:return 1;
            default:return 0;
            }
        }
        void PushEvent(Event ev){
            if(pendingEvents.size()<8)pendingEvents.push_back(std::move(ev));
        }
        void RebuildLogical(bool notifyEvents,bool notifyUi){
            std::map<std::wstring,DeviceInfo> next;
            for(const auto& [epId,ep]:endpoints){
                const auto key=LogicalKey(ep.containerId,ep.name);
                if(key.empty())continue;
                auto& dev=next[key];
                if(dev.id.empty()){dev.id=key;dev.containerId=ep.containerId;dev.glyph=ep.glyph;}
                if(dev.name.empty()||(!ep.name.empty()&&ep.name.size()<dev.name.size()))dev.name=ep.name;
                if(GlyphRank(ep.glyph)>GlyphRank(dev.glyph))dev.glyph=ep.glyph;
                if(ep.connected.value_or(false))dev.connected=true;
                if(ep.battery)dev.battery=ep.battery;
            }
            for(const auto& [key,ext]:externalDevices){
                auto it=next.find(key);
                if(it!=next.end()){
                    if(ext.battery)it->second.battery=ext.battery;
                    if(GlyphRank(ext.glyph)>GlyphRank(it->second.glyph))it->second.glyph=ext.glyph;
                }else{
                    next[key]=ext;
                }
            }
            bool post=false;
            for(auto& [key,dev]:next){
                auto prevIt=devices.find(key);
                const bool prevKnown=prevIt!=devices.end();
                const bool prevConnected=prevKnown && prevIt->second.connected;
                if(prevKnown){
                    if(!dev.battery && prevIt->second.battery && dev.connected)dev.battery=prevIt->second.battery;
                    dev.lowAlerted=prevIt->second.lowAlerted;
                    if(!dev.connected)dev.lowAlerted=false;
                }
                if(notifyEvents && ready){
                    const std::wstring label=dev.name.empty()?std::wstring(nagi::i18n::T(L"蓝牙设备")):dev.name;
                    if(prevKnown && prevConnected!=dev.connected){
                        PushEvent(Event{label,dev.connected,dev.battery,false,dev.glyph});
                        if(dev.connected && dev.battery && *dev.battery<=20)dev.lowAlerted=true;
                        post=true;
                        if(dev.connected){probeDirty=true;cv.notify_one();}
                    }else if(!prevKnown && dev.connected){
                        PushEvent(Event{label,true,dev.battery,false,dev.glyph});
                        if(dev.battery && *dev.battery<=20)dev.lowAlerted=true;
                        post=true;
                        probeDirty=true;cv.notify_one();
                    }else if(dev.connected && dev.battery && *dev.battery<=20 && !dev.lowAlerted){
                        dev.lowAlerted=true;
                        PushEvent(Event{label,true,dev.battery,true,dev.glyph});
                        post=true;
                    }
                }
            }
            if(notifyEvents && ready){
                for(const auto& [key,prev]:devices){
                    if(prev.connected && next.find(key)==next.end()){
                        const std::wstring label=prev.name.empty()?std::wstring(nagi::i18n::T(L"蓝牙设备")):prev.name;
                        PushEvent(Event{label,false,std::nullopt,false,prev.glyph});
                        post=true;
                    }
                }
            }
            if(devices!=next)notifyUi=true;
            devices=std::move(next);
            if((post||notifyUi) && hwnd)PostMessageW(hwnd,bluetooth_changed,0,0);
        }
    };
    std::shared_ptr<Shared> shared_;
    Watcher watcher_{nullptr};
    Watcher::Added_revoker added_;
    Watcher::Updated_revoker updated_;
    Watcher::Removed_revoker removed_;
    Watcher::EnumerationCompleted_revoker completed_;
    Watcher::Stopped_revoker stopped_;
    std::thread probeWorker_;

    static std::wstring ToLower(std::wstring s){
        for(auto& c:s)c=static_cast<wchar_t>(std::towlower(c));
        return s;
    }
    static bool ContainsAny(const std::wstring& haystack,std::initializer_list<const wchar_t*> needles){
        for(const auto* n:needles)if(haystack.find(n)!=std::wstring::npos)return true;
        return false;
    }
    static std::wstring FormatGuid(const winrt::guid& g){
        wchar_t buf[48]{};
        swprintf_s(buf,L"{%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x}",
            g.Data1,g.Data2,g.Data3,g.Data4[0],g.Data4[1],g.Data4[2],g.Data4[3],g.Data4[4],g.Data4[5],g.Data4[6],g.Data4[7]);
        return buf;
    }
    static bool IsBaseContainer(const std::wstring& cid){
        return cid.empty() || cid==L"{00000000-0000-0000-ffff-ffffffffffff}" || cid==L"{00000000-0000-0000-0000-000000000000}";
    }
    static std::wstring ReadContainerId(const Props& p){
        try{
            for(const wchar_t* key:{L"System.Devices.Aep.ContainerId",L"System.Devices.ContainerId"}){
                if(!p.HasKey(key))continue;
                auto val=p.Lookup(key).try_as<winrt::Windows::Foundation::IPropertyValue>();
                if(!val)continue;
                if(val.Type()==winrt::Windows::Foundation::PropertyType::Guid){
                    auto cid=FormatGuid(val.GetGuid());
                    if(!IsBaseContainer(cid))return cid;
                }else if(val.Type()==winrt::Windows::Foundation::PropertyType::String){
                    auto cid=ToLower(val.GetString().c_str());
                    if(!IsBaseContainer(cid))return cid;
                }
            }
        }catch(...){}
        return {};
    }
    static constexpr wchar_t btBatteryKey[]=L"{104EA319-6EE2-4701-BD47-8DDBF425BBE5} 2";
    static std::optional<unsigned> ReadBatteryProp(const Props& p){
        try{
            for(const wchar_t* key:{btBatteryKey,L"System.Devices.BatteryLife"}){
                if(!p.HasKey(key))continue;
                auto value=p.Lookup(key).try_as<winrt::Windows::Foundation::IPropertyValue>();
                if(!value)continue;
                unsigned n=101;
                const auto t=value.Type();
                if(t==winrt::Windows::Foundation::PropertyType::UInt8)n=value.GetUInt8();
                else if(t==winrt::Windows::Foundation::PropertyType::UInt32)n=value.GetUInt32();
                else if(t==winrt::Windows::Foundation::PropertyType::Int32){
                    const int v=value.GetInt32();
                    if(v>=0)n=static_cast<unsigned>(v);
                }
                if(n<=100)return n;
            }
        }catch(...){}
        return {};
    }
    static std::optional<bool> ReadConnection(const Props& p){
        constexpr wchar_t key[]=L"System.Devices.Aep.IsConnected";
        try{if(p.HasKey(key))return winrt::unbox_value<bool>(p.Lookup(key));}catch(...){}
        return {};
    }
    static visual::Glyph ClassifyGlyph(const std::wstring& name,const Props* props){
        std::wstring text=ToLower(name);
        if(props){
            try{
                constexpr wchar_t key[]=L"System.Devices.Aep.Category";
                if(props->HasKey(key)){
                    auto val=props->Lookup(key).try_as<winrt::Windows::Foundation::IPropertyValue>();
                    if(val){
                        if(val.Type()==winrt::Windows::Foundation::PropertyType::String){
                            text+=L" ";text+=ToLower(val.GetString().c_str());
                        }else if(val.Type()==winrt::Windows::Foundation::PropertyType::StringArray){
                            winrt::com_array<winrt::hstring> arr;
                            val.GetStringArray(arr);
                            for(const auto& item:arr){text+=L" ";text+=ToLower(item.c_str());}
                        }
                    }
                }
            }catch(...){}
        }
        if(ContainsAny(text,{L"headphone",L"headset",L"earbud",L"airpods",L"buds",L"wh-",L"wf-",L"audio",L"speaker",L"耳机",L"音箱",L"音响"}))
            return visual::Glyph::headphones;
        if(ContainsAny(text,{L"mouse",L"mx master",L"mx anywhere",L"deathadder",L"viper",L"g pro",L"鼠标"}))
            return visual::Glyph::mouse;
        if(ContainsAny(text,{L"keyboard",L"keychron",L"hhkb",L"键盘"}))
            return visual::Glyph::keyboard;
        if(ContainsAny(text,{L"gamepad",L"controller",L"xbox",L"dualshock",L"dualsense",L"手柄"}))
            return visual::Glyph::gamepad;
        return visual::Glyph::bluetooth;
    }
    static bool IsSystemBatteryName(const std::wstring& id,const std::wstring& name){
        const auto lowId=ToLower(id);
        const auto lowName=ToLower(name);
        return ContainsAny(lowId,{L"pnp0c0a",L"acpi"}) || ContainsAny(lowName,{L"acpi",L"control method battery",L"microsoft surface"});
    }
    static std::optional<unsigned> ProbeGattBattery(const std::wstring& id){
        try{
            using namespace winrt::Windows::Devices::Bluetooth;
            using namespace winrt::Windows::Devices::Bluetooth::GenericAttributeProfile;
            using namespace winrt::Windows::Storage::Streams;
            auto dev=BluetoothLEDevice::FromIdAsync(id).get();
            if(!dev)return {};
            auto cleanupDev=[&]{try{dev.Close();}catch(...){}};
            auto svcRes=dev.GetGattServicesForUuidAsync(GattServiceUuids::Battery(),BluetoothCacheMode::Cached).get();
            if(svcRes.Status()!=GattCommunicationStatus::Success || svcRes.Services().Size()==0){cleanupDev();return {};}
            auto svc=svcRes.Services().GetAt(0);
            auto cleanupSvc=[&]{try{svc.Close();}catch(...){}};
            auto chRes=svc.GetCharacteristicsForUuidAsync(GattCharacteristicUuids::BatteryLevel(),BluetoothCacheMode::Cached).get();
            if(chRes.Status()!=GattCommunicationStatus::Success || chRes.Characteristics().Size()==0){cleanupSvc();cleanupDev();return {};}
            auto ch=chRes.Characteristics().GetAt(0);
            auto valRes=ch.ReadValueAsync(BluetoothCacheMode::Cached).get();
            if(valRes.Status()!=GattCommunicationStatus::Success || !valRes.Value() || valRes.Value().Length()==0)
                valRes=ch.ReadValueAsync(BluetoothCacheMode::Uncached).get();
            std::optional<unsigned> pct;
            if(valRes.Status()==GattCommunicationStatus::Success && valRes.Value() && valRes.Value().Length()>0){
                auto reader=DataReader::FromBuffer(valRes.Value());
                const unsigned n=reader.ReadByte();
                if(n<=100)pct=n;
            }
            cleanupSvc();cleanupDev();
            return pct;
        }catch(...){}
        return {};
    }
    static void ProbeOnce(const std::shared_ptr<Shared>& s){
        using namespace winrt::Windows::Devices::Enumeration;
        std::vector<Endpoint> connectedEps;
        std::vector<std::wstring> containers;
        {
            std::lock_guard lock(s->mutex);
            if(!s->active || s->stop)return;
            for(const auto& [id,ep]:s->endpoints){
                if(ep.connected.value_or(false)){
                    connectedEps.push_back(ep);
                    if(!ep.containerId.empty() && std::find(containers.begin(),containers.end(),ep.containerId)==containers.end())
                        containers.push_back(ep.containerId);
                }
            }
        }
        std::map<std::wstring,unsigned> epBatteries;
        std::map<std::wstring,unsigned> containerBatteries;
        auto pnpProps=winrt::single_threaded_vector<winrt::hstring>({btBatteryKey,L"System.Devices.BatteryLife"});
        // 1. PnP Devnode Battery per connected container (captures Bluetooth HFP & HID PnP battery).
        for(const auto& cid:containers){
            {std::lock_guard lock(s->mutex);if(!s->active||s->stop)return;}
            try{
                const winrt::hstring selector{L"System.Devices.ContainerId:=\""+cid+L"\""};
                auto devs=DeviceInformation::FindAllAsync(selector,pnpProps,DeviceInformationKind::Device).get();
                for(auto const& d:devs){
                    if(auto pct=ReadBatteryProp(d.Properties())){
                        containerBatteries[cid]=*pct;break;
                    }
                }
            }catch(...){}
        }
        // 2. BLE GATT Battery Service (0x180F / 0x2A19) when PnP/AEP did not already supply battery.
        for(const auto& ep:connectedEps){
            {std::lock_guard lock(s->mutex);if(!s->active||s->stop)return;}
            if(!ep.isBle)continue;
            if(ep.battery || (!ep.containerId.empty() && containerBatteries.contains(ep.containerId)))continue;
            if(auto pct=ProbeGattBattery(ep.id))epBatteries[ep.id]=*pct;
        }
        // 3. Windows.Devices.Power.Battery for HID/2.4GHz wireless peripherals & battery-backed devices.
        std::map<std::wstring,DeviceInfo> nextExternal;
        try{
            using winrt::Windows::Devices::Power::Battery;
            auto battProps=winrt::single_threaded_vector<winrt::hstring>({L"System.Devices.ContainerId"});
            auto battDevs=DeviceInformation::FindAllAsync(Battery::GetDeviceSelector(),battProps).get();
            for(auto const& info:battDevs){
                {std::lock_guard lock(s->mutex);if(!s->active||s->stop)return;}
                const std::wstring id=info.Id().c_str();
                const std::wstring name=info.Name().c_str();
                const std::wstring cid=ReadContainerId(info.Properties());
                if(cid.empty() || IsSystemBatteryName(id,name))continue;
                try{
                    auto batt=Battery::FromIdAsync(info.Id()).get();
                    if(!batt)continue;
                    auto report=batt.GetReport();
                    auto rem=report.RemainingCapacityInMilliwattHours();
                    auto full=report.FullChargeCapacityInMilliwattHours();
                    if(rem && full && full.Value()>0 && rem.Value()>=0){
                        const unsigned pct=std::min(100u,static_cast<unsigned>((static_cast<long long>(rem.Value())*100LL)/full.Value()));
                        containerBatteries[cid]=pct;
                        DeviceInfo ext;
                        ext.id=cid;ext.containerId=cid;
                        ext.name=name.empty()?std::wstring(nagi::i18n::T(L"无线设备")):name;
                        ext.connected=true;ext.battery=pct;
                        ext.glyph=ClassifyGlyph(ext.name,nullptr);
                        if(ext.glyph==visual::Glyph::bluetooth)ext.glyph=visual::Glyph::battery;
                        nextExternal[cid]=std::move(ext);
                    }
                }catch(...){}
            }
        }catch(...){}

        std::lock_guard lock(s->mutex);
        if(!s->active || s->stop)return;
        for(auto& [id,ep]:s->endpoints){
            if(auto it=epBatteries.find(id);it!=epBatteries.end())ep.battery=it->second;
            else if(!ep.containerId.empty()){
                if(auto cit=containerBatteries.find(ep.containerId);cit!=containerBatteries.end())ep.battery=cit->second;
            }
        }
        s->externalDevices=std::move(nextExternal);
        s->RebuildLogical(true,false);
    }
    void RunProbe(std::shared_ptr<Shared> s){
        try{winrt::init_apartment(winrt::apartment_type::multi_threaded);}catch(...){return;}
        while(true){
            {
                std::unique_lock lock(s->mutex);
                s->cv.wait_for(lock,std::chrono::seconds(60),[&]{return s->stop || !s->active || s->probeDirty;});
                if(s->stop || !s->active)break;
                s->probeDirty=false;
            }
            ProbeOnce(s);
        }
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
            std::vector<winrt::hstring> props{
                L"System.Devices.Aep.IsConnected",
                btBatteryKey,
                L"System.Devices.BatteryLife",
                L"System.Devices.Aep.ContainerId",
                L"System.Devices.ContainerId",
                L"System.Devices.Aep.Category"
            };
            watcher_=DeviceInformation::CreateWatcher(selector,props,DeviceInformationKind::AssociationEndpoint);
            shared_=std::make_shared<Shared>();shared_->hwnd=hwnd;
            auto s=shared_;
            added_=watcher_.Added(winrt::auto_revoke,[s](auto const&,DeviceInformation const& d){
                try{
                    std::lock_guard lock(s->mutex);if(!s->active)return;
                    const std::wstring id=d.Id().c_str();
                    auto& ep=s->endpoints[id];
                    ep.id=id;
                    ep.isBle=id.rfind(L"BluetoothLE#",0)==0;
                    ep.name=d.Name().c_str();
                    if(auto cid=ReadContainerId(d.Properties());!cid.empty())ep.containerId=cid;
                    if(auto batt=ReadBatteryProp(d.Properties()))ep.battery=batt;
                    ep.glyph=ClassifyGlyph(ep.name,&d.Properties());
                    ep.connected=ReadConnection(d.Properties());
                    s->RebuildLogical(true,false);
                }catch(...){}
            });
            updated_=watcher_.Updated(winrt::auto_revoke,[s](auto const&,DeviceInformationUpdate const& d){
                try{
                    std::lock_guard lock(s->mutex);if(!s->active)return;
                    auto it=s->endpoints.find(d.Id().c_str());
                    if(it!=s->endpoints.end()){
                        auto& ep=it->second;
                        if(auto cid=ReadContainerId(d.Properties());!cid.empty())ep.containerId=cid;
                        if(auto batt=ReadBatteryProp(d.Properties()))ep.battery=batt;
                        if(ep.glyph==visual::Glyph::bluetooth)ep.glyph=ClassifyGlyph(ep.name,&d.Properties());
                        if(auto conn=ReadConnection(d.Properties()))ep.connected=conn;
                        s->RebuildLogical(true,false);
                    }
                }catch(...){}
            });
            removed_=watcher_.Removed(winrt::auto_revoke,[s](auto const&,DeviceInformationUpdate const& d){
                try{
                    std::lock_guard lock(s->mutex);if(!s->active)return;
                    s->endpoints.erase(d.Id().c_str());
                    s->RebuildLogical(true,false);
                }catch(...){}
            });
            completed_=watcher_.EnumerationCompleted(winrt::auto_revoke,[s](auto const&,auto const&){
                std::lock_guard lock(s->mutex);
                s->ready=true;
                s->probeDirty=true;
                s->RebuildLogical(false,true);
                s->cv.notify_one();
            });
            stopped_=watcher_.Stopped(winrt::auto_revoke,[s](auto const&,auto const&){
                std::lock_guard lock(s->mutex);if(s->active){s->failed=true;PostMessageW(s->hwnd,bluetooth_changed,0,0);}
            });
            probeWorker_=std::thread([this,s]{RunProbe(s);});
            watcher_.Start();return true;
        }catch(...){Stop();return false;}
    }
    void Refresh(){
        if(!shared_)return;
        std::lock_guard lock(shared_->mutex);
        shared_->probeDirty=true;
        shared_->cv.notify_one();
    }
    std::optional<Event> TakeEvent(){
        if(!shared_)return {};
        std::lock_guard lock(shared_->mutex);
        if(shared_->pendingEvents.empty())return {};
        Event out=std::move(shared_->pendingEvents.front());
        shared_->pendingEvents.erase(shared_->pendingEvents.begin());
        return out;
    }
    std::wstring Take(){
        auto ev=TakeEvent();
        if(!ev)return {};
        std::wstring result=ev->name+(ev->connected?nagi::i18n::T(L" · 已连接"):nagi::i18n::T(L" · 已断开"));
        if(ev->battery)result+=nagi::i18n::T(L" · 电量 ")+std::to_wstring(*ev->battery)+L"%";
        if(result.size()>100)result.resize(100);
        return result;
    }
    std::vector<DeviceInfo> ConnectedDevices()const {
        std::vector<DeviceInfo> result;if(!shared_)return result;
        std::lock_guard lock(shared_->mutex);
        for(const auto& [id,d]:shared_->devices){
            if(d.connected && !d.name.empty() && result.size()<32)result.push_back(d);
        }
        return result;
    }
    std::vector<std::wstring> Connected()const {
        std::vector<std::wstring> result;
        for(const auto& d:ConnectedDevices()){
            result.push_back(d.name+(d.battery?nagi::i18n::T(L" · 电量 ")+std::to_wstring(*d.battery)+L"%":nagi::i18n::T(L" · 电量未知")));
        }
        return result;
    }
    void Stop(){
        if(shared_){
            {std::lock_guard lock(shared_->mutex);shared_->active=false;shared_->stop=true;}
            shared_->cv.notify_all();
        }
        added_.revoke();updated_.revoke();removed_.revoke();completed_.revoke();stopped_.revoke();
        if(watcher_){try{watcher_.Stop();}catch(...){}watcher_=nullptr;}
        if(probeWorker_.joinable())probeWorker_.join();
        shared_.reset();
    }
    ~BluetoothProvider(){Stop();}
};
}
