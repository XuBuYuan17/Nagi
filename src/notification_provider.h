#pragma once
#include <windows.h>
#include <appmodel.h>
#include <string>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.UI.Notifications.h>
#include <winrt/Windows.UI.Notifications.Management.h>

namespace nagi {
inline constexpr UINT notification_access=WM_APP+22, notification_added=WM_APP+23;
class NotificationProvider {
    using Listener=winrt::Windows::UI::Notifications::Management::UserNotificationListener;
    using Access=winrt::Windows::UI::Notifications::Management::UserNotificationListenerAccessStatus;
    using Request=winrt::Windows::Foundation::IAsyncOperation<Access>;
    Listener listener_{nullptr};
    Request request_{nullptr};
    Listener::NotificationChanged_revoker changed_;
    unsigned generation_=0;
    bool active_=false;
public:
    enum class Result { unavailable, denied, pending, active, failed };
    struct Item { std::wstring app,title,body,appId; };
    static bool HasIdentity() {
        UINT32 length=0;
        return GetCurrentPackageFullName(&length,nullptr)==ERROR_INSUFFICIENT_BUFFER;
    }
    bool Active()const{return active_;}
    bool Pending()const{return request_!=nullptr;}
    void Stop() {
        ++generation_;active_=false;
        changed_.revoke();
        if(request_) {
            try{request_.Cancel();}catch(...){}
            request_=nullptr;
        }
        listener_=nullptr;
    }
    Result Subscribe(HWND hwnd) {
        try {
            if(!listener_ || listener_.GetAccessStatus()!=Access::Allowed){Stop();return Result::denied;}
            const auto generation=generation_;
            changed_=listener_.NotificationChanged(winrt::auto_revoke,[hwnd,generation](auto const&,auto const& args){
                try {
                    if(args.ChangeKind()==winrt::Windows::UI::Notifications::UserNotificationChangedKind::Added)
                        PostMessageW(hwnd,notification_added,args.UserNotificationId(),generation);
                }catch(...){}
            });
            active_=true;return Result::active;
        }catch(...){Stop();return Result::failed;}
    }
    // Called only from the main UI thread; request consent solely after an explicit user action.
    Result Start(HWND hwnd,bool requestConsent) {
        Stop();
        if(!HasIdentity())return Result::unavailable;
        try{
            listener_=Listener::Current();
            if(!listener_)return Result::unavailable;
            if(listener_.GetAccessStatus()==Access::Allowed)return Subscribe(hwnd);
            if(!requestConsent){Stop();return Result::denied;}
            request_=listener_.RequestAccessAsync();
            const auto generation=generation_;
            request_.Completed([hwnd,generation](auto const& operation,winrt::Windows::Foundation::AsyncStatus status){
                bool allowed=false;
                try{if(status==winrt::Windows::Foundation::AsyncStatus::Completed)allowed=operation.GetResults()==Access::Allowed;}catch(...){}
                PostMessageW(hwnd,notification_access,allowed?1:0,generation);
            });
            return Result::pending;
        }catch(...){Stop();return Result::failed;}
    }
    Result Finish(HWND hwnd,bool allowed,unsigned generation) {
        if(generation!=generation_ || !request_)return Result::unavailable;
        request_=nullptr;
        if(!allowed){Stop();return Result::denied;}
        return Subscribe(hwnd);
    }
    bool Current(unsigned generation)const{return generation==generation_;}
    bool CheckAccess() {
        if(!active_)return false;
        try{if(listener_.GetAccessStatus()==Access::Allowed)return true;}catch(...){}
        Stop();return false;
    }
    bool Read(unsigned id,unsigned generation,bool includeText,Item& result,const std::wstring& excludedApp={}) {
        if(!Current(generation)||!CheckAccess())return false;
        try{
            auto item=listener_.GetNotification(id);
            if(!item)return false;
            result.app=item.AppInfo().DisplayInfo().DisplayName().c_str();
            if(result.app.empty())result.app=L"Windows";
            result.appId=item.AppInfo().AppUserModelId().c_str();
            if(!excludedApp.empty() && result.appId==excludedApp)return false;
            if(result.app.size()>80)result.app.resize(80);
            if(includeText){
                auto binding=item.Notification().Visual().GetBinding(winrt::Windows::UI::Notifications::KnownNotificationBindings::ToastGeneric());
                if(binding){
                    auto elements=binding.GetTextElements();
                    if(elements.Size()>0)result.title=elements.GetAt(0).Text().c_str();
                    if(elements.Size()>1)result.body=elements.GetAt(1).Text().c_str();
                    if(result.title.size()>120)result.title.resize(120);
                    if(result.body.size()>180)result.body.resize(180);
                }
            }
            return true;
        }catch(...){return false;}
    }
};
}
