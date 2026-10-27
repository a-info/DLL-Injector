#pragma once

#include <vector>

// FontAwesome 6 free faces, kept as function-local statics so the ~1.4 MB of
// font bytes is only materialised when an icon font is actually requested.
namespace dll_injector::fa6
{
const std::vector<unsigned char>& solid();
const std::vector<unsigned char>& regular();
const std::vector<unsigned char>& brands();
} // namespace dll_injector::fa6
