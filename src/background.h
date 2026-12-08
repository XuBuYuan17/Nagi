#pragma once
#include <windows.h>
#include <string>

namespace nagi::background {
inline constexpr wchar_t runKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline constexpr wchar_t runName[]=L"Nagi";
inline std::wstring StartupCommand() {
    wchar_t path[32768]{};
    const DWORD n=GetModuleFileNameW(nullptr,path,32768);
    if (!n || n>=32768) return {};
    return L"\"" + std::wstring(path,n) + L"\"";
}
inline std::wstring RegisteredCommand() {
    wchar_t value[32768]{};
    DWORD bytes=sizeof(value);
    if(RegGetValueW(HKEY_CURRENT_USER,runKey,runName,RRF_RT_REG_SZ,nullptr,value,&bytes)!=ERROR_SUCCESS) return {};
    return value;
}
inline bool StartupEnabled() {
    const auto command=StartupCommand();
    return !command.empty() && _wcsicmp(command.c_str(),RegisteredCommand().c_str())==0;
}
inline bool SetStartup(bool enabled) {
    const auto command=StartupCommand();
    if(command.empty())return false;
    HKEY key=nullptr;
    if(!enabled) {
        if(!StartupEnabled())return true;
        if(RegOpenKeyExW(HKEY_CURRENT_USER,runKey,0,KEY_SET_VALUE,&key)!=ERROR_SUCCESS)return false;
        const auto result=RegDeleteValueW(key,runName);RegCloseKey(key);
        return result==ERROR_SUCCESS||result==ERROR_FILE_NOT_FOUND;
    }
    if(RegCreateKeyExW(HKEY_CURRENT_USER,runKey,0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)return false;
    const auto result=RegSetValueExW(key,runName,0,REG_SZ,reinterpret_cast<const BYTE*>(command.c_str()),
        static_cast<DWORD>((command.size()+1)*sizeof(wchar_t)));
    RegCloseKey(key);return result==ERROR_SUCCESS;
}
}
