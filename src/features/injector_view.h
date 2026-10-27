#pragma once

#include <string>

struct ID3D11Device;
struct ID3D11DeviceContext;

namespace dll_injector
{
void render_injector_screen();

void injector_set_device(ID3D11Device* device, ID3D11DeviceContext* context);

void injector_add_dropped_dll(const std::string& utf8_path);
}

