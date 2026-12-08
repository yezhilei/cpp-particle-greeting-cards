#pragma once

// 主题由编译脚本选择。每个成品使用各自的祝福文件。
struct Rgb { int r, g, b; };
enum class Theme { Heart, Orbit, Butterfly, Whale };

struct ThemeStyle {
    Theme type;
    const wchar_t* title;
    const wchar_t* message;
    const wchar_t* noteFile;
    Rgb background;
    Rgb haze;
    Rgb ink;
    Rgb accent;
    Rgb particle[4];
};

inline constexpr ThemeStyle Themes[] = {
    {Theme::Heart, L"心动来信", L"愿你被好好喜欢，也记得好好喜欢自己。", L"heart-note.txt",
     {12, 6, 14}, {67, 17, 34}, {255, 226, 218}, {231, 149, 152},
     {{155, 49, 89}, {238, 88, 123}, {255, 157, 157}, {255, 213, 175}}},
    {Theme::Orbit, L"星环来信", L"愿你往喜欢的方向走，也记得抬头看星星。", L"orbit-note.txt",
     {5, 10, 24}, {27, 35, 82}, {229, 237, 255}, {174, 192, 238},
     {{53, 102, 182}, {96, 168, 237}, {170, 211, 254}, {250, 198, 136}}},
    {Theme::Butterfly, L"蝶落微光", L"愿你按自己的节奏走，路上都有好风景。", L"butterfly-note.txt",
     {5, 15, 15}, {19, 54, 43}, {247, 232, 188}, {172, 213, 171},
     {{46, 152, 121}, {103, 217, 174}, {166, 211, 237}, {251, 207, 130}}},
    {Theme::Whale, L"星海鲸歌", L"愿你的心有一片海，可以安静，也可以远行。", L"whale-note.txt",
     {3, 14, 25}, {17, 56, 73}, {222, 244, 247}, {159, 219, 223},
     {{45, 124, 169}, {79, 193, 218}, {169, 236, 239}, {248, 224, 161}}}
};

#ifndef CARD_THEME
#define CARD_THEME 0
#endif
static_assert(CARD_THEME >= 0 && CARD_THEME <= 3, "Invalid particle card theme");
inline constexpr const ThemeStyle& CurrentTheme = Themes[CARD_THEME];
