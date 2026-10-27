#pragma once

#include "imgui.h"
#include "imgui_internal.h"

#include <memory>
#include <unordered_map>

namespace dll_injector::ui_runtime
{
inline float scale = 1.f;
inline bool fonts_dirty = false;
inline ImVec2 host_size{380.f, 300.f};

inline void set_scale(float value, bool rebuild_fonts)
{
    scale = value > 0.f ? value : 1.f;
    fonts_dirty = fonts_dirty || rebuild_fonts;
}

namespace detail
{
class animation_bucket_base
{
  public:
    virtual ~animation_bucket_base() = default;
    virtual void collect(int current_frame, int max_unused_frames) = 0;
    virtual void clear() noexcept = 0;
};

void register_animation_bucket(animation_bucket_base* bucket);

template <typename T> class animation_bucket final : public animation_bucket_base
{
  public:
    animation_bucket()
    {
        register_animation_bucket(this);
    }

    T* get(ImGuiID id, int current_frame)
    {
        entry& item = states_[id];
        if (!item.value)
            item.value = std::make_unique<T>();
        item.last_seen_frame = current_frame;
        return item.value.get();
    }

    void collect(int current_frame, int max_unused_frames) override
    {
        for (auto item = states_.begin(); item != states_.end();)
        {
            if (current_frame - item->second.last_seen_frame > max_unused_frames)
                item = states_.erase(item);
            else
                ++item;
        }
    }

    void clear() noexcept override
    {
        states_.clear();
    }

  private:
    struct entry
    {
        std::unique_ptr<T> value;
        int last_seen_frame = 0;
    };

    std::unordered_map<ImGuiID, entry> states_;
};
}

template <typename T> T* animation_state(ImGuiID id)
{
    static detail::animation_bucket<T> states;
    const ImGuiContext* context = ImGui::GetCurrentContext();
    return states.get(id, context ? ImGui::GetFrameCount() : 0);
}

void collect_animation_states(int max_unused_frames = 3600);
void clear_animation_states() noexcept;

inline void push_font(ImFont* font)
{
    ImGui::PushFont(font, font ? font->LegacySize : 0.f);
}

inline void pop_font()
{
    ImGui::PopFont();
}

void apply_style();
}

namespace dll_injector::mo
{

struct ease
{
    float x1, y1, x2, y2;
    float operator()(float t) const;
};

inline constexpr ease EASE_OUT{0.16f, 1.f, 0.3f, 1.f};
inline constexpr ease EASE_IN_OUT{0.77f, 0.f, 0.175f, 1.f};

inline constexpr ease EASE_OUT_NAMED{0.f, 0.f, 0.58f, 1.f};
inline constexpr ease EASE_IN_OUT_NAMED{0.42f, 0.f, 0.58f, 1.f};

inline constexpr ease EASE_STANDARD{0.4f, 0.f, 0.2f, 1.f};

struct spring_cfg
{
    float stiffness, damping, mass;
};

inline constexpr spring_cfg SPRING_PRESS{500.f, 30.f, 0.6f};
inline constexpr spring_cfg SPRING_SWAP{460.f, 30.f, 0.55f};
inline constexpr spring_cfg SPRING_LAYOUT{360.f, 32.f, 0.6f};

spring_cfg from_bounce(float duration, float bounce, float mass = 1.f);

struct spring
{
    float value = 0.f;
    float velocity = 0.f;
    bool seeded = false;

    void snap(float v)
    {
        value = v;
        velocity = 0.f;
        seeded = true;
    }
    float to(float target, const spring_cfg& cfg, float dt);
};

struct clock
{
    float elapsed = 0.f;

    void reset()
    {
        elapsed = 0.f;
    }
    void advance(float dt)
    {
        elapsed += dt;
    }
    float progress(float duration, float delay = 0.f) const;
    float eased(const ease& e, float duration, float delay = 0.f) const
    {
        return e(progress(duration, delay));
    }
    bool done(float duration, float delay = 0.f) const
    {
        return elapsed >= duration + delay;
    }
};

float keyframes(const float* values, int count, float t, float duration, const ease& e);

struct presence
{
    bool mounted = false;
    bool exiting = false;
    float in = 0.f;
    float out = 0.f;
    bool skip_enter = true;

    bool update(bool want, float dt, float exit_duration);
};

inline float lerp(float a, float b, float t)
{
    return a + (b - a) * t;
}
ImU32 mix(ImU32 a, ImU32 b, float t);
ImU32 with_alpha(ImU32 col, float alpha);
}

namespace dll_injector
{

inline ImU32 c_background = IM_COL32(0x15, 0x15, 0x15, 0xFF);
inline ImU32 c_foreground = IM_COL32(0xF2, 0xF2, 0xF2, 0xFF);
inline ImU32 c_card = IM_COL32(0x1C, 0x1C, 0x1C, 0xFF);
inline ImU32 c_muted_foreground = IM_COL32(0x86, 0x86, 0x86, 0xFF);
inline ImU32 c_border = IM_COL32(0xFF, 0xFF, 0xFF, 0x0D);
inline ImU32 c_border_strong = IM_COL32(0xFF, 0xFF, 0xFF, 0x1A);
inline ImU32 c_primary = IM_COL32(0xF2, 0xF2, 0xF2, 0xFF);
inline ImU32 c_primary_foreground = IM_COL32(0x15, 0x15, 0x15, 0xFF);

inline constexpr ImU32 c_destructive = IM_COL32(0xEE, 0x34, 0x3B, 0xFF);
inline constexpr ImU32 c_success = IM_COL32(0x00, 0xBD, 0x6C, 0xFF);
inline constexpr ImU32 c_amber_500 = IM_COL32(0xF9, 0x9C, 0x00, 0xFF);
inline constexpr ImU32 c_amber_400 = IM_COL32(0xFC, 0xBB, 0x00, 0xFF);

inline constexpr ImU32 c_emerald_400 = IM_COL32(0x34, 0xD3, 0x99, 0xFF);
inline constexpr ImU32 c_emerald_500 = IM_COL32(0x10, 0xB9, 0x81, 0xFF);
inline constexpr ImU32 c_emerald_600 = IM_COL32(0x05, 0x96, 0x69, 0xFF);

void set_dark(bool dark);
bool is_dark();

inline constexpr float text_xs = 12.f, leading_xs = 16.f;
inline constexpr float text_sm = 14.f, leading_sm = 20.f;
inline constexpr float text_base = 16.f, leading_base = 24.f;
inline constexpr float text_xl = 20.f, leading_xl = 28.f;

inline constexpr float tracking_tight = -0.025f;

inline constexpr float sp_1 = 4.f;
inline constexpr float sp_1_5 = 6.f;
inline constexpr float sp_2 = 8.f;
inline constexpr float sp_3 = 12.f;
inline constexpr float sp_3_5 = 14.f;
inline constexpr float sp_4 = 16.f;
inline constexpr float sp_5 = 20.f;
inline constexpr float sp_6 = 24.f;
inline constexpr float sp_10 = 40.f;
inline constexpr float sp_11 = 44.f;
inline constexpr float sp_12 = 48.f;

inline constexpr float max_w_sm = 384.f;
inline constexpr float rounded_3xl = 24.f;
inline constexpr float rounded_md = 6.f;

inline float px(float v)
{
    return v * ui_runtime::scale;
}
inline ImVec2 px(float x, float y)
{
    return ImVec2(x * ui_runtime::scale, y * ui_runtime::scale);
}

inline float line_top(ImFont* f, float line_height)
{
    return (line_height - (f ? f->LegacySize : 0.f)) * 0.5f;
}

ImFont* font_regular(float size);
ImFont* font_medium(float size);
ImFont* font_semibold(float size);
}

