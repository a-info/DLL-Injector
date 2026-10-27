#pragma once

#include "imgui.h"

#include <array>
#include <cstddef>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>

namespace dll_injector::dx11
{
Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> create_rgba_texture(
    ID3D11Device* device, ID3D11DeviceContext* context, const unsigned char* pixels,
    unsigned int width, unsigned int height, bool generate_mips = true);

class pixel_shader_pass
{
  public:
    pixel_shader_pass() = default;
    pixel_shader_pass(const pixel_shader_pass&) = delete;
    pixel_shader_pass& operator=(const pixel_shader_pass&) = delete;

    bool initialize(ID3D11Device* device, ID3D11DeviceContext* context, const char* source,
                    std::size_t source_size, const char* debug_name, std::size_t constants_size,
                    bool linear_sampler, const char* entry_point = "main");

    void reset();
    bool ready() const;

    bool upload_constants(const void* data, std::size_t size) const;
    void bind(ID3D11ShaderResourceView* const* resources = nullptr, unsigned int resource_count = 0,
              unsigned int resource_slot = 1, unsigned int sampler_slot = 1) const;

  private:
    ID3D11DeviceContext* context_ = nullptr;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> shader_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    std::size_t constants_size_ = 0;
    bool requires_sampler_ = false;
};
}

namespace dll_injector::platform
{
class d3d11_renderer final
{
  public:
    d3d11_renderer() = default;
    ~d3d11_renderer();

    d3d11_renderer(const d3d11_renderer&) = delete;
    d3d11_renderer& operator=(const d3d11_renderer&) = delete;

    [[nodiscard]] bool initialize(HWND window);
    [[nodiscard]] bool resize(UINT width, UINT height);

    [[nodiscard]] HRESULT test_occlusion();
    void clear(const std::array<float, 4>& color) const;
    [[nodiscard]] HRESULT present(UINT sync_interval = 1);
    [[nodiscard]] HRESULT last_error() const noexcept;

    [[nodiscard]] ID3D11Device* device() const noexcept;
    [[nodiscard]] ID3D11DeviceContext* context() const noexcept;
    [[nodiscard]] IDXGISwapChain* swap_chain() const noexcept;

  private:
    [[nodiscard]] bool create_render_target();
    void reset() noexcept;

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGISwapChain> swap_chain_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> render_target_;
    bool occluded_ = false;
    HRESULT last_error_ = S_OK;
};
}

struct ID3D11Device;
struct ID3D11DeviceContext;
struct IDXGISwapChain;

namespace dll_injector::snapshot
{

void request();

bool ready();

ImTextureID texture();
void poll(ID3D11Device* device, ID3D11DeviceContext* context, IDXGISwapChain* swap_chain);

void release();
void shutdown();

void attach(ID3D11Device* device, ID3D11DeviceContext* context, IDXGISwapChain* swap_chain);

void capture_backdrop(ImDrawList* draw_list);

void invalidate_backdrop();
bool backdrop_ready();
ImTextureID backdrop();
}

