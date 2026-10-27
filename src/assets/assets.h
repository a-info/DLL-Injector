#pragma once

#include "imgui.h"

#include <filesystem>
#include <string>
#include <vector>

namespace dll_injector::asset_io
{
std::filesystem::path asset_directory(const wchar_t* name, const wchar_t* environment_key);

std::vector<std::filesystem::path> image_files(const std::filesystem::path& directory);

std::vector<unsigned char> read_binary(const std::filesystem::path& path);
std::string stem_utf8(const std::filesystem::path& path);
}

struct ID3D11Device;
struct ID3D11DeviceContext;

namespace dll_injector::avatars
{
void load(const std::filesystem::path& people_directory,
          const std::filesystem::path& logo_directory, const std::filesystem::path& brand_directory,
          ID3D11Device* device, ID3D11DeviceContext* context);
void shutdown();

ImTextureID me();
ImTextureID other(int index);
ImTextureID logo(int index);

ImTextureID brand(const char* name);

bool draw(ImDrawList* draw_list, ImTextureID texture, const ImVec2& top_left, float size,
          float alpha, float rounding = -1.f);
}

