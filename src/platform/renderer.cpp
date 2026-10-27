
#include "platform/renderer.h"

#include <iterator>
#include <utility>

namespace dll_injector::platform
{
d3d11_renderer::~d3d11_renderer()
{
    reset();
}

bool d3d11_renderer::initialize(HWND window)
{
    reset();
    if (!window)
    {
        last_error_ = E_INVALIDARG;
        return false;
    }

    DXGI_SWAP_CHAIN_DESC description{};
    description.BufferCount = 2;
    description.BufferDesc.Width = 0;
    description.BufferDesc.Height = 0;
    description.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    description.BufferDesc.RefreshRate.Numerator = 60;
    description.BufferDesc.RefreshRate.Denominator = 1;
    description.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    description.OutputWindow = window;
    description.SampleDesc.Count = 1;
    description.SampleDesc.Quality = 0;
    description.Windowed = TRUE;
    description.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    constexpr D3D_FEATURE_LEVEL feature_levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};

    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    Microsoft::WRL::ComPtr<IDXGISwapChain> swap_chain;
    D3D_FEATURE_LEVEL feature_level{};

    const auto create = [&](D3D_DRIVER_TYPE driver_type)
    {
        device.Reset();
        context.Reset();
        swap_chain.Reset();
        return ::D3D11CreateDeviceAndSwapChain(nullptr, driver_type, nullptr, 0, feature_levels,
                                               static_cast<UINT>(std::size(feature_levels)),
                                               D3D11_SDK_VERSION, &description,
                                               swap_chain.GetAddressOf(), device.GetAddressOf(),
                                               &feature_level, context.GetAddressOf());
    };

    HRESULT result = create(D3D_DRIVER_TYPE_HARDWARE);
    if (result == DXGI_ERROR_UNSUPPORTED)
        result = create(D3D_DRIVER_TYPE_WARP);
    if (FAILED(result))
    {
        last_error_ = result;
        return false;
    }

    device_ = std::move(device);
    context_ = std::move(context);
    swap_chain_ = std::move(swap_chain);
    if (!create_render_target())
    {
        const HRESULT failure = last_error_;
        reset();
        last_error_ = failure;
        return false;
    }
    last_error_ = S_OK;
    return true;
}

bool d3d11_renderer::resize(UINT width, UINT height)
{
    if (!swap_chain_ || !context_ || width == 0 || height == 0)
    {
        last_error_ = E_INVALIDARG;
        return false;
    }

    context_->OMSetRenderTargets(0, nullptr, nullptr);
    render_target_.Reset();

    const HRESULT resize_result =
        swap_chain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(resize_result))
    {
        last_error_ = resize_result;
        return false;
    }

    const bool created = create_render_target();
    if (created)
        last_error_ = S_OK;
    return created;
}

HRESULT d3d11_renderer::test_occlusion()
{
    if (!swap_chain_)
        return E_POINTER;
    if (!occluded_)
        return S_OK;

    const HRESULT result = swap_chain_->Present(0, DXGI_PRESENT_TEST);
    if (result != DXGI_STATUS_OCCLUDED)
        occluded_ = false;
    return result;
}

void d3d11_renderer::clear(const std::array<float, 4>& color) const
{
    if (!context_ || !render_target_)
        return;

    ID3D11RenderTargetView* target = render_target_.Get();
    context_->OMSetRenderTargets(1, &target, nullptr);
    context_->ClearRenderTargetView(target, color.data());
}

HRESULT d3d11_renderer::present(UINT sync_interval)
{
    if (!swap_chain_)
        return E_POINTER;

    const HRESULT result = swap_chain_->Present(sync_interval, 0);
    occluded_ = result == DXGI_STATUS_OCCLUDED;
    return result;
}

HRESULT d3d11_renderer::last_error() const noexcept
{
    return last_error_;
}

ID3D11Device* d3d11_renderer::device() const noexcept
{
    return device_.Get();
}

ID3D11DeviceContext* d3d11_renderer::context() const noexcept
{
    return context_.Get();
}

IDXGISwapChain* d3d11_renderer::swap_chain() const noexcept
{
    return swap_chain_.Get();
}

bool d3d11_renderer::create_render_target()
{
    if (!swap_chain_ || !device_)
    {
        last_error_ = E_POINTER;
        return false;
    }

    Microsoft::WRL::ComPtr<ID3D11Texture2D> back_buffer;
    const HRESULT buffer_result = swap_chain_->GetBuffer(0, IID_PPV_ARGS(&back_buffer));
    if (FAILED(buffer_result))
    {
        last_error_ = buffer_result;
        return false;
    }

    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
    const HRESULT target_result =
        device_->CreateRenderTargetView(back_buffer.Get(), nullptr, &target);
    if (FAILED(target_result))
    {
        last_error_ = target_result;
        return false;
    }

    render_target_ = std::move(target);
    return true;
}

void d3d11_renderer::reset() noexcept
{
    if (context_)
        context_->ClearState();
    render_target_.Reset();
    swap_chain_.Reset();
    context_.Reset();
    device_.Reset();
    occluded_ = false;
    last_error_ = S_OK;
}
}


#include <d3dcompiler.h>

#include <cstring>
#include <limits>
#include <string>

namespace dll_injector::dx11
{
Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> create_rgba_texture(
    ID3D11Device* device, ID3D11DeviceContext* context, const unsigned char* pixels,
    unsigned int width, unsigned int height, bool generate_mips)
{
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
    if (!device || !context || !pixels || width == 0 || height == 0)
        return view;

    D3D11_TEXTURE2D_DESC description{};
    description.Width = width;
    description.Height = height;
    description.MipLevels = generate_mips ? 0u : 1u;
    description.ArraySize = 1;
    description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    description.SampleDesc.Count = 1;
    description.Usage = D3D11_USAGE_DEFAULT;
    description.BindFlags =
        D3D11_BIND_SHADER_RESOURCE | (generate_mips ? D3D11_BIND_RENDER_TARGET : 0u);
    description.MiscFlags = generate_mips ? D3D11_RESOURCE_MISC_GENERATE_MIPS : 0u;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    if (FAILED(device->CreateTexture2D(&description, nullptr, &texture)))
        return view;

    context->UpdateSubresource(texture.Get(), 0, nullptr, pixels, width * 4u, 0);

    D3D11_SHADER_RESOURCE_VIEW_DESC view_description{};
    view_description.Format = description.Format;
    view_description.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    view_description.Texture2D.MipLevels = generate_mips ? UINT_MAX : 1u;
    if (FAILED(device->CreateShaderResourceView(texture.Get(), &view_description, &view)))
        return {};

    if (generate_mips)
        context->GenerateMips(view.Get());
    return view;
}

namespace
{
void log_compile_error(const char* debug_name, ID3DBlob* errors)
{
    std::string message = "[DLL Injector] ";
    message += debug_name ? debug_name : "pixel shader";
    message += " failed to compile:\n";
    ::OutputDebugStringA(message.c_str());

    if (errors && errors->GetBufferPointer())
        ::OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
}

bool create_pixel_shader(ID3D11Device* device, const char* source, std::size_t source_size,
                         const char* debug_name, const char* entry_point,
                         Microsoft::WRL::ComPtr<ID3D11PixelShader>& shader)
{
    Microsoft::WRL::ComPtr<ID3DBlob> bytecode;
    Microsoft::WRL::ComPtr<ID3DBlob> errors;
    const HRESULT compiled = ::D3DCompile(source, source_size, nullptr, nullptr, nullptr,
                                          entry_point, "ps_4_0", 0, 0, &bytecode, &errors);
    if (FAILED(compiled) || !bytecode)
    {
        log_compile_error(debug_name, errors.Get());
        return false;
    }

    return SUCCEEDED(device->CreatePixelShader(bytecode->GetBufferPointer(),
                                               bytecode->GetBufferSize(), nullptr, &shader));
}

bool create_constant_buffer(ID3D11Device* device, std::size_t size,
                            Microsoft::WRL::ComPtr<ID3D11Buffer>& buffer)
{
    if (size == 0 || size % 16 != 0 || size > (std::numeric_limits<unsigned int>::max)())
        return false;

    D3D11_BUFFER_DESC description{};
    description.ByteWidth = static_cast<unsigned int>(size);
    description.Usage = D3D11_USAGE_DYNAMIC;
    description.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    return SUCCEEDED(device->CreateBuffer(&description, nullptr, &buffer));
}

bool create_linear_sampler(ID3D11Device* device,
                           Microsoft::WRL::ComPtr<ID3D11SamplerState>& sampler)
{
    D3D11_SAMPLER_DESC description{};
    description.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    description.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    description.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    description.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    description.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
    description.MaxLOD = D3D11_FLOAT32_MAX;
    return SUCCEEDED(device->CreateSamplerState(&description, &sampler));
}
}

bool pixel_shader_pass::initialize(ID3D11Device* device, ID3D11DeviceContext* context,
                                   const char* source, std::size_t source_size,
                                   const char* debug_name, std::size_t constants_size,
                                   bool linear_sampler, const char* entry_point)
{
    if (ready())
        return true;
    if (!device || !context || !source || source_size == 0 || !entry_point ||
        entry_point[0] == '\0')
        return false;

    Microsoft::WRL::ComPtr<ID3D11PixelShader> shader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler;

    if (!create_pixel_shader(device, source, source_size, debug_name, entry_point, shader) ||
        !create_constant_buffer(device, constants_size, constants) ||
        (linear_sampler && !create_linear_sampler(device, sampler)))
        return false;

    context_ = context;
    shader_ = std::move(shader);
    constants_ = std::move(constants);
    sampler_ = std::move(sampler);
    constants_size_ = constants_size;
    requires_sampler_ = linear_sampler;
    return true;
}

void pixel_shader_pass::reset()
{
    sampler_.Reset();
    constants_.Reset();
    shader_.Reset();
    context_ = nullptr;
    constants_size_ = 0;
    requires_sampler_ = false;
}

bool pixel_shader_pass::ready() const
{
    return context_ && shader_ && constants_ && (!requires_sampler_ || sampler_);
}

bool pixel_shader_pass::upload_constants(const void* data, std::size_t size) const
{
    if (!ready() || !data || size != constants_size_)
        return false;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context_->Map(constants_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
        return false;

    std::memcpy(mapped.pData, data, size);
    context_->Unmap(constants_.Get(), 0);
    return true;
}

void pixel_shader_pass::bind(ID3D11ShaderResourceView* const* resources,
                             unsigned int resource_count, unsigned int resource_slot,
                             unsigned int sampler_slot) const
{
    if (!ready())
        return;

    ID3D11Buffer* constants = constants_.Get();
    context_->PSSetShader(shader_.Get(), nullptr, 0);
    context_->PSSetConstantBuffers(0, 1, &constants);

    if (resources && resource_count > 0)
        context_->PSSetShaderResources(resource_slot, resource_count, resources);

    if (sampler_)
    {
        ID3D11SamplerState* sampler = sampler_.Get();
        context_->PSSetSamplers(sampler_slot, 1, &sampler);
    }
}
}


#include <d3d11.h>
#include <wrl/client.h>

namespace dll_injector::snapshot
{
namespace
{
struct texture_copy
{
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
    UINT width = 0;
    UINT height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;

    void reset()
    {
        view.Reset();
        texture.Reset();
        width = height = 0;
        format = DXGI_FORMAT_UNKNOWN;
    }

    bool ensure(ID3D11Device* device, const D3D11_TEXTURE2D_DESC& source)
    {
        if (texture && width == source.Width && height == source.Height && format == source.Format)
            return true;

        reset();

        D3D11_TEXTURE2D_DESC copy = source;
        copy.Usage = D3D11_USAGE_DEFAULT;
        copy.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        copy.CPUAccessFlags = 0;
        copy.MiscFlags = 0;
        copy.MipLevels = 1;
        copy.SampleDesc.Count = 1;
        copy.SampleDesc.Quality = 0;

        Microsoft::WRL::ComPtr<ID3D11Texture2D> next_texture;
        if (FAILED(device->CreateTexture2D(&copy, nullptr, &next_texture)))
            return false;

        D3D11_SHADER_RESOURCE_VIEW_DESC view_description{};
        view_description.Format = copy.Format;
        view_description.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        view_description.Texture2D.MipLevels = 1;

        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> next_view;
        if (FAILED(device->CreateShaderResourceView(next_texture.Get(), &view_description,
                                                    &next_view)))
            return false;

        texture = std::move(next_texture);
        view = std::move(next_view);
        width = source.Width;
        height = source.Height;
        format = source.Format;
        return true;
    }
};

texture_copy g_snapshot;
texture_copy g_backdrop;
bool g_requested = false;
bool g_ready = false;
bool g_backdrop_ready = false;

ID3D11Device* g_device = nullptr;
ID3D11DeviceContext* g_context = nullptr;
IDXGISwapChain* g_swap_chain = nullptr;

void backdrop_callback(const ImDrawList*, const ImDrawCmd*)
{
    if (!g_device || !g_context || !g_swap_chain)
        return;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> backbuffer;
    if (FAILED(g_swap_chain->GetBuffer(0, IID_PPV_ARGS(&backbuffer))))
        return;

    D3D11_TEXTURE2D_DESC description{};
    backbuffer->GetDesc(&description);
    if (!g_backdrop.ensure(g_device, description))
        return;

    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> render_target;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth_stencil;
    g_context->OMGetRenderTargets(1, &render_target, &depth_stencil);
    g_context->OMSetRenderTargets(0, nullptr, nullptr);
    g_context->CopyResource(g_backdrop.texture.Get(), backbuffer.Get());

    ID3D11RenderTargetView* target = render_target.Get();
    g_context->OMSetRenderTargets(1, &target, depth_stencil.Get());
    g_backdrop_ready = true;
}
}

void attach(ID3D11Device* device, ID3D11DeviceContext* context, IDXGISwapChain* swap_chain)
{
    g_device = device;
    g_context = context;
    g_swap_chain = swap_chain;
}

void capture_backdrop(ImDrawList* draw_list)
{
    if (!draw_list || !g_device)
        return;

    draw_list->AddCallback(backdrop_callback, nullptr);
    draw_list->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
}

void invalidate_backdrop()
{
    g_backdrop_ready = false;
    g_backdrop.reset();
}

bool backdrop_ready()
{
    return g_backdrop_ready && g_backdrop.view;
}

ImTextureID backdrop()
{
    return g_backdrop.view ? reinterpret_cast<ImTextureID>(g_backdrop.view.Get())
                           : ImTextureID_Invalid;
}

void request()
{
    g_requested = true;
    g_ready = false;
}

bool ready()
{
    return g_ready && g_snapshot.view;
}

ImTextureID texture()
{
    return g_snapshot.view ? reinterpret_cast<ImTextureID>(g_snapshot.view.Get())
                           : ImTextureID_Invalid;
}

void release()
{
    g_snapshot.reset();
    g_ready = false;
    g_requested = false;
}

void shutdown()
{
    g_snapshot.reset();
    g_backdrop.reset();
    g_requested = g_ready = g_backdrop_ready = false;
    g_device = nullptr;
    g_context = nullptr;
    g_swap_chain = nullptr;
}

void poll(ID3D11Device* device, ID3D11DeviceContext* context, IDXGISwapChain* swap_chain)
{
    if (!g_requested || !device || !context || !swap_chain)
        return;
    g_requested = false;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> backbuffer;
    if (FAILED(swap_chain->GetBuffer(0, IID_PPV_ARGS(&backbuffer))))
        return;

    D3D11_TEXTURE2D_DESC description{};
    backbuffer->GetDesc(&description);
    if (!g_snapshot.ensure(device, description))
        return;

    context->CopyResource(g_snapshot.texture.Get(), backbuffer.Get());
    g_ready = true;
}
}

