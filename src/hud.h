#pragma once
#include "asset_resolver.h"
#include "d3d_types.h"
#include "gameplay.h"
#include "hud_font_atlas.h"
#include <string>
#include <vector>

struct HudVertex
{
    XMFLOAT2 pos;
    XMFLOAT2 uv;
    XMFLOAT4 color;
};

struct ViewportRect
{
    float x = 0, y = 0, w = 1920, h = 1080;
};

class HudRenderer
{
public:
    bool Init(ID3D11Device* device, ID3D11DeviceContext* ctx, const AssetResolver& resolver);
    // v2.1 device-lost recovery: release all HUD GPU objects before the old device goes away.
    void Reset();
    void BeginFrame(float screenW, float screenH);

    void DrawRect(float x, float y, float w, float h, const XMFLOAT4& color);
    static float EffectiveTextScale(float scale) { return std::max(scale, 1.24f); }
    static float MeasureTextWidth(const std::string& text, float scale)
    {
        float eff = EffectiveTextScale(scale);
        float w = 0.0f;
        for (char ch : text)
        {
            unsigned char c = static_cast<unsigned char>(ch);
            if (c < 32 || c > 126) c = '?';
            w += kHudFontGlyphs[c - 32].advance * eff;
        }
        return w;
    }
    void DrawText(float x, float y, float scale, const std::string& text, const XMFLOAT4& color);
    void DrawTextFitted(float x, float y, float maxWidthPx, float scale, const std::string& text, const XMFLOAT4& color);

    void DrawPlayerViewportHud(
        const ViewportRect& vp,
        const GameplayState& gp,
        const PlayerState& p,
        const PlayerInputState& in,
        const XMMATRIX& viewProj,
        const std::string& updaterStatus,
        float daySpeed,
        int activePlayers = 1
    );

    void DrawThirdPlayerOverviewPanel(const ViewportRect& vp, const GameplayState& gp);
    void DrawSplitDividers(float screenW, float screenH, int activePlayers);
    void DrawFullScreenWorldMapIfOpen(const GameplayState& gp, int activePlayers, const std::string& updaterStatus, float daySpeed);
    void EndFrame(ID3D11DeviceContext* ctx);

private:
    void BuildFontTexture(ID3D11Device* device);
    void PushQuad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, const XMFLOAT4& col);
    void DrawMiniMap(const ViewportRect& vp, const GameplayState& gp, const PlayerState& p);
    void DrawMenuOverlay(const ViewportRect& vp, const GameplayState& gp, const PlayerState& p, const std::string& updaterStatus, float daySpeed);
    void DrawStar5(float cx, float cy, float rOuter, float rInner, const XMFLOAT4& col);
    void DrawButtonBadge(float x, float y, char letter, const XMFLOAT4& bgCol, float sc);
    void DrawCutsceneOverlay(const ViewportRect& vp, const PlayerState& p);
    void DrawMapImageQuad(const ViewportRect& vp, float x, float y, float w, float h, float u0, float v0, float u1, float v1);

    ComPtr<ID3D11VertexShader> m_vs;
    ComPtr<ID3D11PixelShader>  m_ps;
    ComPtr<ID3D11InputLayout>  m_layout;
    ComPtr<ID3D11Buffer>       m_cb;
    ComPtr<ID3D11Buffer>       m_vb;
    ComPtr<ID3D11ShaderResourceView> m_fontSRV;
    ComPtr<ID3D11ShaderResourceView> m_mapSRV;
    ComPtr<ID3D11SamplerState> m_pointSampler;
    ComPtr<ID3D11SamplerState> m_linearSampler;
    ComPtr<ID3D11BlendState>   m_alphaBlend;
    ComPtr<ID3D11DepthStencilState> m_noDepth;
    ComPtr<ID3D11RasterizerState> m_rsScissor;

    // Per-player HUD vertex ranges, each clipped to that player's viewport rect.
    struct HudRange
    {
        UINT start = 0;
        UINT count = 0;
        D3D11_RECT rect = { 0, 0, 0, 0 };
        bool useScissor = false;
        bool useMapTex = false;
    };
    UINT m_curRangeStart = 0;
    std::vector<HudRange> m_ranges;

    static constexpr size_t MAX_HUD_VERTS = 32768;
    std::vector<HudVertex> m_verts;
    float m_screenW = 1920.0f;
    float m_screenH = 1080.0f;
    bool  m_hasHiResFont = false;
};
