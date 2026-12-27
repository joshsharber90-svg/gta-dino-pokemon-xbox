#pragma once
#include "asset_resolver.h"
#include "city_world.h"
#include "d3d_types.h"
#include "gameplay.h"
#include "hud.h"
#include "input.h"
#include <string>

class Renderer
{
public:
    bool Init(void* coreWindowUnknown, uint32_t width, uint32_t height, const AssetResolver& resolver);
    bool Resize(uint32_t width, uint32_t height);

    HRESULT RenderFrame(
        CityWorld& world,
        const GameplayState& gp,
        const InputManager& input,
        HudRenderer& hud,
        float totalTime,
        float timeOfDay,
        float daySpeed,
        const std::string& updaterStatus
    );

    // v2.1 UWP lifecycle: release cached device memory on suspend.
    void Trim();

    // v2.1 device-lost recovery: release every D3D11/DXGI object owned by the renderer
    // (including the swap chain) so a new device + swap chain can be created on the same CoreWindow.
    void Reset();

    ID3D11Device* GetDevice() const { return m_device.Get(); }
    ID3D11DeviceContext* GetContext() const { return m_ctx.Get(); }
    uint32_t GetWidth() const { return m_width; }
    uint32_t GetHeight() const { return m_height; }

    static ViewportRect GetSplitViewport(int playerIdx, int activePlayers, uint32_t width, uint32_t height);

private:
    bool CreateSizeDependentResources();
    bool CreateShadowCascade(ComPtr<ID3D11DepthStencilView>& dsv, ComPtr<ID3D11ShaderResourceView>& srv);
    bool InitShaders(const AssetResolver& resolver);
    bool LoadShaderFile(const AssetResolver& resolver, const std::string& csoRel, const std::string& hlslRel, const char* entry, const char* target, std::vector<uint8_t>& out);

    uint32_t m_width = 1920;
    uint32_t m_height = 1080;

    ComPtr<ID3D11Device>           m_device;
    ComPtr<ID3D11DeviceContext>    m_ctx;
    ComPtr<IDXGISwapChain1>        m_swapChain;
    ComPtr<ID3D11RenderTargetView> m_backbufferRTV;

    // HDR offscreen scene target + Depth
    ComPtr<ID3D11Texture2D>          m_hdrTex;
    ComPtr<ID3D11RenderTargetView>   m_hdrRTV;
    ComPtr<ID3D11ShaderResourceView> m_hdrSRV;
    ComPtr<ID3D11DepthStencilView>   m_dsv;
    ComPtr<ID3D11ShaderResourceView> m_depthSRV; // v3.5.0: Depth SRV for GTAO/SSAO contact shadows

    // Half-res Bloom ping-pong targets
    ComPtr<ID3D11RenderTargetView>   m_bloomRTV[2];
    ComPtr<ID3D11ShaderResourceView> m_bloomSRV[2];
    uint32_t m_bloomW = 960;
    uint32_t m_bloomH = 540;

    // 2-Cascade 2048x2048 Shadow Maps
    static constexpr UINT SHADOW_SIZE = 2048;
    ComPtr<ID3D11DepthStencilView>   m_shadowNearDSV;
    ComPtr<ID3D11ShaderResourceView> m_shadowNearSRV;
    ComPtr<ID3D11DepthStencilView>   m_shadowFarDSV;
    ComPtr<ID3D11ShaderResourceView> m_shadowFarSRV;

    // PBR & Sky shaders
    ComPtr<ID3D11VertexShader> m_mainVS;
    ComPtr<ID3D11PixelShader>  m_mainPS;
    ComPtr<ID3D11VertexShader> m_shadowVS;
    ComPtr<ID3D11PixelShader>  m_shadowPS;
    ComPtr<ID3D11VertexShader> m_skyVS;
    ComPtr<ID3D11PixelShader>  m_skyPS;
    ComPtr<ID3D11InputLayout>  m_pbrLayout;

    // Post-process shaders
    ComPtr<ID3D11VertexShader> m_postVS;
    ComPtr<ID3D11PixelShader>  m_bloomBrightPS;
    ComPtr<ID3D11PixelShader>  m_bloomBlurPS;
    ComPtr<ID3D11PixelShader>  m_compositePS;

    // Constant buffers
    ComPtr<ID3D11Buffer> m_frameCB;
    ComPtr<ID3D11Buffer> m_objectCB;
    ComPtr<ID3D11Buffer> m_boneCB;
    ComPtr<ID3D11Buffer> m_postCB;
    ComPtr<ID3D11Buffer> m_carDamageCB;
    XMFLOAT3 m_smoothCamPos[4] = {};
    XMFLOAT3 m_smoothTarget[4] = {};
    bool     m_camInit[4] = {};
    float    m_smoothFov[4] = { 62.0f, 62.0f, 62.0f, 62.0f };
    float    m_camOcclT[4] = { 1.0f, 1.0f, 1.0f, 1.0f }; // v4.0.0: asymmetric spring-damped occlusion pull-in
    float    m_smoothSpeed[4] = {};
    float    m_chaseYaw[4] = {};
    bool     m_chaseYawInit[4] = {};
    float    m_lazyOffset[4] = {};

    // States & samplers
    ComPtr<ID3D11SamplerState> m_linearWrap;
    ComPtr<ID3D11SamplerState> m_linearClamp;
    ComPtr<ID3D11SamplerState> m_shadowCmp;
    ComPtr<ID3D11RasterizerState> m_rsSolid;
    ComPtr<ID3D11RasterizerState> m_rsShadow;
    ComPtr<ID3D11DepthStencilState> m_dsDefault;
    ComPtr<ID3D11DepthStencilState> m_dsDepthReadOnly;
    ComPtr<ID3D11DepthStencilState> m_dsSky;
    ComPtr<ID3D11BlendState> m_bsAlpha;

    ComPtr<ID3D11ShaderResourceView> m_fallbackWhite;
};
