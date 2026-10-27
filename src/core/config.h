#pragma once

#include <string>
#include <string_view>

namespace dll_injector::product_info
{
inline constexpr char name[] = "DLL Injector";
inline constexpr char version[] = "0.1.0";

inline constexpr wchar_t window_class[] = L"DLLInjectorWindow";
inline constexpr wchar_t window_title[] = L"DLL Injector";

inline constexpr char environment_prefix[] = "DLL_INJECTOR_";
inline constexpr wchar_t environment_prefix_wide[] = L"DLL_INJECTOR_";
}

namespace dll_injector::environment
{
[[nodiscard]] std::string value(std::string_view key);
[[nodiscard]] std::wstring value(std::wstring_view key);
}

namespace dll_injector::brand
{
struct credit_profile
{
    const char* user_name;
    const char* user_github;
    const char* user_initials;
    const char* author;
    const char* repo;
};

namespace profiles
{
constexpr credit_profile a_shop{
    "A! Shop",
    "github.com/poncippg-spec",
    "A",
    "A! Shop",
    "github.com/poncippg-spec/DLL-Injector",
};

constexpr credit_profile placeholder{
    "Nova Dev",
    "github.com/dev-placeholder",
    "ND",
    "Nova Dev",
    "github.com/dev-placeholder/DLL-Injector",
};
}

constexpr const credit_profile& active = profiles::a_shop;

constexpr const char* product = dll_injector::product_info::name;

constexpr const char* user_name = active.user_name;
constexpr const char* user_github = active.user_github;
constexpr const char* user_initials = active.user_initials;

constexpr const char* author = active.author;
constexpr const char* repo = active.repo;

constexpr const char* game = "DLL Injector";
}

