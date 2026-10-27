#include "features/injector_view.h"

#include "features/injector.h"

#include "assets/assets.h"
#include "core/config.h"
#include "platform/renderer.h"
#include "ui/widgets.h"
#include "ui/shapes.h"
#include "ui/style.h"

#include "Fonts/fa6_icons.h"
#include "Fonts/fa6_brands_icons.h"

#include "imgui.h"
#include "imgui_internal.h"

#include <d3d11.h>
#include <windows.h>
#include <commdlg.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace dll_injector
{
namespace
{

constexpr ImU32 k_accent = IM_COL32(0x14, 0xC6, 0xC6, 0xFF);
constexpr ImU32 k_accent_deep = IM_COL32(0x0E, 0x8F, 0x8F, 0xFF);
constexpr ImU32 k_accent_glow = IM_COL32(0x2A, 0xE6, 0xE6, 0xFF);
constexpr ImU32 k_card = IM_COL32(0x0E, 0x11, 0x14, 0xFF);
constexpr ImU32 k_card_edge = IM_COL32(0x22, 0x2C, 0x30, 0xFF);
constexpr ImU32 k_field = IM_COL32(0xFF, 0xFF, 0xFF, 0x08);
constexpr ImU32 k_field_edge = IM_COL32(0xFF, 0xFF, 0xFF, 0x14);
constexpr ImU32 k_hover = IM_COL32(0xFF, 0xFF, 0xFF, 0x0E);
constexpr ImU32 k_text = IM_COL32(0xE8, 0xF2, 0xF2, 0xFF);
constexpr ImU32 k_text_muted = IM_COL32(0x93, 0xA8, 0xA8, 0xFF);
constexpr ImU32 k_danger = IM_COL32(0xEE, 0x34, 0x3B, 0xFF);
constexpr ImU32 k_on_accent = IM_COL32(0x04, 0x16, 0x18, 0xFF);

constexpr float k_card_w = 500.f;
constexpr float k_card_h = 440.f;
constexpr float k_round = 18.f;
constexpr float k_pad = 20.f;

struct win_entry
{
    HWND hwnd = nullptr;
    std::string title;
    DWORD pid = 0;
};

struct button_anim
{
    color_tween bg;
    color_tween fg;
    mo::spring press;
};

struct injector_ui_state
{
    bool dark_seeded = false;
    mo::clock enter;
    float enter_dt = 0.f;

    char process_name[128] = {};
    DWORD target_pid = 0;
    std::string target_arch;
    std::string target_path;
    input_state in_process;

    std::vector<std::string> dlls;
    std::set<int> selected_dlls;
    int select_anchor = -1;
    float dll_scroll = 0.f;

    bool modal_open = false;
    int modal_tab = 0;
    char modal_search[128] = {};
    input_state in_search;
    int modal_sel = -1;
    float modal_scroll = 0.f;
    std::vector<injector::proc_entry> procs;
    std::vector<win_entry> wins;
    mo::presence modal_presence;
    mo::spring modal_scale;

    float refresh_timer = 0.f;

    bool busy = false;
};

injector_ui_state& ui()
{
    static injector_ui_state s;
    return s;
}

std::string utf8_lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

std::wstring utf8_to_wide(const std::string& s)
{
    if (s.empty())
        return {};
    const int need = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (need <= 0)
        return {};
    std::wstring w((size_t)need - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), need);
    return w;
}

std::string wide_to_utf8(const wchar_t* w)
{
    const int need = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string u8((size_t)(need > 0 ? need - 1 : 0), '\0');
    if (need > 0)
        WideCharToMultiByte(CP_UTF8, 0, w, -1, u8.data(), need, nullptr, nullptr);
    return u8;
}

bool browse_for_dlls(HWND owner, std::vector<std::string>& outs)
{
    std::vector<wchar_t> buf(32768, L'\0');
    if (!outs.empty())
    {
        const size_t slash = outs.back().find_last_of("\\/");
        if (slash != std::string::npos)
        {
            const std::wstring dir = utf8_to_wide(outs.back().substr(0, slash + 1));
            if (dir.size() < buf.size())
                wcscpy_s(buf.data(), buf.size(), dir.c_str());
        }
    }

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"Dynamic libraries\0*.dll\0All files\0*.*\0";
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = (DWORD)buf.size();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR |
                OFN_ALLOWMULTISELECT | OFN_EXPLORER;
    ofn.lpstrDefExt = L"dll";

    if (!GetOpenFileNameW(&ofn))
        return false;

    size_t pos = 0;
    const std::wstring first = buf.data();
    pos += first.size() + 1;
    const wchar_t* rest = buf.data() + pos;
    if (rest[0] == L'\0')
    {
        outs.push_back(wide_to_utf8(first.c_str()));
        return true;
    }

    std::wstring dir = first;
    if (!dir.empty() && dir.back() != L'\\')
        dir += L'\\';
    while (*rest)
    {
        const std::wstring name = rest;
        if (name.empty())
            break;
        outs.push_back(wide_to_utf8((dir + name).c_str()));
        rest += name.size() + 1;
    }
    return true;
}

std::string filename_only(const std::string& path)
{
    const size_t slash = path.find_last_of("\\/");
    return (slash == std::string::npos) ? path : path.substr(slash + 1);
}

void refresh_procs()
{
    injector_ui_state& s = ui();
    s.procs = injector::enumerate();
}

bool lock_proc_by_name(const char* name)
{
    injector_ui_state& s = ui();
    const std::string needle = utf8_lower(name ? name : "");
    if (needle.empty())
        return false;
    std::string with_ext = needle;
    if (with_ext.size() < 4 || with_ext.compare(with_ext.size() - 4, 4, ".exe") != 0)
        with_ext += ".exe";

    for (const auto& pr : s.procs)
    {
        const std::string lname = utf8_lower(pr.utf8_name);
        if (lname == needle || lname == with_ext)
        {
            s.target_pid = pr.pid;
            strncpy_s(s.process_name, pr.utf8_name.c_str(), _TRUNCATE);
            s.target_arch = pr.bit64 ? "x64" : "x86";
            s.target_path = pr.utf8_path;
            return true;
        }
    }
    return false;
}

BOOL CALLBACK enum_window_proc(HWND hwnd, LPARAM lparam)
{
    if (!IsWindowVisible(hwnd))
        return TRUE;
    const int len = GetWindowTextLengthW(hwnd);
    if (len <= 0)
        return TRUE;

    std::wstring w((size_t)len + 1, L'\0');
    GetWindowTextW(hwnd, w.data(), len + 1);
    w.resize((size_t)len);

    const int need = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string u8((size_t)(need > 0 ? need - 1 : 0), '\0');
    if (need > 0)
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, u8.data(), need, nullptr, nullptr);

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);

    auto* out = reinterpret_cast<std::vector<win_entry>*>(lparam);
    out->push_back({hwnd, u8, pid});
    return TRUE;
}

void refresh_windows()
{
    injector_ui_state& s = ui();
    s.wins.clear();
    EnumWindows(enum_window_proc, reinterpret_cast<LPARAM>(&s.wins));
}


ID3D11Device* g_device = nullptr;
ID3D11DeviceContext* g_context = nullptr;

std::vector<std::string> g_drop_queue;

constexpr int k_icon_side = 32;

using icon_srv = Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>;

icon_srv make_icon_texture(const std::wstring& wpath)
{
    if (!g_device || !g_context || wpath.empty())
        return {};

    HICON icon = nullptr;
    if (ExtractIconExW(wpath.c_str(), 0, &icon, nullptr, 1) == 0 || !icon)
        ExtractIconExW(wpath.c_str(), 0, nullptr, &icon, 1);
    if (!icon)
        return {};

    std::vector<unsigned char> rgba;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = k_icon_side;
    bi.bmiHeader.biHeight = -k_icon_side;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dib && bits)
    {
        HGDIOBJ old = SelectObject(mem, dib);
        memset(bits, 0, (size_t)k_icon_side * k_icon_side * 4);
        DrawIconEx(mem, 0, 0, icon, k_icon_side, k_icon_side, 0, nullptr, DI_NORMAL);
        SelectObject(mem, old);

        const unsigned char* src = static_cast<const unsigned char*>(bits);
        rgba.resize((size_t)k_icon_side * k_icon_side * 4);
        bool any_alpha = false;
        for (int i = 0; i < k_icon_side * k_icon_side; i++)
        {
            const unsigned char b = src[i * 4 + 0];
            const unsigned char g = src[i * 4 + 1];
            const unsigned char r = src[i * 4 + 2];
            const unsigned char a = src[i * 4 + 3];
            if (a)
                any_alpha = true;
            rgba[i * 4 + 0] = r;
            rgba[i * 4 + 1] = g;
            rgba[i * 4 + 2] = b;
            rgba[i * 4 + 3] = a;
        }
        if (!any_alpha)
        {
            for (int i = 0; i < k_icon_side * k_icon_side; i++)
            {
                const bool colored = rgba[i * 4 + 0] || rgba[i * 4 + 1] || rgba[i * 4 + 2];
                rgba[i * 4 + 3] = colored ? 255 : 0;
            }
        }
    }
    if (dib)
        DeleteObject(dib);
    if (mem)
        DeleteDC(mem);
    if (screen)
        ReleaseDC(nullptr, screen);
    DestroyIcon(icon);

    if (rgba.empty())
        return {};
    return dx11::create_rgba_texture(g_device, g_context, rgba.data(), k_icon_side, k_icon_side);
}

ImTextureID icon_for_path(const std::string& utf8_path)
{
    if (utf8_path.empty())
        return ImTextureID_Invalid;

    static std::unordered_map<std::string, icon_srv> cache;
    auto it = cache.find(utf8_path);
    if (it == cache.end())
        it = cache.emplace(utf8_path, make_icon_texture(utf8_to_wide(utf8_path))).first;

    const icon_srv& srv = it->second;
    return srv ? reinterpret_cast<ImTextureID>(srv.Get()) : ImTextureID_Invalid;
}

std::string path_for_pid(DWORD pid)
{
    for (const auto& pr : ui().procs)
        if (pr.pid == pid)
            return pr.utf8_path;
    return {};
}

std::string query_image_path(DWORD pid)
{
    std::string out;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (h)
    {
        wchar_t buf[1024];
        DWORD chars = ARRAYSIZE(buf);
        if (QueryFullProcessImageNameW(h, 0, buf, &chars))
        {
            const int need =
                WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
            if (need > 0)
            {
                out.assign((size_t)need - 1, '\0');
                WideCharToMultiByte(CP_UTF8, 0, buf, -1, out.data(), need, nullptr, nullptr);
            }
        }
        CloseHandle(h);
    }
    return out;
}


void fill_round(ImDrawList* dl, const ImRect& r, ImU32 col, float rad)
{
    dl->AddRectFilled(r.Min, r.Max, col, px(rad));
}

void stroke_round(ImDrawList* dl, const ImRect& r, ImU32 col, float rad, float w = 1.f)
{
    dl->AddRect(ImVec2(r.Min.x + px(0.5f), r.Min.y + px(0.5f)),
                ImVec2(r.Max.x - px(0.5f), r.Max.y - px(0.5f)), col, px(rad), ImDrawFlags_None,
                px(w));
}

void label_text(ImDrawList* dl, const ImVec2& at, const char* s, ImU32 col, bool caps = false,
                const char* glyph = nullptr, icons::fa::family face = icons::fa::family::solid)
{
    ImFont* f = font_semibold(10.f);
    ImVec2 origin = at;
    if (glyph != nullptr)
    {
        const float ih = px(11.f);
        const float iw = icons::fa::width(glyph, ih, face);
        icons::fa::draw(dl, glyph, ImVec2(origin.x + iw * 0.5f, origin.y + px(7.f)), ih, col, face);
        origin.x += iw + px(5.f);
    }

    if (caps)
        draw_text_tracked(dl, f, origin, col, s, px(1.2f));
    else
        draw_text(dl, f, origin, col, s);
}

enum button_kind
{
    btn_solid = 0,
    btn_outline,
    btn_outline_danger
};

bool g_block_main_input = false;

bool press_rect(const ImRect& box, ImGuiID id, bool* hovered, bool* held)
{
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    if (win->SkipItems || g_block_main_input)
    {
        *hovered = false;
        *held = false;
        return false;
    }
    ImGui::SetCursorScreenPos(box.Min);
    ImGui::ItemSize(ImVec2(0.f, 0.f));
    ImGui::ItemAdd(box, id);
    return ImGui::ButtonBehavior(box, id, hovered, held, ImGuiButtonFlags_None);
}

bool anim_button(ImDrawList* dl, const char* id, const ImRect& box, const char* text,
                 button_kind kind, bool enabled = true, float font_size = 13.f,
                 const char* glyph = nullptr,
                 icons::fa::family face = icons::fa::family::solid)
{
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    const ImGuiID item_id = win->GetID(id);
    button_anim& st = *ui_runtime::animation_state<button_anim>(item_id);

    const float dt = ImGui::GetIO().DeltaTime;

    bool hovered = false, held = false;
    bool pressed = false;
    if (enabled)
        pressed = press_rect(box, item_id, &hovered, &held);

    const float press = st.press.to(held && hovered ? 1.f : 0.f, mo::SPRING_PRESS, dt);

    ImU32 target_bg = 0;
    ImU32 target_border = 0;
    ImU32 target_fg = k_text;
    if (kind == btn_solid)
    {
        target_bg = !enabled ? mo::with_alpha(k_accent, 0.16f)
                             : (hovered ? k_accent_glow : k_accent);
        target_fg = enabled ? k_on_accent : k_text_muted;
    }
    else if (kind == btn_outline)
    {
        target_bg = hovered && enabled ? mo::with_alpha(k_accent, 0.16f) : 0u;
        target_border = enabled ? mo::with_alpha(k_accent, 0.7f) : mo::with_alpha(k_text_muted, 0.3f);
        target_fg = enabled ? k_text : k_text_muted;
    }
    else
    {
        target_bg = hovered && enabled ? mo::with_alpha(k_danger, 0.16f) : 0u;
        target_border = enabled ? mo::with_alpha(k_danger, 0.7f) : mo::with_alpha(k_text_muted, 0.3f);
        target_fg = enabled ? k_danger : k_text_muted;
    }
    if (!enabled)
        target_fg = k_text_muted;

    const ImU32 bg = st.bg.update(target_bg, dt, 0.14f);
    const ImU32 fg = st.fg.update(target_fg, dt, 0.14f);

    const float scale = 1.f - 0.025f * press;
    const ImVec2 c = box.GetCenter();
    const ImVec2 half((box.GetWidth() * 0.5f) * scale, (box.GetHeight() * 0.5f) * scale);
    const ImRect drawn(c - half, c + half);
    const float rad = box.GetHeight() * 0.32f;

    if (bg != 0)
        fill_round(dl, drawn, bg, rad);
    if (kind != btn_solid)
        stroke_round(dl, drawn, target_border, rad);

    ImFont* f = font_medium(font_size);
    const float tw = text_width(f, text);
    float x = c.x - tw * 0.5f;

    if (glyph != nullptr)
    {
        const float ih = px(font_size + 1.f);
        const float iw = icons::fa::width(glyph, ih, face);
        const float gap = px(7.f);
        x = c.x - (iw + gap + tw) * 0.5f;
        icons::fa::draw(dl, glyph, ImVec2(x + iw * 0.5f, c.y), ih, fg, face);
        x += iw + gap;
    }

    draw_text(dl, f, ImVec2(x, c.y - f->LegacySize * 0.5f), fg, text);

    return pressed;
}


enum icon_tone
{
    tone_neutral = 0,
    tone_danger
};

bool icon_button(ImDrawList* dl, const char* id, const ImRect& box, int kind, icon_tone tone)
{
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    const ImGuiID iid = win->GetID(id);
    button_anim& st = *ui_runtime::animation_state<button_anim>(iid);
    const float dt = ImGui::GetIO().DeltaTime;

    bool hov = false, held = false;
    const bool pressed = press_rect(box, iid, &hov, &held);
    const float press = st.press.to(held && hov ? 1.f : 0.f, mo::SPRING_PRESS, dt);

    const ImU32 bg_target =
        hov ? (tone == tone_danger ? mo::with_alpha(k_danger, 0.20f)
                                   : mo::with_alpha(k_text, 0.10f))
            : 0u;
    const ImU32 bg = st.bg.update(bg_target, dt, 0.15f);

    const float scale = 1.f - 0.10f * press;
    const ImVec2 c = box.GetCenter();
    const ImVec2 half(box.GetWidth() * 0.5f * scale, box.GetHeight() * 0.5f * scale);
    const ImRect drawn(c - half, c + half);
    const float rad = drawn.GetHeight() * 0.32f;

    if (bg != 0)
        fill_round(dl, drawn, bg, rad);

    const bool danger = (tone == tone_danger);
    const ImU32 icol = danger ? (hov ? k_danger : mo::with_alpha(k_text_muted, 0.9f))
                              : (hov ? k_text : k_text_muted);

    icons::fa::draw(dl, kind == 1 ? ICON_FA_XMARK : ICON_FA_MINUS, c, px(13.f), icol);

    if (hov)
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

    return pressed;
}

void draw_title_bar(ImDrawList* dl, const ImRect& card)
{
    injector_ui_state& s = ui();
    const float a = s.enter.eased(mo::EASE_OUT, 0.28f, 0.f);

    const float chip = px(26.f);
    const ImVec2 logo(card.Min.x + px(k_pad), card.Min.y + (px(48.f) - chip) * 0.5f);
    const ImRect logo_box(logo, logo + ImVec2(chip, chip));
    fill_round(dl, logo_box, mo::with_alpha(k_accent, a), 8.f);
    icons::fa::draw(dl, ICON_FA_SYRINGE, logo_box.GetCenter(), chip * 0.58f,
                    mo::with_alpha(k_on_accent, a));

    ImFont* tf = font_semibold(16.f);
    const ImVec2 title_at(logo_box.Max.x + px(10.f),
                          card.Min.y + px(12.f) + line_top(tf, px(leading_base)));
    draw_text(dl, tf, title_at, mo::with_alpha(k_text, a), product_info::name);

    static const std::string version = std::string("v") + product_info::version;
    ImFont* vf = font_medium(10.f);
    draw_text(dl, vf,
              ImVec2(title_at.x + text_width(tf, product_info::name) + px(7.f),
                     title_at.y + (tf->LegacySize - vf->LegacySize) * 0.5f),
              mo::with_alpha(k_text_muted, a * 0.85f), version.c_str());

    const float btn = px(30.f);
    const float gap = px(6.f);
    const float right = card.Max.x - px(k_pad);
    const float cy = card.Min.y + (px(48.f) - btn) * 0.5f;

    const ImRect close_box(ImVec2(right - btn, cy), ImVec2(right, cy + btn));
    const ImRect min_box(ImVec2(right - btn * 2.f - gap, cy),
                         ImVec2(right - btn - gap, cy + btn));

    if (icon_button(dl, "win_min", min_box, 0, tone_neutral))
        ::ShowWindow(::GetActiveWindow(), SW_MINIMIZE);
    if (icon_button(dl, "win_close", close_box, 1, tone_danger))
        ::PostMessageW(::GetActiveWindow(), WM_CLOSE, 0, 0);
}

void draw_dll_list(ImDrawList* dl, const ImRect& box)
{
    injector_ui_state& s = ui();
    fill_round(dl, box, k_field, 12.f);
    stroke_round(dl, box, k_field_edge, 12.f);

    const float row_h = px(38.f);
    const float content_h = row_h * (float)s.dlls.size();
    const float max_scroll = ImMax(0.f, content_h - box.GetHeight() + px(8.f));
    if (box.Contains(ImGui::GetIO().MousePos))
        s.dll_scroll -= ImGui::GetIO().MouseWheel * px(60.f);
    s.dll_scroll = ImClamp(s.dll_scroll, 0.f, max_scroll);

    dl->PushClipRect(box.Min, box.Max, true);
    if (s.dlls.empty())
    {
        ImFont* ef = font_regular(12.f);
        const char* hint = "No dlls queued — click Add DLL";
        const float hw = text_width(ef, hint);
        const ImVec2 hint_at(box.Min.x + (box.GetWidth() - hw) * 0.5f,
                             box.Min.y + box.GetHeight() * 0.5f - ef->LegacySize * 0.5f + px(12.f));
        const float ib = px(22.f);
        icons::fa::draw(dl, ICON_FA_INBOX,
                        ImVec2(hint_at.x + hw * 0.5f, hint_at.y - px(10.f) - ib * 0.34f), ib,
                        mo::with_alpha(k_text_muted, 0.55f));
        draw_text(dl, ef, hint_at, k_text_muted, hint);
    }
    float y = box.Min.y + px(4.f) - s.dll_scroll;
    for (int i = 0; i < (int)s.dlls.size(); i++, y += row_h)
    {
        const ImRect row(ImVec2(box.Min.x + px(4.f), y), ImVec2(box.Max.x - px(4.f), y + row_h));
        if (row.Max.y < box.Min.y || row.Min.y > box.Max.y)
            continue;

        const bool sel = (s.selected_dlls.count(i) != 0);
        ImGuiWindow* win = ImGui::GetCurrentWindow();
        const ImGuiID rid = win->GetID((void*)(intptr_t)i);
        bool hovered = false, held = false;
        if (press_rect(row, rid, &hovered, &held))
        {
            const ImGuiIO& io = ImGui::GetIO();
            if (io.KeyCtrl)
            {
                if (s.selected_dlls.erase(i) == 0)
                    s.selected_dlls.insert(i);
                s.select_anchor = i;
            }
            else if (io.KeyShift && s.select_anchor >= 0)
            {
                s.selected_dlls.clear();
                for (int k = ImMin(s.select_anchor, i); k <= ImMax(s.select_anchor, i); k++)
                    s.selected_dlls.insert(k);
            }
            else
            {
                s.selected_dlls.clear();
                s.selected_dlls.insert(i);
                s.select_anchor = i;
            }
        }

        if (sel)
        {
            fill_round(dl, row, mo::with_alpha(k_accent, 0.22f), 8.f);
            stroke_round(dl, row, mo::with_alpha(k_accent, 0.8f), 8.f);
        }
        else if (hovered)
        {
            fill_round(dl, row, k_hover, 8.f);
        }

        ImFont* nf = font_medium(12.f);
        const std::string name = filename_only(s.dlls[i]);
        const float ig = px(14.f);
        const float iw = icons::fa::width(ICON_FA_FILE_CODE, ig);
        icons::fa::draw(dl, ICON_FA_FILE_CODE, ImVec2(row.Min.x + px(12.f) + iw * 0.5f,
                                                      row.GetCenter().y),
                        ig, sel ? k_accent_glow : mo::with_alpha(k_text_muted, 0.85f));
        draw_text(dl, nf,
                  ImVec2(row.Min.x + px(12.f) + iw + px(8.f),
                         row.GetCenter().y - nf->LegacySize * 0.5f),
                  sel ? k_text : k_text_muted, name.c_str());
        if (sel)
            icons::fa::draw(dl, ICON_FA_CIRCLE_CHECK,
                            ImVec2(row.Max.x - px(14.f), row.GetCenter().y), px(13.f),
                            k_accent_glow);
    }
    dl->PopClipRect();
}

void draw_modal(ImDrawList* dl, const ImRect& card)
{
    injector_ui_state& s = ui();

    g_block_main_input = false;

    const bool want = s.modal_open;
    if (!s.modal_presence.update(want, s.enter_dt, 0.16f))
        return;
    const bool exiting = s.modal_presence.exiting;
    const float p = mo::EASE_OUT(
        ImClamp((exiting ? s.modal_presence.out : s.modal_presence.in) / 0.16f, 0.f, 1.f));
    const float alpha = exiting ? 1.f - p : p;

    dl->AddRectFilled(card.Min, card.Max, mo::with_alpha(IM_COL32(0x05, 0x04, 0x0A, 0xFF), 0.6f * alpha),
                      px(k_round));

    const float mw = px(340.f);
    const float mh = px(372.f);
    const ImVec2 center = card.GetCenter();
    const float sc = mo::lerp(0.92f, 1.f, alpha);
    const ImVec2 half(mw * 0.5f * sc, mh * 0.5f * sc);
    const ImRect panel(center - half, center + half);

    rounded_panel::draw(dl, panel.Min, panel.Max, mo::with_alpha(k_card, alpha), px(14.f));
    stroke_round(dl, panel, mo::with_alpha(k_card_edge, alpha), 14.f);

    ImFont* hf = font_semibold(14.f);
    const float hg = px(15.f);
    const float hgw = icons::fa::width(ICON_FA_MAGNET, hg);
    const float hx = panel.Min.x + px(16.f);
    const float hy = panel.Min.y + px(14.f) + line_top(hf, px(leading_base));
    icons::fa::draw(dl, ICON_FA_MAGNET, ImVec2(hx + hgw * 0.5f, hy + hf->LegacySize * 0.5f), hg,
                    mo::with_alpha(k_accent_glow, alpha));
    draw_text(dl, hf, ImVec2(hx + hgw + px(8.f), hy), mo::with_alpha(k_text, alpha),
              "Select Running Process");

    const float cb = px(28.f);
    const ImRect close_box(ImVec2(panel.Max.x - px(14.f) - cb, panel.Min.y + px(12.f)),
                           ImVec2(panel.Max.x - px(14.f), panel.Min.y + px(12.f) + cb));
    if (icon_button(dl, "modal_close", close_box, 1, tone_danger))
        s.modal_open = false;

    const float tab_y = panel.Min.y + px(48.f);
    const float tab_w = px(120.f);
    const float tab_h = px(30.f);
    const ImRect tab1(panel.Min.x + px(16.f), tab_y, panel.Min.x + px(16.f) + tab_w,
                      tab_y + tab_h);
    const ImRect tab2(tab1.Max.x + px(8.f), tab_y, tab1.Max.x + px(8.f) + tab_w, tab_y + tab_h);

    auto draw_tab = [&](const ImRect& box, const char* text, int index, const char* glyph,
                        icons::fa::family face = icons::fa::family::solid) {
        const bool active = (s.modal_tab == index);
        if (active)
            fill_round(dl, box, k_accent, 8.f);
        stroke_round(dl, box, active ? k_accent : mo::with_alpha(k_text_muted, 0.3f * alpha), 8.f);
        ImFont* f = font_medium(12.f);
        const float tw = text_width(f, text);
        const ImU32 col = active ? k_on_accent : mo::with_alpha(k_text_muted, alpha);
        float x = box.GetCenter().x - tw * 0.5f;
        if (glyph != nullptr)
        {
            const float ih = px(12.f);
            const float iw = icons::fa::width(glyph, ih, face);
            const ImVec2 c = box.GetCenter();
            x = c.x - (iw + px(6.f) + tw) * 0.5f;
            icons::fa::draw(dl, glyph, ImVec2(x + iw * 0.5f, c.y), ih, col, face);
            x += iw + px(6.f);
        }
        draw_text(dl, f, ImVec2(x, box.GetCenter().y - f->LegacySize * 0.5f), col, text);
        ImGuiWindow* win = ImGui::GetCurrentWindow();
        bool hov = false, held = false;
        if (press_rect(box, win->GetID(text), &hov, &held))
        {
            s.modal_tab = index;
            s.modal_scroll = 0.f;
            s.modal_sel = -1;
            if (index == 1)
                refresh_windows();
        }
    };
    draw_tab(tab1, "Process List", 0, ICON_FA_LIST_UL);
    draw_tab(tab2, "Window List", 1, ICON_FA_WINDOWS, icons::fa::family::brands);

    const float search_y = tab_y + tab_h + px(12.f);
    input_desc sd;
    sd.label = nullptr;
    sd.placeholder = "Filter by name...";
    sd.buf = s.modal_search;
    sd.buf_size = IM_ARRAYSIZE(s.modal_search);
    input_update(s.in_search, sd, s.enter_dt);
    input_draw("proc_search", s.in_search, sd, ImVec2(panel.Min.x + px(16.f), search_y - px(26.f)),
               panel.GetWidth() - px(32.f), nullptr);

    const float list_top = search_y + px(44.f) + px(10.f);
    const float list_bottom = panel.Max.y - px(52.f);
    const ImRect list_box(panel.Min.x + px(16.f), list_top, panel.Max.x - px(16.f), list_bottom);
    fill_round(dl, list_box, k_field, 10.f);
    stroke_round(dl, list_box, k_field_edge, 10.f);

    const std::string needle = utf8_lower(s.modal_search);
    const float row_h = px(28.f);

    int total = 0;
    if (s.modal_tab == 0)
        for (const auto& pr : s.procs)
            if (needle.empty() || utf8_lower(pr.utf8_name).find(needle) != std::string::npos)
                total++;
    else
        for (const auto& wn : s.wins)
            if (needle.empty() || utf8_lower(wn.title).find(needle) != std::string::npos)
                total++;

    const float content_h = row_h * (float)total;
    const float max_scroll = ImMax(0.f, content_h - list_box.GetHeight() + px(4.f));
    if (list_box.Contains(ImGui::GetIO().MousePos))
        s.modal_scroll -= ImGui::GetIO().MouseWheel * px(60.f);
    s.modal_scroll = ImClamp(s.modal_scroll, 0.f, max_scroll);

    dl->PushClipRect(list_box.Min, list_box.Max, true);
    float y = list_box.Min.y + px(2.f) - s.modal_scroll;
    int vis = 0;
    ImGuiWindow* win = ImGui::GetCurrentWindow();

    auto row = [&](const char* name, DWORD pid, int kind_index, const std::string& path) {
        const ImRect r(list_box.Min.x + px(2.f), y, list_box.Max.x - px(2.f), y + row_h);
        if (r.Max.y >= list_box.Min.y && r.Min.y <= list_box.Max.y)
        {
            const bool sel = (s.modal_sel == vis);
            bool hov = false, held = false;
            if (press_rect(r, win->GetID((void*)(intptr_t)(kind_index * 100000 + vis)),
                           &hov, &held))
                s.modal_sel = vis;
            if (sel)
                fill_round(dl, r, mo::with_alpha(k_accent, 0.28f), 6.f);
            else if (hov)
                fill_round(dl, r, k_hover, 6.f);

            const float chip = px(20.f);
            const ImVec2 at(r.Min.x + px(8.f), r.GetCenter().y - chip * 0.5f);
            const ImTextureID tex = icon_for_path(path);
            if (tex != ImTextureID_Invalid)
            {
                avatars::draw(dl, tex, at, chip, alpha, 5.f);
            }
            else
            {
                fill_round(dl, ImRect(at, at + ImVec2(chip, chip)),
                           sel ? mo::with_alpha(k_accent, 0.28f) : k_hover, 6.f);
                icons::fa::draw(dl, ICON_FA_CUBE, at + ImVec2(chip * 0.5f, chip * 0.5f), px(12.f),
                                sel ? k_accent_glow : mo::with_alpha(k_text_muted, alpha));
            }

            char line[300];
            ImFormatString(line, IM_ARRAYSIZE(line), "%s (%lu)", name, (unsigned long)pid);
            ImFont* nf = font_regular(12.f);
            draw_text(dl, nf, ImVec2(at.x + chip + px(9.f), r.GetCenter().y - nf->LegacySize * 0.5f),
                      sel ? k_text : mo::with_alpha(k_text_muted, alpha), line);

            if (sel)
                icons::fa::draw(dl, ICON_FA_CIRCLE_CHECK,
                                ImVec2(r.Max.x - px(13.f), r.GetCenter().y), px(12.f),
                                mo::with_alpha(k_accent_glow, alpha));
        }
        y += row_h;
        vis++;
    };

    if (s.modal_tab == 0)
    {
        int idx = 0;
        for (const auto& pr : s.procs)
        {
            if (!needle.empty() && utf8_lower(pr.utf8_name).find(needle) == std::string::npos)
            {
                idx++;
                continue;
            }
            row(pr.utf8_name.c_str(), pr.pid, idx, pr.utf8_path);
        }
    }
    else
    {
        int idx = 0;
        for (const auto& wn : s.wins)
        {
            if (!needle.empty() && utf8_lower(wn.title).find(needle) == std::string::npos)
            {
                idx++;
                continue;
            }
            row(wn.title.c_str(), wn.pid, idx, path_for_pid(wn.pid));
        }
    }
    dl->PopClipRect();

    const float fb_w = px(84.f);
    const float fb_h = px(32.f);
    const ImRect close_btn(panel.Max.x - px(16.f) - fb_w, panel.Max.y - px(16.f) - fb_h,
                           panel.Max.x - px(16.f), panel.Max.y - px(16.f));
    const ImRect select_btn(close_btn.Min.x - px(8.f) - fb_w, close_btn.Min.y, close_btn.Min.x - px(8.f),
                            close_btn.Max.y);

    char foot[64];
    ImFormatString(foot, IM_ARRAYSIZE(foot), "Showing %d / %d %s", total,
                   s.modal_tab == 0 ? (int)s.procs.size() : (int)s.wins.size(),
                   s.modal_tab == 0 ? "processes" : "windows");
    ImFont* ff = font_regular(11.f);
    const float foot_x = panel.Min.x + px(16.f);
    const float avail = select_btn.Min.x - px(8.f) - foot_x;
    const char* k_dots = "...";
    if (text_width(ff, foot) > avail)
    {
        int len = static_cast<int>(strlen(foot));
        while (len > 1 && text_width(ff, foot, foot + len) + text_width(ff, k_dots) > avail)
            len--;
        draw_text(dl, ff, ImVec2(foot_x, panel.Max.y - px(34.f) + line_top(ff, px(leading_sm))),
                  mo::with_alpha(k_text_muted, alpha), foot, foot + len);
        draw_text(dl, ff,
                  ImVec2(foot_x + text_width(ff, foot, foot + len),
                         panel.Max.y - px(34.f) + line_top(ff, px(leading_sm))),
                  mo::with_alpha(k_text_muted, alpha), k_dots);
    }
    else
    {
        draw_text(dl, ff, ImVec2(foot_x, panel.Max.y - px(34.f) + line_top(ff, px(leading_sm))),
                  mo::with_alpha(k_text_muted, alpha), foot);
    }

    if (anim_button(dl, "modal_cancel", close_btn, "Close", btn_outline_danger, true, 13.f,
                    ICON_FA_XMARK))
        s.modal_open = false;

    if (anim_button(dl, "modal_select", select_btn, "Select", btn_solid, s.modal_sel >= 0, 13.f,
                    ICON_FA_CHECK))
    {
        int seen = 0;
        bool found = false;
        if (s.modal_tab == 0)
        {
            for (const auto& pr : s.procs)
            {
                if (!needle.empty() &&
                    utf8_lower(pr.utf8_name).find(needle) == std::string::npos)
                    continue;
                if (seen == s.modal_sel)
                {
                    s.target_pid = pr.pid;
                    strncpy_s(s.process_name, pr.utf8_name.c_str(), _TRUNCATE);
                    s.target_arch = pr.bit64 ? "x64" : "x86";
                    s.target_path = pr.utf8_path;
                    found = true;
                    break;
                }
                seen++;
            }
        }
        else
        {
            for (const auto& wn : s.wins)
            {
                if (!needle.empty() && utf8_lower(wn.title).find(needle) == std::string::npos)
                    continue;
                if (seen == s.modal_sel)
                {
                    s.target_pid = wn.pid;
                    strncpy_s(s.process_name, wn.title.c_str(), _TRUNCATE);
                    s.target_arch.clear();
                    s.target_path = path_for_pid(wn.pid);
                    found = true;
                    break;
                }
                seen++;
            }
        }
        if (found)
        {
            s.modal_open = false;
            char line[160];
            ImFormatString(line, IM_ARRAYSIZE(line), "pid %lu", s.target_pid);
            toast("Target locked", line, toast_success);
        }
    }
}

}

void injector_set_device(ID3D11Device* device, ID3D11DeviceContext* context)
{
    g_device = device;
    g_context = context;
}

void injector_add_dropped_dll(const std::string& utf8_path)
{
    if (!utf8_path.empty())
        g_drop_queue.push_back(utf8_path);
}

void render_injector_screen()
{
    injector_ui_state& s = ui();

    if (!g_drop_queue.empty())
    {
        int added = 0;
        for (const std::string& path : g_drop_queue)
        {
            const bool dup = std::find(s.dlls.begin(), s.dlls.end(), path) != s.dlls.end();
            if (dup)
                continue;
            s.dlls.push_back(path);
            s.selected_dlls.insert((int)s.dlls.size() - 1);
            s.select_anchor = (int)s.dlls.size() - 1;
            added++;
        }
        g_drop_queue.clear();
        if (added > 0)
        {
            char line[64];
            ImFormatString(line, IM_ARRAYSIZE(line), "%d dll(s) queued", added);
            toast("DLLs added", line, toast_success);
        }
    }

    if (!s.dark_seeded)
    {
        set_dark(true);
        s.dark_seeded = true;
        refresh_procs();
        strncpy_s(s.process_name, "HD-Player.exe", _TRUNCATE);
        lock_proc_by_name(s.process_name);
    }

    const float dt = ImGui::GetIO().DeltaTime;
    s.enter_dt = dt;
    s.enter.advance(dt);

    const ImVec2 size = px(k_card_w, k_card_h);
    ui_runtime::host_size = size;
    ImGui::SetNextWindowSize(size);
    ImGui::SetNextWindowPos(ImVec2(0.f, 0.f));

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoFocusOnAppearing |
        ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("DLLInjector", nullptr, flags);
    ui_runtime::apply_style();

    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImDrawList* dl = win->DrawList;
    const ImRect card(win->Pos, win->Pos + size);

    rounded_panel::draw(dl, card.Min, card.Max, k_card, px(k_round));
    stroke_round(dl, card, k_card_edge, k_round);

    dl->AddRectFilled(ImVec2(card.Min.x + px(k_round), card.Min.y),
                      ImVec2(card.Max.x - px(k_round), card.Min.y + px(2.f)),
                      mo::with_alpha(k_accent_glow, 0.5f));

    draw_title_bar(dl, card);

    const bool modal_active = (s.modal_open || s.modal_presence.mounted);
    g_block_main_input = modal_active;

    if (modal_active)
    {
        s.refresh_timer += dt;
        if (s.refresh_timer >= 2.5f)
        {
            s.refresh_timer = 0.f;
            refresh_procs();
            if (s.modal_tab == 1)
                refresh_windows();
        }
    }
    else
    {
        s.refresh_timer = 0.f;
    }

    const float content_x = card.Min.x + px(k_pad);
    const float content_w = card.GetWidth() - px(k_pad * 2.f);
    const float a2 = s.enter.eased(mo::EASE_OUT, 0.3f, 0.06f);

    const float caps_y = card.Min.y + px(64.f);
    label_text(dl, ImVec2(content_x, caps_y), "PROCESS NAME", mo::with_alpha(k_text_muted, a2),
               true, ICON_FA_CROSSHAIRS);

    const float select_w = px(96.f);
    const float chip_w = s.target_pid != 0 ? px(30.f) + px(10.f) : 0.f;
    const float field_x = content_x + chip_w;
    const float field_w = content_w - select_w - chip_w - px(10.f);
    const float field_top = card.Min.y + px(86.f);
    const float field_box_h = px(44.f);

    if (s.target_pid != 0)
    {
        if (s.target_path.empty())
            s.target_path = query_image_path(s.target_pid);
        const float chip = px(30.f);
        const ImVec2 icon_at(content_x, field_top + (field_box_h - chip) * 0.5f);
        const ImTextureID tex = icon_for_path(s.target_path);
        if (tex != ImTextureID_Invalid)
            avatars::draw(dl, tex, icon_at, chip, 1.f, 7.f);
        else
        {
            fill_round(dl, ImRect(icon_at, icon_at + ImVec2(chip, chip)), k_hover, 7.f);
            icons::fa::draw(dl, ICON_FA_CUBE, ImVec2(icon_at.x + chip * 0.5f, icon_at.y + chip * 0.5f),
                            px(14.f), mo::with_alpha(k_text_muted, a2));
        }
    }

    input_desc pd;
    pd.label = nullptr;
    pd.placeholder = "pick a target process";
    pd.buf = s.process_name;
    pd.buf_size = IM_ARRAYSIZE(s.process_name);
    input_update(s.in_process, pd, dt);
    input_draw("process_field", s.in_process, pd, ImVec2(field_x, field_top - px(26.f)), field_w,
               nullptr);

    const ImRect select_box(field_x + field_w + px(10.f), field_top,
                            field_x + field_w + px(10.f) + select_w, field_top + field_box_h);
    if (anim_button(dl, "open_select", select_box, "Select", btn_solid, true, 13.f,
                    ICON_FA_CROSSHAIRS))
    {
        refresh_procs();
        s.modal_sel = -1;
        s.modal_scroll = 0.f;
        s.modal_open = true;
    }

    if (s.target_pid != 0)
    {
        char tb[96];
        if (s.target_arch.empty())
            ImFormatString(tb, IM_ARRAYSIZE(tb), "target pid %lu", s.target_pid);
        else
            ImFormatString(tb, IM_ARRAYSIZE(tb), "pid %lu  ·  %s", s.target_pid,
                           s.target_arch.c_str());
        ImFont* tf = font_regular(11.f);
        const float bg = px(11.f);
        const float btw = icons::fa::width(ICON_FA_LOCK, bg);
        const float by = select_box.Max.y + px(6.f);
        icons::fa::draw(dl, ICON_FA_LOCK, ImVec2(content_x + btw * 0.5f, by + tf->LegacySize * 0.5f),
                        bg, mo::with_alpha(k_accent_glow, a2));
        draw_text(dl, tf, ImVec2(content_x + btw + px(6.f), by),
                  mo::with_alpha(k_accent_glow, a2), tb);
    }

    const float list_label_y = select_box.Max.y + px(24.f);
    label_text(dl, ImVec2(content_x, list_label_y), "INJECT LIST",
               mo::with_alpha(k_text_muted, a2), true, ICON_FA_LIST_UL);

    const float btn_col_w = px(110.f);
    const float list_top = list_label_y + px(20.f);
    const float list_bottom = card.Max.y - px(70.f);
    const ImRect list_box(content_x, list_top, card.Max.x - px(k_pad) - btn_col_w - px(12.f),
                          list_bottom);
    draw_dll_list(dl, list_box);

    const float rb_w = btn_col_w;
    const float rb_h = px(38.f);
    const float rb_gap = px(10.f);
    const float rb_x = card.Max.x - px(k_pad) - rb_w;
    float ry = list_top;

    if (anim_button(dl, "add_dll", ImRect(rb_x, ry, rb_x + rb_w, ry + rb_h), "Add DLL", btn_solid,
                    true, 13.f, ICON_FA_FOLDER_OPEN))
    {
        std::vector<std::string> paths;
        if (browse_for_dlls(::GetActiveWindow(), paths))
        {
            int added = 0;
            for (const std::string& path : paths)
            {
                if (std::find(s.dlls.begin(), s.dlls.end(), path) != s.dlls.end())
                    continue;
                s.dlls.push_back(path);
                s.selected_dlls.insert((int)s.dlls.size() - 1);
                added++;
            }
            if (added > 0)
                s.select_anchor = (int)s.dlls.size() - 1;
        }
    }
    ry += rb_h + rb_gap;
    if (anim_button(dl, "refresh", ImRect(rb_x, ry, rb_x + rb_w, ry + rb_h), "Refresh", btn_outline,
                    true, 13.f, ICON_FA_ARROW_ROTATE_RIGHT))
    {
        refresh_procs();
        if (s.target_pid == 0)
            lock_proc_by_name(s.process_name);
        toast("Refreshed", "process list updated", toast_info);
    }
    ry += rb_h + rb_gap;
    if (anim_button(dl, "remove", ImRect(rb_x, ry, rb_x + rb_w, ry + rb_h), "Remove",
                    btn_outline_danger, !s.selected_dlls.empty(), 13.f, ICON_FA_TRASH_CAN))
    {
        for (auto it = s.selected_dlls.rbegin(); it != s.selected_dlls.rend(); ++it)
            if (*it < (int)s.dlls.size())
                s.dlls.erase(s.dlls.begin() + *it);
        s.selected_dlls.clear();
        s.select_anchor = -1;
    }
    ry += rb_h + rb_gap;
    if (anim_button(dl, "clear_all", ImRect(rb_x, ry, rb_x + rb_w, ry + rb_h), "Clear All",
                    btn_outline_danger, !s.dlls.empty(), 13.f, ICON_FA_ERASER))
    {
        s.dlls.clear();
        s.selected_dlls.clear();
        s.select_anchor = -1;
    }

    const ImRect inject_box(content_x, card.Max.y - px(58.f), card.Max.x - px(k_pad),
                            card.Max.y - px(18.f));
    const bool can_inject = (s.target_pid != 0 || s.process_name[0] != 0) && !s.dlls.empty() && !s.busy;

    {
        const ImGuiID iid = win->GetID("inject_big");
        button_anim& st = *ui_runtime::animation_state<button_anim>(iid);
        bool hov = false, held = false;
        bool pressed = false;
        if (can_inject)
            pressed = press_rect(inject_box, iid, &hov, &held);
        const float press = st.press.to(held && hov ? 1.f : 0.f, mo::SPRING_PRESS, dt);
        const float scale = 1.f - 0.02f * press;
        const ImVec2 c = inject_box.GetCenter();
        const ImVec2 half(inject_box.GetWidth() * 0.5f * scale, inject_box.GetHeight() * 0.5f * scale);
        const ImRect drawn(c - half, c + half);
        const ImU32 bg = st.bg.update(can_inject ? (hov ? k_accent_glow : k_accent)
                                                  : mo::with_alpha(k_text_muted, 0.15f),
                                      dt, 0.14f);
        fill_round(dl, drawn, bg, 12.f);
        ImFont* f = font_semibold(15.f);
        const char* lbl = s.busy ? "Injecting..." : "INJECT";
        const char* mark = s.busy ? ICON_FA_CIRCLE_NOTCH : ICON_FA_SYRINGE;
        const ImU32 ink = can_inject ? k_on_accent : k_text_muted;
        const float tw = text_width(f, lbl);
        const float ig = px(18.f);
        const float igw = icons::fa::width(mark, ig);
        const float gap = px(10.f);
        const float sx = drawn.GetCenter().x - (igw + gap + tw) * 0.5f;
        const ImVec2 icon_at(sx + igw * 0.5f, c.y);

        const int spin_from = s.busy ? draw_utils::rotation_start(dl) : 0;
        icons::fa::draw(dl, mark, icon_at, ig, ink);
        if (s.busy)
            draw_utils::rotate_vertices(dl, spin_from, (float)ImGui::GetTime() * 2.4f, icon_at);

        draw_text(dl, f, ImVec2(sx + igw + gap, c.y - f->LegacySize * 0.5f), ink, lbl);

        if (pressed)
        {
            s.busy = true;
            if (s.target_pid == 0)
            {
                refresh_procs();
                lock_proc_by_name(s.process_name);
            }
            if (s.target_pid == 0)
            {
                s.busy = false;
                toast("Target not running", "no process matches the typed name", toast_error);
            }
            else
            {
                if (s.target_path.empty())
                    s.target_path = query_image_path(s.target_pid);
                std::string exe = filename_only(s.target_path);
                if (exe.empty())
                    exe = s.process_name;
                for (auto& ch : exe)
                    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                const bool allow_hijack = (exe == "hd-player.exe");

                std::wstring wpath;
                int ok = 0, fail = 0;
                bool any_hijacked = false;
                std::string last_err;
                for (const std::string& dll : s.dlls)
                {
                    wpath = utf8_to_wide(dll);
                    const injector::inject_result r =
                        injector::inject(s.target_pid, wpath, allow_hijack);
                    if (r.ok)
                    {
                        ok++;
                        if (r.handle_hijacked)
                            any_hijacked = true;
                    }
                    else
                    {
                        fail++;
                        std::string e;
                        const int need = WideCharToMultiByte(CP_UTF8, 0, r.error.c_str(), -1,
                                                             nullptr, 0, nullptr, nullptr);
                        if (need > 0)
                        {
                            e.assign((size_t)need - 1, '\0');
                            WideCharToMultiByte(CP_UTF8, 0, r.error.c_str(), -1, e.data(), need,
                                                nullptr, nullptr);
                        }
                        last_err = e;
                    }
                }
                s.busy = false;
                char line[240];
                const std::string first_dll = s.dlls.empty() ? std::string() : filename_only(s.dlls.front());
                if (fail == 0)
                {
                    ImFormatString(line, IM_ARRAYSIZE(line), "pid %lu - %d module(s) loaded%s (%s)",
                                   (unsigned long)s.target_pid, ok,
                                   any_hijacked ? " hijacked" : "", first_dll.c_str());
                    toast("Inject complete", line, toast_success);
                }
                else
                {
                    ImFormatString(line, IM_ARRAYSIZE(line), "pid %lu - %d ok, %d failed - %s",
                                   (unsigned long)s.target_pid, ok, fail, last_err.c_str());
                    toast("Partial failure", line, toast_error);
                }
            }
        }
    }

    if (s.modal_open || s.modal_presence.mounted)
        draw_modal(dl, card);

    toasts_draw(ImRect(card.Min.x, card.Min.y + px(52.f), card.Max.x, card.Max.y), true);
    ImGui::End();
}

}

