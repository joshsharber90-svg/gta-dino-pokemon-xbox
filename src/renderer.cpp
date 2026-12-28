#include "renderer.h"
#include "physics.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <utility>
#include <vector>

ViewportRect Renderer::GetSplitViewport(int playerIdx, int activePlayers, uint32_t width, uint32_t height)
{
    float w = static_cast<float>(width);
    float h = static_cast<float>(height);
    if (activePlayers <= 1) return { 0, 0, w, h };
    if (activePlayers == 2)
    {
        return (playerIdx == 0) ? ViewportRect{ 0, 0, w, h * 0.5f } : ViewportRect{ 0, h * 0.5f, w, h * 0.5f };
    }
    float hw = w * 0.5f;
    float hh = h * 0.5f;
    int col = playerIdx & 1;
    int row = (playerIdx >> 1) & 1;
    return { col * hw, row * hh, hw, hh };
}

bool Renderer::CreateShadowCascade(ComPtr<ID3D11DepthStencilView>& dsv, ComPtr<ID3D11ShaderResourceView>& srv)
{
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = SHADOW_SIZE;
    td.Height = SHADOW_SIZE;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R32_TYPELESS;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;

    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(m_device->CreateTexture2D(&td, nullptr, &tex))) return false;

    D3D11_DEPTH_STENCIL_VIEW_DESC dsvd = {};
    dsvd.Format = DXGI_FORMAT_D32_FLOAT;
    dsvd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    if (FAILED(m_device->CreateDepthStencilView(tex.Get(), &dsvd, &dsv))) return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC srvd = {};
    srvd.Format = DXGI_FORMAT_R32_FLOAT;
    srvd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvd.Texture2D.MipLevels = 1;
    if (FAILED(m_device->CreateShaderResourceView(tex.Get(), &srvd, &srv))) return false;

    return true;
}

bool Renderer::CreateSizeDependentResources()
{
    m_backbufferRTV.Reset();
    m_hdrTex.Reset(); m_hdrRTV.Reset(); m_hdrSRV.Reset();
    m_dsv.Reset(); m_depthSRV.Reset();
    for (int i = 0; i < 2; ++i) { m_bloomRTV[i].Reset(); m_bloomSRV[i].Reset(); }

    ComPtr<ID3D11Texture2D> backBuffer;
    if (FAILED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer)))) return false;
    if (FAILED(m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, &m_backbufferRTV))) return false;

    // HDR offscreen scene target (R16G16B16A16_FLOAT)
    D3D11_TEXTURE2D_DESC hd = {};
    hd.Width = m_width;
    hd.Height = m_height;
    hd.MipLevels = 1;
    hd.ArraySize = 1;
    hd.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    hd.SampleDesc.Count = 1;
    hd.Usage = D3D11_USAGE_DEFAULT;
    hd.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(m_device->CreateTexture2D(&hd, nullptr, &m_hdrTex))) return false;
    if (FAILED(m_device->CreateRenderTargetView(m_hdrTex.Get(), nullptr, &m_hdrRTV))) return false;
    if (FAILED(m_device->CreateShaderResourceView(m_hdrTex.Get(), nullptr, &m_hdrSRV))) return false;

    // Main Depth-Stencil (v3.5.0: R24G8_TYPELESS so CompositePS can sample depth for GTAO/SSAO contact shadows)
    D3D11_TEXTURE2D_DESC dd = {};
    dd.Width = m_width;
    dd.Height = m_height;
    dd.MipLevels = 1;
    dd.ArraySize = 1;
    dd.Format = DXGI_FORMAT_R24G8_TYPELESS;
    dd.SampleDesc.Count = 1;
    dd.Usage = D3D11_USAGE_DEFAULT;
    dd.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> depthTex;
    if (FAILED(m_device->CreateTexture2D(&dd, nullptr, &depthTex))) return false;

    D3D11_DEPTH_STENCIL_VIEW_DESC dsvd = {};
    dsvd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dsvd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    if (FAILED(m_device->CreateDepthStencilView(depthTex.Get(), &dsvd, &m_dsv))) return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC dsrvd = {};
    dsrvd.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    dsrvd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    dsrvd.Texture2D.MipLevels = 1;
    if (FAILED(m_device->CreateShaderResourceView(depthTex.Get(), &dsrvd, &m_depthSRV))) return false;

    // Half-res Bloom targets
    m_bloomW = std::max(1u, m_width / 2);
    m_bloomH = std::max(1u, m_height / 2);
    D3D11_TEXTURE2D_DESC bd = hd;
    bd.Width = m_bloomW;
    bd.Height = m_bloomH;
    for (int i = 0; i < 2; ++i)
    {
        ComPtr<ID3D11Texture2D> btex;
        if (FAILED(m_device->CreateTexture2D(&bd, nullptr, &btex))) return false;
        if (FAILED(m_device->CreateRenderTargetView(btex.Get(), nullptr, &m_bloomRTV[i]))) return false;
        if (FAILED(m_device->CreateShaderResourceView(btex.Get(), nullptr, &m_bloomSRV[i]))) return false;
    }

    return true;
}

bool Renderer::LoadShaderFile(
    const AssetResolver& resolver,
    const std::string& csoRel,
    const std::string& hlslRel,
    const char* entry,
    const char* target,
    std::vector<uint8_t>& out)
{
    // If a Wi-Fi content update supplied an overridden .hlsl shader, compile it first!
    if (resolver.HasOverride(hlslRel))
    {
        std::string hlslPath = resolver.Resolve(hlslRel);
        std::string src;
        if (AssetResolver::ReadTextFile(hlslPath, src))
        {
            ComPtr<ID3DBlob> blob, err;
            if (SUCCEEDED(D3DCompile(src.data(), src.size(), hlslPath.c_str(), nullptr, nullptr, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &err)))
            {
                out.resize(blob->GetBufferSize());
                std::memcpy(out.data(), blob->GetBufferPointer(), out.size());
                return true;
            }
        }
    }
    // Prefer precompiled .cso directly (zero runtime D3DCompile overhead on Xbox!)
    // Only accept a bytecode blob that starts with the 4-byte "DXBC" header; a corrupt
    // Wi-Fi override in LocalFolder/content falls back to the packaged .cso.
    auto readValidCso = [&](const std::string& path) -> bool
    {
        std::ifstream cf(path, std::ios::binary | std::ios::ate);
        if (!cf) return false;
        auto sz = cf.tellg();
        if (sz < 4) return false;
        std::vector<uint8_t> bytes(static_cast<size_t>(sz));
        cf.seekg(0);
        cf.read(reinterpret_cast<char*>(bytes.data()), sz);
        if (!cf || bytes[0] != 'D' || bytes[1] != 'X' || bytes[2] != 'B' || bytes[3] != 'C') return false;
        out = std::move(bytes);
        return true;
    };
    if (readValidCso(resolver.Resolve(csoRel))) return true;
    if (resolver.HasOverride(csoRel) && readValidCso(resolver.PackageAssetsDir() + "/" + csoRel)) return true;
    // Fallback to runtime HLSL compile
    std::string hlslPath = resolver.Resolve(hlslRel);
    std::string src;
    if (!AssetResolver::ReadTextFile(hlslPath, src)) return false;
    ComPtr<ID3DBlob> blob, err;
    if (FAILED(D3DCompile(src.data(), src.size(), hlslPath.c_str(), nullptr, nullptr, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &err)))
        return false;
    out.resize(blob->GetBufferSize());
    std::memcpy(out.data(), blob->GetBufferPointer(), out.size());
    return true;
}

bool Renderer::InitShaders(const AssetResolver& resolver)
{
    std::vector<uint8_t> b;
    if (!LoadShaderFile(resolver, "shaders/MainVS.cso", "shaders/pbr.hlsl", "MainVS", "vs_5_0", b)) return false;
    if (FAILED(m_device->CreateVertexShader(b.data(), b.size(), nullptr, &m_mainVS))) return false;

    D3D11_INPUT_ELEMENT_DESC ied[] = {
        { "POSITION",     0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL",       0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD",     0, DXGI_FORMAT_R32G32_FLOAT,       0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TANGENT",      0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "BLENDINDICES", 0, DXGI_FORMAT_R32G32B32A32_UINT,  0, 48, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "BLENDWEIGHT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 64, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    if (FAILED(m_device->CreateInputLayout(ied, 6, b.data(), b.size(), &m_pbrLayout))) return false;

    if (!LoadShaderFile(resolver, "shaders/MainPS.cso", "shaders/pbr.hlsl", "MainPS", "ps_5_0", b)) return false;
    if (FAILED(m_device->CreatePixelShader(b.data(), b.size(), nullptr, &m_mainPS))) return false;

    if (!LoadShaderFile(resolver, "shaders/ShadowVS.cso", "shaders/pbr.hlsl", "ShadowVS", "vs_5_0", b)) return false;
    if (FAILED(m_device->CreateVertexShader(b.data(), b.size(), nullptr, &m_shadowVS))) return false;
    if (LoadShaderFile(resolver, "shaders/ShadowPS.cso", "shaders/pbr.hlsl", "ShadowPS", "ps_5_0", b))
        m_device->CreatePixelShader(b.data(), b.size(), nullptr, &m_shadowPS);

    if (!LoadShaderFile(resolver, "shaders/SkyVS.cso", "shaders/pbr.hlsl", "SkyVS", "vs_5_0", b)) return false;
    if (FAILED(m_device->CreateVertexShader(b.data(), b.size(), nullptr, &m_skyVS))) return false;

    if (!LoadShaderFile(resolver, "shaders/SkyPS.cso", "shaders/pbr.hlsl", "SkyPS", "ps_5_0", b)) return false;
    if (FAILED(m_device->CreatePixelShader(b.data(), b.size(), nullptr, &m_skyPS))) return false;

    if (!LoadShaderFile(resolver, "shaders/PostVS.cso", "shaders/post.hlsl", "PostVS", "vs_5_0", b)) return false;
    if (FAILED(m_device->CreateVertexShader(b.data(), b.size(), nullptr, &m_postVS))) return false;

    if (!LoadShaderFile(resolver, "shaders/BloomBrightPS.cso", "shaders/post.hlsl", "BloomBrightPS", "ps_5_0", b)) return false;
    if (FAILED(m_device->CreatePixelShader(b.data(), b.size(), nullptr, &m_bloomBrightPS))) return false;

    if (!LoadShaderFile(resolver, "shaders/BloomBlurPS.cso", "shaders/post.hlsl", "BloomBlurPS", "ps_5_0", b)) return false;
    if (FAILED(m_device->CreatePixelShader(b.data(), b.size(), nullptr, &m_bloomBlurPS))) return false;

    if (!LoadShaderFile(resolver, "shaders/CompositePS.cso", "shaders/post.hlsl", "CompositePS", "ps_5_0", b)) return false;
    if (FAILED(m_device->CreatePixelShader(b.data(), b.size(), nullptr, &m_compositePS))) return false;

    return true;
}

void Renderer::Reset()
{
    // Unbind everything first so the immediate context drops its references.
    if (m_ctx)
    {
        m_ctx->ClearState();
        m_ctx->Flush();
    }

    // Size-dependent targets (backbuffer, HDR, depth, bloom, shadow cascades).
    m_backbufferRTV.Reset();
    m_hdrRTV.Reset();
    m_hdrSRV.Reset();
    m_hdrTex.Reset();
    m_dsv.Reset();
    m_depthSRV.Reset();
    for (int i = 0; i < 2; ++i)
    {
        m_bloomRTV[i].Reset();
        m_bloomSRV[i].Reset();
    }
    m_shadowNearDSV.Reset();
    m_shadowNearSRV.Reset();
    m_shadowFarDSV.Reset();
    m_shadowFarSRV.Reset();

    // Shaders and input layout.
    m_mainVS.Reset();
    m_mainPS.Reset();
    m_shadowVS.Reset(); m_shadowPS.Reset();
    m_skyVS.Reset();
    m_skyPS.Reset();
    m_pbrLayout.Reset();
    m_postVS.Reset();
    m_bloomBrightPS.Reset();
    m_bloomBlurPS.Reset();
    m_compositePS.Reset();

    // Constant buffers.
    m_frameCB.Reset();
    m_objectCB.Reset();
    m_boneCB.Reset();
    m_postCB.Reset();
    m_carDamageCB.Reset();
    for (int i = 0; i < 4; ++i) m_camInit[i] = false;

    // States and samplers.
    m_linearWrap.Reset();
    m_linearClamp.Reset();
    m_shadowCmp.Reset();
    m_rsSolid.Reset();
    m_rsShadow.Reset();
    m_dsDefault.Reset();
    m_dsDepthReadOnly.Reset();
    m_dsSky.Reset();
    m_bsAlpha.Reset();
    m_fallbackWhite.Reset();

    // Swap chain must be gone before CreateSwapChainForCoreWindow is called again
    // on the same CoreWindow (otherwise DXGI_ERROR_INVALID_CALL).
    m_swapChain.Reset();
    m_ctx.Reset();
    m_device.Reset();
}

bool Renderer::Init(void* coreWindowUnknown, uint32_t width, uint32_t height, const AssetResolver& resolver)
{
    // Drop any previous device/swap chain first (no-op on the very first call).
    Reset();

    m_width = std::max(1u, width);
    m_height = std::max(1u, height);

    D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 2, D3D11_SDK_VERSION, &m_device, nullptr, &m_ctx)))
        return false;

    ComPtr<IDXGIDevice3> dxgiDevice;
    if (FAILED(m_device.As(&dxgiDevice))) return false;
    ComPtr<IDXGIAdapter> adapter;
    if (FAILED(dxgiDevice->GetAdapter(&adapter))) return false;
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) return false;

    DXGI_SWAP_CHAIN_DESC1 scd = {};
    scd.Width = m_width;
    scd.Height = m_height;
    scd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    scd.SampleDesc.Count = 1;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.BufferCount = 2;
    scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    scd.Scaling = DXGI_SCALING_STRETCH;

    if (FAILED(factory->CreateSwapChainForCoreWindow(m_device.Get(), static_cast<IUnknown*>(coreWindowUnknown), &scd, nullptr, &m_swapChain)))
        return false;

    if (!CreateSizeDependentResources()) return false;
    if (!CreateShadowCascade(m_shadowNearDSV, m_shadowNearSRV)) return false;
    if (!CreateShadowCascade(m_shadowFarDSV, m_shadowFarSRV)) return false;
    if (!InitShaders(resolver)) return false;

    auto makeCB = [&](UINT sz, ComPtr<ID3D11Buffer>& out) {
        D3D11_BUFFER_DESC d = { sz, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 };
        return SUCCEEDED(m_device->CreateBuffer(&d, nullptr, &out));
    };
    if (!makeCB(sizeof(FrameCB), m_frameCB)) return false;
    if (!makeCB(sizeof(ObjectCB), m_objectCB)) return false;
    if (!makeCB(sizeof(BoneCB), m_boneCB)) return false;
    if (!makeCB(sizeof(PostCB), m_postCB)) return false;
    if (!makeCB(sizeof(CarDamageCB), m_carDamageCB)) return false;
    { CarDamageCB z = {}; m_ctx->UpdateSubresource(m_carDamageCB.Get(), 0, nullptr, &z, 0, 0); }

    D3D11_SAMPLER_DESC sd = {};
    sd.Filter = D3D11_FILTER_ANISOTROPIC;
    sd.MaxAnisotropy = 16;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    m_device->CreateSamplerState(&sd, &m_linearWrap);

    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    m_device->CreateSamplerState(&sd, &m_linearClamp);

    D3D11_SAMPLER_DESC csd = {};
    csd.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    csd.AddressU = csd.AddressV = csd.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
    csd.BorderColor[0] = csd.BorderColor[1] = csd.BorderColor[2] = csd.BorderColor[3] = 1.0f;
    csd.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
    m_device->CreateSamplerState(&csd, &m_shadowCmp);

    D3D11_RASTERIZER_DESC rsd = {};
    rsd.FillMode = D3D11_FILL_SOLID;
    rsd.CullMode = D3D11_CULL_BACK;
    rsd.DepthClipEnable = TRUE;
    m_device->CreateRasterizerState(&rsd, &m_rsSolid);

    rsd.DepthBias = 60;
    rsd.SlopeScaledDepthBias = 1.8f;
    m_device->CreateRasterizerState(&rsd, &m_rsShadow);

    D3D11_DEPTH_STENCIL_DESC dsd = {};
    dsd.DepthEnable = TRUE;
    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dsd.DepthFunc = D3D11_COMPARISON_LESS;
    m_device->CreateDepthStencilState(&dsd, &m_dsDefault);

    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    dsd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    m_device->CreateDepthStencilState(&dsd, &m_dsDepthReadOnly);
    m_device->CreateDepthStencilState(&dsd, &m_dsSky);

    D3D11_BLEND_DESC bsd = {};
    bsd.RenderTarget[0].BlendEnable = TRUE;
    bsd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bsd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bsd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bsd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bsd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bsd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bsd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    m_device->CreateBlendState(&bsd, &m_bsAlpha);

    m_fallbackWhite = CreateSolidTexture(m_device.Get(), 255, 255, 255, 255);
    return true;
}

bool Renderer::Resize(uint32_t width, uint32_t height)
{
    m_width = std::max(1u, width);
    m_height = std::max(1u, height);
    m_ctx->OMSetRenderTargets(0, nullptr, nullptr);
    m_backbufferRTV.Reset();
    if (FAILED(m_swapChain->ResizeBuffers(2, m_width, m_height, DXGI_FORMAT_B8G8R8A8_UNORM, 0)))
        return false;
    return CreateSizeDependentResources();
}

HRESULT Renderer::RenderFrame(
    CityWorld& world,
    const GameplayState& gp,
    const InputManager& input,
    HudRenderer& hud,
    float totalTime,
    float timeOfDay,
    float daySpeed,
    const std::string& updaterStatus)
{
    int activePlayers = input.GetActivePlayerCount();

    // =========================================================================
    // 1. DYNAMIC DAY/NIGHT ATMOSPHERIC CYCLE
    // =========================================================================
    // Strictly 1:1 synced with 24-hour clock (0.0=Midnight, 0.25=6AM Sunrise, 0.50=Noon, 0.75=6PM Sunset!)
    float sunAngle = (timeOfDay - 0.25f) * 6.2831853f;
    float sunElev = std::sin(sunAngle);
    float dayFactor = std::clamp((sunElev + 0.14f) / 0.72f, 0.0f, 1.0f);
    float sunsetW = std::clamp(1.0f - std::fabs(sunElev - 0.12f) * 3.6f, 0.0f, 1.0f) * (1.0f - gp.weather.overcast * 0.5f);
    float nightLampBoost = std::clamp(1.0f - dayFactor * 1.45f, 0.08f, 1.0f);

    XMVECTOR sunDirV = XMVector3Normalize(XMVectorSet(std::cos(sunAngle) * 0.85f, std::max(sunElev, 0.18f), 0.45f, 0.0f));
    XMFLOAT3 sunDirF;
    XMStoreFloat3(&sunDirF, sunDirV);

    XMFLOAT3 sunColDay = { 1.0f, 0.96f, 0.88f };
    XMFLOAT3 sunColSunset = { 1.0f, 0.58f, 0.30f };
    XMFLOAT3 sunColNight = { 0.30f, 0.42f, 0.72f };
    XMFLOAT3 sunRgb = {
        sunColNight.x * (1.0f - dayFactor) + (sunColDay.x * (1.0f - sunsetW) + sunColSunset.x * sunsetW) * dayFactor,
        sunColNight.y * (1.0f - dayFactor) + (sunColDay.y * (1.0f - sunsetW) + sunColSunset.y * sunsetW) * dayFactor,
        sunColNight.z * (1.0f - dayFactor) + (sunColDay.z * (1.0f - sunsetW) + sunColSunset.z * sunsetW) * dayFactor
    };
    float sunIntensity = (0.65f + dayFactor * 2.55f) * gp.cfg.sunIntensity;

    XMFLOAT3 fogDay = { 0.62f, 0.76f, 0.90f };
    XMFLOAT3 fogSunset = { 0.82f, 0.52f, 0.38f };
    XMFLOAT3 fogNight = { 0.05f, 0.08f, 0.15f };
    XMFLOAT3 fogRgb = {
        fogNight.x * (1.0f - dayFactor) + (fogDay.x * (1.0f - sunsetW) + fogSunset.x * sunsetW) * dayFactor,
        fogNight.y * (1.0f - dayFactor) + (fogDay.y * (1.0f - sunsetW) + fogSunset.y * sunsetW) * dayFactor,
        fogNight.z * (1.0f - dayFactor) + (fogDay.z * (1.0f - sunsetW) + fogSunset.z * sunsetW) * dayFactor
    };

    // =========================================================================
    // 2. 2-CASCADE REAL-TIME DIRECTIONAL SHADOW MAPS (Near 35m + Far 180m)
    // =========================================================================
    // v2.1: frame cascades around ALL active split-screen players (1-4), not just P1.
    int shadowPlayers = std::clamp(activePlayers, 1, static_cast<int>(MAX_LOCAL_PLAYERS));
    XMFLOAT3 p1 = gp.players[0].pos;
    float cx = 0.0f, cz = 0.0f;
    for (int i = 0; i < shadowPlayers; ++i) { cx += gp.players[i].pos.x; cz += gp.players[i].pos.z; }
    cx /= static_cast<float>(shadowPlayers);
    cz /= static_cast<float>(shadowPlayers);
    float spread = 0.0f;   // max distance of any active player from the centroid
    float fromP1 = 0.0f;   // max distance of any active player from P1
    for (int i = 0; i < shadowPlayers; ++i)
    {
        float dx = gp.players[i].pos.x - cx, dz = gp.players[i].pos.z - cz;
        spread = std::max(spread, std::sqrt(dx * dx + dz * dz));
        float ex = gp.players[i].pos.x - p1.x, ez = gp.players[i].pos.z - p1.z;
        fromP1 = std::max(fromP1, std::sqrt(ex * ex + ez * ez));
    }
    if (!std::isfinite(spread)) spread = 0.0f;
    if (!std::isfinite(fromP1)) fromP1 = 0.0f;

    // Cascade 0 (near): tight around P1 while everyone is close; once players separate,
    // follow the group centroid but never grow past ~2x the original 35 m radius.
    XMFLOAT3 nearCenter = p1;
    float nearRadius = 35.0f;
    if (shadowPlayers > 1 && fromP1 > 20.0f)
    {
        nearCenter = { cx, 0.0f, cz };
        nearRadius = std::clamp(spread + 35.0f, 35.0f, 70.0f);
    }
    // Cascade 1 (far): centered on the centroid, expanded to cover every active player
    // (plus margin), capped at 260 m.
    XMFLOAT3 farCenter = (shadowPlayers > 1) ? XMFLOAT3{ cx, 0.0f, cz } : p1;
    float farRadius = 180.0f;
    if (shadowPlayers > 1)
        farRadius = std::clamp(spread + 120.0f, 180.0f, 260.0f);

    auto buildLightVP = [&](const XMFLOAT3& focus, float radius, float depthSpan) {
        XMVECTOR center = XMVectorSet(focus.x, 0.0f, focus.z, 1.0f);
        XMVECTOR eye = XMVectorAdd(center, XMVectorScale(sunDirV, depthSpan * 0.5f));
        XMMATRIX lv = XMMatrixLookAtLH(eye, center, XMVectorSet(0, 1, 0, 0));
        XMMATRIX lp = XMMatrixOrthographicLH(radius * 2.0f, radius * 2.0f, 1.0f, depthSpan);
        return lv * lp;
    };
    XMMATRIX lightVPNear = buildLightVP(nearCenter, nearRadius, 160.0f + nearRadius);
    XMMATRIX lightVPFar  = buildLightVP(farCenter, farRadius, 360.0f + farRadius);

    ID3D11ShaderResourceView* nullSRVs[6] = {};
    m_ctx->PSSetShaderResources(0, 6, nullSRVs);
    m_ctx->IASetInputLayout(m_pbrLayout.Get());
    m_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_ctx->RSSetState(m_rsShadow.Get());
    m_ctx->OMSetDepthStencilState(m_dsDefault.Get(), 0);
    m_ctx->VSSetShader(m_shadowVS.Get(), nullptr, 0);
    m_ctx->PSSetShader(m_shadowPS.Get(), nullptr, 0);
    ID3D11SamplerState* shSamps[1] = { m_linearWrap.Get() };
    m_ctx->PSSetSamplers(0, 1, shSamps);
    ID3D11Buffer* shPsCBs[2] = { m_frameCB.Get(), m_objectCB.Get() };
    m_ctx->PSSetConstantBuffers(0, 2, shPsCBs);
    ID3D11Buffer* cbs[4] = { m_frameCB.Get(), m_objectCB.Get(), m_boneCB.Get(), m_carDamageCB.Get() };
    m_ctx->VSSetConstantBuffers(0, 4, cbs);

    D3D11_VIEWPORT svp = { 0, 0, static_cast<float>(SHADOW_SIZE), static_cast<float>(SHADOW_SIZE), 0.0f, 1.0f };
    m_ctx->RSSetViewports(1, &svp);

    // Near cascade (alpha-tested foliage shadows enabled within 45 m of nearCenter)
    {
        FrameCB fcb = {};
        XMStoreFloat4x4(&fcb.lightViewProjNear, lightVPNear);
        m_ctx->UpdateSubresource(m_frameCB.Get(), 0, nullptr, &fcb, 0, 0);
        m_ctx->OMSetRenderTargets(0, nullptr, m_shadowNearDSV.Get());
        m_ctx->ClearDepthStencilView(m_shadowNearDSV.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
        CityWorld::CullContext nearCull;
        nearCull.camPos = nearCenter;
        nearCull.cosHalfFov = -1.0f;
        nearCull.activePlayers = activePlayers;
        nearCull.isShadowPass = true;
        nearCull.isFarShadow = false;
        nearCull.allowAlphaMaskShadows = true;
        world.Draw(m_ctx.Get(), m_objectCB.Get(), m_boneCB.Get(), m_carDamageCB.Get(), m_fallbackWhite.Get(), gp, activePlayers, true, false, &nearCull);
    }
    // Far cascade (1-draw m_shadowVB fast path; skip pedestrians & small props for 60 FPS split-screen)
    {
        FrameCB fcb = {};
        XMStoreFloat4x4(&fcb.lightViewProjNear, lightVPFar);
        m_ctx->UpdateSubresource(m_frameCB.Get(), 0, nullptr, &fcb, 0, 0);
        m_ctx->OMSetRenderTargets(0, nullptr, m_shadowFarDSV.Get());
        m_ctx->ClearDepthStencilView(m_shadowFarDSV.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
        CityWorld::CullContext farCull;
        farCull.camPos = farCenter;
        farCull.cosHalfFov = -1.0f;
        farCull.activePlayers = activePlayers;
        farCull.isShadowPass = true;
        farCull.isFarShadow = true;
        farCull.allowAlphaMaskShadows = false;
        world.Draw(m_ctx.Get(), m_objectCB.Get(), m_boneCB.Get(), m_carDamageCB.Get(), m_fallbackWhite.Get(), gp, activePlayers, true, false, &farCull);
    }

    // =========================================================================
    // 3. HDR MAIN SCENE PASS (1P / 2P / 3P / 4P SPLIT-SCREEN)
    // =========================================================================
    ID3D11RenderTargetView* hdrRTV = m_hdrRTV.Get();
    m_ctx->OMSetRenderTargets(1, &hdrRTV, m_dsv.Get());
    float clearCol[4] = { 0.04f, 0.05f, 0.07f, 1.0f }; // Dark cinema charcoal (zero white 4th quadrant!)
    m_ctx->ClearRenderTargetView(m_hdrRTV.Get(), clearCol);
    m_ctx->ClearDepthStencilView(m_dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

    ID3D11SamplerState* samps[3] = { m_linearWrap.Get(), m_linearClamp.Get(), m_shadowCmp.Get() };
    m_ctx->PSSetSamplers(0, 3, samps);
    m_ctx->PSSetConstantBuffers(0, 4, cbs);

    ID3D11ShaderResourceView* globalSRVs[3] = {
        world.GetSkySRV() ? world.GetSkySRV() : m_fallbackWhite.Get(),
        m_shadowNearSRV.Get(),
        m_shadowFarSRV.Get()
    };
    m_ctx->PSSetShaderResources(3, 3, globalSRVs);

    XMMATRIX playerViewProjs[MAX_LOCAL_PLAYERS];
    ViewportRect playerVps[MAX_LOCAL_PLAYERS];
    float blendFactor[4] = { 0, 0, 0, 0 };

    for (int pi = 0; pi < activePlayers; ++pi)
    {
        const auto& p = gp.players[pi];
        const auto& pin = input.GetPlayer(pi);
        ViewportRect vr = GetSplitViewport(pi, activePlayers, m_width, m_height);
        playerVps[pi] = vr;

        D3D11_VIEWPORT vp = { vr.x, vr.y, vr.w, vr.h, 0.0f, 1.0f };
        m_ctx->RSSetViewports(1, &vp);

        bool mounted = (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()));
        float riderHeight = 1.75f;
        float camDist = 7.4f;
        XMFLOAT3 target = { p.pos.x, p.pos.y + riderHeight, p.pos.z };
        XMFLOAT3 desiredCam = target;
        float rawSpeedMps = p.moveSpeed;
        if (p.drivingVehicleIdx >= 0 && p.drivingVehicleIdx < static_cast<int>(gp.vehicles.size()))
        {
            const auto& dv = gp.vehicles[p.drivingVehicleIdx];
            rawSpeedMps = std::sqrt(dv.velX * dv.velX + dv.velZ * dv.velZ);
        }
        else if (mounted)
        {
            rawSpeedMps = std::max(p.moveSpeed, p.dinos[p.ridingDinoIdx].moveSpeed);
        }
        m_smoothSpeed[pi] += (rawSpeedMps - m_smoothSpeed[pi]) * 0.14f;
        float spdMps = m_smoothSpeed[pi];
        // v4.0.0: Dynamic Chase Camera speed FOV kick (62 deg idle -> 76 deg top speed)
        float speedFovDeg = 62.0f + std::clamp(spdMps * 0.42f, 0.0f, 14.0f);
        float speedPullback = std::clamp(std::max(0.0f, spdMps - 2.5f) * 0.055f, 0.0f, 3.2f);
        bool aimingNow = pin.holdLT && (p.drivingVehicleIdx < 0) && !p.climbing && !p.swimming;
        float aimFovDeg = (p.equippedTool == ToolSlot::SniperRifle) ? 24.0f : gp.cfg.aimFov;
        if (p.equippedTool == ToolSlot::AssaultRifle) aimFovDeg = std::min(aimFovDeg, 40.0f); // v4.4.0 crisp rifle ADS zoom
        if (p.equippedTool == ToolSlot::Pistol) aimFovDeg = std::min(aimFovDeg, 44.0f);
        float targetFovDeg = aimingNow ? aimFovDeg : speedFovDeg;
        m_smoothFov[pi] += (targetFovDeg - m_smoothFov[pi]) * 0.18f;
        float fov = XMConvertToRadians(m_smoothFov[pi]);

        if (gp.pk.active && p.pkInBattle)
        {
            // v4.2.0 Pokemon-style battle camera: side-on stadium view framing both raised trainer
            // platforms and the two active dinosaurs on the floor, shifting toward the attacker.
            const float ax = GameplayState::ARENA_INST_X, az = GameplayState::ARENA_INST_Z;
            float focus = std::clamp(gp.pk.camFocus, -1.0f, 1.0f);
            float sideSign = (p.pkSide == 1) ? -1.0f : 1.0f; // east trainer sees the mirrored side view
            target = { ax + focus * 9.0f, 3.6f + std::fabs(focus) * 0.6f, az };
            float dist = 40.0f - std::fabs(focus) * 9.0f;
            desiredCam = { ax + focus * 12.0f - sideSign * 6.0f, 15.5f - std::fabs(focus) * 3.0f, az + sideSign * dist };
            if (gp.pk.camShake > 0.0f)
            {
                desiredCam.x += std::sin(totalTime * 47.0f) * gp.pk.camShake * 0.45f;
                desiredCam.y += std::cos(totalTime * 39.0f) * gp.pk.camShake * 0.30f;
            }
            fov = 52.0f * 3.14159265f / 180.0f;
        }
        else if (p.inCutscene && p.cutsceneBeatIdx >= 0 && p.cutsceneBeatIdx < static_cast<int>(p.cutsceneBeats.size()))
        {
            const auto& beat = p.cutsceneBeats[p.cutsceneBeatIdx];
            float sweep = p.cutsceneTimer * 0.22f;
            float cs = std::cos(sweep), sn = std::sin(sweep);
            target = { beat.lookAt.x, beat.lookAt.y + 2.0f, beat.lookAt.z };
            desiredCam = {
                target.x + beat.camOffset.x * cs - beat.camOffset.z * sn,
                target.y + beat.camOffset.y,
                target.z + beat.camOffset.x * sn + beat.camOffset.z * cs
            };
            fov = XMConvertToRadians(50.0f);
        }
        else
        {
            static const float kFootDist[4] = { 7.6f, 11.2f, 4.3f, 0.20f };
            static const float kRideScale[4] = { 1.35f, 1.85f, 0.85f, 0.0f };
            int cm = std::clamp(p.cameraMode, 0, 3);
            bool isFP = (cm == 3);
            if (mounted)
            {
                XMFLOAT3 seat = gp.GetDinoSaddleWorldPos(p.dinos[p.ridingDinoIdx]);
                const auto& rSp = gp.species[std::clamp(p.dinos[p.ridingDinoIdx].speciesIdx, 0, static_cast<int>(gp.species.size()) - 1)];
                float dinoEffH = gp.GetDinoEffectiveHeight(p.dinos[p.ridingDinoIdx]);
                float giantPad = std::max(0.0f, dinoEffH - 4.2f); // v4.5.0: pull camera cleanly outside Brachiosaurus / Diplodocus body!
                riderHeight = (seat.y - p.pos.y) + (rSp.canFly ? 2.05f : 1.65f) + giantPad * 0.45f;
                target = { seat.x, seat.y + (rSp.canFly ? 1.95f : 1.55f) + giantPad * 0.35f, seat.z };
                float baseRide = std::clamp((rSp.canFly ? 10.8f : 8.8f) + (seat.y - p.pos.y) * 1.35f + giantPad * 1.55f, rSp.canFly ? 11.4f : 9.4f, 28.0f);
                camDist = isFP ? 0.20f : (aimingNow ? baseRide * 0.60f : (baseRide * kRideScale[cm] + speedPullback * 0.85f));
            }
            else if (p.drivingVehicleIdx >= 0)
            {
                float baseCarDist = (cm == 0) ? 7.2f : ((cm == 1) ? 10.2f : 5.0f);
                camDist = isFP ? 0.20f : (baseCarDist + speedPullback);
                target = { p.pos.x, p.pos.y + 1.55f, p.pos.z };
            }
            else
            {
                camDist = isFP ? 0.20f : (aimingNow ? 3.2f : (kFootDist[cm] + speedPullback * 0.55f));
            }
            if (isFP)
            {
                desiredCam = { target.x, target.y + 0.14f, target.z };
                target = {
                    desiredCam.x + std::sin(p.camYaw) * std::cos(p.camPitch) * 12.0f,
                    desiredCam.y - std::sin(p.camPitch) * 12.0f,
                    desiredCam.z + std::cos(p.camYaw) * std::cos(p.camPitch) * 12.0f
                };
            }
            else
            {
                float useYaw = p.camYaw;
                float rightOff = 0.0f;
                float heightBoost = 1.05f;
                if (p.drivingVehicleIdx >= 0 && p.drivingVehicleIdx < static_cast<int>(gp.vehicles.size()))
                {
                    // v3.2.0: Elastic driving chase-camera yaw lag (briefly holds travel direction during hard 90-deg drifts to show side profile)
                    const auto& dv = gp.vehicles[p.drivingVehicleIdx];
                    if (!m_chaseYawInit[pi]) { m_chaseYaw[pi] = p.camYaw; m_chaseYawInit[pi] = true; }
                    float dYaw = p.camYaw - m_chaseYaw[pi];
                    while (dYaw > 3.14159265f) dYaw -= 6.2831853f;
                    while (dYaw < -3.14159265f) dYaw += 6.2831853f;
                    // v3.4.0: Loose rubber-band drift chase camera (swings out to reveal car side profile) + smooth right-stick rear-look!
                    float elasticRate = (dv.slipIntensity > 0.22f) ? 0.062f : 0.145f;
                    m_chaseYaw[pi] += dYaw * elasticRate;
                    useYaw = m_chaseYaw[pi] + p.rearLookOffset;
                    heightBoost = 1.18f;
                }
                else
                {
                    m_chaseYaw[pi] = p.camYaw;
                    m_chaseYawInit[pi] = true;
                    if (!mounted)
                    {
                        // v3.2.0: Smooth right-offset lazy-follow on foot, tightening to over-the-shoulder when holding LT to aim
                        float targetOff = aimingNow ? 0.72f : 0.52f;
                        // Gentle horizontal drift lag when strafing so character drifts slightly before camera recenters
                        float lateralDrift = aimingNow ? 0.0f : std::clamp((p.velX * std::cos(p.camYaw) - p.velZ * std::sin(p.camYaw)) * -0.055f, -0.32f, 0.32f);
                        m_lazyOffset[pi] += ((targetOff + lateralDrift) - m_lazyOffset[pi]) * (aimingNow ? 0.24f : 0.10f);
                        rightOff = m_lazyOffset[pi];
                        heightBoost = aimingNow ? 0.34f : 0.92f;
                        if (aimingNow) camDist = 2.55f;
                    }
                }
                // v3.3.0: Smooth KO/death camera pull-back & upward drift (never snaps abruptly!)
                if (p.respawnTimer > 0.0f)
                {
                    float downFrac = std::clamp((2.5f - p.respawnTimer) / 1.4f, 0.0f, 1.0f);
                    float downEase = downFrac * downFrac * (3.0f - 2.0f * downFrac);
                    camDist += 3.2f * downEase;
                    heightBoost += 1.65f * downEase;
                    target.y = p.pos.y + 1.15f - 0.55f * downEase;
                    rightOff *= (1.0f - downEase);
                }
                // v4.0.0: Subtle steering look-ahead into corners so upcoming OKC intersections/alleys appear early!
                float lookAheadLat = (p.drivingVehicleIdx >= 0 || mounted) ? (p.steerLookAhead * std::clamp(spdMps * 0.10f, 0.0f, 1.45f)) : 0.0f;
                float rxC = std::cos(useYaw);
                float rzC = -std::sin(useYaw);
                target.x += rxC * (rightOff + lookAheadLat);
                target.z += rzC * (rightOff + lookAheadLat);
                desiredCam = {
                    target.x - std::sin(useYaw) * std::cos(p.camPitch) * camDist,
                    target.y + std::sin(p.camPitch) * camDist + heightBoost,
                    target.z - std::cos(useYaw) * std::cos(p.camPitch) * camDist
                };
            }
        }
        // v4.0.0: Asymmetric spring-damped occlusion pull-in (snap IN fast ~0.04s on wall hit, ease OUT smoothly ~0.35s!)
        XMFLOAT3 clampedCam = physics::ClampCameraAgainstAABBs(target, desiredCam, world.GetColliders());
        float desDx = desiredCam.x - target.x, desDy = desiredCam.y - target.y, desDz = desiredCam.z - target.z;
        float clmDx = clampedCam.x - target.x, clmDy = clampedCam.y - target.y, clmDz = clampedCam.z - target.z;
        float desLen = std::sqrt(desDx * desDx + desDy * desDy + desDz * desDz);
        float clmLen = std::sqrt(clmDx * clmDx + clmDy * clmDy + clmDz * clmDz);
        float targetOcclT = (desLen > 0.05f) ? std::clamp(clmLen / desLen, 0.18f, 1.0f) : 1.0f;
        float occlAlpha = (targetOcclT < m_camOcclT[pi]) ? 0.58f : 0.09f; // snap in fast, ease out smoothly
        m_camOcclT[pi] += (targetOcclT - m_camOcclT[pi]) * occlAlpha;
        m_camOcclT[pi] = std::min(m_camOcclT[pi], targetOcclT); // never ease back through a solid wall
        XMFLOAT3 rawCamPos = {
            target.x + desDx * m_camOcclT[pi],
            std::max(clampedCam.y, target.y + desDy * m_camOcclT[pi]),
            target.z + desDz * m_camOcclT[pi]
        };
        // v2.5: Smooth spring-damped third-person camera follow (instant snap on >18m teleports/cutscenes/FP)
        bool isFirstPerson = (!p.inCutscene && std::clamp(p.cameraMode, 0, 3) == 3);
        float dxC = rawCamPos.x - m_smoothCamPos[pi].x, dyC = rawCamPos.y - m_smoothCamPos[pi].y, dzC = rawCamPos.z - m_smoothCamPos[pi].z;
        if (!m_camInit[pi] || p.inCutscene || isFirstPerson || (dxC * dxC + dyC * dyC + dzC * dzC) > 324.0f)
        {
            m_smoothCamPos[pi] = rawCamPos;
            m_smoothTarget[pi] = target;
            m_camInit[pi] = true;
        }
        else
        {
            float alphaP = (p.respawnTimer > 0.0f) ? 0.08f : ((p.drivingVehicleIdx >= 0 && spdMps > 22.0f) ? 0.18f : 0.26f);
            float alphaT = (p.respawnTimer > 0.0f) ? 0.10f : 0.34f;
            m_smoothCamPos[pi].x += (rawCamPos.x - m_smoothCamPos[pi].x) * alphaP;
            m_smoothCamPos[pi].y += (rawCamPos.y - m_smoothCamPos[pi].y) * alphaP;
            m_smoothCamPos[pi].z += (rawCamPos.z - m_smoothCamPos[pi].z) * alphaP;
            m_smoothTarget[pi].x += (target.x    - m_smoothTarget[pi].x) * alphaT;
            m_smoothTarget[pi].y += (target.y    - m_smoothTarget[pi].y) * alphaT;
            m_smoothTarget[pi].z += (target.z    - m_smoothTarget[pi].z) * alphaT;
        }
        XMFLOAT3 camPos = physics::ClampCameraAgainstAABBs(m_smoothTarget[pi], m_smoothCamPos[pi], world.GetColliders());
        // v4.1.0: Clamp chase camera cleanly beneath elevated I-40 overpass & bridge decks (never clip into dark deck underside!)
        const auto& camOccs = world.GetCameraOccluders();
        if (!camOccs.empty())
        {
            for (const auto& deck : camOccs)
            {
                if (m_smoothTarget[pi].y < deck.minPt.y &&
                    camPos.x >= deck.minPt.x - 0.6f && camPos.x <= deck.maxPt.x + 0.6f &&
                    camPos.z >= deck.minPt.z - 0.6f && camPos.z <= deck.maxPt.z + 0.6f &&
                    camPos.y > deck.minPt.y - 0.35f)
                {
                    camPos.y = deck.minPt.y - 0.35f;
                }
            }
            camPos = physics::ClampCameraAgainstAABBs(m_smoothTarget[pi], camPos, camOccs);
        }
        // v4.1.0: Keep camera strictly above steep red-dirt cliff terrain & ground surface along sightline
        {
            // v4.3.0: Solid Camera-vs-Dino & Camera-vs-Vehicle push-out (camera NEVER clips inside hollow dinosaurs or cars!)
            {
                auto pushCamOutOfSphere = [&](const XMFLOAT3& c, float rad) {
                    float dx = camPos.x - c.x, dy = camPos.y - c.y, dz = camPos.z - c.z;
                    float d2 = dx * dx + dy * dy + dz * dz;
                    if (d2 < rad * rad && d2 > 1e-5f)
                    {
                        float d = std::sqrt(d2);
                        float push = (rad - d) + 0.12f;
                        camPos.x += (dx / d) * push;
                        camPos.y += std::max(0.0f, (dy / d)) * push + 0.08f;
                        camPos.z += (dz / d) * push;
                    }
                };
                for (const auto& wd : gp.wildDinos)
                {
                    if (wd.tamed || wd.respawnTimer > 0.0f || wd.hp <= 0.0f) continue;
                    if (std::fabs(wd.pos.x - camPos.x) > 12.0f || std::fabs(wd.pos.z - camPos.z) > 12.0f) continue;
                    float dRad = (wd.speciesIdx >= 0 && wd.speciesIdx < static_cast<int>(gp.species.size()))
                        ? std::clamp(gp.species[wd.speciesIdx].targetHeight * 0.52f, 1.35f, 3.8f) : 2.0f;
                    pushCamOutOfSphere({ wd.pos.x, wd.pos.y + dRad * 0.72f, wd.pos.z }, dRad + 0.55f);
                }
                for (int opi = 0; opi < activePlayers; ++opi)
                {
                    for (const auto& od : gp.players[opi].dinos)
                    {
                        if (od.isEgg || od.knockedOut || od.hp <= 0.0f) continue;
                        if (std::fabs(od.pos.x - camPos.x) > 10.0f || std::fabs(od.pos.z - camPos.z) > 10.0f) continue;
                        float dRad = 1.45f + 0.35f * static_cast<float>(std::clamp(od.stage, 0, 3));
                        pushCamOutOfSphere({ od.pos.x, od.pos.y + dRad * 0.65f, od.pos.z }, dRad + 0.45f);
                    }
                }
                for (size_t vi = 0; vi < gp.vehicles.size(); ++vi)
                {
                    if (static_cast<int>(vi) == p.drivingVehicleIdx) continue;
                    const auto& vv = gp.vehicles[vi];
                    if (std::fabs(vv.pos.x - camPos.x) > 6.5f || std::fabs(vv.pos.z - camPos.z) > 6.5f) continue;
                    if (camPos.y < vv.pos.y + 2.15f)
                        pushCamOutOfSphere({ vv.pos.x, vv.pos.y + 1.05f, vv.pos.z }, std::max(vv.halfW, vv.halfL * 0.65f) + 0.55f);
                }
            }
            float camGroundY = physics::GetTerrainHeight(camPos.x, camPos.z);
            if (camPos.y < camGroundY + 0.72f) camPos.y = camGroundY + 0.72f;
            float midX = 0.5f * (m_smoothTarget[pi].x + camPos.x);
            float midZ = 0.5f * (m_smoothTarget[pi].z + camPos.z);
            float midGroundY = physics::GetTerrainHeight(midX, midZ);
            if (0.5f * (m_smoothTarget[pi].y + camPos.y) < midGroundY + 0.45f)
                camPos.y = std::max(camPos.y, midGroundY + 0.85f);
        }
        target = m_smoothTarget[pi];
        if (p.drivingVehicleIdx >= 0 && spdMps > 27.0f && !isFirstPerson)
        {
            float vib = std::clamp((spdMps - 27.0f) / 36.0f, 0.0f, 1.0f) * 0.032f;
            camPos.x += std::sin(totalTime * 53.0f) * vib;
            camPos.y += std::cos(totalTime * 67.0f) * vib * 0.75f;
        }
        // v4.0.0: Quadratic-decay Perlin/sinusoidal impact trauma shake (translational + camera roll!)
        float rollShake = 0.0f;
        float traumaSq = p.cameraTrauma * p.cameraTrauma;
        if (p.cameraShakeTimer > 0.0f || traumaSq > 0.001f)
        {
            float amp = p.cameraShakeTimer * 0.85f + traumaSq * 0.68f;
            float p1 = std::sin(totalTime * 47.0f + pi * 1.7f) * 0.65f + std::sin(totalTime * 89.0f + pi * 3.1f) * 0.35f;
            float p2 = std::cos(totalTime * 53.0f + pi * 2.3f) * 0.65f + std::cos(totalTime * 97.0f + pi * 4.7f) * 0.35f;
            float sx = p1 * amp;
            float sy = p2 * amp * 0.72f;
            camPos.x += sx; camPos.y += sy;
            target.x += sx * 0.42f; target.y += sy * 0.42f;
            rollShake = (std::sin(totalTime * 41.0f + pi * 2.9f) * 0.055f) * traumaSq;
        }

        XMVECTOR camUp = XMVectorSet(std::sin(rollShake), std::cos(rollShake), 0.0f, 0.0f);
        XMMATRIX view = XMMatrixLookAtLH(XMLoadFloat3(&camPos), XMLoadFloat3(&target), camUp);
        float aspect = vr.w / std::max(vr.h, 1.0f);
        XMMATRIX proj = XMMatrixPerspectiveFovLH(fov, aspect, 0.15f, 3600.0f);
        XMMATRIX viewProj = view * proj;
        playerViewProjs[pi] = viewProj;

        FrameCB fcb = {};
        XMStoreFloat4x4(&fcb.view, view);
        XMStoreFloat4x4(&fcb.proj, proj);
        XMStoreFloat4x4(&fcb.viewProj, viewProj);
        XMStoreFloat4x4(&fcb.lightViewProjNear, lightVPNear);
        XMStoreFloat4x4(&fcb.lightViewProjFar, lightVPFar);
        fcb.cameraPos = { camPos.x, camPos.y, camPos.z, totalTime };
        fcb.sunDir = { sunDirF.x, sunDirF.y, sunDirF.z, sunIntensity };
        fcb.sunColor = { sunRgb.x, sunRgb.y, sunRgb.z, 0.00048f };
        fcb.fogColor = { fogRgb.x, fogRgb.y, fogRgb.z, 380.0f };
        float skyDayF = std::clamp(dayFactor * (1.0f - gp.weather.overcast * 0.35f) + gp.weather.lightningFlash * 0.65f, 0.0f, 1.0f);
        // v3.3.0: Lifted global brightness & TV readability (both day shadow fill & readable night moonlight/skyglow)
        float ambInt  = std::max(0.54f, (0.58f + dayFactor * 0.64f) * gp.cfg.ambientIntensity * (1.0f - gp.weather.overcast * 0.18f) + gp.weather.lightningFlash * 0.45f);
        fcb.skyParams     = { skyDayF, nearRadius, ambInt, nightLampBoost };
        fcb.weatherParams = { sunsetW, gp.weather.wetness, gp.weather.overcast, gp.weather.lightningFlash };

        // v3.4.0: Pack up to 24 dynamic point lights (explosions, muzzle flashes, alternating red/blue police lightbars, headlights & brake lights!)
        int dli = 0;
        auto pushLight = [&](float lx, float ly, float lz, float rad, float cr, float cg, float cb, float intensity) {
            if (dli >= FrameCB::MAX_DYN_LIGHTS) return;
            float ddx = lx - camPos.x, ddz = lz - camPos.z;
            if (ddx * ddx + ddz * ddz > 130.0f * 130.0f) return;
            fcb.dynLightPosRad[dli] = { lx, ly, lz, rad };
            fcb.dynLightCol[dli]    = { cr, cg, cb, intensity };
            ++dli;
        };
        for (const auto& ex : gp.explosions)
        {
            if (dli >= FrameCB::MAX_DYN_LIGHTS) break;
            float t = std::clamp(ex.age / std::max(ex.maxAge, 0.1f), 0.0f, 1.0f);
            if (t >= 0.72f) continue;
            float fade = (1.0f - t / 0.72f);
            pushLight(ex.pos.x, ex.pos.y + 1.8f, ex.pos.z, std::max(22.0f, ex.maxRadius * 4.2f), 1.0f, 0.64f, 0.26f, 14.0f * fade * fade);
        }
        for (const auto& mf : gp.muzzleFlashes)
        {
            if (dli >= FrameCB::MAX_DYN_LIGHTS) break;
            pushLight(mf.pos.x, mf.pos.y, mf.pos.z, 10.5f, 1.0f, 0.78f, 0.38f, 5.4f);
        }
        // v4.1.0: Realistic localized police cruiser red/blue lightbar reflections (never washes out entire grass fields!)
        float sirenBoost = 1.0f + gp.weather.wetness * 0.25f + (1.0f - dayFactor) * 0.32f;
        for (const auto& pu : gp.policeUnits)
        {
            if (!pu.isCruiser || dli >= FrameCB::MAX_DYN_LIGHTS - 1) continue;
            float rxP = std::cos(pu.yaw) * 0.55f, rzP = -std::sin(pu.yaw) * 0.55f;
            float pulse = std::sin(pu.sirenPhase * (pu.yelpMode ? 2.4f : 1.5f));
            float redI  = (pulse >= 0.0f ? 2.65f : 0.45f) * sirenBoost;
            float blueI = (pulse <  0.0f ? 2.85f : 0.45f) * sirenBoost;
            pushLight(pu.pos.x - rxP, pu.pos.y + 2.05f, pu.pos.z - rzP, 11.5f, 1.00f, 0.10f, 0.08f, redI);
            pushLight(pu.pos.x + rxP, pu.pos.y + 2.05f, pu.pos.z + rzP, 11.5f, 0.10f, 0.36f, 1.00f, blueI);
        }
        // Nearby vehicle headlights & bright red brake lights (especially vivid in rain & at night!)
        for (const auto& v : gp.vehicles)
        {
            if (dli >= FrameCB::MAX_DYN_LIGHTS) break;
            if (v.wrecked) continue;
            float ddx = v.pos.x - camPos.x, ddz = v.pos.z - camPos.z;
            if (ddx * ddx + ddz * ddz > 62.0f * 62.0f) continue;
            float fxV = std::sin(v.yaw), fzV = std::cos(v.yaw);
            if (v.isPolice)
            {
                float pulse = std::sin(v.sirenPhase * 1.8f + totalTime * 9.0f);
                pushLight(v.pos.x, v.pos.y + 2.05f, v.pos.z, 10.5f,
                          pulse >= 0.0f ? 1.0f : 0.10f, pulse >= 0.0f ? 0.10f : 0.36f, pulse >= 0.0f ? 0.08f : 1.0f, 2.45f * sirenBoost);
            }
            if (v.driverPlayerIdx >= 0 || v.brakingNow || dayFactor < 0.65f || gp.weather.wetness > 0.25f)
            {
                if (v.driverPlayerIdx >= 0 || dayFactor < 0.65f || gp.weather.wetness > 0.35f)
                    pushLight(v.pos.x + fxV * (v.halfL + 1.8f), v.pos.y + 0.85f, v.pos.z + fzV * (v.halfL + 1.8f), 16.0f, 1.0f, 0.94f, 0.80f, 3.6f * sirenBoost * 0.7f);
                if (v.brakingNow || (v.driverPlayerIdx >= 0 && gp.weather.wetness > 0.25f))
                    pushLight(v.pos.x - fxV * (v.halfL + 0.4f), v.pos.y + 0.82f, v.pos.z - fzV * (v.halfL + 0.4f), 11.0f, 1.0f, 0.08f, 0.06f, (v.brakingNow ? 4.8f : 2.1f) * sirenBoost);
            }
        }

        m_ctx->UpdateSubresource(m_frameCB.Get(), 0, nullptr, &fcb, 0, 0);

        // v3.3.0: Per-viewport camera-cone CullContext (eliminates cross-player & behind-camera skinning/draws!)
        CityWorld::CullContext vpCull;
        vpCull.camPos = camPos;
        float fdx = target.x - camPos.x, fdz = target.z - camPos.z;
        float flen = std::sqrt(fdx * fdx + fdz * fdz);
        vpCull.camFwdXZ = (flen > 1e-4f) ? XMFLOAT2{ fdx / flen, fdz / flen } : XMFLOAT2{ std::sin(p.camYaw), std::cos(p.camYaw) };
        float halfHFov = std::atan(std::tan(fov * 0.5f) * std::max(aspect, 1.0f)) + 0.28f;
        vpCull.cosHalfFov = std::cos(std::min(halfHFov, 1.48f));
        vpCull.nearBubble = 12.0f;
        vpCull.activePlayers = activePlayers;
        vpCull.viewportPlayerIdx = pi;
        vpCull.isShadowPass = false;
        vpCull.isFarShadow = false;
        vpCull.allowAlphaMaskShadows = false;

        // 3a. Skybox
        m_ctx->RSSetState(m_rsSolid.Get());
        m_ctx->OMSetBlendState(nullptr, blendFactor, 0xFFFFFFFF);
        m_ctx->OMSetDepthStencilState(m_dsSky.Get(), 0);
        m_ctx->IASetInputLayout(nullptr);
        m_ctx->VSSetShader(m_skyVS.Get(), nullptr, 0);
        m_ctx->PSSetShader(m_skyPS.Get(), nullptr, 0);
        m_ctx->Draw(3, 0);

        // 3b. Opaque PBR Pass
        m_ctx->OMSetDepthStencilState(m_dsDefault.Get(), 0);
        m_ctx->IASetInputLayout(m_pbrLayout.Get());
        m_ctx->VSSetShader(m_mainVS.Get(), nullptr, 0);
        m_ctx->PSSetShader(m_mainPS.Get(), nullptr, 0);
        world.Draw(m_ctx.Get(), m_objectCB.Get(), m_boneCB.Get(), m_carDamageCB.Get(), m_fallbackWhite.Get(), gp, activePlayers, false, false, &vpCull);

        // 3c. Alpha-Blended Reflective Glass & Soft VFX Pass
        m_ctx->OMSetDepthStencilState(m_dsDepthReadOnly.Get(), 0);
        m_ctx->OMSetBlendState(m_bsAlpha.Get(), blendFactor, 0xFFFFFFFF);
        world.Draw(m_ctx.Get(), m_objectCB.Get(), m_boneCB.Get(), m_carDamageCB.Get(), m_fallbackWhite.Get(), gp, activePlayers, false, true, &vpCull);
        m_ctx->OMSetBlendState(nullptr, blendFactor, 0xFFFFFFFF);
    }

    // =========================================================================
    // 4. HDR BLOOM + ACES FILMIC TONE MAPPING + VIGNETTE POST-PROCESS
    // =========================================================================
    m_ctx->PSSetShaderResources(0, 6, nullSRVs);
    m_ctx->OMSetDepthStencilState(nullptr, 0);
    m_ctx->IASetInputLayout(nullptr);
    m_ctx->VSSetShader(m_postVS.Get(), nullptr, 0);
    ID3D11Buffer* pcb[1] = { m_postCB.Get() };
    m_ctx->PSSetConstantBuffers(0, 1, pcb);
    ID3D11SamplerState* postSamp[1] = { m_linearClamp.Get() };
    m_ctx->PSSetSamplers(0, 1, postSamp);

    D3D11_VIEWPORT bvp = { 0, 0, static_cast<float>(m_bloomW), static_cast<float>(m_bloomH), 0.0f, 1.0f };
    D3D11_VIEWPORT fvp = { 0, 0, static_cast<float>(m_width), static_cast<float>(m_height), 0.0f, 1.0f };

    // 4a. Bloom Bright Extract (HDR -> Bloom[0])
    {
        PostCB pc = { { 1.0f / m_bloomW, 1.0f / m_bloomH }, 1.15f, 0.35f, { 1, 0 }, 1.32f, 0.12f, { 0, 0, 0, 0 }, { static_cast<float>(activePlayers), 0, 0, 0 } };
        m_ctx->UpdateSubresource(m_postCB.Get(), 0, nullptr, &pc, 0, 0);
        ID3D11RenderTargetView* rt = m_bloomRTV[0].Get();
        m_ctx->OMSetRenderTargets(1, &rt, nullptr);
        m_ctx->RSSetViewports(1, &bvp);
        ID3D11ShaderResourceView* sr = m_hdrSRV.Get();
        m_ctx->PSSetShaderResources(0, 1, &sr);
        m_ctx->PSSetShader(m_bloomBrightPS.Get(), nullptr, 0);
        m_ctx->Draw(3, 0);
    }
    // 4b. Bloom Blur H (Bloom[0] -> Bloom[1])
    {
        m_ctx->PSSetShaderResources(0, 2, nullSRVs);
        PostCB pc = { { 1.0f / m_bloomW, 1.0f / m_bloomH }, 1.15f, 0.35f, { 1.0f, 0.0f }, 1.32f, 0.12f, { 0, 0, 0, 0 }, { static_cast<float>(activePlayers), 0, 0, 0 } };
        m_ctx->UpdateSubresource(m_postCB.Get(), 0, nullptr, &pc, 0, 0);
        ID3D11RenderTargetView* rt = m_bloomRTV[1].Get();
        m_ctx->OMSetRenderTargets(1, &rt, nullptr);
        ID3D11ShaderResourceView* sr = m_bloomSRV[0].Get();
        m_ctx->PSSetShaderResources(0, 1, &sr);
        m_ctx->PSSetShader(m_bloomBlurPS.Get(), nullptr, 0);
        m_ctx->Draw(3, 0);
    }
    // 4c. Bloom Blur V (Bloom[1] -> Bloom[0])
    {
        m_ctx->PSSetShaderResources(0, 2, nullSRVs);
        PostCB pc = { { 1.0f / m_bloomW, 1.0f / m_bloomH }, 1.15f, 0.35f, { 0.0f, 1.0f }, 1.32f, 0.12f, { 0, 0, 0, 0 }, { static_cast<float>(activePlayers), 0, 0, 0 } };
        m_ctx->UpdateSubresource(m_postCB.Get(), 0, nullptr, &pc, 0, 0);
        ID3D11RenderTargetView* rt = m_bloomRTV[0].Get();
        m_ctx->OMSetRenderTargets(1, &rt, nullptr);
        ID3D11ShaderResourceView* sr = m_bloomSRV[1].Get();
        m_ctx->PSSetShaderResources(0, 1, &sr);
        m_ctx->PSSetShader(m_bloomBlurPS.Get(), nullptr, 0);
        m_ctx->Draw(3, 0);
    }
    // 4d. Composite (HDR + Bloom[0] -> Backbuffer with ACES + Per-Viewport 'wasted' Grayscale + 1.32 TV Exposure Lift)
    {
        m_ctx->PSSetShaderResources(0, 2, nullSRVs);
        float pDesat[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        for (int i = 0; i < std::min(activePlayers, 4); ++i)
        {
            if (gp.players[i].respawnTimer > 0.0f)
                pDesat[i] = std::clamp((2.5f - gp.players[i].respawnTimer) / 0.55f, 0.18f, 0.96f);
        }
        PostCB pc = {
            { 1.0f / m_width, 1.0f / m_height }, 1.25f, 0.22f, { 0, 0 }, 1.32f, 0.12f,
            { pDesat[0], pDesat[1], pDesat[2], pDesat[3] },
            { static_cast<float>(activePlayers), gp.weather.rainIntensity, 0.15f, 3600.0f }
        };
        m_ctx->UpdateSubresource(m_postCB.Get(), 0, nullptr, &pc, 0, 0);
        ID3D11RenderTargetView* rt = m_backbufferRTV.Get();
        m_ctx->OMSetRenderTargets(1, &rt, nullptr);
        m_ctx->RSSetViewports(1, &fvp);
        ID3D11ShaderResourceView* srvs[3] = { m_hdrSRV.Get(), m_bloomSRV[0].Get(), m_depthSRV.Get() };
        m_ctx->PSSetShaderResources(0, 3, srvs);
        m_ctx->PSSetShader(m_compositePS.Get(), nullptr, 0);
        m_ctx->Draw(3, 0);
        m_ctx->PSSetShaderResources(0, 3, nullSRVs);
    }

    // =========================================================================
    // 5. NATIVE D3D11 2D HUD & SATELLITE MINI-MAP
    // =========================================================================
    hud.BeginFrame(static_cast<float>(m_width), static_cast<float>(m_height));
    for (int pi = 0; pi < activePlayers; ++pi)
    {
        hud.DrawPlayerViewportHud(playerVps[pi], gp, gp.players[pi], input.GetPlayer(pi), playerViewProjs[pi], updaterStatus, daySpeed, activePlayers);
    }
    if (activePlayers == 3)
        hud.DrawThirdPlayerOverviewPanel({ m_width * 0.5f, m_height * 0.5f, m_width * 0.5f, m_height * 0.5f }, gp);
    if (activePlayers > 1)
        hud.DrawSplitDividers(static_cast<float>(m_width), static_cast<float>(m_height), activePlayers);
    hud.DrawFullScreenWorldMapIfOpen(gp, activePlayers, updaterStatus, daySpeed);
    hud.EndFrame(m_ctx.Get());

    return m_swapChain ? m_swapChain->Present(1, 0) : E_FAIL;
}

void Renderer::Trim()
{
    if (m_ctx) m_ctx->ClearState();
    ComPtr<IDXGIDevice3> dxgiDevice;
    if (m_device && SUCCEEDED(m_device.As(&dxgiDevice)) && dxgiDevice)
        dxgiDevice->Trim();
}
