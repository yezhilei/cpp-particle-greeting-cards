#define UNICODE
#define _UNICODE
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <vector>
#include "resource.h"
#include "themes.h"

namespace {

// 想直接改默认内容时，修改这两行，再重新编译运行。
constexpr auto DefaultRecipient = L"特别的你";
constexpr auto DefaultMessage = CurrentTheme.message;
constexpr UINT_PTR AnimationTimer = 1;
using Clock = std::chrono::steady_clock;
using Pixel = std::uint32_t;

struct Greeting {
    std::wstring recipient = DefaultRecipient;
    std::wstring message = DefaultMessage;
};

std::wstring decode(const std::string& text) {
    if (text.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (length <= 0) return {};
    std::wstring result(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), result.data(), length);
    return result;
}

std::string encode(const std::wstring& text) {
    if (text.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (length <= 0) return {};
    std::string result(static_cast<std::size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), result.data(), length, nullptr, nullptr);
    return result;
}

std::filesystem::path greetingFile() {
    std::wstring executable(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
    executable.resize(length);
    return std::filesystem::path(executable).parent_path() / CurrentTheme.noteFile;
}

std::wstring normalized(std::wstring value, std::size_t limit, const wchar_t* fallback) {
    const auto first = value.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos) return fallback;
    value = value.substr(first, value.find_last_not_of(L" \t\r\n") - first + 1);
    if (value.size() > limit) value.resize(limit);
    if (!value.empty() && value.back() >= 0xD800 && value.back() <= 0xDBFF) value.pop_back();
    return value.empty() ? fallback : value;
}

Greeting loadGreeting(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    std::array<char, 1024> bytes{};
    input.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    std::string data(bytes.data(), static_cast<std::size_t>(input.gcount()));
    if (data.compare(0, 3, "\xef\xbb\xbf") == 0) data.erase(0, 3);
    const auto first = data.find('\n');
    const auto second = first == std::string::npos ? first : data.find('\n', first + 1);
    const std::string name = data.substr(0, first);
    const std::string wish = first == std::string::npos ? "" : data.substr(first + 1, second - first - 1);
    return {normalized(decode(name), 18, DefaultRecipient), normalized(decode(wish), 64, DefaultMessage)};
}

bool saveGreeting(const std::filesystem::path& path, const Greeting& greeting) {
    auto temporary = path;
    temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
    output << "\xef\xbb\xbf" << encode(greeting.recipient) << "\r\n" << encode(greeting.message) << "\r\n";
    output.close();
    if (output && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
    DeleteFileW(temporary.c_str());
    return false;
}

Pixel pack(Rgb color) {
    return static_cast<Pixel>((color.r << 16) | (color.g << 8) | color.b);
}

// 用一张 32 位位图绘制所有粒子，再一次性复制到窗口，避免闪烁。
class Surface {
public:
    Surface() : dc(CreateCompatibleDC(nullptr)) {}
    ~Surface() {
        release();
        if (dc) DeleteDC(dc);
    }
    Surface(const Surface&) = delete;
    Surface& operator=(const Surface&) = delete;

    bool resize(int nextWidth, int nextHeight) {
        if (pixels && width == nextWidth && height == nextHeight) return true;
        release();
        if (!dc || nextWidth <= 0 || nextHeight <= 0) return false;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = nextWidth;
        info.bmiHeader.biHeight = -nextHeight;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* data = nullptr;
        bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &data, nullptr, 0);
        if (!bitmap) return false;
        previous = SelectObject(dc, bitmap);
        pixels = static_cast<Pixel*>(data);
        width = nextWidth;
        height = nextHeight;
        return true;
    }

    void light(float x, float y, float radius, Rgb color, float opacity) {
        if (opacity <= 0 || x + radius < 0 || y + radius < 0 || x - radius >= width || y - radius >= height) return;
        const int left = std::max(0, static_cast<int>(std::floor(x - radius)));
        const int right = std::min(width - 1, static_cast<int>(std::ceil(x + radius)));
        const int top = std::max(0, static_cast<int>(std::floor(y - radius)));
        const int bottom = std::min(height - 1, static_cast<int>(std::ceil(y + radius)));
        const float inverseRadius = 1.0f / (radius * radius);
        for (int row = top; row <= bottom; ++row) {
            const float dy = row + .5f - y;
            for (int column = left; column <= right; ++column) {
                const float dx = column + .5f - x;
                const float falloff = 1.0f - (dx * dx + dy * dy) * inverseRadius;
                const int alpha = static_cast<int>(std::max(0.0f, falloff) * opacity * 256.0f);
                if (alpha <= 0) continue;
                Pixel& pixel = pixels[static_cast<std::size_t>(row) * width + column];
                const int inverse = 256 - alpha;
                const int red = (static_cast<int>((pixel >> 16) & 255) * inverse + color.r * alpha) >> 8;
                const int green = (static_cast<int>((pixel >> 8) & 255) * inverse + color.g * alpha) >> 8;
                const int blue = (static_cast<int>(pixel & 255) * inverse + color.b * alpha) >> 8;
                pixel = pack({red, green, blue});
            }
        }
    }

    bool saveBitmap(const std::filesystem::path& path) const {
        if (!pixels) return false;
        GdiFlush();
        BITMAPINFOHEADER info{};
        info.biSize = sizeof(info);
        info.biWidth = width;
        info.biHeight = -height;
        info.biPlanes = 1;
        info.biBitCount = 32;
        info.biSizeImage = static_cast<DWORD>(static_cast<std::size_t>(width) * height * sizeof(Pixel));
        BITMAPFILEHEADER header{};
        header.bfType = 0x4D42;
        header.bfOffBits = sizeof(header) + sizeof(info);
        header.bfSize = header.bfOffBits + info.biSizeImage;
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char*>(&header), sizeof(header));
        output.write(reinterpret_cast<const char*>(&info), sizeof(info));
        output.write(reinterpret_cast<const char*>(pixels), info.biSizeImage);
        output.close();
        return static_cast<bool>(output);
    }

    HDC dc = nullptr;
    Pixel* pixels = nullptr;
    int width = 0;
    int height = 0;

private:
    void release() {
        if (bitmap) {
            SelectObject(dc, previous);
            DeleteObject(bitmap);
        }
        bitmap = nullptr;
        previous = nullptr;
        pixels = nullptr;
        width = 0;
        height = 0;
    }

    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
};

#include "animation.h"

struct App {
    Scene scene;
    const std::filesystem::path path = greetingFile();
    Greeting greeting = loadGreeting(path);
    Clock::time_point started = Clock::now();
};

INT_PTR CALLBACK greetingDialog(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_INITDIALOG) {
        const auto* app = reinterpret_cast<const App*>(lParam);
        SetWindowLongPtrW(dialog, DWLP_USER, lParam);
        SendDlgItemMessageW(dialog, IDC_RECIPIENT, EM_SETLIMITTEXT, 18, 0);
        SendDlgItemMessageW(dialog, IDC_MESSAGE, EM_SETLIMITTEXT, 64, 0);
        SetDlgItemTextW(dialog, IDC_RECIPIENT, app->greeting.recipient.c_str());
        SetDlgItemTextW(dialog, IDC_MESSAGE, app->greeting.message.c_str());
        return TRUE;
    }
    if (message != WM_COMMAND) return FALSE;
    switch (LOWORD(wParam)) {
    case IDOK: {
        auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(dialog, DWLP_USER));
        wchar_t name[19]{}, wish[65]{};
        GetDlgItemTextW(dialog, IDC_RECIPIENT, name, ARRAYSIZE(name));
        GetDlgItemTextW(dialog, IDC_MESSAGE, wish, ARRAYSIZE(wish));
        Greeting updated{normalized(name, 18, DefaultRecipient), normalized(wish, 64, DefaultMessage)};
        if (!saveGreeting(app->path, updated)) {
            MessageBoxW(dialog, L"无法保存祝福文件。请把程序放到可写入的普通文件夹再试。", L"祝福未保存", MB_OK | MB_ICONWARNING);
            return TRUE;
        }
        app->greeting = updated;
        EndDialog(dialog, IDOK);
        return TRUE;
    }
    case IDCANCEL:
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        const auto* creation = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(creation->lpCreateParams));
    }
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_GETMINMAXINFO: {
        auto* limits = reinterpret_cast<MINMAXINFO*>(lParam);
        limits->ptMinTrackSize = {520, 480};
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_TIMER:
        if (wParam == AnimationTimer && !IsIconic(window)) InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_KEYDOWN:
        if (!app || (lParam & (1LL << 30))) return 0;
        if (wParam == VK_SPACE) app->started = Clock::now();
        if (wParam == VK_F2) {
            const auto result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_GREETING), window,
                                                greetingDialog, reinterpret_cast<LPARAM>(app));
            if (result == IDOK) InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        HDC target = BeginPaint(window, &paint);
        RECT area{};
        GetClientRect(window, &area);
        if (app && !IsIconic(window)) {
            const float elapsed = std::chrono::duration<float>(Clock::now() - app->started).count();
            if (app->scene.render(area.right, area.bottom, elapsed, app->greeting)) {
                BitBlt(target, 0, 0, area.right, area.bottom, app->scene.surface.dc, 0, 0, SRCCOPY);
            }
        }
        EndPaint(window, &paint);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(window, AnimationTimer);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    SetProcessDPIAware();
    App app;
    int count = 0;
    LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (arguments && count >= 3 && std::wstring(arguments[1]) == L"--snapshot") {
        // 测试入口使用同一套绘制代码，无需打开窗口就能检查动画画面。
        const int width = count >= 4 ? std::clamp(_wtoi(arguments[3]), 520, 1800) : 1120;
        const int height = count >= 5 ? std::clamp(_wtoi(arguments[4]), 480, 1300) : 700;
        const float seconds = count >= 6 ? static_cast<float>(std::clamp(_wtof(arguments[5]), 0.0, 10.0)) : 4.1f;
        const bool ok = app.scene.render(width, height, seconds, app.greeting) && app.scene.surface.saveBitmap(arguments[2]);
        LocalFree(arguments);
        return ok ? 0 : 2;
    }
    if (arguments) LocalFree(arguments);

    constexpr auto ClassName = L"ParticleGreetingCardNative";
    WNDCLASSW windowClass{};
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = windowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    windowClass.lpszClassName = ClassName;
    if (!RegisterClassW(&windowClass)) return 1;

    RECT display{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &display, 0);
    const int width = std::clamp(static_cast<int>(display.right - display.left - 44), 520, 1136);
    const int height = std::clamp(static_cast<int>(display.bottom - display.top - 44), 480, 740);
    const int x = static_cast<int>(display.left + (display.right - display.left - width) / 2);
    const int y = static_cast<int>(display.top + (display.bottom - display.top - height) / 2);
    const HWND window = CreateWindowExW(0, ClassName, CurrentTheme.title, WS_OVERLAPPEDWINDOW,
                                       x, y, width, height, nullptr, nullptr, instance, &app);
    if (!window) return 1;
    if (!SetTimer(window, AnimationTimer, 32, nullptr)) return 1;
    app.started = Clock::now();
    ShowWindow(window, show);
    UpdateWindow(window);

    MSG event{};
    BOOL state;
    while ((state = GetMessageW(&event, nullptr, 0, 0)) > 0) {
        TranslateMessage(&event);
        DispatchMessageW(&event);
    }
    return state < 0 ? 1 : static_cast<int>(event.wParam);
}
