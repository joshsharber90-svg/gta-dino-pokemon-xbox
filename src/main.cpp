#include <windows.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Gaming.Input.h>
#include <winrt/Windows.Graphics.Display.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Core.h>

#include "d3d_types.h"
#include "city_world.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <sstream>

using namespace winrt;
using namespace winrt::Windows::ApplicationModel;
using namespace winrt::Windows::ApplicationModel::Core;
using namespace winrt::Windows::Gaming::Input;
using namespace winrt::Windows::UI::Core;
using namespace winrt::Windows::System;

static std::string WideToUtf8(const std::wstring& w)
{
    if (w.empty()) return {};
    int sz = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(sz, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), sz, nullptr, nullptr);
    return out;
}

static float ApplyDeadzone(float v, float dz = 0.14f)
{
    if (!std::isfinite(v)) return 0.0f;
    if (std::fabs(v) < dz) return 0.0f;
    return (v > 0.0f ? (v - dz) : (v + dz)) / (1.0f - dz);
}

class XboxGameApp : public implements<XboxGameApp, IFrameworkViewSource, IFrameworkView>
{
public:
    IFrameworkView CreateView() { return *this; }

    void Initialize(CoreApplicationView const&) {}

    void SetWindow(CoreWindow const& window)
    {
        m_window = window;
        {
            auto bounds = m_window.Bounds();
            UpdatePixelSize(bounds.Width, bounds.Height);
        }
        m_window.Closed([this](auto&&, auto&&) { m_running = false; });
        m_window.SizeChanged([this](auto&&, WindowSizeChangedEventArgs const& args) {
            UpdatePixelSize(args.Size().Width, args.Size().Height);
            if (m_swapChain) ResizeSwapChain();
        });
    }

    void Load(hstring const&) {}

    void Run()
    {
        m_window.Activate();
        if (!InitD3D()) return;

        std::string pkgRoot = WideToUtf8(Package::Current().InstalledLocation().Path().c_str());
        std::string assetRoot = pkgRoot + "/assets";
        if (!InitPipeline(assetRoot + "/shaders/pbr.hlsl")) return;
        m_world.Init(m_device.Get(), m_ctx.Get(), assetRoot);

        auto prevTime = std::chrono::steady_clock::now();
        float totalTime = 0.0f;

        while (m_running)
        {
            m_window.Dispatcher().ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent);

            auto now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(now - prevTime).count();
            prevTime = now;
            dt = std::clamp(dt, 0.001f, 0.05f);
            totalTime += dt;

            PollInput(dt);
            m_world.Update(dt, totalTime, m_moveX, m_moveZ, m_sprinting, m_camYaw);
            RenderFrame(totalTime);
        }
    }

    void Uninitialize() {}

private:
    // Convert CoreWindow size in DIPs to physical pixels so the swapchain renders at native TV resolution.
    void UpdatePixelSize(float dipW, float dipH)
    {
        float scale = 1.0f;
        try
        {
            scale = static_cast<float>(winrt::Windows::Graphics::Display::DisplayInformation::GetForCurrentView().RawPixelsPerViewPixel());
        }
        catch (...)
        {
            scale = 1.0f;
        }
        if (!std::isfinite(scale) || scale <= 0.0f) scale = 1.0f;

        float pw = std::isfinite(dipW) ? dipW * scale : 1920.0f;
        float ph = std::isfinite(dipH) ? dipH * scale : 1080.0f;
        if (pw < 1.0f) pw = 1920.0f;
        if (ph < 1.0f) ph = 1080.0f;
        pw = std::clamp(pw, 1.0f, 3840.0f);
        ph = std::clamp(ph, 1.0f, 2160.0f);
        m_width = static_cast<uint32_t>(std::lround(pw));
        m_height = static_cast<uint32_t>(std::lround(ph));
    }

    bool InitD3D()
    {
        D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        if (FAILED(D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
            levels, _countof(levels), D3D11_SDK_VERSION,
            &m_device, nullptr, &m_ctx)))
        {
            return false;
        }

        ComPtr<IDXGIDevice3> dxgiDevice;
        if (FAILED(m_device.As(&dxgiDevice)) || !dxgiDevice) return false;
        ComPtr<IDXGIAdapter> adapter;
        if (FAILED(dxgiDevice->GetAdapter(&adapter)) || !adapter) return false;
        ComPtr<IDXGIFactory2> factory;
        if (FAILED(adapter->GetParent(IID_PPV_ARGS(&factory))) || !factory) return false;

        DXGI_SWAP_CHAIN_DESC1 scd = {};
        scd.Width = m_width;
        scd.Height = m_height;
        scd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        scd.SampleDesc.Count = 1;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.BufferCount = 2;
        scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        scd.Scaling = DXGI_SCALING_STRETCH;

        if (FAILED(factory->CreateSwapChainForCoreWindow(
            m_device.Get(), winrt::get_unknown(m_window), &scd, nullptr, &m_swapChain)))
        {
            return false;
        }

        if (!CreateBackBufferTargets()) return false;
        CreateShadowMap();
        m_fallbackWhite = CreateSolidTexture(m_device.Get(), 255, 255, 255, 255);
        return true;
    }

    bool CreateBackBufferTargets()
    {
        m_rtv.Reset();
        m_dsv.Reset();

        ComPtr<ID3D11Texture2D> backBuf;
        if (FAILED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuf))) || !backBuf) return false;
        if (FAILED(m_device->CreateRenderTargetView(backBuf.Get(), nullptr, &m_rtv))) return false;

        D3D11_TEXTURE2D_DESC dsd = {};
        dsd.Width = m_width;
        dsd.Height = m_height;
        dsd.MipLevels = 1;
        dsd.ArraySize = 1;
        dsd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        dsd.SampleDesc.Count = 1;
        dsd.BindFlags = D3D11_BIND_DEPTH_STENCIL;

        ComPtr<ID3D11Texture2D> depthTex;
        if (FAILED(m_device->CreateTexture2D(&dsd, nullptr, &depthTex)) || !depthTex) return false;
        if (FAILED(m_device->CreateDepthStencilView(depthTex.Get(), nullptr, &m_dsv))) return false;
        return true;
    }

    void ResizeSwapChain()
    {
        m_ctx->OMSetRenderTargets(0, nullptr, nullptr);
        m_rtv.Reset();
        m_dsv.Reset();
        if (FAILED(m_swapChain->ResizeBuffers(2, m_width, m_height, DXGI_FORMAT_B8G8R8A8_UNORM, 0))) return;
        CreateBackBufferTargets();
    }

    void CreateShadowMap()
    {
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = 2048;
        td.Height = 2048;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R32_TYPELESS;
        td.SampleDesc.Count = 1;
        td.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;

        ComPtr<ID3D11Texture2D> shadowTex;
        m_device->CreateTexture2D(&td, nullptr, &shadowTex);

        D3D11_DEPTH_STENCIL_VIEW_DESC dsvd = {};
        dsvd.Format = DXGI_FORMAT_D32_FLOAT;
        dsvd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        m_device->CreateDepthStencilView(shadowTex.Get(), &dsvd, &m_shadowDSV);

        D3D11_SHADER_RESOURCE_VIEW_DESC srvd = {};
        srvd.Format = DXGI_FORMAT_R32_FLOAT;
        srvd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srvd.Texture2D.MipLevels = 1;
        m_device->CreateShaderResourceView(shadowTex.Get(), &srvd, &m_shadowSRV);
    }

    bool InitPipeline(const std::string& hlslPath)
    {
        std::ifstream f(hlslPath);
        if (!f.is_open()) return false;
        std::stringstream ss;
        ss << f.rdbuf();
        std::string src = ss.str();

        auto compile = [&](const char* entry, const char* target, ComPtr<ID3DBlob>& blob) {
            ComPtr<ID3DBlob> err;
            HRESULT hr = D3DCompile(src.data(), src.size(), hlslPath.c_str(), nullptr, nullptr, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &err);
            return SUCCEEDED(hr);
        };

        ComPtr<ID3DBlob> vsBlob, psBlob, shadowVsBlob, skyVsBlob, skyPsBlob;
        if (!compile("MainVS", "vs_5_0", vsBlob)) return false;
        if (!compile("MainPS", "ps_5_0", psBlob)) return false;
        if (!compile("ShadowVS", "vs_5_0", shadowVsBlob)) return false;
        if (!compile("SkyVS", "vs_5_0", skyVsBlob)) return false;
        if (!compile("SkyPS", "ps_5_0", skyPsBlob)) return false;

        m_device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &m_mainVS);
        m_device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_mainPS);
        m_device->CreateVertexShader(shadowVsBlob->GetBufferPointer(), shadowVsBlob->GetBufferSize(), nullptr, &m_shadowVS);
        m_device->CreateVertexShader(skyVsBlob->GetBufferPointer(), skyVsBlob->GetBufferSize(), nullptr, &m_skyVS);
        m_device->CreatePixelShader(skyPsBlob->GetBufferPointer(), skyPsBlob->GetBufferSize(), nullptr, &m_skyPS);

        D3D11_INPUT_ELEMENT_DESC layout[] = {
            { "POSITION",     0, DXGI_FORMAT_R32G32B32_FLOAT,    0, offsetof(PbrVertex, pos),     D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "NORMAL",       0, DXGI_FORMAT_R32G32B32_FLOAT,    0, offsetof(PbrVertex, normal),  D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD",     0, DXGI_FORMAT_R32G32_FLOAT,       0, offsetof(PbrVertex, uv),      D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TANGENT",      0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(PbrVertex, tangent), D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "BLENDINDICES", 0, DXGI_FORMAT_R32G32B32A32_UINT,  0, offsetof(PbrVertex, joints),  D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "BLENDWEIGHT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(PbrVertex, weights), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        m_device->CreateInputLayout(layout, _countof(layout), vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), &m_inputLayout);

        auto makeCB = [&](UINT sz, ComPtr<ID3D11Buffer>& buf) {
            D3D11_BUFFER_DESC bd = {};
            bd.ByteWidth = (sz + 15) & ~15u;
            bd.Usage = D3D11_USAGE_DEFAULT;
            bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            m_device->CreateBuffer(&bd, nullptr, &buf);
        };
        makeCB(sizeof(FrameCB), m_frameCB);
        makeCB(sizeof(ObjectCB), m_objectCB);
        makeCB(sizeof(BoneCB), m_boneCB);

        // Samplers
        D3D11_SAMPLER_DESC sd = {};
        sd.Filter = D3D11_FILTER_ANISOTROPIC;
        sd.MaxAnisotropy = 8;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        m_device->CreateSamplerState(&sd, &m_wrapSampler);

        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        m_device->CreateSamplerState(&sd, &m_clampSampler);

        D3D11_SAMPLER_DESC ssd = {};
        ssd.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        ssd.AddressU = ssd.AddressV = ssd.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
        ssd.BorderColor[0] = ssd.BorderColor[1] = ssd.BorderColor[2] = ssd.BorderColor[3] = 1.0f;
        ssd.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
        m_device->CreateSamplerState(&ssd, &m_shadowSampler);

        D3D11_DEPTH_STENCIL_DESC dsd = {};
        dsd.DepthEnable = TRUE;
        dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        dsd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        m_device->CreateDepthStencilState(&dsd, &m_depthDefault);

        dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        m_device->CreateDepthStencilState(&dsd, &m_depthSky);

        D3D11_RASTERIZER_DESC rd = {};
        rd.FillMode = D3D11_FILL_SOLID;
        rd.CullMode = D3D11_CULL_NONE; // glTF double-sided friendly
        rd.DepthClipEnable = TRUE;
        m_device->CreateRasterizerState(&rd, &m_rastDefault);

        return true;
    }

    void PollInput(float dt)
    {
        m_moveX = 0.0f;
        m_moveZ = 0.0f;
        float lookX = 0.0f, lookY = 0.0f;

        // Xbox Series S Gamepad via Windows.Gaming.Input
        auto pads = Gamepad::Gamepads();
        if (pads.Size() > 0)
        {
            auto reading = pads.GetAt(0).GetCurrentReading();
            // Un-inverted Left Stick: +X right, +Y forward
            m_moveX = ApplyDeadzone(static_cast<float>(reading.LeftThumbstickX));
            m_moveZ = ApplyDeadzone(static_cast<float>(reading.LeftThumbstickY));
            // Un-inverted Right Stick X & Y: +X orbit right, +Y pitch up
            lookX = ApplyDeadzone(static_cast<float>(reading.RightThumbstickX));
            lookY = ApplyDeadzone(static_cast<float>(reading.RightThumbstickY));

            bool lsPressed = (reading.Buttons & GamepadButtons::LeftThumbstick) == GamepadButtons::LeftThumbstick;
            if (lsPressed && !m_prevLsPressed) m_sprintToggle = !m_sprintToggle;
            m_prevLsPressed = lsPressed;
            m_sprinting = m_sprintToggle; // LS click only; RT reserved for roar/tools/weapons
            if (std::fabs(m_moveX) < 0.05f && std::fabs(m_moveZ) < 0.05f) m_sprintToggle = false;
        }
        else
        {
            // PC UWP keyboard fallback
            auto down = [&](VirtualKey k) {
                return (m_window.GetAsyncKeyState(k) & CoreVirtualKeyStates::Down) == CoreVirtualKeyStates::Down;
            };
            if (down(VirtualKey::W)) m_moveZ += 1.0f;
            if (down(VirtualKey::S)) m_moveZ -= 1.0f;
            if (down(VirtualKey::D)) m_moveX += 1.0f;
            if (down(VirtualKey::A)) m_moveX -= 1.0f;
            if (down(VirtualKey::Right)) lookX += 1.0f;
            if (down(VirtualKey::Left))  lookX -= 1.0f;
            if (down(VirtualKey::Up))    lookY += 1.0f;
            if (down(VirtualKey::Down))  lookY -= 1.0f;
            m_sprinting = down(VirtualKey::Shift);
        }

        m_camYaw   += lookX * 2.3f * dt;
        m_camPitch  = std::clamp(m_camPitch - lookY * 1.7f * dt, -0.35f, 1.05f); // stick up -> camera lowers -> view pitches up
    }

    void RenderFrame(float totalTime)
    {
        XMFLOAT3 playerPos = m_world.GetPlayerPos();
        XMFLOAT3 target = { playerPos.x, playerPos.y + 1.55f, playerPos.z };

        // Third-person orbit camera with smooth spring & collision clamping
        float camDist = 6.2f;
        float horiz = camDist * std::cos(m_camPitch);
        XMFLOAT3 desiredCam = {
            target.x - std::sin(m_camYaw) * horiz,
            target.y + std::sin(m_camPitch) * camDist + 1.1f,
            target.z - std::cos(m_camYaw) * horiz
        };
        XMFLOAT3 camPos = m_world.ClampCameraPos(target, desiredCam);

        XMMATRIX view = XMMatrixLookAtLH(
            XMLoadFloat3(&camPos),
            XMLoadFloat3(&target),
            XMVectorSet(0, 1, 0, 0)
        );
        XMMATRIX proj = XMMatrixPerspectiveFovLH(
            XMConvertToRadians(58.0f),
            static_cast<float>(m_width) / static_cast<float>(m_height),
            0.15f, 350.0f
        );

        // Directional sun shadow frustum centered around player
        XMVECTOR sunDir = XMVector3Normalize(XMVectorSet(0.45f, 0.78f, -0.42f, 0.0f));
        XMVECTOR focus = XMLoadFloat3(&playerPos);
        XMVECTOR lightPos = XMVectorAdd(focus, XMVectorScale(sunDir, 65.0f));
        XMMATRIX lightView = XMMatrixLookAtLH(lightPos, focus, XMVectorSet(0, 1, 0, 0));
        XMMATRIX lightProj = XMMatrixOrthographicLH(95.0f, 95.0f, 5.0f, 180.0f);
        XMMATRIX lightVP = lightView * lightProj;

        FrameCB fcb = {};
        XMStoreFloat4x4(&fcb.view, view);
        XMStoreFloat4x4(&fcb.proj, proj);
        XMStoreFloat4x4(&fcb.viewProj, view * proj);
        XMStoreFloat4x4(&fcb.lightViewProj, lightVP);
        fcb.cameraPos = { camPos.x, camPos.y, camPos.z, totalTime };
        XMFLOAT3 sd;
        XMStoreFloat3(&sd, sunDir);
        fcb.sunDir   = { sd.x, sd.y, sd.z, 3.2f };
        fcb.sunColor = { 1.0f, 0.96f, 0.88f, 0.0045f }; // fog density in w
        fcb.fogColor = { 0.62f, 0.74f, 0.88f, 35.0f };  // fog start dist in w
        m_ctx->UpdateSubresource(m_frameCB.Get(), 0, nullptr, &fcb, 0, 0);

        ID3D11Buffer* cbs[3] = { m_frameCB.Get(), m_objectCB.Get(), m_boneCB.Get() };
        m_ctx->VSSetConstantBuffers(0, 3, cbs);
        m_ctx->PSSetConstantBuffers(0, 3, cbs);
        m_ctx->IASetInputLayout(m_inputLayout.Get());
        m_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_ctx->RSSetState(m_rastDefault.Get());
        m_ctx->OMSetDepthStencilState(m_depthDefault.Get(), 0);

        // PASS 1: 2048x2048 Directional Shadow Map
        ID3D11ShaderResourceView* nullSRV = nullptr;
        m_ctx->PSSetShaderResources(3, 1, &nullSRV);
        m_ctx->OMSetRenderTargets(0, nullptr, m_shadowDSV.Get());
        m_ctx->ClearDepthStencilView(m_shadowDSV.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
        D3D11_VIEWPORT svp = { 0, 0, 2048.0f, 2048.0f, 0.0f, 1.0f };
        m_ctx->RSSetViewports(1, &svp);
        m_ctx->VSSetShader(m_shadowVS.Get(), nullptr, 0);
        m_ctx->PSSetShader(nullptr, nullptr, 0);
        m_world.Draw(m_ctx.Get(), m_objectCB.Get(), m_boneCB.Get(), m_fallbackWhite.Get(), true);

        // PASS 2: Main PBR Pass
        if (!m_rtv || !m_dsv) { m_swapChain->Present(1, 0); return; }
        float clearColor[4] = { 0.52f, 0.68f, 0.86f, 1.0f };
        ID3D11RenderTargetView* rtv = m_rtv.Get();
        m_ctx->OMSetRenderTargets(1, &rtv, m_dsv.Get());
        m_ctx->ClearRenderTargetView(rtv, clearColor);
        m_ctx->ClearDepthStencilView(m_dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
        D3D11_VIEWPORT vp = { 0, 0, static_cast<float>(m_width), static_cast<float>(m_height), 0.0f, 1.0f };
        m_ctx->RSSetViewports(1, &vp);

        ID3D11SamplerState* samplers[3] = { m_wrapSampler.Get(), m_clampSampler.Get(), m_shadowSampler.Get() };
        m_ctx->PSSetSamplers(0, 3, samplers);
        ID3D11ShaderResourceView* globalSRVs[2] = { m_shadowSRV.Get(), m_world.GetSkySRV() ? m_world.GetSkySRV() : m_fallbackWhite.Get() };
        m_ctx->PSSetShaderResources(3, 2, globalSRVs);

        m_ctx->VSSetShader(m_mainVS.Get(), nullptr, 0);
        m_ctx->PSSetShader(m_mainPS.Get(), nullptr, 0);
        m_world.Draw(m_ctx.Get(), m_objectCB.Get(), m_boneCB.Get(), m_fallbackWhite.Get(), false);

        // PASS 3: Equirectangular Skybox Dome
        m_ctx->OMSetDepthStencilState(m_depthSky.Get(), 0);
        m_ctx->IASetInputLayout(nullptr);
        m_ctx->VSSetShader(m_skyVS.Get(), nullptr, 0);
        m_ctx->PSSetShader(m_skyPS.Get(), nullptr, 0);
        m_ctx->Draw(3, 0);

        m_swapChain->Present(1, 0); // 60fps VSync on Xbox Series S
    }

    CoreWindow m_window{ nullptr };
    bool m_running = true;
    uint32_t m_width = 1920;
    uint32_t m_height = 1080;

    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext> m_ctx;
    ComPtr<IDXGISwapChain1> m_swapChain;
    ComPtr<ID3D11RenderTargetView> m_rtv;
    ComPtr<ID3D11DepthStencilView> m_dsv;
    ComPtr<ID3D11DepthStencilView> m_shadowDSV;
    ComPtr<ID3D11ShaderResourceView> m_shadowSRV;
    ComPtr<ID3D11ShaderResourceView> m_fallbackWhite;

    ComPtr<ID3D11VertexShader> m_mainVS, m_shadowVS, m_skyVS;
    ComPtr<ID3D11PixelShader> m_mainPS, m_skyPS;
    ComPtr<ID3D11InputLayout> m_inputLayout;
    ComPtr<ID3D11Buffer> m_frameCB, m_objectCB, m_boneCB;
    ComPtr<ID3D11SamplerState> m_wrapSampler, m_clampSampler, m_shadowSampler;
    ComPtr<ID3D11DepthStencilState> m_depthDefault, m_depthSky;
    ComPtr<ID3D11RasterizerState> m_rastDefault;

    CityWorld m_world;
    float m_moveX = 0.0f, m_moveZ = 0.0f;
    float m_camYaw = 3.14159f;
    float m_camPitch = 0.22f;
    bool m_sprinting = false;
    bool m_sprintToggle = false;
    bool m_prevLsPressed = false;
};

int __stdcall wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    init_apartment();
    CoreApplication::Run(make<XboxGameApp>());
    return 0;
}
