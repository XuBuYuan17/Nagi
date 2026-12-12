#pragma once
#include <windows.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Storage.Streams.h>
#include <atomic>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include <string>
#include "local_lyrics.h"

namespace nagi {
inline constexpr UINT media_changed = WM_APP + 4;
struct MediaState {
    std::wstring app, title, artist, lyric;
    std::vector<std::wstring> next, players;
    std::wstring selectedApp;
    std::shared_ptr<const std::vector<uint8_t>> artwork;
    bool playing = false, toggle = false, previous = false, skip = false;
    long long positionMs = 0, durationMs = 0;
    bool timelineValid = false, seek = false;
    long long startTicks = 0;
    std::chrono::steady_clock::time_point sampled{};
    long long PositionMs() const {
        if (!timelineValid) return 0;
        const auto elapsed = playing ? std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-sampled).count() : 0LL;
        return std::clamp(positionMs+elapsed,0LL,durationMs);
    }
    bool operator==(const MediaState&) const = default;
};
enum class MediaAction { toggle, previous, next, seek };
struct MediaCommand { MediaAction action; long long ms=0; };

class MediaProvider {
    using Manager = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager;
    using Session = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession;
    using Status = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus;
    struct Signal {
        std::mutex mutex;
        std::condition_variable cv;
        bool dirty = true, stop = false;
        std::wstring preferredApp;
        std::vector<MediaCommand> commands;
        void Wake() { { std::lock_guard lock(mutex); dirty = true; } cv.notify_one(); }
    };
    std::shared_ptr<Signal> signal_ = std::make_shared<Signal>();
    std::mutex stateMutex_;
    MediaState state_;
    std::thread worker_;
    static std::filesystem::path BridgePath() {
        wchar_t buffer[32768]{};
        DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA",buffer,32768);
        if (!n || n >= 32768) return {};
        return std::filesystem::path(buffer) / L"Nagi" / L"media_snapshot.json";
    }
    static bool IsZTMusic(const std::wstring& app) { return app==L"com.zheting.music" || app==L"com.zheting.music.dev"; }
    static void ReadBridge(MediaState& s, std::filesystem::path path) {
        if (path.empty() || s.title.empty()) return;
        try {
            if (IsZTMusic(s.app)) {
                if (!std::filesystem::is_regular_file(path.parent_path()/L"enable_ztmusic")) return;
                path=path.parent_path()/(L"media_"+s.app+L".json");
            }
            std::error_code ec;
            auto size = std::filesystem::file_size(path,ec);
            if (ec || size > 65536) return;
            auto stamp = std::filesystem::last_write_time(path,ec);
            if (ec || std::filesystem::file_time_type::clock::now()-stamp > std::chrono::seconds(15)) return;
            std::ifstream file(path,std::ios::binary);
            std::string raw((std::istreambuf_iterator<char>(file)),{});
            if (raw.size()>65536) return;
            using namespace winrt::Windows::Data::Json;
            auto obj = JsonObject::Parse(winrt::to_hstring(raw));
            if (obj.GetNamedNumber(L"version",0) != 1 ||
                obj.GetNamedString(L"app",L"") != winrt::hstring(s.app) ||
                obj.GetNamedString(L"title",L"") != winrt::hstring(s.title) ||
                obj.GetNamedString(L"artist",L"") != winrt::hstring(s.artist)) return;
            auto lyric = obj.GetNamedString(L"lyric",L"");
            s.lyric = std::wstring(lyric.c_str()).substr(0,240);
            if (obj.HasKey(L"next")) {
                auto queue = obj.GetNamedArray(L"next");
                for (uint32_t i=0; i<queue.Size() && i<3; ++i)
                    s.next.push_back(std::wstring(queue.GetStringAt(i).c_str()).substr(0,160));
            }
        } catch (...) { s.lyric.clear(); s.next.clear(); }
    }
    void Publish(HWND hwnd, MediaState s) {
        { std::lock_guard lock(stateMutex_); if (s == state_) return; state_ = std::move(s); }
        PostMessageW(hwnd,media_changed,0,0);
    }
    void Run(HWND hwnd) {
        try { winrt::init_apartment(winrt::apartment_type::multi_threaded); } catch (...) { return; }
        const auto signal = signal_;
        const auto wake = [weak=std::weak_ptr<Signal>(signal)](auto&&,auto&&) {
            if (auto p=weak.lock()) p->Wake();
        };
        const auto path = BridgePath();
        LocalLyrics local;
        try {
            auto manager = Manager::RequestAsync().get();
            auto managerRevoker = manager.CurrentSessionChanged(winrt::auto_revoke,wake);
            auto sessionsRevoker = manager.SessionsChanged(winrt::auto_revoke,wake);
            Session bound{nullptr};
            Session::MediaPropertiesChanged_revoker propsRevoker;
            Session::PlaybackInfoChanged_revoker playbackRevoker;
            Session::TimelinePropertiesChanged_revoker timelineRevoker;
            MediaState base;
            std::wstring artworkKey;
            std::shared_ptr<const std::vector<uint8_t>> cachedArt;
            bool artworkAttempted=false;
            while (true) {
                bool dirty;
                std::wstring preferred;
                std::vector<MediaCommand> commands;
                {
                    std::unique_lock lock(signal->mutex);
                    if (base.title.empty()) signal->cv.wait(lock,[&]{return signal->dirty || signal->stop || !signal->commands.empty();});
                    else signal->cv.wait_for(lock,std::chrono::milliseconds(base.playing ? (local.HasLines() ? 250 : 750) : 2000),[&]{return signal->dirty || signal->stop || !signal->commands.empty();});
                    if (signal->stop) break;
                    dirty=signal->dirty; signal->dirty=false; commands.swap(signal->commands); preferred=signal->preferredApp;
                }
                try {
                    if (dirty || !commands.empty()) {
                        auto current=manager.GetCurrentSession();
                        Session ztmusic{nullptr};
                        std::error_code markerError;
                        const bool preferZT=preferred.empty() && !path.empty() && std::filesystem::is_regular_file(path.parent_path()/L"enable_ztmusic",markerError);
                        std::vector<std::wstring> players;
                        for (auto session:manager.GetSessions()) {
                            std::wstring id=session.SourceAppUserModelId().c_str();
                            if (std::find(players.begin(),players.end(),id)==players.end()) players.push_back(id);
                            if (!preferred.empty() && id==preferred) current=session;
                            if (preferZT && IsZTMusic(id)) {
                                if (!ztmusic || session==current) ztmusic=session;
                            }
                        }
                        if (ztmusic) current=ztmusic;
                        if (current != bound) {
                            propsRevoker.revoke(); playbackRevoker.revoke(); timelineRevoker.revoke();
                            bound=current; commands.clear();
                            if (bound) {
                                propsRevoker=bound.MediaPropertiesChanged(winrt::auto_revoke,wake);
                                playbackRevoker=bound.PlaybackInfoChanged(winrt::auto_revoke,wake);
                                timelineRevoker=bound.TimelinePropertiesChanged(winrt::auto_revoke,wake);
                            }
                        }
                        if (bound) {
                            for (auto command : commands) {
                                const auto action=command.action;
                                auto info=bound.GetPlaybackInfo();
                                if (!info || !info.Controls()) continue;
                                const auto controls=info.Controls();
                                if (action==MediaAction::toggle) {
                                    if (controls.IsPlayPauseToggleEnabled()) bound.TryTogglePlayPauseAsync().get();
                                    else if (info.PlaybackStatus()==Status::Playing && controls.IsPauseEnabled()) bound.TryPauseAsync().get();
                                    else if (info.PlaybackStatus()!=Status::Playing && controls.IsPlayEnabled()) bound.TryPlayAsync().get();
                                }
                                if (action==MediaAction::previous && controls.IsPreviousEnabled()) bound.TrySkipPreviousAsync().get();
                                if (action==MediaAction::next && controls.IsNextEnabled()) bound.TrySkipNextAsync().get();
                                if (action==MediaAction::seek && controls.IsPlaybackPositionEnabled() && base.timelineValid) {
                                    // Recheck track metadata before applying a queued seek.
                                    const auto currentProps=bound.TryGetMediaPropertiesAsync().get();
                                    if(currentProps && currentProps.Title()==winrt::hstring(base.title) && currentProps.Artist()==winrt::hstring(base.artist))
                                        bound.TryChangePlaybackPositionAsync(base.startTicks+std::clamp(command.ms,0LL,base.durationMs)*10000).get();
                                }
                            }
                            auto props=bound.TryGetMediaPropertiesAsync().get();
                            auto info=bound.GetPlaybackInfo();
                            base={};
                            base.app=bound.SourceAppUserModelId().c_str();
                            base.title=props.Title().c_str(); base.artist=props.Artist().c_str();
                            auto key=base.app+L"\n"+base.title+L"\n"+base.artist+L"\n"+std::wstring(props.AlbumTitle().c_str());
                            if (key!=artworkKey) { artworkKey=key; cachedArt.reset();artworkAttempted=false; }
                            if (!artworkAttempted) {
                                artworkAttempted=true;
                                try {
                                    auto thumbnail=props.Thumbnail();
                                    if (thumbnail) {
                                        auto stream=thumbnail.OpenReadAsync().get();
                                        const auto bytes=stream.Size();
                                        if (bytes>0 && bytes<=4*1024*1024) {
                                            auto reader=winrt::Windows::Storage::Streams::DataReader(stream.GetInputStreamAt(0));
                                            if (reader.LoadAsync(static_cast<uint32_t>(bytes)).get()==bytes) {
                                                auto data=std::make_shared<std::vector<uint8_t>>(static_cast<size_t>(bytes));
                                                reader.ReadBytes(*data); cachedArt=data;
                                            }
                                        }
                                    }
                                } catch (...) {}
                            }
                            base.artwork=cachedArt;
                            if (info) {
                                base.playing=info.PlaybackStatus()==Status::Playing;
                                auto c=info.Controls();
                                if (c) { base.toggle=c.IsPlayPauseToggleEnabled() || (base.playing ? c.IsPauseEnabled() : c.IsPlayEnabled());
                                    base.previous=c.IsPreviousEnabled(); base.skip=c.IsNextEnabled(); base.seek=c.IsPlaybackPositionEnabled(); }
                            }
                            auto timeline=bound.GetTimelineProperties();
                            if (timeline) {
                                const auto start=timeline.StartTime();
                                base.startTicks=start.count();
                                const auto end=timeline.EndTime();
                                const auto position=timeline.Position();
                                base.durationMs=std::chrono::duration_cast<std::chrono::milliseconds>(end-start).count();
                                if (base.durationMs>0) {
                                    base.positionMs=std::clamp(static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(position-start).count()),0LL,base.durationMs);
                                    // Extrapolate only where the player supplies a valid timeline.
                                    if (base.playing) {
                                        const auto updated=timeline.LastUpdatedTime();
                                        const auto age=std::chrono::duration_cast<std::chrono::milliseconds>(winrt::clock::now()-updated).count();
                                        if (age>=0 && age<base.durationMs)
                                            base.positionMs=std::min(base.durationMs,base.positionMs+age);
                                    }
                                    base.sampled=std::chrono::steady_clock::now();
                                    base.timelineValid=true;
                                }
                            }
                        } else { base={}; cachedArt.reset(); artworkKey.clear();artworkAttempted=false; }
                        base.players=std::move(players); base.selectedApp=preferred;
                    }
                    auto display=base; ReadBridge(display,path);
                    if (display.lyric.empty() && display.timelineValid && display.playing)
                        display.lyric=local.At(display.title,display.artist,display.PositionMs());
                    Publish(hwnd,std::move(display));
                } catch (...) { base={}; Publish(hwnd,{}); }
            }
        } catch (...) { Publish(hwnd,{}); }
        winrt::uninit_apartment();
    }
public:
    ~MediaProvider() { Stop(); }
    void Start(HWND hwnd) { worker_=std::thread([this,hwnd]{Run(hwnd);}); }
    void Stop() {
        { std::lock_guard lock(signal_->mutex); signal_->stop=true; }
        signal_->cv.notify_one();
        if (worker_.joinable()) worker_.join();
    }
    MediaState Read() { std::lock_guard lock(stateMutex_); return state_; }
    void Refresh() { signal_->Wake(); }
    void Select(std::wstring app) {
        { std::lock_guard lock(signal_->mutex); signal_->preferredApp=std::move(app); signal_->commands.clear(); signal_->dirty=true; }
        signal_->cv.notify_one();
    }
    void Command(MediaAction action,long long ms=0) {
        { std::lock_guard lock(signal_->mutex); if (signal_->commands.size()<8) signal_->commands.push_back({action,ms}); }
        signal_->cv.notify_one();
    }
};
}
