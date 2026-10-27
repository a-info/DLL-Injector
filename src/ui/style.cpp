
#include "ui/style.h"

#include "Fonts/data.h"
#include "ui/text.h"

namespace dll_injector
{
ImFont* font_regular(float size)
{
    return fonts.get(geist_regular, size);
}

ImFont* font_medium(float size)
{
    return fonts.get(geist_medium, size);
}

ImFont* font_semibold(float size)
{
    return fonts.get(geist_semibold, size);
}

namespace
{
struct palette
{
    ImU32 background, foreground, card, muted_foreground;
    ImU32 border, border_strong;
};

constexpr palette k_light{
    IM_COL32(0xFC, 0xFC, 0xFC, 0xFF), IM_COL32(0x0B, 0x0B, 0x0B, 0xFF),
    IM_COL32(0xF5, 0xF5, 0xF5, 0xFF), IM_COL32(0x63, 0x63, 0x63, 0xFF),
    IM_COL32(0x0B, 0x0B, 0x0B, 0x0F), IM_COL32(0x0B, 0x0B, 0x0B, 0x1F),
};

constexpr palette k_dark{
    IM_COL32(0x15, 0x15, 0x15, 0xFF), IM_COL32(0xF2, 0xF2, 0xF2, 0xFF),
    IM_COL32(0x1C, 0x1C, 0x1C, 0xFF), IM_COL32(0x86, 0x86, 0x86, 0xFF),
    IM_COL32(0xFF, 0xFF, 0xFF, 0x0D), IM_COL32(0xFF, 0xFF, 0xFF, 0x1A),
};

bool g_dark = true;
}

bool is_dark()
{
    return g_dark;
}

void set_dark(bool dark)
{
    g_dark = dark;
    const palette& p = dark ? k_dark : k_light;

    c_background = p.background;
    c_foreground = p.foreground;
    c_card = p.card;
    c_muted_foreground = p.muted_foreground;
    c_border = p.border;
    c_border_strong = p.border_strong;

    c_primary = p.foreground;
    c_primary_foreground = p.background;
}
}


#include <math.h>

namespace dll_injector::mo
{
spring_cfg from_bounce(float duration, float bounce, float mass)
{
    const float z = ImClamp(1.f - bounce, 0.05f, 1.f);
    const float d = ImMax(duration, 0.01f);

    const float zz = ImMin(z, 0.9999f);
    const float w = -logf(0.001f * sqrtf(1.f - zz * zz) / zz) / (zz * d);

    return spring_cfg{w * w * mass, 2.f * zz * w * mass, mass};
}

float ease::operator()(float t) const
{
    if (t <= 0.f)
        return 0.f;
    if (t >= 1.f)
        return 1.f;

    const float ax = 3.f * x1 - 3.f * x2 + 1.f;
    const float bx = 3.f * x2 - 6.f * x1;
    const float cx = 3.f * x1;

    const float ay = 3.f * y1 - 3.f * y2 + 1.f;
    const float by = 3.f * y2 - 6.f * y1;
    const float cy = 3.f * y1;

    auto sample_x = [&](float u) { return ((ax * u + bx) * u + cx) * u; };
    auto sample_dx = [&](float u) { return (3.f * ax * u + 2.f * bx) * u + cx; };

    float u = t;
    for (int i = 0; i < 8; i++)
    {
        const float x = sample_x(u) - t;
        if (ImFabs(x) < 1e-6f)
            break;

        const float d = sample_dx(u);
        if (ImFabs(d) < 1e-6f)
            break;

        u -= x / d;
    }

    if (u < 0.f || u > 1.f)
    {
        float lo = 0.f, hi = 1.f;
        u = t;
        for (int i = 0; i < 20; i++)
        {
            const float x = sample_x(u);
            if (ImFabs(x - t) < 1e-6f)
                break;
            if (x < t)
                lo = u;
            else
                hi = u;
            u = (lo + hi) * 0.5f;
        }
    }

    return ((ay * u + by) * u + cy) * u;
}

float spring::to(float target, const spring_cfg& cfg, float dt)
{
    if (!seeded)
    {
        snap(target);
        return value;
    }

    if (dt <= 0.f)
        return value;

    dt = ImMin(dt, 0.1f);

    const int steps = ImMax(1, (int)ceilf(dt / 0.001f));
    const float h = dt / (float)steps;

    for (int i = 0; i < steps; i++)
    {
        const float accel = (-cfg.stiffness * (value - target) - cfg.damping * velocity) / cfg.mass;
        velocity += accel * h;
        value += velocity * h;
    }

    const float scale = ImMax(1.f, ImFabs(target));
    if (ImFabs(value - target) < 0.0005f * scale && ImFabs(velocity) < 0.005f * scale)
        snap(target);

    return value;
}

float clock::progress(float duration, float delay) const
{
    if (duration <= 0.f)
        return elapsed >= delay ? 1.f : 0.f;

    return ImClamp((elapsed - delay) / duration, 0.f, 1.f);
}

float keyframes(const float* values, int count, float t, float duration, const ease& e)
{
    if (count <= 0)
        return 0.f;
    if (count == 1)
        return values[0];

    const float progress = duration > 0.f ? ImClamp(t / duration, 0.f, 1.f) : 1.f;
    const float scaled = progress * (float)(count - 1);
    const int index = ImMin((int)scaled, count - 2);
    const float local = e(scaled - (float)index);

    return lerp(values[index], values[index + 1], local);
}

bool presence::update(bool want, float dt, float exit_duration)
{
    if (want)
    {
        if (!mounted)
        {
            mounted = true;
            in = skip_enter ? 1e6f : 0.f;
            exiting = false;
        }
        else if (exiting)
        {
            exiting = false;
            in = 0.f;
        }
    }
    else if (mounted && !exiting)
    {
        exiting = true;
        out = 0.f;
    }

    skip_enter = false;

    if (!mounted)
        return false;

    if (exiting)
    {
        out += dt;
        if (out >= exit_duration)
        {
            mounted = false;
            return false;
        }
    }
    else
    {
        in += dt;
    }

    return true;
}

ImU32 mix(ImU32 a, ImU32 b, float t)
{
    const ImVec4 ca = ImGui::ColorConvertU32ToFloat4(a);
    const ImVec4 cb = ImGui::ColorConvertU32ToFloat4(b);
    return ImGui::ColorConvertFloat4ToU32(ImLerp(ca, cb, ImClamp(t, 0.f, 1.f)));
}

ImU32 with_alpha(ImU32 col, float alpha)
{
    ImVec4 c = ImGui::ColorConvertU32ToFloat4(col);
    c.w *= ImClamp(alpha, 0.f, 1.f);
    return ImGui::ColorConvertFloat4ToU32(c);
}
}


#include <algorithm>
#include <cmath>
#include <vector>

namespace dll_injector::ui_runtime
{
namespace
{
std::vector<detail::animation_bucket_base*>& animation_buckets()
{
    static std::vector<detail::animation_bucket_base*> buckets;
    return buckets;
}

float scaled(float value)
{
    return std::round(value * scale);
}
}

void detail::register_animation_bucket(animation_bucket_base* bucket)
{
    if (!bucket)
        return;

    auto& buckets = animation_buckets();
    if (std::find(buckets.begin(), buckets.end(), bucket) == buckets.end())
        buckets.push_back(bucket);
}

void collect_animation_states(int max_unused_frames)
{
    if (!ImGui::GetCurrentContext() || max_unused_frames < 0)
        return;

    static int last_collection_frame = -1;
    const int current_frame = ImGui::GetFrameCount();
    if (last_collection_frame >= 0 && current_frame >= last_collection_frame &&
        current_frame - last_collection_frame < 120)
        return;

    last_collection_frame = current_frame;
    for (detail::animation_bucket_base* bucket : animation_buckets())
        bucket->collect(current_frame, max_unused_frames);
}

void clear_animation_states() noexcept
{
    for (detail::animation_bucket_base* bucket : animation_buckets())
        bucket->clear();
}

void apply_style()
{
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(scaled(10.f), scaled(10.f));
    style.ItemSpacing = ImVec2(scaled(10.f), scaled(10.f));
    style.WindowBorderSize = 0.f;
    style.ChildBorderSize = 0.f;
    style.FrameBorderSize = 0.f;
    style.FrameRounding = scaled(8.f);
    style.WindowRounding = scaled(14.f);
    style.ScrollbarSize = scaled(10.f);

    style.Colors[ImGuiCol_WindowBg] = ImColor(25, 25, 28).Value;
    style.Colors[ImGuiCol_ChildBg] = ImVec4(0.f, 0.f, 0.f, 0.f);
    style.Colors[ImGuiCol_Text] = ImColor(255, 255, 255).Value;
    style.Colors[ImGuiCol_TextDisabled] = ImColor(110, 110, 129).Value;
    style.Colors[ImGuiCol_FrameBg] = ImVec4(0.f, 0.f, 0.f, 0.f);
    style.Colors[ImGuiCol_FrameBgHovered] = ImVec4(0.f, 0.f, 0.f, 0.f);
    style.Colors[ImGuiCol_FrameBgActive] = ImVec4(0.f, 0.f, 0.f, 0.f);
    style.Colors[ImGuiCol_Border] = ImColor(35, 35, 44).Value;
    style.Colors[ImGuiCol_TextSelectedBg] = ImVec4(176.f / 255.f, 180.f / 255.f, 1.f, 0.28f);
    style.Colors[ImGuiCol_InputTextCursor] = ImColor(176, 180, 255).Value;
    style.Colors[ImGuiCol_NavCursor] = ImVec4(0.f, 0.f, 0.f, 0.f);
}
}

