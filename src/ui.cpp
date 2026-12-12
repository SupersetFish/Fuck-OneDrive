#include "ui.h"
#include "common.h"

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <filesystem>

namespace ui
{
namespace
{
auto Draw() -> ImDrawList* { return ImGui::GetWindowDrawList(); }

auto Font(const wchar_t* leaf, bool merge = false) -> ImFont*
{
    wchar_t root[MAX_PATH] {};
    GetWindowsDirectoryW(root, MAX_PATH);
    const auto file { std::filesystem::path { root } / L"Fonts" / leaf };
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec))
        return nullptr;
    ImFontConfig config {};
    config.MergeMode = merge;
    return ImGui::GetIO().Fonts->AddFontFromFileTTF(common::PathToUtf8(file).c_str(), 16.0f, &config);
}

void Label(float x, float y, const std::string& text, Color color, float size, ImFont* font, float width)
{
    ImGui::PushFont(font, size * scale);
    const auto start { Point(x, y) };
    const bool clip { width > 0 && ImGui::CalcTextSize(text.c_str()).x > width * scale };
    if (clip)
        Draw()->PushClipRect(start, Point(x + width - 13, y + size + 4), true);
    Draw()->AddText(start, color, text.c_str());
    if (clip)
    {
        Draw()->PopClipRect();
        Draw()->AddText(Point(x + width - 13, y), color, "…");
        if (ImGui::IsMouseHoveringRect(start, Point(x + width, y + size)))
            ImGui::SetTooltip("%s", text.c_str());
    }
    ImGui::PopFont();
}

auto Alpha(Color color, int value) -> Color
{
    return (color & 0x00ffffffU) | (static_cast<Color>(value) << 24U);
}
} // namespace

void Init()
{
    auto& io { ImGui::GetIO() };
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    body = Font(L"segoeui.ttf");
    if (!body) body = io.Fonts->AddFontDefault();
    Font(L"msyh.ttc", true);
    Font(L"malgun.ttf", true);
    bold = Font(L"seguisb.ttf");
    if (!bold) bold = body;
    icons = Font(L"SegoeIcons.ttf");
    if (!icons) icons = Font(L"segmdl2.ttf");
    if (!icons) icons = body;
    ImGui::StyleColorsDark();
    auto& style { ImGui::GetStyle() };
    style.WindowPadding = { 0, 0 };
    style.WindowBorderSize = 0;
    style.ChildBorderSize = 0;
    style.ScrollbarRounding = 6;
    style.FrameRounding = 6;
    style.PopupRounding = 12;
    style.ItemSpacing = { 8, 7 };
    auto* colors { style.Colors };
    colors[ImGuiCol_WindowBg] = ImColor(Bg);
    colors[ImGuiCol_PopupBg] = ImColor(Card);
    colors[ImGuiCol_ChildBg] = ImColor(Card);
    colors[ImGuiCol_Border] = ImColor(Border);
    colors[ImGuiCol_FrameBg] = ImColor(Hover);
    colors[ImGuiCol_FrameBgHovered] = ImColor(IM_COL32(48, 59, 71, 255));
    colors[ImGuiCol_FrameBgActive] = colors[ImGuiCol_FrameBgHovered];
    colors[ImGuiCol_CheckMark] = ImColor(Mint);
    colors[ImGuiCol_Button] = ImColor(IM_COL32(47, 56, 67, 255));
    colors[ImGuiCol_ButtonHovered] = ImColor(IM_COL32(60, 73, 85, 255));
    colors[ImGuiCol_ButtonActive] = ImColor(IM_COL32(47, 91, 86, 255));
    colors[ImGuiCol_Header] = ImColor(IM_COL32(36, 78, 70, 255));
    colors[ImGuiCol_HeaderHovered] = ImColor(IM_COL32(38, 60, 60, 255));
    colors[ImGuiCol_Text] = ImColor(White);
    colors[ImGuiCol_TextDisabled] = ImColor(Muted);
    colors[ImGuiCol_NavCursor] = ImColor(Mint);
    colors[ImGuiCol_ModalWindowDimBg] = { 0.01f, 0.02f, 0.04f, 0.72f };
}

void Layout(float factor)
{
    scale = factor;
    auto& s { ImGui::GetStyle() };
    s.FramePadding = { 10 * scale, 8 * scale };
    s.ScrollbarSize = 10 * scale;
    s.FontSizeBase = 18 * scale;
}

auto Point(float x, float y) -> ImVec2 { return { origin.x + x * scale, origin.y + y * scale }; }
void At(float x, float y) { ImGui::SetCursorScreenPos(Point(x, y)); }
void Box(float x, float y, float w, float h, Color color, float radius, Color stroke)
{
    const auto tl { Point(x, y) };
    const auto br { Point(x + w, y + h) };
    Draw()->AddRectFilled(tl, br, color, radius * scale);
    if (stroke) Draw()->AddRect(tl, br, stroke, radius * scale);
}
void Line(float x, float y, float endX, float endY, Color color, float weight)
{
    Draw()->AddLine(Point(x, y), Point(endX, endY), color, weight * scale);
}
void Dot(float x, float y, float r, Color color)
{
    Draw()->AddCircleFilled(Point(x, y), r * scale, color, 32);
}
void Text(float x, float y, const std::string& text, Color color, float size, bool heavy, float width)
{
    const auto adjusted { std::round(size * 1.14f) };
    Label(x, y - (adjusted - size) * 0.5f, text, color, adjusted, heavy ? bold : body, width);
}
void Icon(float x, float y, const char* glyph, Color color, float size)
{
    Label(x, y, glyph, color, size, icons, 0);
}
void Tag(float x, float y, const std::string& text, Color color)
{
    ImGui::PushFont(bold, 16 * scale);
    const auto width { ImGui::CalcTextSize(text.c_str()).x / scale };
    ImGui::PopFont();
    Box(x, y, width + 32, 26, Alpha(color, 23), 13);
    Dot(x + 12, y + 13, 3, color);
    Text(x + 21, y + 5, text, color, 14, true);
}

bool Hit(const char* id, float x, float y, float width, float height, bool enabled)
{
    At(x, y);
    ImGui::BeginDisabled(!enabled);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4 {});
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4 {});
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4 {});
    const auto pressed { ImGui::Button(id, { width * scale, height * scale }) };
    ImGui::PopStyleColor(3);
    ImGui::EndDisabled();
    if (enabled && ImGui::IsItemHovered())
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return enabled && pressed;
}

bool Button(const char* label, float x, float y, float width, const char* glyph, bool primary, bool enabled, bool danger)
{
    ImGui::PushID(label);
    const auto pressed { Hit("##action", x, y, width, 39, enabled) };
    const auto hovered { enabled && ImGui::IsItemHovered() };
    const auto color { danger ? Red : Mint };
    const auto fill { !enabled ? Border : primary ? (hovered ? IM_COL32(149, 245, 218, 255) : color) : hovered ? Hover : Card };
    Box(x, y, width, 39, fill, 8, primary ? 0 : IM_COL32(59, 68, 80, 255));
    const auto fg { !enabled ? Muted : primary ? Ink : White };
    ImGui::PushFont(bold, 18 * scale);
    const auto tw { ImGui::CalcTextSize(label).x / scale };
    ImGui::PopFont();
    const float left { x + (width - tw - (glyph ? 24 : 0)) * 0.5f };
    if (glyph) Icon(left, y + 11, glyph, fg, 17);
    Text(left + (glyph ? 24 : 0), y + 10, label, fg, 16, true);
    ImGui::PopID();
    return pressed;
}

void Logo(float x, float y)
{
    Box(x, y, 36, 36, Mint, 10);
    Icon(x + 6, y + 6, "\uE753", Ink, 24);
    Line(x + 8, y + 28, x + 28, y + 8, Mint, 5);
    Line(x + 8, y + 28, x + 28, y + 8, Ink, 2.5f);
}

/** @brief 以透明层、路径和渐变绘制本机文件夹图标，不需要外部贴图。 */
void Illustration(float x, float y, float width, float height)
{
    auto* draw { Draw() };
    const auto center { x + width - 155 };
    const auto cy { y + height / 2 };
    draw->PushClipRect(Point(x + 3, y + 3), Point(x + width - 3, y + height - 3), true);
    for (int r { 185 }; r > 0; r -= 5)
        Dot(center, cy, static_cast<float>(r), IM_COL32(36, 202, 174, 3));
    for (float i { -225 }; i < 156; i += 15)
        for (float j { -115 }; j < 120; j += 15)
            Dot(center + i, cy + j, 1, IM_COL32(141, 242, 214, 36));
    for (int i {}; i < 4; ++i)
        draw->AddEllipse(Point(center, cy + 29), ImVec2((96 + i * 28) * scale, (29 + i * 11) * scale),
                         IM_COL32(96, 240, 200, 63 - i * 11), -0.17f, 96, 1.2f * scale);
    auto save { origin };
    origin = Point(center, cy);
    Box(-66, -27, 126, 80, IM_COL32(15, 114, 100, 255), 10);
    Box(-66, -39, 56, 32, IM_COL32(33, 182, 146, 255), 10);
    Box(-66, -28, 126, 76, IM_COL32(33, 182, 146, 255), 9);
    Box(-57, -20, 112, 61, IM_COL32(180, 242, 225, 255), 6);
    Box(-49, -31, 95, 64, IM_COL32(236, 255, 250, 255), 6);
    for (int i {}; i < 3; ++i)
        Line(-38, -21 + 7.f * i, 28 - 7.f * i, -21 + 7.f * i, IM_COL32(147, 209, 194, 255), 2);
    const auto start { draw->VtxBuffer.Size };
    Box(-65, -10, 132, 65, Mint, 10);
    for (int k { start }; k < draw->VtxBuffer.Size; ++k)
    {
        auto& v { draw->VtxBuffer[k] };
        const float t { std::clamp(((v.pos.y - origin.y) / scale + 10) / 65, 0.f, 1.f) };
        v.pos.x += (1 - t) * 12 * scale;
        const auto a { static_cast<int>(v.col >> 24) };
        v.col = IM_COL32(static_cast<int>(113 - t * 65), static_cast<int>(244 - t * 47), static_cast<int>(201 - t * 40), a);
    }
    Line(-37, 39, -13, 39, IM_COL32(11, 111, 93, 175), 3);
    Dot(47, -36, 28, IM_COL32(10, 45, 44, 190));
    Dot(47, -39, 26, White);
    Line(47, -51, 47, -28, Ink, 3.5f);
    Line(37, -38, 47, -28, Ink, 3.5f);
    Line(57, -38, 47, -28, Ink, 3.5f);
    for (auto p : { ImVec2 { -94, -25 }, ImVec2 { 104, 7 }, ImVec2 { 5, -68 } })
    {
        Line(p.x - 5, p.y, p.x + 5, p.y, Mint, 1.6f);
        Line(p.x, p.y - 5, p.x, p.y + 5, Mint, 1.6f);
    }
    origin = save;
    draw->PopClipRect();
}
} // namespace ui
