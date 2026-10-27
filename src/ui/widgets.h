#pragma once

#include "imgui.h"
#include "imgui_internal.h"

#include <string>

#include "ui/shapes.h"
#include "ui/style.h"

namespace dll_injector
{
struct caret
{
    float alpha = 0.f;
    float offset = 0.f;
    float target = 0.f;
};

void draw_caret(ImDrawList* dl, caret& c, const ImRect& field, float height, bool active, ImU32 col,
                float alpha = 1.f);
}

namespace dll_injector
{
bool link(const char* id, ImDrawList* draw_list, ImFont* font, const ImVec2& pos, const char* text,
          ImU32 color, float alpha, bool underline = true);

bool link_span(const char* id, ImDrawList* draw_list, ImFont* font, const ImVec2& pos, float width,
               ImU32 color, float alpha);

enum icon_id
{
    icon_none = 0,
    icon_user,
    icon_mail,
    icon_lock
};

struct input_state
{
    dll_injector::caret caret;
    color_tween border_col, ring_col;
    mo::presence error_presence;
    std::string error_text;
    float shake = 1e6f;
    bool had_error = false;
    bool success_mounted = false;
    mo::clock success_draw;
    bool focused = false;

    mo::spring reveal_t, reveal_scale, reveal_hover;
    float reveal_pop = 1e6f;
};

struct input_desc
{
    const char* label = nullptr;
    const char* placeholder = nullptr;
    char* buf = nullptr;
    int buf_size = 0;
    icon_id left = icon_none;
    bool mask = false;
    bool reveal_toggle = false;
    bool* reveal = nullptr;
    const char* error = nullptr;
    bool success = false;
    bool disabled = false;
};

void input_update(input_state& state, const input_desc& description, float delta_time);
float input_height(const input_state& state);
bool input_draw(const char* id, input_state& state, const input_desc& description,
                const ImVec2& pos, float width, bool* out_blurred);

struct checkbox_state
{
    color_tween fill, border;
    mo::spring press;
    mo::presence mark;
    mo::clock mark_draw;
};

void checkbox_update(checkbox_state& state, bool checked, float delta_time);
bool checkbox_draw(const char* id, checkbox_state& state, bool* checked, const char* label,
                   const ImVec2& pos, bool disabled);

enum button_state
{
    btn_idle = 0,
    btn_loading,
    btn_success,
    btn_error
};

struct icon_slot
{
    mo::presence pres;
    mo::spring width, scale, opacity, blur;
    float exit_width = 0.f, exit_scale = 1.f, exit_opacity = 1.f, exit_blur = 0.f;
    bool exit_captured = false;
};

struct cascade_layer
{
    std::string text;
    bool exiting = false;
    float t = 0.f;
    mo::spring letter[64];
    bool live = false;
};

struct stateful_button_state
{
    mo::spring press;
    color_tween background;
    icon_slot loading, success, error;
    cascade_layer layers[2];
    mo::spring text_width;
    float spin = 0.f;
    int last_state = -1;
    std::string last_label;
};

void stateful_button_update(stateful_button_state& state, button_state status, const char* label,
                            float delta_time);
bool stateful_button_draw(const char* id, stateful_button_state& state, button_state status,
                          const ImVec2& pos, float width, bool disabled);
}

struct ImRect;

namespace dll_injector
{

inline constexpr float switch_w = 48.f;
inline constexpr float switch_h = 28.f;

bool switch_toggle(const char* id, const ImVec2& pos, bool* checked, const char* label = nullptr,
                   bool disabled = false);

enum tabs_variant
{
    tabs_pill = 0,
    tabs_underline,
    tabs_segment
};

float tabs_height(tabs_variant variant);
float tabs_width(const char* const* labels, int count, tabs_variant variant);

bool tabs(const char* id, const ImVec2& pos, const char* const* labels, int count, int* active,
          tabs_variant variant = tabs_pill);

inline constexpr float select_h = 38.f;

void select(const char* id, const ImVec2& pos, float width, const char* const* options, int count,
            int* value, const char* placeholder);

inline constexpr float slider_h = 40.f;
inline constexpr float k_slider_track_h = 10.f;

bool range_slider(const char* id, const ImVec2& pos, float width, float* value, float min_value,
                  float max_value, int ticks = 0);

float number_value(const char* id, float target, float duration = 1.2f);

enum badge_status
{
    badge_neutral = 0,
    badge_info,
    badge_warn,
    badge_bad,
    badge_good
};

float badge_width(const char* label, bool medium = false);
void badge(const char* id, ImDrawList* draw_list, const ImVec2& pos, const char* label,
           badge_status status = badge_neutral, bool medium = false, float alpha = 1.f);

inline constexpr float accordion_trigger_h = 54.f;

float accordion(const char* id, ImDrawList* draw_list, const ImVec2& pos, float width,
                const char* title, bool* open, float body_h, float alpha = 1.f,
                float* out_text_alpha = nullptr);

inline constexpr float otp_cell_w = 48.f;
inline constexpr float otp_cell_h = 56.f;
inline constexpr float otp_gap = 8.f;

enum otp_status
{
    otp_idle = 0,
    otp_error,
    otp_success
};

float otp_width(int length);

bool otp_input(const char* id, ImDrawList* draw_list, const ImVec2& pos, char* buf, int length,
               otp_status status = otp_idle, float alpha = 1.f);

enum toast_status
{
    toast_neutral = 0,
    toast_info,
    toast_loading,
    toast_success,
    toast_error
};

void toast(const char* title, const char* description, toast_status status = toast_neutral);
void toasts_draw(const ImRect& area, bool top_anchor = false);

void flush_overlays();

bool overlay_open();
}

