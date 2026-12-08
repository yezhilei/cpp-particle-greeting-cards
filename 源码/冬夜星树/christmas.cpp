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

namespace {

// 想直接改默认内容时，修改这两行，再重新编译运行。
constexpr auto DefaultRecipient = L"特别的你";
constexpr auto DefaultMessage = L"愿每一场雪，都带来一个温柔的好消息。";
constexpr float Pi = 3.14159265f;
constexpr UINT_PTR AnimationTimer = 1;
using Clock = std::chrono::steady_clock;
using Pixel = std::uint32_t;

struct Rgb { int r, g, b; };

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
    return std::filesystem::path(executable).parent_path() / L"greeting.txt";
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

struct Needle {
    float angle, level, radius, size, driftX, driftY, delay;
    int light;
};

struct Snow { float x, y, depth, size; };
struct Spark { float x, y, size, phase, speed; int color; };

class Scene {
public:
    Scene() {
        std::mt19937 random(1225);
        const auto unit = [&random] { return std::generate_canonical<float, 24>(random); };
        needles.reserve(3300);
        for (int i = 0; i < 3050; ++i) {
            const int layer = static_cast<int>(unit() * 8);
            const float offset = unit();
            const float level = (layer + offset * .94f + .04f) / 8.0f;
            const float angle = unit() * 2 * Pi;
            const float branch = .76f + .24f * std::pow(.5f + .5f * std::sin(angle * 8 + layer), .55f);
            const float radius = (.018f + level * .40f) * (.27f + .73f * std::sqrt(unit())) * branch * (.58f + offset * .42f);
            const int kind = i % 53 == 0 ? 3 : i % 29 == 0 ? 2 : i % 11 == 0 ? 1 : 0;
            needles.push_back({angle, level, radius, .55f + unit() * 1.4f, unit(), unit(), unit() * .55f, kind});
        }
        for (int i = 0; i < 245; ++i) {
            const float level = .11f + (i / 245.0f) * .88f;
            const float angle = level * Pi * 9.2f + .24f * std::sin(level * 11.0f);
            needles.push_back({angle, level, (.025f + level * .40f) * (.88f + unit() * .09f), 1.1f + unit() * .68f, unit(), unit(), unit() * .45f, 4});
        }
        // 一串较大的玻璃球固定在枝梢，与树一起转动。
        for (int i = 0; i < 34; ++i) {
            const float level = .19f + .77f * (i + .5f) / 34;
            needles.push_back({i * 2.39996f, level, .018f + level * .365f,
                               2.9f + unit() * 1.3f, unit(), unit(), unit() * .45f, 5 + i % 2});
        }
        for (int i = 0; i < 107; ++i) {
            flakes.push_back({unit(), unit(), unit(), .48f + unit() * 1.2f});
        }
        for (int i = 0; i < 86; ++i) {
            sparks.push_back({.045f + unit() * .91f, .055f + unit() * .83f,
                              .85f + unit() * 1.25f, unit() * 2 * Pi,
                              .8f + unit() * 1.55f, i % 3});
        }
    }

    ~Scene() {
        for (HFONT font : fonts) if (font) DeleteObject(font);
    }

    bool render(int width, int height, float seconds, const Greeting& greeting) {
        const bool resized = width != surface.width || height != surface.height;
        if (!surface.resize(width, height)) return false;
        if (resized) prepare();
        GdiFlush();
        std::memcpy(surface.pixels, background.data(), background.size() * sizeof(Pixel));
        drawSparks(seconds);
        drawTree(seconds);
        drawText(greeting);
        return true;
    }

    Surface surface;

private:
    void prepare() {
        const int width = surface.width;
        const int height = surface.height;
        vertical = static_cast<float>(width) / height < 1.26f;
        center = width * (vertical ? .5f : .345f);
        scale = std::clamp(std::min(width / 1120.0f, height / 700.0f), .6f, 2.2f);
        top = height * (vertical ? .115f : .145f);
        base = height * (vertical ? .62f : .784f);
        treeWidth = std::min(width * (vertical ? .82f : .465f), (base - top) * 1.35f);
        background.resize(static_cast<std::size_t>(width) * height);
        for (int y = 0; y < height; ++y) {
            const float fy = y / static_cast<float>(height);
            for (int x = 0; x < width; ++x) {
                const float fx = x / static_cast<float>(width);
                const float toTree = (x - center) / width;
                const float toHorizon = fy - .6f;
                const float halo = std::max(0.0f, 1.0f - toTree * toTree * 15.0f - toHorizon * toHorizon * 7.4f);
                const float horizon = std::max(0.0f, 1.0f - std::abs(fy - .76f) * 7.6f);
                const float edge = std::min({1.0f, fx * 4.3f, (1.0f - fx) * 4.3f});
                const int grain = static_cast<int>((static_cast<unsigned>(x) * 1031u + static_cast<unsigned>(y) * 2539u) % 11u > 7u);
                background[static_cast<std::size_t>(y) * width + x] = pack({
                    5 + static_cast<int>(halo * halo * 12 + horizon * 2 * edge) + grain,
                    13 + static_cast<int>(halo * halo * 28 + horizon * 5 * edge) + grain,
                    12 + static_cast<int>(halo * halo * 20 + horizon * 8 * edge) + grain
                });
            }
        }
        // 远处的杉树只保留暗色轮廓，地平线上留出一层薄雾。
        for (int x = 0; x < width; ++x) {
            const float fx = x / static_cast<float>(width);
            const float slope = .798f + .031f * std::sin(fx * 9.1f) + .016f * std::cos(fx * 19.4f);
            const float treeLine = std::abs(std::sin(fx * 143.0f)) * std::abs(std::cos(fx * 37.0f)) * .059f;
            for (int y = std::max(0, static_cast<int>((slope - treeLine) * height)); y < height; ++y) {
                Pixel& pixel = background[static_cast<std::size_t>(y) * width + x];
                pixel = ((pixel & 0xfefefeu) >> 1) + ((pixel & 0xfcfcfcu) >> 2);
            }
        }
        for (HFONT font : fonts) if (font) DeleteObject(font);
        // 月牙和积雪倒影只在窗口尺寸变化时计算。
        const float moonX = center - treeWidth * .47f, moonY = top + (base-top)*.13f;
        const float moonR = 12.5f * scale;
        for (int y = std::max(0, int(moonY-moonR*3)); y < std::min(height, int(moonY+moonR*3+1)); ++y) {
            for (int x = std::max(0, int(moonX-moonR*3)); x < std::min(width, int(moonX+moonR*3+1)); ++x) {
                const float dx = (x+.5f-moonX)/moonR, dy = (y+.5f-moonY)/moonR;
                const float dist = std::hypot(dx,dy);
                const float outer = std::clamp((1-dist)*moonR+.5f,0.f,1.f);
                const float inner = std::clamp((std::hypot(dx-.39f,dy+.22f)-.92f)*moonR+.5f,0.f,1.f);
                const float glow = .10f * std::pow(std::max(0.f,1-dist/3),2.f);
                Pixel& p = background[size_t(y)*width+x];
                const float a = .88f*outer*inner+glow;
                p = pack({int(((p>>16)&255)*(1-a)+230*a), int(((p>>8)&255)*(1-a)+225*a), int((p&255)*(1-a)+183*a)});
            }
        }
        for (int i=0; i<680; ++i) {
            const float v = (i+.5f)/680, spread = std::sqrt(v);
            const float x = center + treeWidth * .49f * spread * std::cos(i*2.39996f);
            const float y = base + (base-top)*(.067f+.036f*spread*std::sin(i*2.39996f));
            if(x>=0 && x<width && y>=0 && y<height)
                background[size_t(y)*width+int(x)] = pack({int(28+26*(1-v)),int(49+34*(1-v)),int(45+24*(1-v))});
        }
        const int heading = static_cast<int>(std::clamp(vertical ? width * .078f : width * .060f, 28.0f, 114.0f));
        const int small = static_cast<int>(std::max(14.0f, 15.0f * scale));
        const int body = static_cast<int>(std::max(16.0f, 21.0f * scale));
        fonts = {makeFont(heading, L"Georgia", TRUE), makeFont(body, L"Microsoft YaHei UI"), makeFont(small, L"Microsoft YaHei UI")};
    }

    static HFONT makeFont(int height, const wchar_t* face, DWORD italic = FALSE) {
        return CreateFontW(-height, 0, 0, 0, FW_NORMAL, italic, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
    }

    void drawSparks(float seconds) {
        constexpr std::array<Rgb, 3> colors{{{254, 207, 142}, {181, 225, 197}, {198, 217, 236}}};
        // 每颗粒子用不同的相位和频率缓慢变亮，先画在树和飘雪后面。
        for (const auto& spark : sparks) {
            const float wave = .5f + .5f * std::sin(seconds * spark.speed + spark.phase);
            const float pulse = wave * wave * wave * wave;
            const float x = spark.x * surface.width;
            const float y = spark.y * surface.height;
            const float radius = std::max(.82f, spark.size * scale);
            const Rgb color = colors[static_cast<std::size_t>(spark.color)];
            surface.light(x, y, radius * 3.2f, color, pulse * .13f);
            surface.light(x, y, radius, color, .09f + pulse * .56f);
        }
    }

    void drawTree(float seconds) {
        const float width = static_cast<float>(surface.width);
        const float height = static_cast<float>(surface.height);
        // 角度随时间单向增长，约 10 秒一圈。树冠和灯带共用这个角度。
        const float turn = .48f + std::fmod(seconds * .64f, 2 * Pi);
        const float span = base - top;
        constexpr std::array<Rgb, 7> colors{{{106, 200, 150}, {200, 239, 192}, {255, 183, 117}, {209, 114, 94}, {255, 219, 146}, {218, 73, 79}, {255, 187, 75}}};

        for (const auto& flake : flakes) {
            const float x = std::fmod(flake.x + .039f * std::sin(seconds * .24f + flake.y * 17) + 1.0f, 1.0f) * width;
            const float y = std::fmod(flake.y + seconds * (.008f + flake.depth * .025f), 1.0f) * height;
            surface.light(x, y, std::max(.8f, flake.size * scale), {202, 228, 214}, .23f + flake.depth * .32f);
        }

        // 先画背面再画正面。cubic ease-out 让粒子靠近树时逐渐减速。
        for (int pass = 0; pass < 2; ++pass) {
            for (const auto& point : needles) {
                const float angle = point.angle + turn;
                const float depth = std::sin(angle);
                if ((depth >= 0) != (pass == 1)) continue;
                const float progress = std::clamp((seconds - point.delay) / 2.24f, 0.0f, 1.0f);
                const float distance = 1.0f - progress;
                const float drift = distance * distance * distance;
                const float treeX = center + std::cos(angle) * point.radius * treeWidth;
                const float treeY = top + point.level * span + depth * point.radius * span * .145f;
                const float x = treeX + (point.driftX * width - treeX) * drift;
                const float y = treeY + ((.07f + point.driftY * .76f) * height - treeY) * drift;
                const float facing = .5f + .5f * depth;
                const float twinkle = .78f + .22f * std::sin(seconds * 2.35f + point.level * 51 + point.angle * 5);
                const float intensity = (.26f + .64f * facing) * twinkle * (1.0f - .64f * drift);
                const float size = std::max(.85f, point.size * scale * (.83f + .29f * facing));
                const Rgb color = colors[static_cast<std::size_t>(point.light)];

                if (point.light >= 2 && facing > .55f) surface.light(x, y, size * 4.4f, color, intensity * .27f);
                surface.light(x, y, size, color, intensity);
                if (point.light >= 5) {
                    surface.light(x-.24f*size, y-.29f*size, .47f*size, {255,244,207}, intensity);
                }
            }
        }

        const float intensity = std::clamp((seconds - .44f) / 1.95f, 0.0f, 1.0f);
        const float starY = top - 1.5f * scale;
        surface.light(center, starY, 48 * scale, {234, 171, 103}, intensity * .27f);
        surface.light(center, starY, 19 * scale, {255, 219, 163}, intensity * .70f);
        for (int i = -18; i <= 18; ++i) {
            const float opacity = intensity * (1.0f - std::abs(i) / 20.0f);
            surface.light(center, starY + i * scale, 1.6f * scale, {255, 232, 182}, opacity);
            surface.light(center + i * .78f * scale, starY, 1.25f * scale, {255, 232, 182}, opacity);
        }
        surface.light(center, starY, 5.0f * scale, {255, 246, 207}, intensity);
    }

    void text(const std::wstring& value, RECT area, HFONT font, COLORREF color, UINT flags) const {
        const HGDIOBJ old = font ? SelectObject(surface.dc, font) : nullptr;
        SetTextColor(surface.dc, color);
        DrawTextW(surface.dc, value.c_str(), static_cast<int>(value.size()), &area, flags | DT_NOPREFIX);
        if (old) SelectObject(surface.dc, old);
    }

    void drawText(const Greeting& greeting) const {
        const auto width = static_cast<LONG>(surface.width);
        const auto height = static_cast<LONG>(surface.height);
        SetBkMode(surface.dc, TRANSPARENT);
        const LONG margin = static_cast<LONG>(26 * scale);
        const LONG left = vertical ? margin : static_cast<LONG>(width * .595f);
        const LONG right = width - margin;
        const LONG y = static_cast<LONG>(height * (vertical ? .655f : .361f));
        const LONG offset = static_cast<LONG>(30 * scale);
        text(L"送给 " + greeting.recipient, {left, y, right, y + offset * 2}, fonts[2], RGB(216, 191, 147), DT_CENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        const LONG headingHeight = static_cast<LONG>(height * (vertical ? .105f : .236f));
        const std::wstring title = vertical ? L"Merry Christmas" : L"Merry\nChristmas";
        text(title, {left, y + offset, right, y + offset + headingHeight}, fonts[0], RGB(246, 229, 192), DT_CENTER);
        text(greeting.message, {left, y + offset + headingHeight, right, height - margin - 20}, fonts[1], RGB(221, 227, 214), DT_CENTER | DT_WORDBREAK | DT_END_ELLIPSIS);
        text(L"空格 重播   ·   F2 改祝福", {margin, height - margin - 9, right, height - 8}, fonts[2], RGB(166, 189, 174), DT_RIGHT | DT_SINGLELINE);
        GdiFlush();
    }

    std::vector<Needle> needles;
    std::vector<Snow> flakes;
    std::vector<Spark> sparks;
    std::vector<Pixel> background;
    std::array<HFONT, 3> fonts{};
    bool vertical = false;
    float center = 0, top = 0, base = 0, scale = 1, treeWidth = 0;
};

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
            MessageBoxW(dialog, L"无法写入 greeting.txt。请把程序放到可写入的普通文件夹再试。", L"祝福未保存", MB_OK | MB_ICONWARNING);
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

    constexpr auto ClassName = L"ChristmasParticleCardNative";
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
    const HWND window = CreateWindowExW(0, ClassName, L"冬夜星树 · 圣诞粒子贺卡", WS_OVERLAPPEDWINDOW,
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
