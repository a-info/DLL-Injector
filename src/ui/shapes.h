#pragma once

#include "imgui.h"
#include "imgui_internal.h"

#include <cmath>

#include "ui/style.h"

namespace dll_injector::draw_utils
{
int rotation_start(const ImDrawList* draw_list);

void rotate_vertices(ImDrawList* draw_list, int first_vertex, float radians, const ImVec2& center);
}

namespace dll_injector::svg
{
struct sub_path
{
    ImVector<ImVec2> points;
    ImVector<float> cumulative;
    float length = 0.f;
    bool closed = false;
};

struct shape
{
    ImVector<sub_path> subs;
    float length = 0.f;
};

const shape& path(const char* d);

const shape& circle(float cx, float cy, float r);
const shape& rounded_rect(float x, float y, float w, float h, float rx);

void stroke(ImDrawList* draw_list, const shape& s, const ImVec2& origin, float scale, ImU32 col,
            float width, float fraction = 1.f);
}

namespace dll_injector::icons
{

enum class id
{
    none = 0,

    user,
    mail,
    lock,
    eye,
    eye_off,
    check,
    cross,
    loader,

    search,
    sparkles,
    inbox,
    circle_user_round,
    building_2,
    target,
    list_todo,
    notebook_tabs,
    workflow,
    layout_grid,
    chevron_right,
    chevron_down,
    chevrons_up_down,
    panel_left,
    command,

    sun,
    moon,

    bell,
    info,
    circle_alert,

    clock,
    star,
    settings,
    user_plus,
    log_out,
    plus,
};

void draw(id which, ImDrawList* dl, const ImVec2& top_left, float box, ImU32 col);

void user(ImDrawList* dl, const ImVec2& top_left, float box, ImU32 col);
void mail(ImDrawList* dl, const ImVec2& top_left, float box, ImU32 col);
void lock(ImDrawList* dl, const ImVec2& top_left, float box, ImU32 col);
void eye(ImDrawList* dl, const ImVec2& top_left, float box, ImU32 col);
void eye_off(ImDrawList* dl, const ImVec2& top_left, float box, ImU32 col);
void check(ImDrawList* dl, const ImVec2& top_left, float box, ImU32 col);
void cross(ImDrawList* dl, const ImVec2& top_left, float box, ImU32 col);

void loader(ImDrawList* dl, const ImVec2& center, float box, ImU32 col, float angle);

void stroke_path(ImDrawList* dl, const char* d, const ImVec2& top_left, float box, ImU32 col,
                 float stroke_width, float fraction = 1.f);

namespace fa
{
enum class family
{
    solid,
    regular,
    brands,
};

[[nodiscard]] ImFont* font(family which = family::solid);

float draw(ImDrawList* dl, const char* glyph, const ImVec2& center, float size, ImU32 col,
           family which = family::solid);

float draw_at(ImDrawList* dl, const char* glyph, const ImVec2& top_left, float size, ImU32 col,
              family which = family::solid);

float width(const char* glyph, float size, family which = family::solid);

float ink_height(const char* glyph, float size, family which = family::solid);
}
}

struct ID3D11Device;
struct ID3D11DeviceContext;

namespace dll_injector::rounded_panel
{
[[nodiscard]] bool init(ID3D11Device* device, ID3D11DeviceContext* context);
void shutdown();

void draw(ImDrawList* draw_list, const ImVec2& min, const ImVec2& max, ImU32 fill, float radius);
}

namespace dll_injector
{

float text_width(ImFont* f, const char* s);
float text_width(ImFont* f, const char* s, const char* end);
void draw_text(ImDrawList* dl, ImFont* f, const ImVec2& pos, ImU32 col, const char* s,
               const char* end = nullptr);

int wrapped_line_count(ImFont* f, const char* s, float wrap_width);
void draw_text_wrapped(ImDrawList* dl, ImFont* f, const ImVec2& pos, ImU32 col, const char* s,
                       float wrap_width, float line_height);

template <typename F> void for_each_blur_tap(float blur, ImU32 col, F&& fn)
{
    constexpr int k_taps = 9;
    const float sigma = ImMax(blur * 0.85f, 0.01f);
    const float step = blur * 0.5f;

    float weights[k_taps];
    for (int i = 0; i < k_taps; i++)
    {
        const float d = (float)(i - k_taps / 2) * step;
        weights[i] = expf(-(d * d) / (2.f * sigma * sigma));
    }

    float total = 0.f;
    for (int y = 0; y < k_taps; y++)
        for (int x = 0; x < k_taps; x++)
            total += weights[x] * weights[y];

    const ImVec4 base = ImGui::ColorConvertU32ToFloat4(col);
    for (int ty = 0; ty < k_taps; ty++)
        for (int tx = 0; tx < k_taps; tx++)
        {
            const float w = (weights[tx] * weights[ty]) / total;
            if (w < 0.004f)
                continue;

            ImVec4 c = base;
            c.w *= w;
            fn(ImVec2((float)(tx - k_taps / 2) * step, (float)(ty - k_taps / 2) * step),
               ImGui::ColorConvertFloat4ToU32(c));
        }
}

void draw_text_blur(ImDrawList* dl, ImFont* f, const ImVec2& pos, ImU32 col, const char* s,
                    float blur);
void draw_text_wrapped_blur(ImDrawList* dl, ImFont* f, const ImVec2& pos, ImU32 col, const char* s,
                            float wrap_width, float line_height, float blur);

float draw_text_ellipsis(ImDrawList* dl, ImFont* f, const ImVec2& pos, ImU32 col, const char* s,
                         float max_width);

void claim_pointer();
bool pointer_claimed();

void backdrop_blur(ImDrawList* dl, const ImRect& rect, float radius, float rounding,
                   float alpha = 1.f);

void draw_text_tracked(ImDrawList* dl, ImFont* f, const ImVec2& pos, ImU32 col, const char* s,
                       float tracking);

void draw_border(ImDrawList* dl, const ImRect& box, float rounding, float width, ImU32 border,
                 ImU32 inner);

struct color_tween
{
    ImVec4 current{}, from{}, to{};
    float t = 0.f;
    bool seeded = false;

    ImU32 update(ImU32 target, float dt, float duration = 0.2f);
};

}

