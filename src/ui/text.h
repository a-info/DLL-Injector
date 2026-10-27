#pragma once

#include "imgui.h"

#include <vector>

namespace dll_injector::kerning
{
struct data;

const data& get(const std::vector<unsigned char>& blob);

float layout_units(const data& d);

float pair(const data& d, unsigned int prev_codepoint, unsigned int codepoint);
}

namespace dll_injector
{
class font_cache
{
  public:
    void update();

    ImFont* get(const std::vector<unsigned char>& family, float size, bool icon = false);

    const std::vector<unsigned char>* source_of(ImFont* f) const;

    void install_kerning();

  private:
    struct font_entry
    {
        const std::vector<unsigned char>* source;
        float size;
        ImFont* font;
        bool icon;
    };

    ImFont* add(const std::vector<unsigned char>& family, float size, bool icon);

    std::vector<font_entry> data;
};

inline font_cache fonts;
}

