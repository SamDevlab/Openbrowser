#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>

#include "experimental_renderer/rendering_v2.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace openbrowser::experimental_renderer;
constexpr int kHeader = 30;
constexpr std::size_t kMaxHtml = 1024 * 1024;
constexpr std::size_t kMaxAsset = 16 * 1024 * 1024;

// Only an explicitly selected local file can be read. Document URLs are inert.
bool ReadLocal(const std::filesystem::path& input, std::size_t limit, AssetBytes& bytes) {
    std::error_code ec;
    const auto path = std::filesystem::absolute(input, ec);
    if (ec || path.native().starts_with(L"\\\\") ||
        GetDriveTypeW(path.root_path().c_str()) != DRIVE_FIXED) return false;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > limit) return false;
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    bytes.resize(static_cast<std::size_t>(size));
    if (size != 0 && !file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size))) {
        bytes.clear();
        return false;
    }
    return true;
}

struct WindowState {
    std::string html = "<main style='padding:20px;background:#edf2f7'><h1>Openbrowser renderer</h1>"
                       "<p>Press Ctrl+O to open a local HTML fixture.</p></main>";
    RenderOptions options;
    RenderResult result;
    std::vector<std::uint32_t> dib;
    int scroll{}, visible{}, milliseconds{};
    std::wstring error;
};

void Render(HWND window, WindowState& state) {
    RECT rect{};
    GetClientRect(window, &rect);
    const int width = std::clamp(static_cast<int>(rect.right), 1, 4096);
    state.visible = std::max(1, static_cast<int>(rect.bottom) - kHeader);
    const int height = std::clamp(state.visible, 1, 4096);
    const auto start = std::chrono::steady_clock::now();
    try {
        auto rendered = RenderDocument(state.html, width, height, state.options);
        int content_height = height;
        for (const auto& item : rendered.display_list)
            content_height = std::max(content_height, std::min(4096, item.bounds.y + item.bounds.height));
        if (content_height > height) rendered = RenderDocument(state.html, width, content_height, state.options);
        state.result = std::move(rendered);
        state.dib.resize(state.result.pixels.size());
        for (std::size_t i = 0; i < state.dib.size(); ++i) {
            const auto p = state.result.pixels[i];
            state.dib[i] = (static_cast<std::uint32_t>(p.r) << 16) |
                           (static_cast<std::uint32_t>(p.g) << 8) | p.b;
        }
        state.scroll = std::clamp(state.scroll, 0, std::max(0, state.result.height - state.visible));
        state.error.clear();
    } catch (const std::exception&) {
        state.result = {};
        state.dib.clear();
        state.error = L"Could not render this fixture";
    }
    state.milliseconds = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count());
    InvalidateRect(window, nullptr, TRUE);
}

void OpenFixture(HWND window, WindowState& state) {
    wchar_t path[32768]{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrFilter = L"HTML fixtures\0*.html;*.htm\0All files\0*.*\0\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = static_cast<DWORD>(std::size(path));
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) return;
    AssetBytes bytes;
    if (!ReadLocal(path, kMaxHtml, bytes)) {
        state.error = L"Select a local HTML file of at most 1 MiB";
        InvalidateRect(window, nullptr, TRUE);
        return;
    }
    state.html.assign(bytes.begin(), bytes.end());
    state.scroll = 0;
    Render(window, state);
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    auto* state = reinterpret_cast<WindowState*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        state = static_cast<WindowState*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (!state) return DefWindowProcW(window, message, wp, lp);
    switch (message) {
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) Render(window, *state);
        return 0;
    case WM_KEYDOWN:
        if (wp == 'O' && (GetKeyState(VK_CONTROL) & 0x8000)) { OpenFixture(window, *state); return 0; }
        if (wp == VK_PRIOR || wp == VK_NEXT) {
            state->scroll += (wp == VK_PRIOR ? -1 : 1) * state->visible;
            state->scroll = std::clamp(state->scroll, 0, std::max(0, state->result.height - state->visible));
            InvalidateRect(window, nullptr, TRUE);
            return 0;
        }
        break;
    case WM_MOUSEWHEEL:
        state->scroll = std::clamp(state->scroll - GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * 60,
                                   0, std::max(0, state->result.height - state->visible));
        InvalidateRect(window, nullptr, TRUE);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(window, &paint);
        RECT client{};
        GetClientRect(window, &client);
        FillRect(dc, &client, reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        if (!state->dib.empty()) {
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = state->result.width;
            info.bmiHeader.biHeight = -state->result.height;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            const int saved = SaveDC(dc);
            IntersectClipRect(dc, 0, kHeader, client.right, client.bottom);
            SetDIBitsToDevice(dc, 0, kHeader - state->scroll, state->result.width, state->result.height,
                              0, 0, 0, state->result.height, state->dib.data(), &info, DIB_RGB_COLORS);
            RestoreDC(dc, saved);
        }
        RECT header{0, 0, client.right, kHeader};
        FillRect(dc, &header, reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkMode(dc, TRANSPARENT);
        const auto status = state->error.empty()
            ? L"Local renderer  |  Ctrl+O  |  " + std::to_wstring(state->result.dom.size()) +
              L" nodes  |  " + std::to_wstring(state->result.display_list.size()) +
              L" items  |  " + std::to_wstring(state->milliseconds) + L" ms"
            : state->error;
        TextOutW(dc, 8, 6, status.c_str(), static_cast<int>(status.size()));
        EndPaint(window, &paint);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}
}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    WindowState state;
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            const std::wstring arg = argv[i];
            AssetBytes bytes;
            if (arg == L"--font" && i + 1 < argc) {
                if (ReadLocal(argv[++i], kMaxAsset, bytes)) state.options.font = std::move(bytes);
                else state.error = L"Could not open local font";
            } else if (arg == L"--fallback-font" && i + 1 < argc) {
                if (state.options.fallback_fonts.size() >= 4) { ++i; state.error = L"At most four fallback fonts are allowed"; }
                else if (ReadLocal(argv[++i], kMaxAsset, bytes)) state.options.fallback_fonts.push_back(std::move(bytes));
                else state.error = L"Could not open local fallback font";
            } else if (arg == L"--image" && i + 2 < argc) {
                const std::wstring key = argv[++i];
                std::string utf8(key.begin(), key.end());
                if (ReadLocal(argv[++i], kMaxAsset, bytes)) state.options.images.emplace(std::move(utf8), std::move(bytes));
                else state.error = L"Could not open local image";
            } else if (ReadLocal(arg, kMaxHtml, bytes)) state.html.assign(bytes.begin(), bytes.end());
            else state.error = L"Could not open local HTML";
        }
        LocalFree(argv);
    }
    WNDCLASSW cls{};
    cls.lpfnWndProc = WindowProc;
    cls.hInstance = instance;
    cls.lpszClassName = L"OpenbrowserExperimentalRenderer";
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassW(&cls)) return 1;
    HWND window = CreateWindowExW(0, cls.lpszClassName, L"Openbrowser independent renderer",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 900, 650, nullptr, nullptr, instance, &state);
    if (!window) return 1;
    ShowWindow(window, show);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}
