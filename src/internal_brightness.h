#pragma once
#include <windows.h>
#include <wbemidl.h>
#include <wrl/client.h>
#include <oleauto.h>
#include <algorithm>
#include <string>

namespace nagi::internal_display {
using Microsoft::WRL::ComPtr;
struct Bstr {
    BSTR value;
    explicit Bstr(const wchar_t* s):value(SysAllocString(s)){}
    ~Bstr(){SysFreeString(value);}
    operator BSTR()const{return value;}
};
struct Var {VARIANT v{};~Var(){VariantClear(&v);}};
inline bool SingleActive(IWbemServices* svc,const wchar_t* query,ComPtr<IWbemClassObject>& object) {
    ComPtr<IEnumWbemClassObject> items;
    if(FAILED(svc->ExecQuery(Bstr(L"WQL"),Bstr(query),WBEM_FLAG_FORWARD_ONLY|WBEM_FLAG_RETURN_IMMEDIATELY,nullptr,items.GetAddressOf())))return false;
    ULONG count=0;
    if(FAILED(items->Next(2000,1,object.GetAddressOf(),&count))||count!=1)return false;
    ComPtr<IWbemClassObject> extra;
    const HRESULT hr=items->Next(2000,1,extra.GetAddressOf(),&count);
    return hr==WBEM_S_FALSE && count==0;
}
inline bool AdjustInitialized(int delta,DWORD& percent) {
    ComPtr<IWbemLocator> locator;ComPtr<IWbemServices> svc;
    if(FAILED(CoCreateInstance(CLSID_WbemLocator,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(locator.GetAddressOf()))))return false;
    if(FAILED(locator->ConnectServer(Bstr(L"ROOT\\WMI"),nullptr,nullptr,nullptr,WBEM_FLAG_CONNECT_USE_MAX_WAIT,nullptr,nullptr,svc.GetAddressOf())))return false;
    if(FAILED(CoSetProxyBlanket(svc.Get(),RPC_C_AUTHN_WINNT,RPC_C_AUTHZ_NONE,nullptr,RPC_C_AUTHN_LEVEL_CALL,RPC_C_IMP_LEVEL_IMPERSONATE,nullptr,EOAC_NONE)))return false;
    ComPtr<IWbemClassObject> brightness,methods;
    if(!SingleActive(svc.Get(),L"SELECT * FROM WmiMonitorBrightness WHERE Active = TRUE",brightness)
       ||!SingleActive(svc.Get(),L"SELECT * FROM WmiMonitorBrightnessMethods WHERE Active = TRUE",methods))return false;
    Var current,id1,id2,path;
    if(FAILED(brightness->Get(L"CurrentBrightness",0,&current.v,nullptr,nullptr))||current.v.vt!=VT_UI1||current.v.bVal>100)return false;
    if(FAILED(brightness->Get(L"InstanceName",0,&id1.v,nullptr,nullptr))||FAILED(methods->Get(L"InstanceName",0,&id2.v,nullptr,nullptr))
        ||id1.v.vt!=VT_BSTR||id2.v.vt!=VT_BSTR||!id1.v.bstrVal||!id2.v.bstrVal||wcscmp(id1.v.bstrVal,id2.v.bstrVal)!=0)return false;
    if(FAILED(methods->Get(L"__PATH",0,&path.v,nullptr,nullptr))||path.v.vt!=VT_BSTR||!path.v.bstrVal)return false;
    ComPtr<IWbemClassObject> cls,signature,args,result;
    if(FAILED(svc->GetObject(Bstr(L"WmiMonitorBrightnessMethods"),0,nullptr,cls.GetAddressOf(),nullptr))
       ||FAILED(cls->GetMethod(L"WmiSetBrightness",0,signature.GetAddressOf(),nullptr))
       ||!signature||FAILED(signature->SpawnInstance(0,args.GetAddressOf())))return false;
    VARIANT timeout{};timeout.vt=VT_UI4;timeout.ulVal=0;
    VARIANT level{};level.vt=VT_UI1;level.bVal=static_cast<BYTE>(std::clamp(static_cast<int>(current.v.bVal)+(delta>0?10:-10),0,100));
    if(FAILED(args->Put(L"Timeout",0,&timeout,0))||FAILED(args->Put(L"Brightness",0,&level,0)))return false;
    if(FAILED(svc->ExecMethod(path.v.bstrVal,Bstr(L"WmiSetBrightness"),0,nullptr,args.Get(),result.GetAddressOf(),nullptr))||!result)return false;
    Var status;
    if(FAILED(result->Get(L"ReturnValue",0,&status.v,nullptr,nullptr))||
       !((status.v.vt==VT_UI4&&status.v.ulVal==0)||(status.v.vt==VT_I4&&status.v.lVal==0)))return false;
    brightness.Reset();
    if(!SingleActive(svc.Get(),L"SELECT * FROM WmiMonitorBrightness WHERE Active = TRUE",brightness))return false;
    Var actual,actualId;
    if(FAILED(brightness->Get(L"CurrentBrightness",0,&actual.v,nullptr,nullptr))||actual.v.vt!=VT_UI1||actual.v.bVal>100
       ||FAILED(brightness->Get(L"InstanceName",0,&actualId.v,nullptr,nullptr))||actualId.v.vt!=VT_BSTR||!actualId.v.bstrVal||wcscmp(actualId.v.bstrVal,id1.v.bstrVal)!=0)return false;
    percent=actual.v.bVal;return true;
}
inline bool Adjust(int delta,DWORD& percent){
    if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return false;
    const bool ok=AdjustInitialized(delta,percent);
    CoUninitialize();return ok;
}
}
