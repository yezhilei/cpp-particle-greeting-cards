#pragma once
struct Rgb { int r,g,b; };
struct ThemeStyle { const wchar_t* title; const wchar_t* message; const wchar_t* noteFile; Rgb background,haze,ink,accent; Rgb particle[4]; };
inline constexpr ThemeStyle Themes[] = {
    {L"元旦快乐", L"新年的第一束烟火，送给一路同行的你。", L"newyear-note.txt", {9,9,24},{39,24,61},{255,235,207},{238,183,149},{{255,144,95},{255,209,121},{125,215,246},{243,143,190}}},
    {L"生日快乐", L"今天的蜡烛为你点亮。慢慢许愿，好好长大。", L"birthday-note.txt", {23,10,18},{68,27,41},{255,235,215},{243,187,177},{{212,100,127},{254,167,178},{255,227,190},{255,197,95}}},
    {L"蒲公英的旅行", L"风把种子送向远方，愿你也能在喜欢的地方落脚。", L"dandelion-note.txt", {7,21,23},{32,55,43},{246,243,213},{185,219,183},{{121,174,131},{231,224,167},{224,248,226},{249,207,146}}}
};
#ifndef CARD_THEME
#define CARD_THEME 0
#endif
static_assert(CARD_THEME>=0 && CARD_THEME<3);
inline constexpr const ThemeStyle& CurrentTheme = Themes[CARD_THEME];
