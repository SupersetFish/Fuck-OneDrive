#pragma once

#include <imgui.h>
#include <string>

namespace ui
{
using Color = ImU32;
constexpr auto Bg { IM_COL32(15, 18, 23, 255) };
constexpr auto Side { IM_COL32(21, 25, 31, 255) };
constexpr auto Card { IM_COL32(25, 30, 37, 255) };
constexpr auto Hover { IM_COL32(34, 42, 51, 255) };
constexpr auto Border { IM_COL32(44, 51, 61, 255) };
constexpr auto White { IM_COL32(240, 244, 249, 255) };
constexpr auto Soft { IM_COL32(162, 175, 193, 255) };
constexpr auto Muted { IM_COL32(134, 149, 170, 255) };
constexpr auto Mint { IM_COL32(92, 231, 190, 255) };
constexpr auto Amber { IM_COL32(255, 194, 110, 255) };
constexpr auto Red { IM_COL32(255, 134, 132, 255) };
constexpr auto Ink { IM_COL32(10, 38, 32, 255) };
inline float scale { 1.0f };
inline ImVec2 origin {};
inline ImFont* body {};
inline ImFont* bold {};
inline ImFont* icons {};

void Init();
void Layout(float factor);
[[nodiscard]] auto Point(float x, float y) -> ImVec2;
void At(float x, float y);
void Box(float x, float y, float w, float h, Color color, float radius = 10, Color stroke = 0);
void Line(float x, float y, float endX, float endY, Color color = Border, float weight = 1);
void Dot(float x, float y, float r, Color color);
void Text(float x, float y, const std::string& text, Color color = White, float size = 16, bool heavy = false,
          float width = 0);
void Icon(float x, float y, const char* glyph, Color color = Soft, float size = 18);
void Tag(float x, float y, const std::string& text, Color color);
bool Hit(const char* id, float x, float y, float width, float height, bool enabled = true);
bool Button(const char* label, float x, float y, float width, const char* glyph = nullptr,
            bool primary = false, bool enabled = true, bool danger = false);
void Illustration(float x, float y, float width, float height);
void Logo(float x, float y);
} // namespace ui
