#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <cwchar>
#include <algorithm>

using Microsoft::WRL::ComPtr;
static ComPtr<ID2D1Factory> factory;
static ComPtr<IDWriteFactory> writeFactory;
static ComPtr<IDWriteTextFormat> textFormat;
static ComPtr<ID2D1HwndRenderTarget> target;
static ComPtr<ID2D1SolidColorBrush> brush;

static void Position(HWND hwnd) {
    const HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(MONITORINFO)};
    if (!GetMonitorInfoW(monitor, &info)) return;
    const UINT dpi = GetDpiForWindow(hwnd);
    const auto& work = info.rcWork;
    const int width = std::min(MulDiv(220, dpi, 96), static_cast<int>(work.right - work.left));
    const int height = std::min(MulDiv(40, dpi, 96), static_cast<int>(work.bottom - work.top));
    const int margin = MulDiv(8, dpi, 96);
    SetWindowPos(hwnd, HWND_TOPMOST, work.left + (work.right - work.left - width) / 2,
                 work.top + std::min(margin, static_cast<int>(work.bottom-work.top-height)), width, height,
                 SWP_NOACTIVATE);
}

static bool InitGraphics() {
    return SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()))
        && SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(writeFactory.GetAddressOf())))
        && SUCCEEDED(writeFactory->CreateTextFormat(L"Segoe UI", nullptr,
            DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
            14.0f, L"en-us", textFormat.GetAddressOf()));
}

static void Paint(HWND hwnd) {
    PAINTSTRUCT ps{};
    BeginPaint(hwnd, &ps);
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const float dpi = static_cast<float>(GetDpiForWindow(hwnd));
    if (!target && rc.right > 0 && rc.bottom > 0) {
        auto props = D2D1::RenderTargetProperties();
        props.dpiX = props.dpiY = dpi;
        if (SUCCEEDED(factory->CreateHwndRenderTarget(props,
                D2D1::HwndRenderTargetProperties(hwnd, D2D1::SizeU(rc.right, rc.bottom)),
                target.GetAddressOf()))) {
            if (FAILED(target->CreateSolidColorBrush(D2D1::ColorF(0xECECEC), brush.GetAddressOf())))
                target.Reset();
        }
    }
    if (target && brush) {
        target->BeginDraw();
        target->Clear(D2D1::ColorF(0x292929));
        textFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        textFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        auto size = target->GetSize();
        target->DrawText(L"Nagi", 4, textFormat.Get(), D2D1::RectF(0, 0, size.width, size.height), brush.Get());
        if (FAILED(target->EndDraw())) { brush.Reset(); target.Reset(); }
    }
    EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_PAINT: Paint(hwnd); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SIZE:
        if (target && FAILED(target->Resize(D2D1::SizeU(LOWORD(l), HIWORD(l))))) {
            brush.Reset(); target.Reset();
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_DPICHANGED:
        brush.Reset(); target.Reset();
        Position(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
        Position(hwnd);
        return 0;
    case WM_RBUTTONUP: DestroyWindow(hwnd); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, message, w, l);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (!InitGraphics()) return 1;
    if (std::wcsstr(command, L"--smoke-test")) return 0;

    WNDCLASSW wc{};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"NagiWindow";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassW(&wc)) return 2;
    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        wc.lpszClassName, L"Nagi", WS_POPUP,
        0, 0, 220, 40, nullptr, nullptr, instance, nullptr);
    if (!hwnd) return 3;
    Position(hwnd);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    MSG message{};
    BOOL result;
    while ((result = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    brush.Reset(); target.Reset();
    return result < 0 ? 4 : static_cast<int>(message.wParam);
}
