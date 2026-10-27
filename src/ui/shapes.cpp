
#include "ui/shapes.h"

#include "Fonts/fa6_data.h"
#include "ui/text.h"

#include <algorithm>
#include <cmath>

namespace dll_injector::draw_utils
{
int rotation_start(const ImDrawList* draw_list)
{
    return draw_list ? draw_list->VtxBuffer.Size : 0;
}

void rotate_vertices(ImDrawList* draw_list, int first_vertex, float radians, const ImVec2& center)
{
    if (!draw_list || radians == 0.f)
        return;

    const int begin = (std::max)(first_vertex, 0);
    const float sine = std::sin(radians);
    const float cosine = std::cos(radians);

    for (int index = begin; index < draw_list->VtxBuffer.Size; ++index)
    {
        ImVec2& position = draw_list->VtxBuffer[index].pos;
        const float x = position.x - center.x;
        const float y = position.y - center.y;
        position.x = center.x + x * cosine - y * sine;
        position.y = center.y + x * sine + y * cosine;
    }
}
}


#include <map>
#include <string>

namespace dll_injector::svg
{
namespace
{

constexpr int k_arc_segments_per_turn = 96;
constexpr float k_min_step = 0.35f;

struct cursor
{
    const char* p;
    bool valid = true;

    void skip()
    {
        while (*p == ' ' || *p == ',' || *p == '\t' || *p == '\n' || *p == '\r')
            p++;
    }

    bool at_command() const
    {
        const char c = *p;
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
    }

    bool more()
    {
        skip();
        return *p != '\0' && !at_command();
    }

    float number()
    {
        skip();
        char* end = nullptr;
        const float v = strtof(p, &end);
        if (end == p)
        {
            valid = false;
            return 0.f;
        }
        p = end;
        return v;
    }

    float flag()
    {
        skip();
        if (*p == '0' || *p == '1')
        {
            const float v = (*p == '1') ? 1.f : 0.f;
            p++;
            return v;
        }
        return number();
    }
};

void push_point(sub_path& sp, const ImVec2& pt)
{
    if (sp.points.Size > 0)
    {
        const ImVec2 last = sp.points.back();
        if (ImFabs(last.x - pt.x) < 1e-5f && ImFabs(last.y - pt.y) < 1e-5f)
            return;
    }
    sp.points.push_back(pt);
}

void arc_to(sub_path& sp, const ImVec2& from, const ImVec2& to, float rx, float ry, float x_rot_deg,
            bool large_arc, bool sweep)
{
    if (rx == 0.f || ry == 0.f)
    {
        push_point(sp, to);
        return;
    }

    rx = ImFabs(rx);
    ry = ImFabs(ry);

    const float phi = x_rot_deg * (IM_PI / 180.f);
    const float cos_phi = ImCos(phi);
    const float sin_phi = ImSin(phi);

    const float dx2 = (from.x - to.x) * 0.5f;
    const float dy2 = (from.y - to.y) * 0.5f;

    const float x1p = cos_phi * dx2 + sin_phi * dy2;
    const float y1p = -sin_phi * dx2 + cos_phi * dy2;

    const float lambda = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry);
    if (lambda > 1.f)
    {
        const float s = ImSqrt(lambda);
        rx *= s;
        ry *= s;
    }

    const float rx2 = rx * rx, ry2 = ry * ry;
    const float num = rx2 * ry2 - rx2 * y1p * y1p - ry2 * x1p * x1p;
    const float den = rx2 * y1p * y1p + ry2 * x1p * x1p;
    float factor = den > 0.f ? ImSqrt(ImMax(num, 0.f) / den) : 0.f;
    if (large_arc == sweep)
        factor = -factor;

    const float cxp = factor * (rx * y1p / ry);
    const float cyp = factor * -(ry * x1p / rx);

    const ImVec2 centre(cos_phi * cxp - sin_phi * cyp + (from.x + to.x) * 0.5f,
                        sin_phi * cxp + cos_phi * cyp + (from.y + to.y) * 0.5f);

    auto angle_of = [&](float x, float y) { return atan2f((y - cyp) / ry, (x - cxp) / rx); };

    const float theta1 = angle_of(x1p, y1p);
    float delta = angle_of(-x1p, -y1p) - theta1;

    if (!sweep && delta > 0.f)
        delta -= 2.f * IM_PI;
    else if (sweep && delta < 0.f)
        delta += 2.f * IM_PI;

    const int segments =
        ImMax(2, (int)ceilf(ImFabs(delta) / (2.f * IM_PI) * k_arc_segments_per_turn));
    for (int i = 1; i <= segments; i++)
    {
        const float theta = theta1 + delta * ((float)i / (float)segments);
        const float ex = rx * ImCos(theta);
        const float ey = ry * ImSin(theta);
        push_point(sp, ImVec2(cos_phi * ex - sin_phi * ey + centre.x,
                              sin_phi * ex + cos_phi * ey + centre.y));
    }
}

void cubic_to(sub_path& sp, const ImVec2& p0, const ImVec2& p1, const ImVec2& p2, const ImVec2& p3)
{

    const float hull = ImSqrt(ImLengthSqr(ImVec2(p1.x - p0.x, p1.y - p0.y))) +
                       ImSqrt(ImLengthSqr(ImVec2(p2.x - p1.x, p2.y - p1.y))) +
                       ImSqrt(ImLengthSqr(ImVec2(p3.x - p2.x, p3.y - p2.y)));

    const int steps = ImClamp((int)ceilf(hull / k_min_step), 2, 512);
    for (int i = 1; i <= steps; i++)
    {
        const float t = (float)i / (float)steps;
        const float u = 1.f - t;
        const float w0 = u * u * u;
        const float w1 = 3.f * u * u * t;
        const float w2 = 3.f * u * t * t;
        const float w3 = t * t * t;
        push_point(sp, ImVec2(w0 * p0.x + w1 * p1.x + w2 * p2.x + w3 * p3.x,
                              w0 * p0.y + w1 * p1.y + w2 * p2.y + w3 * p3.y));
    }
}

void quadratic_to(sub_path& sp, const ImVec2& p0, const ImVec2& p1, const ImVec2& p2)
{

    const ImVec2 c1(p0.x + (2.f / 3.f) * (p1.x - p0.x), p0.y + (2.f / 3.f) * (p1.y - p0.y));
    const ImVec2 c2(p2.x + (2.f / 3.f) * (p1.x - p2.x), p2.y + (2.f / 3.f) * (p1.y - p2.y));
    cubic_to(sp, p0, c1, c2, p2);
}

void line_to(sub_path& sp, const ImVec2& from, const ImVec2& to)
{
    const float dist = ImSqrt(ImLengthSqr(ImVec2(to.x - from.x, to.y - from.y)));
    const int steps = ImMax(1, (int)ceilf(dist / k_min_step));
    for (int i = 1; i <= steps; i++)
        push_point(sp, ImLerp(from, to, (float)i / (float)steps));
}

void measure(shape& s)
{
    s.length = 0.f;
    for (sub_path& sp : s.subs)
    {
        sp.length = 0.f;
        sp.cumulative.clear();
        sp.cumulative.push_back(0.f);
        for (int i = 1; i < sp.points.Size; i++)
        {
            const ImVec2 d(sp.points[i].x - sp.points[i - 1].x,
                           sp.points[i].y - sp.points[i - 1].y);
            sp.length += ImSqrt(ImLengthSqr(d));
            sp.cumulative.push_back(sp.length);
        }
        s.length += sp.length;
    }
}

shape build_path(const char* d)
{
    shape out;
    cursor c{d};

    ImVec2 pen(0, 0);
    ImVec2 start(0, 0);
    char command = 0;

    ImVec2 last_cubic_ctrl(0, 0);
    ImVec2 last_quad_ctrl(0, 0);
    bool had_cubic = false, had_quad = false;

    c.skip();
    while (*c.p)
    {
        const char* iteration_start = c.p;
        if (c.at_command())
        {
            command = *c.p;
            c.p++;
        }
        else if (command == 'M')
            command = 'L';
        else if (command == 'm')
            command = 'l';

        switch (command)
        {
        case 'M':
        case 'm':
        {
            const float x = c.number();
            const float y = c.number();
            pen = (command == 'm') ? ImVec2(pen.x + x, pen.y + y) : ImVec2(x, y);
            start = pen;
            out.subs.push_back(sub_path());
            push_point(out.subs.back(), pen);
            break;
        }
        case 'L':
        case 'l':
        {
            const float x = c.number();
            const float y = c.number();
            const ImVec2 next = (command == 'l') ? ImVec2(pen.x + x, pen.y + y) : ImVec2(x, y);
            if (!out.subs.empty())
                line_to(out.subs.back(), pen, next);
            pen = next;
            break;
        }
        case 'H':
        case 'h':
        {
            const float x = c.number();
            const ImVec2 next = (command == 'h') ? ImVec2(pen.x + x, pen.y) : ImVec2(x, pen.y);
            if (!out.subs.empty())
                line_to(out.subs.back(), pen, next);
            pen = next;
            break;
        }
        case 'V':
        case 'v':
        {
            const float y = c.number();
            const ImVec2 next = (command == 'v') ? ImVec2(pen.x, pen.y + y) : ImVec2(pen.x, y);
            if (!out.subs.empty())
                line_to(out.subs.back(), pen, next);
            pen = next;
            break;
        }
        case 'C':
        case 'c':
        {
            const float x1 = c.number(), y1 = c.number();
            const float x2 = c.number(), y2 = c.number();
            const float x = c.number(), y = c.number();
            const bool rel = (command == 'c');
            const ImVec2 c1 = rel ? ImVec2(pen.x + x1, pen.y + y1) : ImVec2(x1, y1);
            const ImVec2 c2 = rel ? ImVec2(pen.x + x2, pen.y + y2) : ImVec2(x2, y2);
            const ImVec2 next = rel ? ImVec2(pen.x + x, pen.y + y) : ImVec2(x, y);
            if (!out.subs.empty())
                cubic_to(out.subs.back(), pen, c1, c2, next);
            pen = next;
            last_cubic_ctrl = c2;
            had_cubic = true;
            had_quad = false;
            break;
        }
        case 'S':
        case 's':
        {
            const float x2 = c.number(), y2 = c.number();
            const float x = c.number(), y = c.number();
            const bool rel = (command == 's');
            const ImVec2 c1 =
                had_cubic ? ImVec2(2.f * pen.x - last_cubic_ctrl.x, 2.f * pen.y - last_cubic_ctrl.y)
                          : pen;
            const ImVec2 c2 = rel ? ImVec2(pen.x + x2, pen.y + y2) : ImVec2(x2, y2);
            const ImVec2 next = rel ? ImVec2(pen.x + x, pen.y + y) : ImVec2(x, y);
            if (!out.subs.empty())
                cubic_to(out.subs.back(), pen, c1, c2, next);
            pen = next;
            last_cubic_ctrl = c2;
            had_cubic = true;
            had_quad = false;
            break;
        }
        case 'Q':
        case 'q':
        {
            const float x1 = c.number(), y1 = c.number();
            const float x = c.number(), y = c.number();
            const bool rel = (command == 'q');
            const ImVec2 c1 = rel ? ImVec2(pen.x + x1, pen.y + y1) : ImVec2(x1, y1);
            const ImVec2 next = rel ? ImVec2(pen.x + x, pen.y + y) : ImVec2(x, y);
            if (!out.subs.empty())
                quadratic_to(out.subs.back(), pen, c1, next);
            pen = next;
            last_quad_ctrl = c1;
            had_quad = true;
            had_cubic = false;
            break;
        }
        case 'T':
        case 't':
        {
            const float x = c.number(), y = c.number();
            const bool rel = (command == 't');
            const ImVec2 c1 =
                had_quad ? ImVec2(2.f * pen.x - last_quad_ctrl.x, 2.f * pen.y - last_quad_ctrl.y)
                         : pen;
            const ImVec2 next = rel ? ImVec2(pen.x + x, pen.y + y) : ImVec2(x, y);
            if (!out.subs.empty())
                quadratic_to(out.subs.back(), pen, c1, next);
            pen = next;
            last_quad_ctrl = c1;
            had_quad = true;
            had_cubic = false;
            break;
        }
        case 'A':
        case 'a':
        {
            const float rx = c.number();
            const float ry = c.number();
            const float rot = c.number();
            const bool large = c.flag() != 0.f;
            const bool sweep = c.flag() != 0.f;
            const float x = c.number();
            const float y = c.number();
            const ImVec2 next = (command == 'a') ? ImVec2(pen.x + x, pen.y + y) : ImVec2(x, y);
            if (!out.subs.empty())
                arc_to(out.subs.back(), pen, next, rx, ry, rot, large, sweep);
            pen = next;
            had_cubic = had_quad = false;
            break;
        }
        case 'Z':
        case 'z':
        {
            if (!out.subs.empty())
            {
                line_to(out.subs.back(), pen, start);
                out.subs.back().closed = true;
            }
            pen = start;
            break;
        }
        default:
            c.number();
            break;
        }

        if (!c.valid)
            return {};

        if (command != 'Z' && command != 'z')
        {
            if (!c.more())
            {
                c.skip();
                if (!*c.p)
                    break;
            }
        }
        else
        {
            c.skip();
        }

        if (c.p == iteration_start)
            return {};
    }

    measure(out);
    return out;
}

shape build_circle(float cx, float cy, float r)
{
    shape out;
    out.subs.push_back(sub_path());
    sub_path& sp = out.subs.back();
    sp.closed = true;

    const int segments = k_arc_segments_per_turn;
    for (int i = 0; i <= segments; i++)
    {
        const float a = (float)i / (float)segments * 2.f * IM_PI;
        sp.points.push_back(ImVec2(cx + ImCos(a) * r, cy + ImSin(a) * r));
    }

    measure(out);
    return out;
}

shape build_rounded_rect(float x, float y, float w, float h, float rx)
{
    shape out;
    out.subs.push_back(sub_path());
    sub_path& sp = out.subs.back();
    sp.closed = true;

    rx = ImMin(rx, ImMin(w, h) * 0.5f);

    const float x0 = x, y0 = y, x1 = x + w, y1 = y + h;
    const int corner_segments = k_arc_segments_per_turn / 4;

    auto corner = [&](float ccx, float ccy, float from, float to)
    {
        for (int i = 0; i <= corner_segments; i++)
        {
            const float a = ImLerp(from, to, (float)i / (float)corner_segments);
            push_point(sp, ImVec2(ccx + ImCos(a) * rx, ccy + ImSin(a) * rx));
        }
    };

    push_point(sp, ImVec2(x0 + rx, y0));
    line_to(sp, ImVec2(x0 + rx, y0), ImVec2(x1 - rx, y0));
    corner(x1 - rx, y0 + rx, -IM_PI * 0.5f, 0.f);
    line_to(sp, ImVec2(x1, y0 + rx), ImVec2(x1, y1 - rx));
    corner(x1 - rx, y1 - rx, 0.f, IM_PI * 0.5f);
    line_to(sp, ImVec2(x1 - rx, y1), ImVec2(x0 + rx, y1));
    corner(x0 + rx, y1 - rx, IM_PI * 0.5f, IM_PI);
    line_to(sp, ImVec2(x0, y1 - rx), ImVec2(x0, y0 + rx));
    corner(x0 + rx, y0 + rx, IM_PI, IM_PI * 1.5f);

    measure(out);
    return out;
}

std::map<std::string, shape>& cache()
{
    static std::map<std::string, shape> store;
    return store;
}
}

const shape& path(const char* d)
{
    static const shape empty;
    if (!d)
        return empty;

    auto& store = cache();
    auto it = store.find(d);
    if (it != store.end())
        return it->second;

    return store.emplace(d, build_path(d)).first->second;
}

const shape& circle(float cx, float cy, float r)
{
    char key[96];
    ImFormatString(key, IM_ARRAYSIZE(key), "@circle %.4f %.4f %.4f", cx, cy, r);

    auto& store = cache();
    auto it = store.find(key);
    if (it != store.end())
        return it->second;

    return store.emplace(key, build_circle(cx, cy, r)).first->second;
}

const shape& rounded_rect(float x, float y, float w, float h, float rx)
{
    char key[128];
    ImFormatString(key, IM_ARRAYSIZE(key), "@rect %.4f %.4f %.4f %.4f %.4f", x, y, w, h, rx);

    auto& store = cache();
    auto it = store.find(key);
    if (it != store.end())
        return it->second;

    return store.emplace(key, build_rounded_rect(x, y, w, h, rx)).first->second;
}

void stroke(ImDrawList* draw_list, const shape& s, const ImVec2& origin, float scale, ImU32 col,
            float width, float fraction)
{
    if ((col & IM_COL32_A_MASK) == 0 || s.subs.empty())
        return;

    fraction = ImClamp(fraction, 0.f, 1.f);
    if (fraction <= 0.f)
        return;

    float budget = s.length * fraction;

    ImVector<ImVec2> screen;
    for (const sub_path& sp : s.subs)
    {
        if (sp.points.Size < 2 || budget <= 0.f)
            break;

        const bool whole = budget >= sp.length - 1e-4f;
        screen.resize(0);

        if (whole)
        {
            for (const ImVec2& p : sp.points)
                screen.push_back(ImVec2(origin.x + p.x * scale, origin.y + p.y * scale));
            budget -= sp.length;
        }
        else
        {
            for (int i = 0; i < sp.points.Size; i++)
            {
                if (sp.cumulative[i] > budget)
                {

                    const float span = sp.cumulative[i] - sp.cumulative[i - 1];
                    const float t = span > 0.f ? (budget - sp.cumulative[i - 1]) / span : 0.f;
                    const ImVec2 p = ImLerp(sp.points[i - 1], sp.points[i], t);
                    screen.push_back(ImVec2(origin.x + p.x * scale, origin.y + p.y * scale));
                    break;
                }
                screen.push_back(
                    ImVec2(origin.x + sp.points[i].x * scale, origin.y + sp.points[i].y * scale));
            }
            budget = 0.f;
        }

        if (screen.Size < 2)
            continue;

        const float thickness = width * scale;
        draw_list->AddPolyline(screen.Data, screen.Size, col, thickness,
                               sp.closed && whole ? ImDrawFlags_Closed : ImDrawFlags_None);

        if (!sp.closed || !whole)
        {
            const float radius = thickness * 0.5f;
            draw_list->AddCircleFilled(screen.front(), radius, col, 12);
            draw_list->AddCircleFilled(screen.back(), radius, col, 12);
        }
    }
}
}


namespace dll_injector::icons
{
namespace
{
constexpr float k_view_box = 24.f;
constexpr float k_stroke = 2.f;

float unit(float box)
{
    return box / k_view_box;
}
}

void stroke_path(ImDrawList* dl, const char* d, const ImVec2& top_left, float box, ImU32 col,
                 float stroke_width, float fraction)
{
    svg::stroke(dl, svg::path(d), top_left, unit(box), col, stroke_width, fraction);
}

void user(ImDrawList* dl, const ImVec2& tl, float box, ImU32 col)
{
    const float s = unit(box);
    svg::stroke(dl, svg::path("M19 21v-2a4 4 0 0 0-4-4H9a4 4 0 0 0-4 4v2"), tl, s, col, k_stroke);
    svg::stroke(dl, svg::circle(12, 7, 4), tl, s, col, k_stroke);
}

void mail(ImDrawList* dl, const ImVec2& tl, float box, ImU32 col)
{
    const float s = unit(box);
    svg::stroke(dl, svg::rounded_rect(2, 4, 20, 16, 2), tl, s, col, k_stroke);
    svg::stroke(dl, svg::path("m22 7-8.991 5.727a2 2 0 0 1-2.009 0L2 7"), tl, s, col, k_stroke);
}

void lock(ImDrawList* dl, const ImVec2& tl, float box, ImU32 col)
{
    const float s = unit(box);
    svg::stroke(dl, svg::rounded_rect(3, 11, 18, 11, 2), tl, s, col, k_stroke);
    svg::stroke(dl, svg::path("M7 11V7a5 5 0 0 1 10 0v4"), tl, s, col, k_stroke);
}

void eye(ImDrawList* dl, const ImVec2& tl, float box, ImU32 col)
{
    const float s = unit(box);
    svg::stroke(dl,
                svg::path("M2.062 12.348a1 1 0 0 1 0-.696 10.75 10.75 0 0 1 19.876 0 1 1 0 0 1 0 "
                          ".696 10.75 10.75 0 0 1-19.876 0"),
                tl, s, col, k_stroke);
    svg::stroke(dl, svg::circle(12, 12, 3), tl, s, col, k_stroke);
}

void eye_off(ImDrawList* dl, const ImVec2& tl, float box, ImU32 col)
{
    const float s = unit(box);
    svg::stroke(dl,
                svg::path("M10.733 5.076a10.744 10.744 0 0 1 11.205 6.575 1 1 0 0 1 0 .696 10.747 "
                          "10.747 0 0 1-1.444 2.49"),
                tl, s, col, k_stroke);
    svg::stroke(dl, svg::path("M14.084 14.158a3 3 0 0 1-4.242-4.242"), tl, s, col, k_stroke);
    svg::stroke(dl,
                svg::path("M17.479 17.499a10.75 10.75 0 0 1-15.417-5.151 1 1 0 0 1 0-.696 10.75 "
                          "10.75 0 0 1 4.446-5.143"),
                tl, s, col, k_stroke);
    svg::stroke(dl, svg::path("m2 2 20 20"), tl, s, col, k_stroke);
}

void check(ImDrawList* dl, const ImVec2& tl, float box, ImU32 col)
{
    svg::stroke(dl, svg::path("M20 6 9 17l-5-5"), tl, unit(box), col, k_stroke);
}

void cross(ImDrawList* dl, const ImVec2& tl, float box, ImU32 col)
{
    const float s = unit(box);
    svg::stroke(dl, svg::path("M18 6 6 18"), tl, s, col, k_stroke);
    svg::stroke(dl, svg::path("m6 6 12 12"), tl, s, col, k_stroke);
}

void loader(ImDrawList* dl, const ImVec2& center, float box, ImU32 col, float angle)
{

    const float s = unit(box);
    const float radius = 9.f * s;
    const float thickness = k_stroke * s;

    constexpr int k_segments = 48;
    constexpr float k_sweep = 288.f * (IM_PI / 180.f);

    ImVec2 points[k_segments + 1];
    for (int i = 0; i <= k_segments; i++)
    {
        const float a = angle + k_sweep * ((float)i / (float)k_segments);
        points[i] = ImVec2(center.x + ImCos(a) * radius, center.y + ImSin(a) * radius);
    }

    dl->AddPolyline(points, k_segments + 1, col, thickness, ImDrawFlags_None);
    dl->AddCircleFilled(points[0], thickness * 0.5f, col, 12);
    dl->AddCircleFilled(points[k_segments], thickness * 0.5f, col, 12);
}

void draw(id which, ImDrawList* dl, const ImVec2& tl, float box, ImU32 col)
{
    const float s = unit(box);
    auto path = [&](const char* d) { svg::stroke(dl, svg::path(d), tl, s, col, k_stroke); };
    auto circle = [&](float cx, float cy, float r)
    { svg::stroke(dl, svg::circle(cx, cy, r), tl, s, col, k_stroke); };
    auto rect = [&](float x, float y, float w, float h, float rx)
    { svg::stroke(dl, svg::rounded_rect(x, y, w, h, rx), tl, s, col, k_stroke); };

    switch (which)
    {
    case id::user:
        user(dl, tl, box, col);
        break;
    case id::mail:
        mail(dl, tl, box, col);
        break;
    case id::lock:
        lock(dl, tl, box, col);
        break;
    case id::eye:
        eye(dl, tl, box, col);
        break;
    case id::eye_off:
        eye_off(dl, tl, box, col);
        break;
    case id::check:
        check(dl, tl, box, col);
        break;
    case id::cross:
        cross(dl, tl, box, col);
        break;

    case id::search:
        path("m21 21-4.34-4.34");
        circle(11, 11, 8);
        break;

    case id::sparkles:
        path("M11.017 2.814a1 1 0 0 1 1.966 0l1.051 5.558a2 2 0 0 0 1.594 1.594l5.558 1.051a1 1 0 "
             "0 1 0 1.966l-5.558 1.051a2 2 0 0 0-1.594 1.594l-1.051 5.558a1 1 0 0 1-1.966 "
             "0l-1.051-5.558a2 2 0 0 0-1.594-1.594l-5.558-1.051a1 1 0 0 1 0-1.966l5.558-1.051a2 2 "
             "0 0 0 1.594-1.594z");
        path("M20 2v4");
        path("M22 4h-4");
        circle(4, 20, 2);
        break;

    case id::inbox:
        path("M22 12L16 12L14 15L10 15L8 12L2 12");
        path("M5.45 5.11 2 12v6a2 2 0 0 0 2 2h16a2 2 0 0 0 2-2v-6l-3.45-6.89A2 2 0 0 0 16.76 "
             "4H7.24a2 2 0 0 0-1.79 1.11z");
        break;

    case id::circle_user_round:
        path("M17.925 20.056a6 6 0 0 0-11.851.001");
        circle(12, 11, 4);
        circle(12, 12, 10);
        break;

    case id::building_2:
        path("M10 12h4");
        path("M10 8h4");
        path("M14 21v-3a2 2 0 0 0-4 0v3");
        path("M6 10H4a2 2 0 0 0-2 2v7a2 2 0 0 0 2 2h16a2 2 0 0 0 2-2V9a2 2 0 0 0-2-2h-2");
        path("M6 21V5a2 2 0 0 1 2-2h8a2 2 0 0 1 2 2v16");
        break;

    case id::target:
        circle(12, 12, 10);
        circle(12, 12, 6);
        circle(12, 12, 2);
        break;

    case id::list_todo:
        path("M13 5h8");
        path("M13 12h8");
        path("M13 19h8");
        path("m3 17 2 2 4-4");
        rect(3, 4, 6, 6, 1);
        break;

    case id::notebook_tabs:
        path("M2 6h4");
        path("M2 10h4");
        path("M2 14h4");
        path("M2 18h4");
        rect(4, 2, 16, 20, 2);
        path("M15 2v20");
        path("M15 7h5");
        path("M15 12h5");
        path("M15 17h5");
        break;

    case id::workflow:
        rect(3, 3, 8, 8, 2);
        path("M7 11v4a2 2 0 0 0 2 2h4");
        rect(13, 13, 8, 8, 2);
        break;

    case id::layout_grid:
        rect(3, 3, 7, 7, 1);
        rect(14, 3, 7, 7, 1);
        rect(14, 14, 7, 7, 1);
        rect(3, 14, 7, 7, 1);
        break;

    case id::chevron_right:
        path("m9 18 6-6-6-6");
        break;

    case id::chevron_down:
        path("m6 9 6 6 6-6");
        break;

    case id::chevrons_up_down:
        path("m7 15 5 5 5-5");
        path("m7 9 5-5 5 5");
        break;

    case id::panel_left:
        rect(3, 3, 18, 18, 2);
        path("M9 3v18");
        break;

    case id::sun:
        circle(12, 12, 4);
        path("M12 2v2");
        path("M12 20v2");
        path("m4.93 4.93 1.41 1.41");
        path("m17.66 17.66 1.41 1.41");
        path("M2 12h2");
        path("M20 12h2");
        path("m6.34 17.66-1.41 1.41");
        path("m19.07 4.93-1.41 1.41");
        break;

    case id::moon:
        path("M20.985 12.486a9 9 0 1 1-9.473-9.472c.405-.022.617.46.402.803a6 6 0 0 0 8.268 "
             "8.268c.344-.215.825-.004.803.401");
        break;

    case id::bell:
        path("M10.268 21a2 2 0 0 0 3.464 0");
        path("M3.262 15.326A1 1 0 0 0 4 17h16a1 1 0 0 0 .74-1.673C19.41 13.956 18 12.499 18 8A6 6 "
             "0 0 0 6 8c0 4.499-1.411 5.956-2.738 7.326");
        break;

    case id::info:
        circle(12, 12, 10);
        path("M12 16v-4");
        path("M12 8h.01");
        break;

    case id::circle_alert:
        circle(12, 12, 10);
        path("M12 8v4");
        path("M12 16h.01");
        break;

    case id::clock:
        circle(12, 12, 10);
        path("M12 6v6l4 2");
        break;

    case id::star:
        path("M11.525 2.295a.53.53 0 0 1 .95 0l2.31 4.679a2.123 2.123 0 0 0 1.595 "
             "1.16l5.166.756a.53.53 0 0 1 .294.904l-3.736 3.638a2.123 2.123 0 0 0-.611 1.878l.882 "
             "5.14a.53.53 0 0 1-.771.56l-4.618-2.428a2.122 2.122 0 0 0-1.973 0L6.396 21.01a.53.53 "
             "0 0 1-.77-.56l.881-5.139a2.122 2.122 0 0 0-.611-1.879L2.16 9.795a.53.53 0 0 1 "
             ".294-.906l5.165-.755a2.122 2.122 0 0 0 1.597-1.16z");
        break;

    case id::settings:
        path("M9.671 4.136a2.34 2.34 0 0 1 4.659 0 2.34 2.34 0 0 0 3.319 1.915 2.34 2.34 0 0 1 "
             "2.33 4.033 2.34 2.34 0 0 0 0 3.831 2.34 2.34 0 0 1-2.33 4.033 2.34 2.34 0 0 0-3.319 "
             "1.915 2.34 2.34 0 0 1-4.659 0 2.34 2.34 0 0 0-3.32-1.915 2.34 2.34 0 0 1-2.33-4.033 "
             "2.34 2.34 0 0 0 0-3.831A2.34 2.34 0 0 1 6.35 6.051a2.34 2.34 0 0 0 3.319-1.915");
        circle(12, 12, 3);
        break;

    case id::user_plus:
        path("M16 21v-2a4 4 0 0 0-4-4H6a4 4 0 0 0-4 4v2");
        circle(9, 7, 4);
        path("M19 8v6");
        path("M22 11h-6");
        break;

    case id::log_out:
        path("m16 17 5-5-5-5");
        path("M21 12H9");
        path("M9 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h4");
        break;

    case id::plus:
        path("M5 12h14");
        path("M12 5v14");
        break;

    case id::command:
        path("M15 6v12a3 3 0 1 0 3-3H6a3 3 0 1 0 3 3V6a3 3 0 1 0-3 3h12a3 3 0 1 0-3-3");
        break;

    default:
        break;
    }
}


namespace fa
{
namespace
{
constexpr float k_face_size = 16.f;

ImWchar codepoint(const char* utf8)
{
    const unsigned char* b = reinterpret_cast<const unsigned char*>(utf8);
    if (b[0] < 0x80u)
        return b[0];
    if ((b[0] & 0xE0u) == 0xC0u && b[1] != 0u)
        return static_cast<ImWchar>(((b[0] & 0x1Fu) << 6) | (b[1] & 0x3Fu));
    if ((b[0] & 0xF0u) == 0xE0u && b[1] != 0u && b[2] != 0u)
        return static_cast<ImWchar>(((b[0] & 0x0Fu) << 12) | ((b[1] & 0x3Fu) << 6) | (b[2] & 0x3Fu));
    return static_cast<ImWchar>(((b[0] & 0x07u) << 18) | ((b[1] & 0x3Fu) << 12) |
                                ((b[2] & 0x3Fu) << 6) | (b[3] & 0x3Fu));
}

bool measure(const char* glyph_utf8, ImFont* f, float size, ImVec4& ink, float& advance)
{
    ink = ImVec4(0.f, 0.f, 0.f, 0.f);
    advance = 0.f;
    if (f == nullptr || glyph_utf8 == nullptr || *glyph_utf8 == 0 || size <= 0.f)
        return false;

    ImFontBaked* baked = f->GetFontBaked(size);
    if (baked == nullptr)
        return false;

    ImFontGlyph* g = baked->FindGlyphNoFallback(codepoint(glyph_utf8));
    if (g == nullptr || g->Visible == 0)
        return false;

    ink = ImVec4(g->X0, g->Y0, g->X1, g->Y1);
    advance = g->AdvanceX;
    return true;
}
}

ImFont* font(family which)
{
    const std::vector<unsigned char>& blob = which == family::brands
                                                 ? dll_injector::fa6::brands()
                                                 : which == family::regular
                                                       ? dll_injector::fa6::regular()
                                                       : dll_injector::fa6::solid();
    return dll_injector::fonts.get(blob, k_face_size, true);
}

float draw(ImDrawList* dl, const char* glyph, const ImVec2& center, float size, ImU32 col,
           family which)
{
    ImVec4 ink;
    float advance = 0.f;
    ImFont* f = font(which);
    if (!measure(glyph, f, size, ink, advance) || (col & IM_COL32_A_MASK) == 0)
        return 0.f;

    const ImVec2 pos(center.x - (ink.x + ink.z) * 0.5f, center.y - (ink.y + ink.w) * 0.5f);
    dl->AddText(f, size, pos, col, glyph);
    return ink.z - ink.x;
}

float draw_at(ImDrawList* dl, const char* glyph, const ImVec2& top_left, float size, ImU32 col,
              family which)
{
    ImVec4 ink;
    float advance = 0.f;
    ImFont* f = font(which);
    if (!measure(glyph, f, size, ink, advance) || (col & IM_COL32_A_MASK) == 0)
        return 0.f;

    dl->AddText(f, size, ImVec2(top_left.x - ink.x, top_left.y - ink.y), col, glyph);
    return advance;
}

float width(const char* glyph, float size, family which)
{
    ImVec4 ink;
    float advance = 0.f;
    return measure(glyph, font(which), size, ink, advance) ? advance : 0.f;
}

float ink_height(const char* glyph, float size, family which)
{
    ImVec4 ink;
    float advance = 0.f;
    return measure(glyph, font(which), size, ink, advance) ? ink.w - ink.y : 0.f;
}
}
}


#include "platform/renderer.h"

namespace dll_injector::rounded_panel
{
namespace
{
struct float4
{
    float x;
    float y;
    float z;
    float w;
};

struct alignas(16) shader_constants
{
    float4 bounds;
    float4 fill_color;
    float4 shape;
    float4 viewport_transform;
};

static_assert(sizeof(float4) == 16);
static_assert(sizeof(shader_constants) == 64);

dx11::pixel_shader_pass g_renderer;

constexpr char k_pixel_shader[] = R"HLSL(
cbuffer RoundedPanelParams : register(b0)
{
    float4 u_bounds;
    float4 u_fill;
    float4 u_shape;
    float4 u_viewport_transform;
};

struct PS_INPUT
{
    float4 pos : SV_POSITION;
};

float rounded_box(float2 sample_position, float2 half_size, float radius)
{
    float2 q = abs(sample_position) - half_size + radius;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
}

float4 main(PS_INPUT input) : SV_Target
{
    float2 inv_framebuffer_scale = u_viewport_transform.zw;
    float2 pixel = input.pos.xy * inv_framebuffer_scale + u_viewport_transform.xy;
    float2 center = (u_bounds.xy + u_bounds.zw) * 0.5;
    float2 half_size = max((u_bounds.zw - u_bounds.xy) * 0.5, 0.0);
    float radius = min(max(u_shape.x, 0.0), min(half_size.x, half_size.y));
    float center_distance = rounded_box(pixel - center, half_size, radius);

    // Most pixels are nowhere near the one-pixel silhouette. Keep those fast
    // and supersample only the narrow outer band.
    if (center_distance > 1.0)
        return 0.0;
    if (center_distance < -1.0)
        return u_fill;

    float coverage_samples = 0.0;
    float sample_feather = 0.5 * max(inv_framebuffer_scale.x, inv_framebuffer_scale.y);
    [unroll] for (int y = 0; y < 8; ++y)
    {
        [unroll] for (int x = 0; x < 8; ++x)
        {
            float2 offset = (float2(x, y) + 0.5) * (1.0 / 8.0) - 0.5;
            float distance = rounded_box(pixel + offset * inv_framebuffer_scale - center,
                half_size, radius);
            coverage_samples += saturate(0.5 - distance / sample_feather);
        }
    }

    return float4(u_fill.rgb, u_fill.a * coverage_samples * (1.0 / 64.0));
}
)HLSL";

float4 to_float4(ImU32 color)
{
    const ImVec4 value = ImGui::ColorConvertU32ToFloat4(color);
    return {value.x, value.y, value.z, value.w};
}

void bind_shader_callback(const ImDrawList*, const ImDrawCmd* command)
{
    if (!command || !command->UserCallbackData ||
        command->UserCallbackDataSize != static_cast<int>(sizeof(shader_constants)))
        return;

    if (g_renderer.upload_constants(command->UserCallbackData, sizeof(shader_constants)))
        g_renderer.bind();
}

void draw_fallback(ImDrawList* draw_list, const ImVec2& min, const ImVec2& max, ImU32 fill,
                   float radius)
{
    draw_list->AddRectFilled(min, max, fill, radius);
}
}

bool init(ID3D11Device* device, ID3D11DeviceContext* context)
{
    return g_renderer.initialize(device, context, k_pixel_shader, sizeof(k_pixel_shader) - 1,
                                 "rounded panel shader", sizeof(shader_constants), false);
}

void shutdown()
{
    g_renderer.reset();
}

void draw(ImDrawList* draw_list, const ImVec2& min, const ImVec2& max, ImU32 fill, float radius)
{
    if (!draw_list || max.x <= min.x || max.y <= min.y)
        return;

    radius = (std::max)(radius, 0.f);
    if (!g_renderer.ready())
    {
        draw_fallback(draw_list, min, max, fill, radius);
        return;
    }

    const ImGuiIO& io = ImGui::GetIO();
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float framebuffer_x =
        io.DisplayFramebufferScale.x > 0.f ? io.DisplayFramebufferScale.x : 1.f;
    const float framebuffer_y =
        io.DisplayFramebufferScale.y > 0.f ? io.DisplayFramebufferScale.y : 1.f;
    shader_constants values{};
    values.bounds = {min.x, min.y, max.x, max.y};
    values.fill_color = to_float4(fill);
    values.shape = {radius, 0.f, 0.f, 0.f};
    values.viewport_transform = {viewport ? viewport->Pos.x : 0.f, viewport ? viewport->Pos.y : 0.f,
                                 1.f / framebuffer_x, 1.f / framebuffer_y};

    draw_list->AddCallback(bind_shader_callback, &values, sizeof(values));
    draw_list->AddRectFilled(min, max, IM_COL32_WHITE);
    draw_list->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
}
}


#include "ui/style.h"

#include "imgui_internal.h"

#include <cstring>
#include <math.h>

namespace dll_injector
{
namespace
{
int decode(const char* p, const char* end, unsigned int* out)
{
    const unsigned int c = (unsigned char)*p;
    if (c < 0x80)
    {
        *out = c;
        return 1;
    }
    return ImTextCharFromUtf8(out, p, end);
}

template <typename F> float walk(ImFont* f, const char* s, const char* end, float tracking, F&& fn)
{
    if (!f || !s)
        return 0.f;
    if (!end)
        end = s + strlen(s);

    const float size = f->LegacySize;

    float x = 0.f;
    unsigned int prev = 0;

    for (const char* p = s; p < end && *p;)
    {
        unsigned int c = 0;
        const int consumed = decode(p, end, &c);
        if (consumed <= 0)
            break;

        if (prev)
            x += ImFontGetKerning(f, size, prev, c);

        fn(c, p, p + consumed, x);

        x += f->CalcTextSizeA(size, FLT_MAX, 0.f, p, p + consumed).x + tracking;
        prev = c;
        p += consumed;
    }

    return x > 0.f ? x - tracking : 0.f;
}

template <typename F>
void for_each_wrapped_line(ImFont* f, const char* s, float wrap_width, F&& callback)
{
    if (!f || !s || !*s)
        return;

    const char* const text_end = s + strlen(s);
    const float size = f->LegacySize;

    const char* line = s;
    while (line < text_end)
    {
        const char* last_break = nullptr;
        const char* fit_end = text_end;

        float x = 0.f;
        unsigned int prev = 0;

        for (const char* p = line; p < text_end;)
        {
            unsigned int c = 0;
            const int consumed = decode(p, text_end, &c);
            if (consumed <= 0)
                break;

            if (prev)
                x += ImFontGetKerning(f, size, prev, c);

            const float advance = f->CalcTextSizeA(size, FLT_MAX, 0.f, p, p + consumed).x;
            if (x + advance > wrap_width && p != line)
            {
                fit_end = last_break ? last_break : p;
                break;
            }

            if (c == ' ')
                last_break = p;

            x += advance;
            prev = c;
            p += consumed;
        }

        callback(line, fit_end);

        line = fit_end;
        while (line < text_end && *line == ' ')
            line++;
    }
}
}

float text_width(ImFont* f, const char* s)
{
    if (!f || !s || !*s)
        return 0.f;
    return f->CalcTextSizeA(f->LegacySize, FLT_MAX, 0.f, s).x;
}

float text_width(ImFont* f, const char* s, const char* end)
{
    if (!f || !s || s == end)
        return 0.f;
    return f->CalcTextSizeA(f->LegacySize, FLT_MAX, 0.f, s, end).x;
}

void draw_text(ImDrawList* dl, ImFont* f, const ImVec2& pos, ImU32 col, const char* s,
               const char* end)
{
    if (!f || !s || (col & IM_COL32_A_MASK) == 0)
        return;
    dl->AddText(f, f->LegacySize, pos, col, s, end);
}

void draw_text_blur(ImDrawList* dl, ImFont* f, const ImVec2& pos, ImU32 col, const char* s,
                    float blur)
{
    if (!f || !s || (col & IM_COL32_A_MASK) == 0)
        return;

    if (blur < 0.25f)
    {
        draw_text(dl, f, pos, col, s);
        return;
    }

    for_each_blur_tap(blur, col,
                      [&](const ImVec2& off, ImU32 tap_col)
                      {
                          dl->AddText(f, f->LegacySize, ImVec2(pos.x + off.x, pos.y + off.y),
                                      tap_col, s, nullptr);
                      });
}

void backdrop_blur(ImDrawList* dl, const ImRect& rect, float radius, float rounding, float alpha)
{
    snapshot::capture_backdrop(dl);
    if (!snapshot::backdrop_ready() || alpha <= 0.004f)
        return;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 origin = vp->Pos;
    const ImVec2 size = vp->Size;
    if (size.x <= 0.f || size.y <= 0.f)
        return;

    constexpr int k_taps = 7;
    const float sigma = ImMax(radius, 0.01f);
    const float step = radius * (4.f / (float)(k_taps - 1));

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

    float accumulated = 0.f;

    dl->PushTexture(ImTextureRef(snapshot::backdrop()));
    for (int ty = 0; ty < k_taps; ty++)
        for (int tx = 0; tx < k_taps; tx++)
        {
            const float w = (weights[tx] * weights[ty]) / total;
            if (w < 0.0008f)
                continue;

            accumulated += w;
            const float a = ImClamp(w / accumulated, 0.f, 1.f) * alpha;
            const ImVec2 off((float)(tx - k_taps / 2) * step, (float)(ty - k_taps / 2) * step);

            dl->PathRect(rect.Min, rect.Max, rounding);
            const int n = dl->_Path.Size;
            if (n >= 3)
            {
                dl->PrimReserve((n - 2) * 3, n);
                const ImDrawIdx base = (ImDrawIdx)dl->_VtxCurrentIdx;
                const ImU32 col = mo::with_alpha(IM_COL32_WHITE, a);

                for (int i = 0; i < n; i++)
                {
                    const ImVec2& p = dl->_Path[i];

                    dl->PrimWriteVtx(p,
                                     ImVec2((p.x + off.x - origin.x) / size.x,
                                            (p.y + off.y - origin.y) / size.y),
                                     col);
                }
                for (int i = 2; i < n; i++)
                {
                    dl->PrimWriteIdx(base);
                    dl->PrimWriteIdx((ImDrawIdx)(base + i - 1));
                    dl->PrimWriteIdx((ImDrawIdx)(base + i));
                }
            }
            dl->_Path.Size = 0;
        }
    dl->PopTexture();
}

void draw_border(ImDrawList* dl, const ImRect& box, float rounding, float width, ImU32 border,
                 ImU32 inner)
{
    dl->AddRectFilled(box.Min, box.Max, border, rounding);

    if (width <= 0.f)
        return;

    dl->AddRectFilled(ImVec2(box.Min.x + width, box.Min.y + width),
                      ImVec2(box.Max.x - width, box.Max.y - width), inner,
                      ImMax(rounding - width, 0.f));
}

void draw_text_tracked(ImDrawList* dl, ImFont* f, const ImVec2& pos, ImU32 col, const char* s,
                       float tracking)
{
    if (!f || !s || (col & IM_COL32_A_MASK) == 0)
        return;

    const bool asked_for_tracking = (tracking != 0.f);
    if (tracking < 0.f)
        tracking = 0.f;

    if (!asked_for_tracking)
    {
        draw_text(dl, f, pos, col, s);
        return;
    }

    walk(f, s, nullptr, tracking, [&](unsigned int, const char* b, const char* e, float x)
         { dl->AddText(f, f->LegacySize, ImVec2(IM_ROUND(pos.x + x), pos.y), col, b, e); });
}

int wrapped_line_count(ImFont* f, const char* s, float wrap_width)
{
    int line_count = 0;
    for_each_wrapped_line(f, s, wrap_width, [&](const char*, const char*) { ++line_count; });
    return ImMax(1, line_count);
}

void draw_text_wrapped(ImDrawList* dl, ImFont* f, const ImVec2& pos, ImU32 col, const char* s,
                       float wrap_width, float line_height)
{
    if (!f || !s || (col & IM_COL32_A_MASK) == 0)
        return;

    float y = pos.y + line_top(f, line_height);
    for_each_wrapped_line(f, s, wrap_width,
                          [&](const char* begin, const char* end)
                          {
                              draw_text(dl, f, ImVec2(pos.x, y), col, begin, end);
                              y += line_height;
                          });
}

void draw_text_wrapped_blur(ImDrawList* dl, ImFont* f, const ImVec2& pos, ImU32 col, const char* s,
                            float wrap_width, float line_height, float blur)
{
    if (!f || !s || (col & IM_COL32_A_MASK) == 0)
        return;

    float y = pos.y + line_top(f, line_height);
    for_each_wrapped_line(f, s, wrap_width,
                          [&](const char* begin, const char* end)
                          {
                              if (blur < 0.25f)
                              {
                                  draw_text(dl, f, ImVec2(pos.x, y), col, begin, end);
                              }
                              else
                              {
                                  for_each_blur_tap(blur, col,
                                                    [&](const ImVec2& off, ImU32 tap_col)
                                                    {
                                                        dl->AddText(
                                                            f, f->LegacySize,
                                                            ImVec2(pos.x + off.x, y + off.y),
                                                            tap_col, begin, end);
                                                    });
                              }
                              y += line_height;
                          });
}

float draw_text_ellipsis(ImDrawList* dl, ImFont* f, const ImVec2& pos, ImU32 col, const char* s,
                         float max_width)
{
    if (!f || !s || !*s || max_width <= 0.f)
        return 0.f;

    const float full = text_width(f, s);
    if (full <= max_width)
    {
        draw_text(dl, f, pos, col, s);
        return full;
    }

    static const char* k_ellipsis = "\xE2\x80\xA6";
    const float dots = text_width(f, k_ellipsis);
    const float room = ImMax(max_width - dots, 0.f);

    const char* end = s;
    const char* cut = s;
    while (*end)
    {
        const char* next = end + 1;
        while ((*next & 0xC0) == 0x80)
            next++;
        if (text_width(f, s, next) > room)
            break;
        cut = next;
        end = next;
    }

    if (cut > s)
        draw_text(dl, f, pos, col, s, cut);

    const float used = text_width(f, s, cut);
    draw_text(dl, f, ImVec2(pos.x + used, pos.y), col, k_ellipsis);
    return used + dots;
}

namespace
{
int g_claim_frame = -100;
}

void claim_pointer()
{
    g_claim_frame = ImGui::GetFrameCount();
}

bool pointer_claimed()
{
    return g_claim_frame >= ImGui::GetFrameCount() - 1;
}

ImU32 color_tween::update(ImU32 target, float dt, float duration)
{
    const ImVec4 want = ImGui::ColorConvertU32ToFloat4(target);

    if (!seeded)
    {
        current = from = to = want;
        seeded = true;
        t = duration;
        return target;
    }

    if (want.x != to.x || want.y != to.y || want.z != to.z || want.w != to.w)
    {
        from = current;
        to = want;
        t = 0.f;
    }

    t += dt;
    const float p = duration > 0.f ? ImClamp(t / duration, 0.f, 1.f) : 1.f;
    current = ImLerp(from, to, mo::EASE_STANDARD(p));

    return ImGui::ColorConvertFloat4ToU32(current);
}
}

