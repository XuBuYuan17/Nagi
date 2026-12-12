#pragma once
#include <windows.h>
#include <string_view>
#include <iterator>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <chrono>
#include <cwctype>
#include <winrt/base.h>

namespace nagi {
class LocalLyrics {
    struct Line { long long time; std::wstring text; };
    std::filesystem::path path_;
    std::filesystem::file_time_type stamp_{};
    bool loaded_ = false;
    std::vector<Line> lines_;
    static std::wstring Safe(std::wstring name) {
        for (auto& c : name)
            if (c < 32 || std::wstring_view(L"<>:\"/\\|?*").find(c)!=std::wstring_view::npos) c=L'_';
        while (!name.empty() && (name.back()==L'.' || name.back()==L' ')) name.pop_back();
        if (name.size()>100) name.resize(100);
        return name;
    }
    static long long Timestamp(std::wstring_view tag) {
        auto colon=tag.find(L':');
        if (colon==tag.npos || colon==0) return -1;
        auto dot=tag.find(L'.',colon+1);
        auto mins=tag.substr(0,colon);
        auto secs=tag.substr(colon+1,dot==tag.npos?tag.npos:dot-colon-1);
        auto number=[](std::wstring_view s)->int {
            if(s.empty() || s.size()>4) return -1;
            int n=0; for(auto c:s) { if(c<L'0'||c>L'9') return -1; n=n*10+c-L'0'; } return n;
        };
        int m=number(mins), s=number(secs);
        if(m<0 || s<0 || s>=60) return -1;
        int fraction=0;
        if(dot!=tag.npos) {
            auto frac=tag.substr(dot+1);
            if(frac.empty() || frac.size()>3) return -1;
            fraction=number(frac);
            if(fraction<0) return -1;
            for(size_t i=frac.size();i<3;++i) fraction*=10;
        }
        return (m*60LL+s)*1000+fraction;
    }
public:
    static std::filesystem::path Directory() {
        wchar_t buf[32768]{};
        const DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",buf,32768);
        return n && n<32768 ? std::filesystem::path(buf)/L"Nagi"/L"lyrics" : std::filesystem::path{};
    }
    bool HasLines() const { return !lines_.empty(); }
    std::wstring At(const std::wstring& title,const std::wstring& artist,long long ms) {
        const auto dir=Directory();
        if(dir.empty() || title.empty()) return {};
        auto name=Safe(artist)+L" - "+Safe(title)+L".lrc";
        if(artist.empty()) name=Safe(title)+L".lrc";
        auto path=dir/name;
        std::error_code ec;
        const auto stamp=std::filesystem::last_write_time(path,ec);
        if(ec) { loaded_=false; lines_.clear(); return {}; }
        if(!loaded_ || path!=path_ || stamp!=stamp_) {
            loaded_=true; path_=path; stamp_=stamp; lines_.clear();
            try {
                const auto size=std::filesystem::file_size(path,ec);
                if(ec || size>1024*1024) return {};
                std::ifstream f(path,std::ios::binary);
                std::string raw(static_cast<size_t>(size),'\0');
                if(!f.read(raw.data(),static_cast<std::streamsize>(size))) return {};
                if(raw.starts_with("\xef\xbb\xbf")) raw.erase(0,3);
                std::wstring text=winrt::to_hstring(raw).c_str();
                long long offset=0;
                for(size_t start=0;start<text.size();) {
                    auto end=text.find(L'\n',start);
                    if(end==text.npos) end=text.size();
                    auto row=std::wstring_view(text).substr(start,end-start);
                    if(!row.empty() && row.back()==L'\r') row.remove_suffix(1);
                    start=end+1;
                    if(row.starts_with(L"[offset:") && row.ends_with(L"]")) {
                        try { offset=std::clamp(std::stoll(std::wstring(row.substr(8,row.size()-9))),-600000LL,600000LL); } catch(...) {}
                        continue;
                    }
                    std::vector<long long> times;
                    size_t pos=0;
                    while(pos<row.size() && row[pos]==L'[') {
                        auto close=row.find(L']',pos+1);
                        if(close==row.npos) break;
                        auto t=Timestamp(row.substr(pos+1,close-pos-1));
                        if(t<0) break;
                        times.push_back(t); pos=close+1;
                    }
                    for(auto time:times) lines_.push_back({time,std::wstring(row.substr(pos,240))});
                    if(lines_.size()>10000) { lines_.clear(); return {}; }
                }
                for(auto& line:lines_) line.time+=offset;
                std::stable_sort(lines_.begin(),lines_.end(),[](const Line& a,const Line& b){return a.time<b.time;});
            } catch(...) { lines_.clear(); }
        }
        auto it=std::upper_bound(lines_.begin(),lines_.end(),ms,[](long long t,const Line& line){return t<line.time;});
        return it==lines_.begin()?std::wstring{}:std::prev(it)->text;
    }
};
}
