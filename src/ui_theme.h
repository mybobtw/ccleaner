#pragma once
// ui_theme.h - colors, fonts and layout metrics (logical px at 96 DPI).
#include <windows.h>
#include <gdiplus.h>

namespace theme {

constexpr int kContentW = 780;
constexpr int kContentH = 660;
constexpr int kGlow = 12;       // transparent margin that holds the amber glow
constexpr int kRadius = 16;     // card corner radius
constexpr float kFontPx = 14.0f;
constexpr float kBigPx = 24.0f;

constexpr const wchar_t* kUiFont = L"Microsoft JhengHei UI";
constexpr const wchar_t* kMonoFont = L"Cascadia Mono";
constexpr const wchar_t* kMonoFallback = L"Consolas";

inline Gdiplus::Color NavyTop(BYTE a = 255) { return Gdiplus::Color(a, 20, 38, 66); }
inline Gdiplus::Color Navy(BYTE a = 255) { return Gdiplus::Color(a, 15, 30, 54); }          // #0F1E36
inline Gdiplus::Color Amber(BYTE a = 255) { return Gdiplus::Color(a, 255, 209, 102); }      // #FFD166
inline Gdiplus::Color AmberGlow(BYTE a) { return Gdiplus::Color(a, 255, 176, 60); }
inline Gdiplus::Color Text2(BYTE a = 255) { return Gdiplus::Color(a, 203, 213, 225); }      // #CBD5E1
inline Gdiplus::Color Blue(BYTE a = 255) { return Gdiplus::Color(a, 96, 165, 250); }        // #60A5FA
inline Gdiplus::Color Border() { return Gdiplus::Color(31, 255, 255, 255); }                // ARGB(31,255,255,255)
inline Gdiplus::Color Danger(BYTE a = 255) { return Gdiplus::Color(a, 239, 68, 68); }

}  // namespace theme
