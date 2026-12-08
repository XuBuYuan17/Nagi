#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <cwchar>
#include "audio_provider.h"

using Microsoft::WRL::ComPtr;
static ComPtr<ID2D1Factory> factory;
static ComPtr<IDWriteFactory> writeFactory;
static ComPtr<IDWriteTextFormat> textFormat;
static ComPtr<ID2D1HwndRenderTarget> target;
static ComPtr<ID2D1SolidColorBrush> brush;
static nagi::AudioProvider audio;
static float volume = 0;
static bool muted = false, hasAudio = false, trayReady = false, hotkeys = false;
static UINT taskbarCreated;
constexpr UINT trayMessage = WM_APP + 3;
constexpr UINT_PTR hideTimer = 1;
constexpr int showId = 1, muteId = 2, replaceId = 3, exitId = 4;
constexpr int upKey = 101, downKey = 102, muteKey = 103;

static bool LightTheme() {
    DWORD value = 0, size = sizeof(value);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size);
    return value != 0;
}
static D2D1_COLOR_F SystemColor(int index) {
    const COLORREF c = GetSysColor(index);
    return D2D1::ColorF(GetRValue(c)/255.f, GetGValue(c)/255.f, GetBValue(c)/255.f);
}
static void Position(HWND hwnd) {
    POINT cursor{};
    GetCursorPos(&cursor);
    HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(MONITORINFO)};
    if (!GetMonitorInfoW(monitor, &info)) return;
    const UINT dpi = GetDpiForWindow(hwnd);
    const auto& work = info.rcWork;
    const int width = std::min(MulDiv(260, dpi, 96), static_cast<int>(work.right - work.left));
    const int height = std::min(MulDiv(48, dpi, 96), static_cast<int>(work.bottom - work.top));
    const int margin = MulDiv(10, dpi, 96);
    SetWindowPos(hwnd, HWND_TOPMOST, work.left + (work.right - work.left - width) / 2,
        work.top + std::min(margin, static_cast<int>(work.bottom - work.top - height)), width, height, SWP_NOACTIVATE);
    RECT rc{}; GetClientRect(hwnd, &rc);
    const int diameter = MulDiv(16, GetDpiForWindow(hwnd), 96);
    HRGN region = CreateRoundRectRgn(0, 0, rc.right + 1, rc.bottom + 1, diameter, diameter);
    if (region && !SetWindowRgn(hwnd, region, TRUE)) DeleteObject(region);
}
static bool InitGraphics() {
    return SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()))
        && SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(writeFactory.GetAddressOf())))
        && SUCCEEDED(writeFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13.f, L"en-us", textFormat.GetAddressOf()));
}
static void Paint(HWND hwnd) {
    PAINTSTRUCT ps{}; BeginPaint(hwnd, &ps);
    RECT rc{}; GetClientRect(hwnd, &rc);
    const float dpi = static_cast<float>(GetDpiForWindow(hwnd));
    if (!target && rc.right > 0 && rc.bottom > 0) {
        auto props = D2D1::RenderTargetProperties();
        props.dpiX = props.dpiY = dpi;
        if (SUCCEEDED(factory->CreateHwndRenderTarget(props,
            D2D1::HwndRenderTargetProperties(hwnd, D2D1::SizeU(rc.right, rc.bottom)), target.GetAddressOf()))) {
            if (FAILED(target->CreateSolidColorBrush(D2D1::ColorF(0xffffff), brush.GetAddressOf())))
                target.Reset();
        }
    }
    if (target && brush) {
        const bool light = LightTheme();
        HIGHCONTRASTW hc{sizeof(HIGHCONTRASTW)};
        const bool contrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0)
            && (hc.dwFlags & HCF_HIGHCONTRASTON);
        const auto bg = contrast ? SystemColor(COLOR_WINDOW) : D2D1::ColorF(light ? 0xf4f4f4 : 0x292929);
        const auto fg = contrast ? SystemColor(COLOR_WINDOWTEXT) : D2D1::ColorF(light ? 0x202020 : 0xf3f3f3);
        const auto accent = contrast ? SystemColor(COLOR_HIGHLIGHT) : D2D1::ColorF(light ? 0x0067c0 : 0x99c8ff);
        const auto track = contrast ? SystemColor(COLOR_GRAYTEXT) : D2D1::ColorF(light ? 0xc3c3c3 : 0x565656);
        const auto s = target->GetSize();
        target->BeginDraw(); target->Clear(bg);
        brush->SetColor(fg);
        textFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        textFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        if (hasAudio && s.width >= 130) {
            wchar_t label[24]{};
            swprintf_s(label, muted ? L"Muted" : L"%d%%", static_cast<int>(volume * 100 + .5f));
            target->DrawText(L"Volume", 6, textFormat.Get(), D2D1::RectF(8, 0, 68, s.height), brush.Get());
            target->DrawText(label, static_cast<UINT32>(wcslen(label)), textFormat.Get(),
                D2D1::RectF(s.width-58, 0, s.width-6, s.height), brush.Get());
            const float left = 76, right = s.width - 66, y = s.height / 2;
            brush->SetColor(track);
            target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(left,y-2,right,y+2),2,2),brush.Get());
            const float amount = muted ? 0.f : volume;
            brush->SetColor(accent);
            if (amount > 0) target->FillRoundedRectangle(D2D1::RoundedRect(
                D2D1::RectF(left,y-2,left+(right-left)*amount,y+2),2,2),brush.Get());
            target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(left+(right-left)*amount,y),4,4),brush.Get());
        } else {
            const wchar_t* label = L"Nagi";
            target->DrawText(label, 4, textFormat.Get(), D2D1::RectF(0,0,s.width,s.height),brush.Get());
        }
        if (FAILED(target->EndDraw())) { brush.Reset(); target.Reset(); }
    }
    EndPaint(hwnd,&ps);
}
static void ShowFlyout(HWND hwnd) {
    hasAudio = audio.Read(volume, muted);
    Position(hwnd);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    InvalidateRect(hwnd, nullptr, FALSE);
    if (trayReady) SetTimer(hwnd, hideTimer, 2200, nullptr);
}
static void Tray(HWND hwnd, bool add) {
    NOTIFYICONDATAW data{sizeof(data)};
    data.hWnd = hwnd; data.uID = 1;
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    data.uCallbackMessage = trayMessage;
    data.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(data.szTip, L"Nagi");
    trayReady = add && Shell_NotifyIconW(NIM_ADD, &data);
    if (!add) Shell_NotifyIconW(NIM_DELETE, &data);
}
static void DisableHotkeys(HWND hwnd) {
    UnregisterHotKey(hwnd, upKey); UnregisterHotKey(hwnd, downKey); UnregisterHotKey(hwnd, muteKey);
    hotkeys = false;
}
static void ToggleHotkeys(HWND hwnd) {
    if (hotkeys) { DisableHotkeys(hwnd); return; }
    if (!audio.Read(volume, muted)) return;
    if (RegisterHotKey(hwnd, upKey, 0, VK_VOLUME_UP) &&
        RegisterHotKey(hwnd, downKey, 0, VK_VOLUME_DOWN) &&
        RegisterHotKey(hwnd, muteKey, 0, VK_VOLUME_MUTE)) hotkeys = true;
    else {
        DisableHotkeys(hwnd);
        MessageBoxW(nullptr, L"Volume keys are unavailable. Windows controls remain enabled.",
            L"Nagi", MB_OK | MB_ICONINFORMATION);
    }
}
static void Menu(HWND hwnd) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, showId, L"Show Nagi");
    AppendMenuW(menu, MF_STRING, muteId, L"Toggle mute");
    AppendMenuW(menu, MF_STRING | (hotkeys ? MF_CHECKED : MF_UNCHECKED), replaceId, L"Experimental volume key takeover");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, exitId, L"Exit");
    POINT p{}; GetCursorPos(&p);
    SetForegroundWindow(hwnd);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
        p.x,p.y,0,hwnd,nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
    switch (command) {
    case showId: ShowFlyout(hwnd); break;
    case muteId: audio.ToggleMute(); ShowFlyout(hwnd); break;
    case replaceId: ToggleHotkeys(hwnd); break;
    case exitId: DestroyWindow(hwnd); break;
    }
}
static void SetFromPointer(HWND hwnd, int x) {
    const float scale = GetDpiForWindow(hwnd)/96.f;
    RECT rc{}; GetClientRect(hwnd,&rc);
    const float left = 76.f, right = rc.right/scale - 66.f;
    if (right > left && hasAudio) audio.Set(std::clamp((x/scale-left)/(right-left),0.f,1.f));
}
static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    if (taskbarCreated && message == taskbarCreated) {
        Tray(hwnd,true);
        if (!trayReady) ShowFlyout(hwnd);
        return 0;
    }
    switch (message) {
    case nagi::audio_changed: ShowFlyout(hwnd); return 0;
    case nagi::audio_device_changed:
        audio.Rebind();
        if (!audio.Read(volume, muted)) DisableHotkeys(hwnd);
        ShowFlyout(hwnd); return 0;
    case WM_HOTKEY:
        if (!hotkeys) return 0;
        if (w == upKey) audio.Step(true);
        else if (w == downKey) audio.Step(false);
        else if (w == muteKey) audio.ToggleMute();
        ShowFlyout(hwnd); return 0;
    case WM_PAINT: Paint(hwnd); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SIZE:
        if (target && FAILED(target->Resize(D2D1::SizeU(LOWORD(l), HIWORD(l))))) {
            brush.Reset(); target.Reset();
        }
        InvalidateRect(hwnd,nullptr,FALSE); return 0;
    case WM_DPICHANGED:
        brush.Reset(); target.Reset(); Position(hwnd);
        InvalidateRect(hwnd,nullptr,FALSE); return 0;
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
        if (IsWindowVisible(hwnd)) Position(hwnd);
        InvalidateRect(hwnd,nullptr,FALSE); return 0;
    case WM_TIMER:
        if (w == hideTimer) { KillTimer(hwnd,hideTimer); if (trayReady) ShowWindow(hwnd,SW_HIDE); }
        return 0;
    case WM_MOUSEWHEEL:
        audio.Step(GET_WHEEL_DELTA_WPARAM(w)>0); ShowFlyout(hwnd); return 0;
    case WM_LBUTTONUP: {
        const int x = GET_X_LPARAM(l);
        const float scale = GetDpiForWindow(hwnd)/96.f;
        RECT rc{}; GetClientRect(hwnd,&rc);
        if (x/scale >= 76 && x/scale <= rc.right/scale-66) SetFromPointer(hwnd,x);
        ShowFlyout(hwnd); return 0;
    }
    case WM_RBUTTONUP: Menu(hwnd); return 0;
    case trayMessage:
        if (l == WM_RBUTTONUP) Menu(hwnd);
        else if (l == WM_LBUTTONUP) ShowFlyout(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd,hideTimer); DisableHotkeys(hwnd); audio.Stop(); Tray(hwnd,false);
        PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd,message,w,l);
}
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (!InitGraphics()) return 1;
    if (std::wcsstr(command,L"--smoke-test")) return 0;
    const HRESULT com = CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if (FAILED(com)) return 5;
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc{};
    wc.lpfnWndProc=WindowProc; wc.hInstance=instance; wc.lpszClassName=L"NagiWindow";
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if (!RegisterClassW(&wc)) { CoUninitialize(); return 2; }
    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        wc.lpszClassName,L"Nagi",WS_POPUP,0,0,260,48,nullptr,nullptr,instance,nullptr);
    if (!hwnd) { CoUninitialize(); return 3; }
    audio.Start(hwnd); Tray(hwnd,true); ShowFlyout(hwnd);
    MSG message{}; BOOL result;
    while ((result=GetMessageW(&message,nullptr,0,0))>0) {
        TranslateMessage(&message); DispatchMessageW(&message);
    }
    if (IsWindow(hwnd)) DestroyWindow(hwnd);
    brush.Reset(); target.Reset(); CoUninitialize();
    return result<0 ? 4 : static_cast<int>(message.wParam);
}
