#pragma once
#include <windows.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <wrl/client.h>
#include <atomic>
#include <new>
#include <functiondiscoverykeys_devpkey.h>
#include <propvarutil.h>
#include <string>
#include <vector>

namespace nagi {
inline constexpr UINT audio_changed = WM_APP + 1;
inline constexpr UINT audio_device_changed = WM_APP + 2;
inline constexpr GUID audioContext={0x5842ab91,0x4231,0x48ed,{0x94,0xf0,0x7a,0xa1,0x69,0x5a,0xe1,0x40}};

class AudioEvents final : public IAudioEndpointVolumeCallback, public IMMNotificationClient {
    std::atomic<ULONG> refs_{1};
    HWND hwnd_;
public:
    explicit AudioEvents(HWND hwnd) : hwnd_(hwnd) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (iid == __uuidof(IUnknown) || iid == __uuidof(IAudioEndpointVolumeCallback))
            *out = static_cast<IAudioEndpointVolumeCallback*>(this);
        else if (iid == __uuidof(IMMNotificationClient))
            *out = static_cast<IMMNotificationClient*>(this);
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG count = --refs_;
        if (!count) delete this;
        return count;
    }
    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA data) override {
        if (data && !IsEqualGUID(data->guidEventContext,audioContext)) PostMessageW(hwnd_, audio_changed, 0, 0);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override {
        if (flow == eRender && role == eMultimedia)
            PostMessageW(hwnd_, audio_device_changed, 0, 0);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};

class AudioProvider {
    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> enumerator_;
    Microsoft::WRL::ComPtr<IAudioEndpointVolume> endpoint_;
    Microsoft::WRL::ComPtr<AudioEvents> events_;
    bool device_registered_ = false;
    bool volume_registered_ = false;
    static std::wstring Name(IMMDevice* device) {
        Microsoft::WRL::ComPtr<IPropertyStore> store;
        if(!device || FAILED(device->OpenPropertyStore(STGM_READ,store.GetAddressOf())))return {};
        PROPVARIANT value{};std::wstring result;
        if(SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName,&value)) && value.vt==VT_LPWSTR && value.pwszVal)result=value.pwszVal;
        PropVariantClear(&value);
        return result;
    }
public:
    struct Output { std::wstring name; bool current=false; };
    std::wstring DefaultName() const {
        Microsoft::WRL::ComPtr<IMMDevice> device;
        if(!enumerator_ || FAILED(enumerator_->GetDefaultAudioEndpoint(eRender,eMultimedia,device.GetAddressOf())))return {};
        return Name(device.Get());
    }
    std::vector<Output> Outputs() const {
        std::vector<Output> result;
        if(!enumerator_)return result;
        Microsoft::WRL::ComPtr<IMMDevice> current;
        LPWSTR currentId=nullptr;
        if(SUCCEEDED(enumerator_->GetDefaultAudioEndpoint(eRender,eMultimedia,current.GetAddressOf())))current->GetId(&currentId);
        Microsoft::WRL::ComPtr<IMMDeviceCollection> devices;
        if(SUCCEEDED(enumerator_->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,devices.GetAddressOf()))) {
            UINT n=0;devices->GetCount(&n);
            for(UINT i=0;i<n && i<32;++i){
                Microsoft::WRL::ComPtr<IMMDevice> device;
                if(FAILED(devices->Item(i,device.GetAddressOf())))continue;
                LPWSTR id=nullptr;device->GetId(&id);
                auto name=Name(device.Get());
                if(!name.empty())result.push_back({std::move(name),id && currentId && wcscmp(id,currentId)==0});
                CoTaskMemFree(id);
            }
        }
        CoTaskMemFree(currentId);return result;
    }
    AudioProvider() = default;
    AudioProvider(const AudioProvider&) = delete;
    AudioProvider& operator=(const AudioProvider&) = delete;
    ~AudioProvider() { Stop(); }
    void Start(HWND hwnd) {
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                IID_PPV_ARGS(enumerator_.GetAddressOf())))) return;
        events_.Attach(new(std::nothrow) AudioEvents(hwnd));
        if (!events_) return;
        device_registered_ = SUCCEEDED(enumerator_->RegisterEndpointNotificationCallback(events_.Get()));
        Rebind();
    }
    void Rebind() {
        if (volume_registered_) endpoint_->UnregisterControlChangeNotify(events_.Get());
        volume_registered_ = false;
        endpoint_.Reset();
        if (!enumerator_ || !events_) return;
        Microsoft::WRL::ComPtr<IMMDevice> device;
        if (FAILED(enumerator_->GetDefaultAudioEndpoint(eRender, eMultimedia, device.GetAddressOf()))) return;
        if (FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                reinterpret_cast<void**>(endpoint_.GetAddressOf())))) return;
        volume_registered_ = SUCCEEDED(endpoint_->RegisterControlChangeNotify(events_.Get()));
    }
    bool Read(float& level, bool& muted) const {
        BOOL m = FALSE;
        if (!endpoint_ || FAILED(endpoint_->GetMasterVolumeLevelScalar(&level)) ||
            FAILED(endpoint_->GetMute(&m))) return false;
        muted = m != FALSE;
        return true;
    }
    bool Step(bool up) {
        return endpoint_ && SUCCEEDED(up?endpoint_->VolumeStepUp(&audioContext):endpoint_->VolumeStepDown(&audioContext));
    }
    bool ToggleMute() {
        BOOL mute=FALSE;
        return endpoint_ && SUCCEEDED(endpoint_->GetMute(&mute)) && SUCCEEDED(endpoint_->SetMute(!mute,&audioContext));
    }
    bool Set(float level) {
        return endpoint_ && SUCCEEDED(endpoint_->SetMasterVolumeLevelScalar(level,&audioContext));
    }
    void Stop() {
        if (volume_registered_) endpoint_->UnregisterControlChangeNotify(events_.Get());
        if (device_registered_) enumerator_->UnregisterEndpointNotificationCallback(events_.Get());
        volume_registered_ = device_registered_ = false;
        endpoint_.Reset(); enumerator_.Reset(); events_.Reset();
    }
};
}
