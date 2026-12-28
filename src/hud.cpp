#include "hud.h"
#include "physics.h"
#include "gltf_model.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <utility>
#include <vector>

// Compact 5x7 bitmap font for ASCII 32..95 (uppercase + digits + symbols; lowercase maps to uppercase)
static const uint8_t FONT5X7[64][5] = {
    {0x00,0x00,0x00,0x00,0x00}, // ' '
    {0x00,0x00,0x5F,0x00,0x00}, // '!'
    {0x00,0x07,0x00,0x07,0x00}, // '"'
    {0x14,0x7F,0x14,0x7F,0x14}, // '#'
    {0x24,0x2A,0x7F,0x2A,0x12}, // '$'
    {0x23,0x13,0x08,0x64,0x62}, // '%'
    {0x36,0x49,0x55,0x22,0x50}, // '&'
    {0x00,0x05,0x03,0x00,0x00}, // '''
    {0x00,0x1C,0x22,0x41,0x00}, // '('
    {0x00,0x41,0x22,0x1C,0x00}, // ')'
    {0x14,0x08,0x3E,0x08,0x14}, // '*'
    {0x08,0x08,0x3E,0x08,0x08}, // '+'
    {0x00,0x50,0x30,0x00,0x00}, // ','
    {0x08,0x08,0x08,0x08,0x08}, // '-'
    {0x00,0x60,0x60,0x00,0x00}, // '.'
    {0x20,0x10,0x08,0x04,0x02}, // '/'
    {0x3E,0x51,0x49,0x45,0x3E}, // '0'
    {0x00,0x42,0x7F,0x40,0x00}, // '1'
    {0x42,0x61,0x51,0x49,0x46}, // '2'
    {0x21,0x41,0x45,0x4B,0x31}, // '3'
    {0x18,0x14,0x12,0x7F,0x10}, // '4'
    {0x27,0x45,0x45,0x45,0x39}, // '5'
    {0x3C,0x4A,0x49,0x49,0x30}, // '6'
    {0x01,0x71,0x09,0x05,0x03}, // '7'
    {0x36,0x49,0x49,0x49,0x36}, // '8'
    {0x06,0x49,0x49,0x29,0x1E}, // '9'
    {0x00,0x36,0x36,0x00,0x00}, // ':'
    {0x00,0x56,0x36,0x00,0x00}, // ';'
    {0x08,0x14,0x22,0x41,0x00}, // '<'
    {0x14,0x14,0x14,0x14,0x14}, // '='
    {0x00,0x41,0x22,0x14,0x08}, // '>'
    {0x02,0x01,0x51,0x09,0x06}, // '?'
    {0x32,0x49,0x79,0x41,0x3E}, // '@'
    {0x7E,0x11,0x11,0x11,0x7E}, // 'A'
    {0x7F,0x49,0x49,0x49,0x36}, // 'B'
    {0x3E,0x41,0x41,0x41,0x22}, // 'C'
    {0x7F,0x41,0x41,0x22,0x1C}, // 'D'
    {0x7F,0x49,0x49,0x49,0x41}, // 'E'
    {0x7F,0x09,0x09,0x09,0x01}, // 'F'
    {0x3E,0x41,0x49,0x49,0x7A}, // 'G'
    {0x7F,0x08,0x08,0x08,0x7F}, // 'H'
    {0x00,0x41,0x7F,0x41,0x00}, // 'I'
    {0x20,0x40,0x41,0x3F,0x01}, // 'J'
    {0x7F,0x08,0x14,0x22,0x41}, // 'K'
    {0x7F,0x40,0x40,0x40,0x40}, // 'L'
    {0x7F,0x02,0x0C,0x02,0x7F}, // 'M'
    {0x7F,0x04,0x08,0x10,0x7F}, // 'N'
    {0x3E,0x41,0x41,0x41,0x3E}, // 'O'
    {0x7F,0x09,0x09,0x09,0x06}, // 'P'
    {0x3E,0x41,0x51,0x21,0x5E}, // 'Q'
    {0x7F,0x09,0x19,0x29,0x46}, // 'R'
    {0x46,0x49,0x49,0x49,0x31}, // 'S'
    {0x01,0x01,0x7F,0x01,0x01}, // 'T'
    {0x3F,0x40,0x40,0x40,0x3F}, // 'U'
    {0x1F,0x20,0x40,0x20,0x1F}, // 'V'
    {0x3F,0x40,0x38,0x40,0x3F}, // 'W'
    {0x63,0x14,0x08,0x14,0x63}, // 'X'
    {0x07,0x08,0x70,0x08,0x07}, // 'Y'
    {0x61,0x51,0x49,0x45,0x43}, // 'Z'
    {0x00,0x7F,0x41,0x41,0x00}, // '['
    {0x02,0x04,0x08,0x10,0x20}, // '\'
    {0x00,0x41,0x41,0x7F,0x00}, // ']'
    {0x04,0x02,0x01,0x02,0x04}, // '^'
    {0x40,0x40,0x40,0x40,0x40}  // '_'
};

static bool ReadValidCso(const std::string& csoPath, std::vector<uint8_t>& outBytes)
{
    std::ifstream cf(csoPath, std::ios::binary | std::ios::ate);
    if (!cf) return false;
    auto sz = cf.tellg();
    if (sz < 4) return false;
    std::vector<uint8_t> bytes(static_cast<size_t>(sz));
    cf.seekg(0);
    cf.read(reinterpret_cast<char*>(bytes.data()), sz);
    // Reject truncated/corrupt bytecode: compiled shaders start with the "DXBC" header.
    if (!cf || bytes[0] != 'D' || bytes[1] != 'X' || bytes[2] != 'B' || bytes[3] != 'C') return false;
    outBytes = std::move(bytes);
    return true;
}

static bool CompileHlslFile(const std::string& hlslPath, const char* entry, const char* target, std::vector<uint8_t>& outBytes)
{
    std::string src;
    if (!AssetResolver::ReadTextFile(hlslPath, src)) return false;
    ComPtr<ID3DBlob> blob, err;
    if (FAILED(D3DCompile(src.data(), src.size(), hlslPath.c_str(), nullptr, nullptr, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &err)))
        return false;
    outBytes.resize(blob->GetBufferSize());
    std::memcpy(outBytes.data(), blob->GetBufferPointer(), outBytes.size());
    return true;
}

// Same priority as Renderer::LoadShaderFile:
//  1) Wi-Fi .hlsl override (compiled at runtime), 2) resolved .cso if it has a valid DXBC header,
//  3) packaged .cso if the override .cso was corrupt, 4) packaged/resolved .hlsl runtime compile.
static bool LoadShaderBytes(const AssetResolver& resolver, const std::string& csoRel, const std::string& hlslRel,
                            const char* entry, const char* target, std::vector<uint8_t>& outBytes)
{
    if (resolver.HasOverride(hlslRel) && CompileHlslFile(resolver.Resolve(hlslRel), entry, target, outBytes))
        return true;
    if (ReadValidCso(resolver.Resolve(csoRel), outBytes)) return true;
    if (resolver.HasOverride(csoRel) && ReadValidCso(resolver.PackageAssetsDir() + "/" + csoRel, outBytes)) return true;
    return CompileHlslFile(resolver.Resolve(hlslRel), entry, target, outBytes);
}

// v2.1: bounds-safe species lookup. A shrunken remote dinosaurs.json (Wi-Fi content
// update) can leave saved speciesIdx values out of range; never index past the end.
static const DinoSpeciesDef& SafeSpecies(const GameplayState& gp, int idx)
{
    static const DinoSpeciesDef kFallback = [] {
        DinoSpeciesDef d;
        d.id = "unknown";
        d.name = "Unknown Dino";
        d.armorTiers = { "None", "None", "None", "None" };
        return d;
    }();
    if (gp.species.empty()) return kFallback;
    int i = std::clamp(idx, 0, static_cast<int>(gp.species.size()) - 1);
    return gp.species[static_cast<size_t>(i)];
}

void HudRenderer::BuildFontTexture(ID3D11Device* device)
{
    // 16x8 grid of 8x8 cells = 128x64 RGBA texture; cell (15,7) is solid white for rectangles!
    const int W = 128, H = 64;
    std::vector<uint8_t> pixels(W * H * 4, 0);

    for (int g = 0; g < 64; ++g)
    {
        int gx = (g % 16) * 8;
        int gy = (g / 16) * 8;
        for (int col = 0; col < 5; ++col)
        {
            uint8_t bits = FONT5X7[g][col];
            for (int row = 0; row < 7; ++row)
            {
                if ((bits >> row) & 1)
                {
                    int px = gx + col + 1;
                    int py = gy + row;
                    size_t idx = static_cast<size_t>((py * W + px) * 4);
                    pixels[idx + 0] = 255;
                    pixels[idx + 1] = 255;
                    pixels[idx + 2] = 255;
                    pixels[idx + 3] = 255;
                }
            }
        }
    }
    // Solid white block at bottom-right cell (120..127, 56..63)
    for (int y = 56; y < 64; ++y)
    {
        for (int x = 120; x < 128; ++x)
        {
            size_t idx = static_cast<size_t>((y * W + x) * 4);
            pixels[idx + 0] = pixels[idx + 1] = pixels[idx + 2] = pixels[idx + 3] = 255;
        }
    }

    D3D11_TEXTURE2D_DESC td = {};
    td.Width = W; td.Height = H; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init = { pixels.data(), static_cast<UINT>(W * 4), 0 };
    ComPtr<ID3D11Texture2D> tex;
    if (SUCCEEDED(device->CreateTexture2D(&td, &init, &tex)))
        device->CreateShaderResourceView(tex.Get(), nullptr, &m_fontSRV);
}

void HudRenderer::Reset()
{
    m_vs.Reset();
    m_ps.Reset();
    m_layout.Reset();
    m_cb.Reset();
    m_vb.Reset();
    m_fontSRV.Reset();
    m_hasHiResFont = false;
    m_mapSRV.Reset();
    m_pointSampler.Reset();
    m_linearSampler.Reset();
    m_alphaBlend.Reset();
    m_noDepth.Reset();
    m_rsScissor.Reset();
    m_ranges.clear();
    m_verts.clear();
}

bool HudRenderer::Init(ID3D11Device* device, ID3D11DeviceContext* ctx, const AssetResolver& resolver)
{
    Reset(); // start from clean ComPtrs if re-initialized on a fresh device

    std::vector<uint8_t> vsBytes, psBytes;
    if (!LoadShaderBytes(resolver, "shaders/HudVS.cso", "shaders/hud.hlsl", "HudVS", "vs_5_0", vsBytes)) return false;
    if (!LoadShaderBytes(resolver, "shaders/HudPS.cso", "shaders/hud.hlsl", "HudPS", "ps_5_0", psBytes)) return false;

    if (FAILED(device->CreateVertexShader(vsBytes.data(), vsBytes.size(), nullptr, &m_vs))) return false;
    if (FAILED(device->CreatePixelShader(psBytes.data(), psBytes.size(), nullptr, &m_ps))) return false;

    D3D11_INPUT_ELEMENT_DESC ied[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 8,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    if (FAILED(device->CreateInputLayout(ied, 3, vsBytes.data(), vsBytes.size(), &m_layout))) return false;

    D3D11_BUFFER_DESC cbd = { sizeof(HudCB), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 };
    if (FAILED(device->CreateBuffer(&cbd, nullptr, &m_cb))) return false;

    D3D11_BUFFER_DESC vbd = {};
    vbd.ByteWidth = static_cast<UINT>(MAX_HUD_VERTS * sizeof(HudVertex));
    vbd.Usage = D3D11_USAGE_DYNAMIC;
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    vbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device->CreateBuffer(&vbd, nullptr, &m_vb))) return false;

    D3D11_SAMPLER_DESC sd = {};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    device->CreateSamplerState(&sd, &m_pointSampler);

    D3D11_BLEND_DESC bd = {};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    device->CreateBlendState(&bd, &m_alphaBlend);

    D3D11_DEPTH_STENCIL_DESC dsd = {};
    dsd.DepthEnable = FALSE;
    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    device->CreateDepthStencilState(&dsd, &m_noDepth);

    D3D11_RASTERIZER_DESC rsd = {};
    rsd.FillMode = D3D11_FILL_SOLID;
    rsd.CullMode = D3D11_CULL_NONE;
    rsd.DepthClipEnable = TRUE;
    rsd.ScissorEnable = TRUE;
    device->CreateRasterizerState(&rsd, &m_rsScissor);

    m_fontSRV = LoadTextureFromFile(device, ctx, resolver.Resolve("textures/ui_font.png"));
    m_hasHiResFont = (m_fontSRV != nullptr);
    if (!m_fontSRV) BuildFontTexture(device);
    D3D11_SAMPLER_DESC lsd = {};
    lsd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    lsd.AddressU = lsd.AddressV = lsd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    lsd.MaxLOD = D3D11_FLOAT32_MAX;
    device->CreateSamplerState(&lsd, &m_linearSampler);
    if (ctx)
    {
        m_mapSRV = LoadTextureFromFile(device, ctx, resolver.Resolve("textures/okc_roadmap.jpg"));
        if (!m_mapSRV) m_mapSRV = LoadTextureFromFile(device, ctx, resolver.Resolve("textures/okc_satellite.jpg"));
    }
    m_verts.reserve(8192);
    return true;
}

void HudRenderer::BeginFrame(float screenW, float screenH)
{
    m_screenW = screenW;
    m_screenH = screenH;
    m_verts.clear();
    m_ranges.clear();
}

void HudRenderer::PushQuad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, const XMFLOAT4& col)
{
    if (m_verts.size() + 6 > MAX_HUD_VERTS) return;
    m_verts.push_back({ { x0, y0 }, { u0, v0 }, col });
    m_verts.push_back({ { x1, y0 }, { u1, v0 }, col });
    m_verts.push_back({ { x1, y1 }, { u1, v1 }, col });
    m_verts.push_back({ { x0, y0 }, { u0, v0 }, col });
    m_verts.push_back({ { x1, y1 }, { u1, v1 }, col });
    m_verts.push_back({ { x0, y1 }, { u0, v1 }, col });
}

void HudRenderer::DrawRect(float x, float y, float w, float h, const XMFLOAT4& color)
{
    if (m_hasHiResFont)
        PushQuad(x, y, x + w, y + h, kHudWhiteU0, kHudWhiteV0, kHudWhiteU1, kHudWhiteV1, color);
    else
        PushQuad(x, y, x + w, y + h, 122.0f / 128.0f, 58.0f / 64.0f, 126.0f / 128.0f, 62.0f / 64.0f, color);
}

void HudRenderer::DrawTextFitted(float x, float y, float maxWidthPx, float scale, const std::string& text, const XMFLOAT4& color)
{
    float effScale = EffectiveTextScale(scale);
    if (maxWidthPx <= 12.0f || text.empty()) return;
    if (MeasureTextWidth(text, effScale) <= maxWidthPx)
    {
        DrawText(x, y, effScale, text, color);
        return;
    }
    const float ellW = MeasureTextWidth("...", effScale);
    if (maxWidthPx <= ellW + 4.0f) return;
    std::string out;
    out.reserve(text.size());
    float acc = 0.0f;
    for (char ch : text)
    {
        unsigned char uc = static_cast<unsigned char>(ch);
        if (uc < 32 || uc > 126) uc = '?';
        float adv = kHudFontGlyphs[uc - 32].advance * effScale;
        if (acc + adv + ellW > maxWidthPx) break;
        out.push_back(ch);
        acc += adv;
    }
    out += "...";
    DrawText(x, y, effScale, out, color);
}

void HudRenderer::DrawText(float x, float y, float scale, const std::string& text, const XMFLOAT4& color)
{
    // v4.5.0: Crisp anti-aliased modern sans-serif TrueType font atlas (Fira Sans Bold, mixed-case, proportional!)
    float effScale = EffectiveTextScale(scale);
    float cx = x;
    bool drawShadow = (color.w > 0.12f) && ((color.x + color.y + color.z) > 0.45f);
    XMFLOAT4 shCol = { 0.0f, 0.0f, 0.0f, std::min(0.84f, color.w * 0.84f) };
    if (m_hasHiResFont)
    {
        float sx = std::max(1.2f, effScale * 0.65f);
        float sy = std::max(1.4f, effScale * 0.80f);
        for (char ch : text)
        {
            unsigned char c = static_cast<unsigned char>(ch);
            if (c < 32 || c > 126) c = '?';
            const TrueTypeGlyph& g = kHudFontGlyphs[c - 32];
            if (g.w > 0.0f && g.h > 0.0f)
            {
                float gx0 = cx + g.xoff * effScale;
                float gy0 = y + g.yoff * effScale;
                float gx1 = gx0 + g.w * effScale;
                float gy1 = gy0 + g.h * effScale;
                if (drawShadow)
                    PushQuad(gx0 + sx, gy0 + sy, gx1 + sx, gy1 + sy, g.u0, g.v0, g.u1, g.v1, shCol);
                PushQuad(gx0, gy0, gx1, gy1, g.u0, g.v0, g.u1, g.v1, color);
            }
            cx += g.advance * effScale;
        }
        return;
    }

    // Legacy 5x7 fallback only if assets/textures/ui_font.png failed to load
    float adv = 6.5f * effScale;
    float gw = 7.0f * effScale;
    float gh = 8.0f * effScale;
    float o2 = std::max(1.6f, effScale * 1.10f);
    for (char ch : text)
    {
        unsigned char c = static_cast<unsigned char>(ch);
        if (c >= 'a' && c <= 'z') c = static_cast<unsigned char>(c - 'a' + 'A');
        if (c < 32 || c > 95) c = '?';
        int g = c - 32;
        float u0 = static_cast<float>((g % 16) * 8) / 128.0f;
        float v0 = static_cast<float>((g / 16) * 8) / 64.0f;
        float u1 = u0 + 7.0f / 128.0f;
        float v1 = v0 + 8.0f / 64.0f;
        if (drawShadow)
            PushQuad(cx + o2, y + o2, cx + gw + o2, y + gh + o2, u0, v0, u1, v1, shCol);
        PushQuad(cx, y, cx + gw, y + gh, u0, v0, u1, v1, color);
        cx += adv;
    }
}

void HudRenderer::DrawStar5(float cx, float cy, float rOuter, float rInner, const XMFLOAT4& col)
{
    if (m_verts.size() + 30 > MAX_HUD_VERTS) return;
    float u = 124.0f / 128.0f, v = 60.0f / 64.0f;
    for (int i = 0; i < 10; ++i)
    {
        float a0 = -1.570796f + i * 0.6283185f;
        float a1 = -1.570796f + (i + 1) * 0.6283185f;
        float r0 = (i % 2 == 0) ? rOuter : rInner;
        float r1 = (i % 2 == 0) ? rInner : rOuter;
        HudVertex vc = { { cx, cy }, { u, v }, col };
        HudVertex v0 = { { cx + std::cos(a0) * r0, cy + std::sin(a0) * r0 }, { u, v }, col };
        HudVertex v1 = { { cx + std::cos(a1) * r1, cy + std::sin(a1) * r1 }, { u, v }, col };
        m_verts.push_back(vc); m_verts.push_back(v0); m_verts.push_back(v1);
    }
}

void HudRenderer::DrawButtonBadge(float x, float y, char letter, const XMFLOAT4& bgCol, float sc)
{
    float sz = 11.0f * sc;
    DrawRect(x, y, sz, sz, { 0.05f, 0.06f, 0.09f, 0.95f });
    DrawRect(x + 1.5f, y + 1.5f, sz - 3.0f, sz - 3.0f, bgCol);
    std::string s(1, letter);
    DrawText(x + sz * 0.28f, y + sz * 0.16f, sc * 0.85f, s, { 0.05f, 0.05f, 0.06f, 1.0f });
}

void HudRenderer::DrawMapImageQuad(const ViewportRect& vp, float x, float y, float w, float h, float u0, float v0, float u1, float v1)
{
    if (!m_mapSRV) return;
    D3D11_RECT scRect = {
        static_cast<LONG>(std::floor(vp.x)),
        static_cast<LONG>(std::floor(vp.y)),
        static_cast<LONG>(std::ceil(vp.x + vp.w)),
        static_cast<LONG>(std::ceil(vp.y + vp.h))
    };
    UINT now = static_cast<UINT>(m_verts.size());
    if (now > m_curRangeStart)
        m_ranges.push_back({ m_curRangeStart, now - m_curRangeStart, scRect, true, false });
    UINT mapStart = static_cast<UINT>(m_verts.size());
    PushQuad(x, y, x + w, y + h, u0, v0, u1, v1, { 1, 1, 1, 0.95f });
    UINT mapEnd = static_cast<UINT>(m_verts.size());
    if (mapEnd > mapStart)
        m_ranges.push_back({ mapStart, mapEnd - mapStart, scRect, true, true });
    m_curRangeStart = mapEnd;
}

void HudRenderer::DrawCutsceneOverlay(const ViewportRect& vp, const PlayerState& p)
{
    if (!p.inCutscene || p.cutsceneBeatIdx < 0 || p.cutsceneBeatIdx >= static_cast<int>(p.cutsceneBeats.size())) return;
    const auto& beat = p.cutsceneBeats[p.cutsceneBeatIdx];
    float barH = std::max(44.0f, vp.h * 0.13f);
    float sc = (vp.h < 600.0f) ? 1.45f : 1.95f;

    DrawRect(vp.x, vp.y, vp.w, barH, { 0.02f, 0.02f, 0.04f, 0.96f });
    DrawRect(vp.x, vp.y + vp.h - barH * 1.45f, vp.w, barH * 1.45f, { 0.02f, 0.02f, 0.04f, 0.96f });

    XMFLOAT4 spCol = { 0.18f, 0.86f, 0.98f, 1.0f };
    if (beat.speaker.find("RAY") != std::string::npos) spCol = { 0.98f, 0.74f, 0.22f, 1.0f };
    else if (beat.speaker.find("VIPER") != std::string::npos || beat.speaker.find("CRANE") != std::string::npos) spCol = { 0.98f, 0.24f, 0.26f, 1.0f };

    float boxX = vp.x + 28.0f;
    float boxY = vp.y + vp.h - barH * 1.32f;
    DrawRect(boxX, boxY, 6.0f, barH * 1.05f, spCol);
    DrawText(boxX + 16.0f, boxY + 2.0f, sc * 0.95f, beat.speaker + "  //  " + beat.role, spCol);

    size_t maxChars = static_cast<size_t>(std::max(34.0f, (vp.w - 90.0f) / (6.2f * sc * 0.82f)));
    std::string line1 = beat.line;
    std::string line2;
    if (line1.size() > maxChars)
    {
        size_t cut = line1.rfind(' ', maxChars);
        if (cut == std::string::npos) cut = maxChars;
        line2 = line1.substr(cut + 1);
        line1 = line1.substr(0, cut);
    }
    DrawText(boxX + 16.0f, boxY + 24.0f * (sc / 1.8f), sc * 0.82f, line1, { 0.96f, 0.97f, 1.0f, 1.0f });
    if (!line2.empty())
        DrawText(boxX + 16.0f, boxY + 42.0f * (sc / 1.8f), sc * 0.82f, line2, { 0.92f, 0.95f, 1.0f, 1.0f });

    float bx = vp.x + vp.w - 235.0f;
    float by = vp.y + vp.h - 28.0f;
    DrawButtonBadge(bx, by, 'A', { 0.20f, 0.86f, 0.34f, 1.0f }, sc * 0.72f);
    DrawText(bx + 20.0f, by + 2.0f, sc * 0.72f, "NEXT", { 0.90f, 0.96f, 0.92f, 1.0f });
    DrawButtonBadge(bx + 98.0f, by, 'B', { 0.92f, 0.24f, 0.24f, 1.0f }, sc * 0.72f);
    DrawText(bx + 118.0f, by + 2.0f, sc * 0.72f, "SKIP", { 0.98f, 0.86f, 0.86f, 1.0f });
}

static std::string FormatIntWithCommas(int value)
{
    bool neg = value < 0;
    std::string s = std::to_string(neg ? -static_cast<long long>(value) : static_cast<long long>(value));
    std::string out;
    int len = static_cast<int>(s.size());
    for (int i = 0; i < len; ++i)
    {
        if (i > 0 && ((len - i) % 3) == 0) out.push_back(',');
        out.push_back(s[i]);
    }
    return neg ? ("-" + out) : out;
}

void HudRenderer::DrawMiniMap(const ViewportRect& vp, const GameplayState& gp, const PlayerState& p)
{
    float mapSize = std::clamp(std::min(vp.w, vp.h) * 0.22f, 110.0f, 190.0f);
    float mx = vp.x + vp.w - mapSize - 16.0f;
    float my = vp.y + (p.wantedStars > 0 ? 64.0f : 16.0f);

    // Real Oklahoma City Vector Mini-Map (aligned 1:1 with uncompressed OKC world bounds!)
    DrawRect(mx - 3, my - 3, mapSize + 6, mapSize + 6, { 0.06f, 0.09f, 0.14f, 0.94f });
    DrawRect(mx, my, mapSize, mapSize, { 0.12f, 0.18f, 0.16f, 0.92f });

    // v4.3.0: Clean dedicated Arena Radar when inside the Instanced Paycom Coliseum (fixes stretched barcode glitch!)
    if (p.inInstancedArena || p.inArenaZone || p.pos.x > 1600.0f)
    {
        DrawRect(mx + 6.0f, my + 6.0f, mapSize - 12.0f, mapSize - 12.0f, { 0.18f, 0.15f, 0.11f, 0.95f });
        DrawRect(mx + 14.0f, my + 14.0f, mapSize - 28.0f, mapSize - 28.0f, { 0.34f, 0.27f, 0.18f, 0.95f });
        // Raised Trainer Platforms (Player West & Rival East)
        DrawRect(mx + 18.0f, my + mapSize * 0.5f - 10.0f, 14.0f, 20.0f, { 0.18f, 0.78f, 1.0f, 0.95f });
        DrawRect(mx + mapSize - 32.0f, my + mapSize * 0.5f - 10.0f, 14.0f, 20.0f, { 1.0f, 0.36f, 0.24f, 0.95f });
        // Center battle ring divider
        DrawRect(mx + mapSize * 0.5f - 1.5f, my + 18.0f, 3.0f, mapSize - 36.0f, { 0.96f, 0.84f, 0.36f, 0.75f });
        // Player blip inside arena
        float ax = std::clamp((p.pos.x - GameplayState::ARENA_INST_X) / 68.0f, -0.42f, 0.42f);
        float az = std::clamp((p.pos.z - GameplayState::ARENA_INST_Z) / 68.0f, -0.42f, 0.42f);
        float pxA = mx + mapSize * (0.5f + ax);
        float pyA = my + mapSize * (0.5f + az);
        DrawRect(pxA - 4.0f, pyA - 4.0f, 8.0f, 8.0f, { 1.0f, 1.0f, 1.0f, 1.0f });
        DrawTextFitted(mx + 6.0f, my + mapSize + 5.0f, mapSize - 12.0f, 1.25f, "PAYCOM ARENA", { 1.0f, 0.90f, 0.45f, 1.0f });
        return;
    }

    const float radarSpan = 480.0f;
    float u0 = std::clamp((p.pos.x - radarSpan * 0.5f + 1150.0f) / 2300.0f, 0.0f, 1.0f);
    float u1 = std::clamp((p.pos.x + radarSpan * 0.5f + 1150.0f) / 2300.0f, 0.0f, 1.0f);
    float v0 = std::clamp((p.pos.z - radarSpan * 0.5f + 1450.0f) / 2170.0f, 0.0f, 1.0f);
    float v1 = std::clamp((p.pos.z + radarSpan * 0.5f + 1450.0f) / 2170.0f, 0.0f, 1.0f);
    if (m_mapSRV)
    {
        DrawMapImageQuad(vp, mx, my, mapSize, mapSize, u0, v0, u1, v1);
    }
    auto toMap = [&](float wx, float wz) -> XMFLOAT2 {
        float wu = (wx + 1150.0f) / 2300.0f;
        float wv = (wz + 1450.0f) / 2170.0f;
        float nu = (wu - u0) / std::max(0.001f, u1 - u0);
        float nv = (wv - v0) / std::max(0.001f, v1 - v0);
        return { mx + std::clamp(nu, 0.03f, 0.97f) * mapSize, my + std::clamp(nv, 0.03f, 0.97f) * mapSize };
    };
    auto inRadar = [&](float wx, float wz) {
        return std::fabs(wx - p.pos.x) < radarSpan * 0.48f && std::fabs(wz - p.pos.z) < radarSpan * 0.48f;
    };

    // Real Oklahoma City satellite imagery shines cleanly underneath landmark/player/dino/police pins!

    // 4x Colosseum Battle Arena (bright magenta/red icon, ALWAYS pinned/clamped to radar edge!)
    {
        XMFLOAT2 ar = toMap(gp.arenaCenter.x, gp.arenaCenter.z);
        if (inRadar(gp.arenaCenter.x, gp.arenaCenter.z))
        {
            float arS = mapSize * (48.0f / radarSpan);
            DrawRect(ar.x - arS * 0.5f, ar.y - arS * 0.5f, arS, arS, { 0.72f, 0.58f, 0.32f, 0.92f });
        }
        DrawRect(ar.x - 5.5f, ar.y - 5.5f, 11, 11, { 0.14f, 0.02f, 0.08f, 0.95f });
        DrawRect(ar.x - 4.0f, ar.y - 4.0f, 8, 8, { 0.98f, 0.16f, 0.58f, 1.0f });
    }

    // All 4 Stores: distinct color-coded icons, clamped to radar border so players can steer to them across the 3x city!
    // 0: Dino Mart (cyan), 1: Armor Forge (purple), 2: Tool Shop (mint), 3: City Armory Weapons (crimson-orange)
    static const XMFLOAT4 kShopColors[4] = {
        { 0.18f, 0.92f, 0.98f, 1.0f },
        { 0.74f, 0.46f, 1.00f, 1.0f },
        { 0.32f, 0.96f, 0.68f, 1.0f },
        { 1.00f, 0.34f, 0.14f, 1.0f }
    };
    for (size_t si = 0; si < gp.shops.size(); ++si)
    {
        const auto& s = gp.shops[si];
        XMFLOAT2 sp = toMap(s.worldPos.x, s.worldPos.z);
        DrawRect(sp.x - 4.5f, sp.y - 4.5f, 9, 9, { 0.04f, 0.06f, 0.10f, 0.95f });
        DrawRect(sp.x - 3.2f, sp.y - 3.2f, 6.4f, 6.4f, kShopColors[si % 4]);
    }

    // House plot (yellow)
    XMFLOAT2 hp = toMap(gp.housePlotPos.x, gp.housePlotPos.z);
    DrawRect(hp.x - 3, hp.y - 3, 6, 6, { 0.95f, 0.85f, 0.25f, 1.0f });

    // Wild dinos (red if chasing predator, orange if calm)
    for (const auto& wd : gp.wildDinos)
    {
        if (wd.tamed || wd.respawnTimer > 0.0f) continue;
        if (!inRadar(wd.pos.x, wd.pos.z)) continue;
        XMFLOAT2 wp = toMap(wd.pos.x, wd.pos.z);
        XMFLOAT4 dc = wd.aggro ? XMFLOAT4{ 1.0f, 0.18f, 0.15f, 1.0f } : XMFLOAT4{ 0.95f, 0.58f, 0.18f, 1.0f };
        DrawRect(wp.x - 2.5f, wp.y - 2.5f, 5, 5, dc);
    }

    // v3.4.0: Road-Graph A* Blue GPS Route Polyline on Minimap!
    if (p.gpsPath.size() >= 2)
    {
        for (size_t gi = 0; gi + 1 < p.gpsPath.size(); ++gi)
        {
            XMFLOAT2 a = toMap(p.gpsPath[gi].x, p.gpsPath[gi].y);
            XMFLOAT2 b = toMap(p.gpsPath[gi + 1].x, p.gpsPath[gi + 1].y);
            float segDx = b.x - a.x, segDy = b.y - a.y;
            float segLen = std::sqrt(segDx * segDx + segDy * segDy);
            int steps = std::clamp(static_cast<int>(segLen / 3.0f), 1, 48);
            for (int s = 0; s <= steps; ++s)
            {
                float t = static_cast<float>(s) / static_cast<float>(steps);
                float px = a.x + segDx * t;
                float py = a.y + segDy * t;
                DrawRect(px - 2.6f, py - 2.6f, 5.2f, 5.2f, { 0.04f, 0.12f, 0.28f, 0.85f });
                DrawRect(px - 1.8f, py - 1.8f, 3.6f, 3.6f, { 0.18f, 0.62f, 1.00f, 0.98f });
            }
        }
    }

    // v3.4.0: Compact Turn-by-Turn OKC GPS Navigation Banner cleanly BELOW Minimap
    // (always visible at 0 stars and never overlaps Wanted Stars pill at 1-5 stars across 1P-4P)
    if (!p.gpsTurnText.empty())
    {
        float gSc = (vp.h < 600.0f) ? 1.05f : 1.25f;
        float gH = 26.0f;
        float gY = my + mapSize + 6.0f;
        if (gY + gH < vp.y + vp.h - 38.0f)
        {
            // v4.1.0: Boxless GTA V GPS readout strictly fitted within minimap width (zero overflow in 3P/4P!)
            DrawTextFitted(mx, gY + 1, mapSize, gSc, p.gpsTurnText, { 0.94f, 0.98f, 1.0f, 1.0f });
            if (!p.currentStreetName.empty())
                DrawTextFitted(mx, gY + 14, mapSize, gSc, p.currentStreetName, { 0.56f, 0.82f, 1.0f, 0.95f });
        }
    }

    // v3.4.0: High-contrast flashing red/blue police blips on radar!
    for (const auto& pu : gp.policeUnits)
    {
        if (!inRadar(pu.pos.x, pu.pos.z)) continue;
        XMFLOAT2 ppu = toMap(pu.pos.x, pu.pos.z);
        bool fl = (std::sin(pu.sirenPhase * 1.8f) >= 0.0f);
        XMFLOAT4 pc = fl ? XMFLOAT4{ 0.12f, 0.46f, 1.0f, 1.0f } : XMFLOAT4{ 1.0f, 0.12f, 0.12f, 1.0f };
        XMFLOAT4 halo = fl ? XMFLOAT4{ 0.12f, 0.46f, 1.0f, 0.35f } : XMFLOAT4{ 1.0f, 0.12f, 0.12f, 0.35f };
        DrawRect(ppu.x - 5.5f, ppu.y - 5.5f, 11, 11, halo);
        DrawRect(ppu.x - 3.5f, ppu.y - 3.5f, 7, 7, { 0.04f, 0.05f, 0.08f, 0.95f });
        DrawRect(ppu.x - 2.6f, ppu.y - 2.6f, 5.2f, 5.2f, pc);
    }

    // Optional GTA-style Career Mission Marker (active stage waypoint, bright gold square, clamped to radar edge!)
    if (gp.careerChapter >= 0 && gp.careerChapter < static_cast<int>(gp.careerChapters.size()))
    {
        const auto& ch = gp.careerChapters[gp.careerChapter];
        const CareerStageDef* activeSt = gp.GetActiveCareerStage();
        XMFLOAT3 mPos = activeSt ? activeSt->markerPos : ch.markerPos;
        XMFLOAT2 mp = toMap(mPos.x, mPos.z);
        DrawRect(mp.x - 5.5f, mp.y - 5.5f, 11, 11, { 0.12f, 0.08f, 0.02f, 0.95f });
        DrawRect(mp.x - 4.0f, mp.y - 4.0f, 8, 8, { 1.0f, 0.84f, 0.15f, 1.0f });
    }

    // v4.0.0: Pack Scent active -> pulsing gold beacons for rare eggs & cash stashes on Minimap!
    if (p.packScentTimer > 0.0f)
    {
        float pulse = 0.55f + 0.45f * std::sin(gp.worldSimTime * 9.0f);
        for (const auto& eg : gp.eggs)
        {
            if (eg.collected) continue;
            XMFLOAT2 ep = toMap(eg.pos.x, eg.pos.z);
            DrawRect(ep.x - 6.0f, ep.y - 6.0f, 12.0f, 12.0f, { 1.0f, 0.88f, 0.20f, 0.35f * pulse });
            DrawRect(ep.x - 3.5f, ep.y - 3.5f, 7.0f, 7.0f, { 1.0f, 0.94f, 0.32f, 1.0f });
        }
        for (const auto& cp : gp.cashPickups)
        {
            if (cp.collected || !cp.isStash) continue;
            if (!inRadar(cp.pos.x, cp.pos.z)) continue;
            XMFLOAT2 sp = toMap(cp.pos.x, cp.pos.z);
            DrawRect(sp.x - 4.5f, sp.y - 4.5f, 9.0f, 9.0f, { 0.25f, 0.98f, 0.55f, 0.40f * pulse });
            DrawRect(sp.x - 2.5f, sp.y - 2.5f, 5.0f, 5.0f, { 0.40f, 1.0f, 0.65f, 1.0f });
        }
    }

    // Owned dinos (lime green)
    for (const auto& d : p.dinos)
    {
        XMFLOAT2 dp = toMap(d.pos.x, d.pos.z);
        DrawRect(dp.x - 3, dp.y - 3, 6, 6, { 0.35f, 0.98f, 0.42f, 1.0f });
    }

    // Active city incident beacon (red dot on mini-map, NOT top screen clutter!)
    if (gp.incident.active)
    {
        XMFLOAT2 ip = toMap(gp.incident.pos.x, gp.incident.pos.z);
        DrawRect(ip.x - 4, ip.y - 4, 8, 8, { 0.98f, 0.18f, 0.18f, 1.0f });
        DrawText(mx, my + mapSize + 5, 1.4f, "INCIDENT: " + gp.incident.label, { 1.0f, 0.45f, 0.40f, 1.0f });
    }

    // Custom GPS Waypoint Pin on Minimap (clamped to border!)
    if (p.hasCustomWaypoint)
    {
        XMFLOAT2 wp = toMap(p.customWaypoint.x, p.customWaypoint.z);
        DrawRect(wp.x - 5.5f, wp.y - 5.5f, 11, 11, { 0.08f, 0.04f, 0.14f, 0.95f });
        DrawRect(wp.x - 4.0f, wp.y - 4.0f, 8, 8, { 0.78f, 0.25f, 1.0f, 1.0f });
    }

    // Bold North (N) Compass Indicator on top-center edge of Minimap!
    DrawRect(mx + mapSize * 0.5f - 10.0f, my - 9.0f, 20.0f, 16.0f, { 0.06f, 0.10f, 0.16f, 0.96f });
    DrawText(mx + mapSize * 0.5f - 4.5f, my - 7.0f, 1.35f, "N", { 1.0f, 0.88f, 0.22f, 1.0f });

    // High-Contrast GTA-Style Directional Chevron/Arrow Marker for Player!
    static const XMFLOAT4 kPCols[4] = {
        { 0.18f, 0.96f, 0.42f, 1.0f }, // P1 Emerald
        { 0.22f, 0.78f, 1.00f, 1.0f }, // P2 Cyan
        { 1.00f, 0.78f, 0.18f, 1.0f }, // P3 Gold
        { 1.00f, 0.36f, 0.76f, 1.0f }  // P4 Magenta
    };
    XMFLOAT4 pCol = kPCols[std::clamp(p.playerIndex, 0, 3)];
    XMFLOAT2 pp = toMap(p.pos.x, p.pos.z);
    float fx = std::sin(p.yaw), fz = std::cos(p.yaw);
    float rx = fz, rz = -fx;
    // Dark outline + directional arrow shaft + bright chevron wings + tip
    DrawRect(pp.x - 5.5f, pp.y - 5.5f, 11, 11, { 0.04f, 0.06f, 0.10f, 0.96f });
    DrawRect(pp.x + fx * 6.5f - 3.5f, pp.y + fz * 6.5f - 3.5f, 7, 7, { 0.04f, 0.06f, 0.10f, 0.96f });
    DrawRect(pp.x - 3.5f, pp.y - 3.5f, 7, 7, pCol);
    DrawRect(pp.x + fx * 6.5f - 2.5f, pp.y + fz * 6.5f - 2.5f, 5, 5, { 1.0f, 1.0f, 1.0f, 1.0f });
    DrawRect(pp.x - fx * 3.0f + rx * 3.5f - 2.0f, pp.y - fz * 3.0f + rz * 3.5f - 2.0f, 4, 4, pCol);
    DrawRect(pp.x - fx * 3.0f - rx * 3.5f - 2.0f, pp.y - fz * 3.0f - rz * 3.5f - 2.0f, 4, 4, pCol);
    int totalMin = static_cast<int>(std::fmod(gp.lastTimeOfDay * 1440.0f + 1440.0f, 1440.0f));
    int hr24 = (totalMin / 60) % 24, mn = totalMin % 60;
    int hr12 = (hr24 % 12 == 0) ? 12 : (hr24 % 12);
    char clkBuf[48];
    std::snprintf(clkBuf, sizeof(clkBuf), "%d:%02d %s - %s", hr12, mn, (hr24 < 12 ? "AM" : "PM"), GameplayState::GetWeatherName(gp.weather.kind));
    // Keep the clock on its own line under the minimap so it never overlaps incident text.
    float clockY = my + mapSize + (gp.incident.active ? 22.0f : 4.0f);
    // v4.3.0: Boxless GTA V clock under minimap (no dark rectangle!)
    DrawText(mx + 2, clockY, 1.15f, clkBuf, { 0.98f, 0.92f, 0.62f, 0.96f });
}

void HudRenderer::DrawMenuOverlay(
    const ViewportRect& vp,
    const GameplayState& gp,
    const PlayerState& p,
    const std::string& updaterStatus,
    float daySpeed)
{
    float scMap = (vp.h < 600.0f) ? 1.45f : 1.95f;
    if (p.menu == MenuMode::WorldMap)
    {
        // v2.5: Adapts cleanly to either the player's own split-screen pane OR full-screen!
        bool isFull = (vp.w >= m_screenW * 0.95f && vp.h >= m_screenH * 0.95f);
        float hdrH = isFull ? 32.0f : 24.0f;
        float hdrSc = isFull ? 1.55f : 1.05f;
        float mw = std::min(vp.w - 24.0f, vp.h - (isFull ? 96.0f : 68.0f));
        mw = std::max(mw, 140.0f);
        float mx = vp.x + (vp.w - mw) * 0.5f;
        float my = vp.y + (vp.h - mw) * 0.5f + (isFull ? 8.0f : 4.0f);
        float zoom = std::clamp(p.mapZoom, 0.85f, 3.5f);
        float span = 2300.0f / zoom;
        float halfSpan = span * 0.5f;
        float u0 = std::clamp((p.mapPanX - halfSpan + 1150.0f) / 2300.0f, 0.0f, 1.0f);
        float u1 = std::clamp((p.mapPanX + halfSpan + 1150.0f) / 2300.0f, 0.0f, 1.0f);
        float v0 = std::clamp((p.mapPanZ - halfSpan + 1450.0f) / 2170.0f, 0.0f, 1.0f);
        float v1 = std::clamp((p.mapPanZ + halfSpan + 1450.0f) / 2170.0f, 0.0f, 1.0f);

        DrawRect(vp.x, vp.y, vp.w, vp.h, { 0.03f, 0.05f, 0.09f, 0.94f });
        DrawRect(mx - 8, my - hdrH - 6, mw + 16, mw + hdrH + 30, { 0.06f, 0.10f, 0.16f, 0.98f });
        DrawRect(mx - 8, my - hdrH - 6, mw + 16, hdrH, { 0.10f, 0.24f, 0.44f, 0.98f });
        std::string mapHdr = isFull
            ? "OKC 1:1 MAP  [LS:MOVE  |  A:WAYPOINT  |  X:TELEPORT  |  LT/RT:ZOOM  |  B:BACK]"
            : "OKC 1:1 MAP  [LS:MOVE | A:WAYPOINT | X:TELEPORT | Y:FULL | B:BACK]";
        DrawText(mx + 4, my - hdrH, hdrSc, mapHdr, { 0.98f, 0.94f, 0.58f, 1 });
        if (m_mapSRV) DrawMapImageQuad(vp, mx, my, mw, mw, u0, v0, u1, v1);
        else DrawRect(mx, my, mw, mw, { 0.18f, 0.22f, 0.28f, 1.0f });

        // Bold North (N) Compass Indicator on Full-Screen Map
        DrawRect(mx + mw - 42, my + 8, 34, 34, { 0.06f, 0.10f, 0.16f, 0.94f });
        DrawText(mx + mw - 31, my + 16, 1.9f, "N", { 1.0f, 0.88f, 0.22f, 1.0f });

        auto mapPt = [&](const XMFLOAT3& wp, bool& visible) -> XMFLOAT2 {
            float wu = (wp.x + 1150.0f) / 2300.0f;
            float wv = (wp.z + 1450.0f) / 2170.0f;
            float nu = (wu - u0) / std::max(0.001f, u1 - u0);
            float nv = (wv - v0) / std::max(0.001f, v1 - v0);
            visible = (nu >= 0.01f && nu <= 0.99f && nv >= 0.01f && nv <= 0.99f);
            return { mx + std::clamp(nu, 0.01f, 0.99f) * mw, my + std::clamp(nv, 0.01f, 0.99f) * mw };
        };
        auto drawLabeledPin = [&](const XMFLOAT3& wp, const char* lbl, const XMFLOAT4& col) {
            bool vis = false;
            XMFLOAT2 pt = mapPt(wp, vis);
            if (!vis) return;
            float tw = static_cast<float>(std::strlen(lbl)) * 7.8f + 10.0f;
            DrawRect(pt.x - 6, pt.y - 6, 12, 12, { 0.05f, 0.07f, 0.11f, 0.95f });
            DrawRect(pt.x - 4, pt.y - 4, 8, 8, col);
            DrawRect(pt.x + 7, pt.y - 9, tw, 18, { 0.06f, 0.09f, 0.14f, 0.88f });
            DrawText(pt.x + 11, pt.y - 6, 1.25f, lbl, col);
        };

        // Every Interactive Building & Major OKC Landmark clearly labeled!
        drawLabeledPin(gp.arenaCenter,    "PAYCOM ARENA",       { 1.00f, 0.28f, 0.64f, 1 });
        drawLabeledPin(gp.wdShopPos,      "WD DIST (807 SE83)", { 1.00f, 0.86f, 0.22f, 1 });
        drawLabeledPin(gp.housePlotPos,   "HOUSE PLOT",         { 0.98f, 0.92f, 0.32f, 1 });
        drawLabeledPin(gp.devonTowerPos,  "DEVON TOWER",        { 0.56f, 0.86f, 1.00f, 1 });
        drawLabeledPin(gp.myriadPos,      "MYRIAD GARDENS",     { 0.34f, 0.96f, 0.52f, 1 });
        drawLabeledPin(gp.scissortailPos, "SCISSORTAIL PARK",   { 0.38f, 0.98f, 0.66f, 1 });
        drawLabeledPin(gp.bricktownPos,   "BRICKTOWN",          { 1.00f, 0.62f, 0.30f, 1 });
        drawLabeledPin(gp.autoAlleyPos,   "AUTO ALLEY MOTORS",  { 1.00f, 0.44f, 0.34f, 1 });
        drawLabeledPin(gp.raceStartPos,   "DINO RACE",          { 0.18f, 0.96f, 1.00f, 1 });
        for (const auto& h : gp.houses)
            drawLabeledPin(h.pos, h.ownerPlayerIdx < 0 ? "HOUSE FOR SALE" : "OWNED HOUSE", h.ownerPlayerIdx < 0 ? XMFLOAT4{ 1.0f, 0.86f, 0.22f, 1 } : XMFLOAT4{ 0.24f, 0.96f, 0.48f, 1 });
        if (gp.shops.size() >= 4)
        {
            drawLabeledPin(gp.shops[0].worldPos, "DINO VET & FEED", { 0.20f, 0.94f, 1.00f, 1 });
            drawLabeledPin(gp.shops[1].worldPos, "ARMOR FORGE",     { 0.78f, 0.50f, 1.00f, 1 });
            drawLabeledPin(gp.shops[2].worldPos, "TOOL SHOP",       { 0.34f, 0.98f, 0.70f, 1 });
            drawLabeledPin(gp.shops[3].worldPos, "CITY ARMORY",     { 1.00f, 0.36f, 0.16f, 1 });
        }
        drawLabeledPin(gp.questBoardPos[0], "QUEST BOARD", { 1.00f, 0.84f, 0.36f, 1 });
        drawLabeledPin(gp.questBoardPos[1], "QUEST BOARD", { 1.00f, 0.84f, 0.36f, 1 });

        if (const CareerStageDef* st = gp.GetActiveCareerStage())
            drawLabeledPin(st->markerPos, "STORY MISSION", { 1.00f, 0.86f, 0.18f, 1.0f });
        drawLabeledPin({  180.0f, 0.0f, -1120.0f }, "STATE CAPITOL",   { 0.98f, 0.92f, 0.65f, 1.0f });
        drawLabeledPin({ -860.0f, 0.0f,   220.0f }, "WHEELER WHEEL",   { 0.98f, 0.72f, 0.32f, 1.0f });
        drawLabeledPin({ -120.0f, 0.0f,   125.0f }, "SKYDANCE / I-40", { 0.86f, 0.94f, 1.00f, 1.0f });
        drawLabeledPin({  260.0f, 0.0f,   180.0f }, "OKC CUSTOMS",     { 1.00f, 0.62f, 0.18f, 1.0f });
        drawLabeledPin({   90.0f, 0.0f,  -450.0f }, "BOB MOORE AUTO",  { 0.32f, 0.86f, 1.00f, 1.0f });
        drawLabeledPin({   90.0f, 0.0f,   450.0f }, "FOWLER CDJR",     { 0.32f, 0.86f, 1.00f, 1.0f });
        drawLabeledPin({  -90.0f, 0.0f,   450.0f }, "COAST TO COAST",  { 0.32f, 0.86f, 1.00f, 1.0f });
        for (const auto& ov : gp.vehicles)
            if (ov.isOwned && ov.ownerPlayerIdx == p.playerIndex)
                drawLabeledPin(ov.pos, "MY CAR", { 0.25f, 1.00f, 0.78f, 1.0f });
        if (p.hasCustomWaypoint)
            drawLabeledPin(p.customWaypoint, "GPS WAYPOINT", { 0.84f, 0.34f, 1.00f, 1 });

        // Bold GTA Player Arrow Markers (P1-P4)
        static const XMFLOAT4 kPCols[4] = {
            { 0.18f, 0.96f, 0.42f, 1.0f }, { 0.22f, 0.78f, 1.00f, 1.0f },
            { 1.00f, 0.78f, 0.18f, 1.0f }, { 1.00f, 0.36f, 0.76f, 1.0f }
        };
        bool pVis = false;
        XMFLOAT2 pp = mapPt(p.pos, pVis);
        XMFLOAT4 pc = kPCols[std::clamp(p.playerIndex, 0, 3)];
        DrawRect(pp.x - 7, pp.y - 7, 14, 14, { 0.04f, 0.06f, 0.10f, 0.98f });
        DrawRect(pp.x - 5, pp.y - 5, 10, 10, pc);
        DrawRect(pp.x + std::sin(p.yaw) * 9.0f - 3.0f, pp.y + std::cos(p.yaw) * 9.0f - 3.0f, 6, 6, { 1, 1, 1, 1 });
        DrawText(pp.x + 10, pp.y - 7, 1.4f, "P" + std::to_string(p.playerIndex + 1), pc);

        // Center Map Pan Crosshair + Live Cursor District / Distance Readout
        float cx = mx + mw * 0.5f, cy = my + mw * 0.5f;
        DrawRect(cx - 12, cy - 2, 24, 4, { 0.04f, 0.08f, 0.14f, 0.92f });
        DrawRect(cx - 2, cy - 12, 4, 24, { 0.04f, 0.08f, 0.14f, 0.92f });
        DrawRect(cx - 10, cy - 1, 20, 2, { 0.35f, 0.96f, 1.00f, 1.0f });
        DrawRect(cx - 1, cy - 10, 2, 20, { 0.35f, 0.96f, 1.00f, 1.0f });
        float cDist = std::sqrt((p.mapPanX - p.pos.x) * (p.mapPanX - p.pos.x) + (p.mapPanZ - p.pos.z) * (p.mapPanZ - p.pos.z));
        std::string curInfo = "CURSOR: " + gp.GetOkcDistrictName(p.mapPanX, p.mapPanZ) + " (" + std::to_string(static_cast<int>(cDist)) + "M)  |  [A] SET WAYPOINT  [X] TELEPORT";
        DrawText(mx + 6, my + mw + 4, hdrSc * 0.90f, curInfo, { 0.62f, 0.95f, 1.00f, 1.0f });
        return;
    }

    // ---------------- v4.2.0 Pokemon-Style Dinosaur Arena menus ----------------
    if (p.menu == MenuMode::ArenaModeSelect || p.menu == MenuMode::TrainerPrep || p.menu == MenuMode::PokemonBattle ||
        p.menu == MenuMode::PokemonSwitch || p.menu == MenuMode::PokemonBetween)
    {
        const bool compact = vp.h < 600.0f;
        auto row = [&](float x, float yy, float w, bool sel, const std::string& label, float tsc) {
            if (sel) DrawRect(x, yy - 4, w, 12.0f * tsc + 6, { 0.22f, 0.44f, 0.72f, 0.88f });
            DrawText(x + 8, yy, tsc, (sel ? "> " : "  ") + label, sel ? XMFLOAT4{ 1, 0.95f, 0.65f, 1 } : XMFLOAT4{ 0.92f, 0.94f, 0.98f, 1 });
        };
        if (p.menu == MenuMode::ArenaModeSelect)
        {
            float mw = std::min(vp.w * 0.80f, 760.0f);
            float mh = std::min(vp.h * 0.78f, 470.0f);
            float mx = vp.x + (vp.w - mw) * 0.5f, my = vp.y + (vp.h - mh) * 0.5f;
            float tsc = compact ? 1.30f : 1.70f;
            DrawRect(mx - 2, my - 2, mw + 4, mh + 4, { 1, 1, 1, 0.16f });
            DrawRect(mx, my, mw, mh, { 0.04f, 0.055f, 0.09f, 0.84f });
            DrawRect(mx, my, mw, 4, { 0.95f, 0.74f, 0.24f, 0.95f });
            DrawText(mx + 22, my + 16, tsc * 1.15f, "PAYCOM CENTER BATTLE ARENA", { 1.0f, 0.40f, 0.70f, 1 });
            DrawText(mx + 22, my + 58, tsc * 0.72f, "CHOOSE YOUR BATTLE MODE", { 0.85f, 0.90f, 1.0f, 1 });
            float yy = my + mh * 0.27f;
            float rh = (compact ? 44.0f : 62.0f);
            const char* titles[4] = { "CLASSIC ARENA BATTLE", "POKEMON-STYLE DINO BATTLE", "DINO TRAINER PREP / LOADOUT", "CLOSE" };
            const char* subs[4] = { "Ride your dino and fight NPC waves or local PVP (original mode)",
                                    "Trainers command dinos from raised platforms - 1P vs Rival or 2-4P PVP",
                                    "Raise, armor and equip your collected Oklahoma City dinosaurs", "" };
            for (int i = 0; i < 4; ++i)
            {
                bool sel = (p.menuCursor == i);
                DrawRect(mx + 18, yy, mw - 36, rh - 8, sel ? XMFLOAT4{ 0.20f, 0.42f, 0.70f, 0.90f } : XMFLOAT4{ 0.10f, 0.13f, 0.19f, 0.80f });
                if (sel) DrawRect(mx + 18, yy, 6, rh - 8, { 1.0f, 0.82f, 0.28f, 1 });
                DrawText(mx + 36, yy + 5, tsc, titles[i], sel ? XMFLOAT4{ 1, 0.95f, 0.65f, 1 } : XMFLOAT4{ 0.92f, 0.94f, 0.98f, 1 });
                if (subs[i][0] && !compact) DrawText(mx + 38, yy + 30, tsc * 0.58f, subs[i], { 0.72f, 0.80f, 0.90f, 1 });
                yy += rh;
            }
            DrawText(mx + 22, my + mh - 26, tsc * 0.62f, "UP/DOWN: CHOOSE    A: SELECT    B: CLOSE", { 0.95f, 0.92f, 0.65f, 1 });
            return;
        }
        if (p.menu == MenuMode::TrainerPrep)
        {
            float mw = std::min(vp.w * 0.86f, 860.0f);
            float mh = std::min(vp.h * 0.86f, 560.0f);
            float mx = vp.x + (vp.w - mw) * 0.5f, my = vp.y + (vp.h - mh) * 0.5f;
            float tsc = compact ? 1.25f : 1.55f;
            DrawRect(mx - 2, my - 2, mw + 4, mh + 4, { 1, 1, 1, 0.16f });
            DrawRect(mx, my, mw, mh, { 0.04f, 0.055f, 0.09f, 0.86f });
            DrawRect(mx, my, mw, 4, { 0.35f, 0.85f, 0.55f, 0.95f });
            DrawText(mx + 20, my + 14, tsc * 1.1f, "DINO TRAINER PREP / LOADOUT    [$" + std::to_string(p.coins) + "]", { 0.55f, 1.0f, 0.70f, 1 });
            if (p.dinos.empty()) { DrawText(mx + 20, my + 70, tsc, "NO DINOS YET - TAME WILD DINOS AROUND OKC", { 1, 1, 1, 1 }); return; }
            int di = std::clamp(p.pkPrepDino, 0, static_cast<int>(p.dinos.size()) - 1);
            const OwnedDino& d = p.dinos[di];
            const auto& sp = SafeSpecies(gp, d.speciesIdx);
            float yy = my + 58;
            float st = 15.0f * tsc;
            // v4.2.0 polish: every Trainer Prep row is fitted so its text stays inside the highlight bar
            // (text starts 24px in from the panel edge; keep it within mw - 48px, clear of the bar's right edge).
            auto prepRow = [&](float x, float yy, float w, bool sel, const std::string& label, float tsc2) {
                if (sel) DrawRect(x, yy - 4, w, 12.0f * tsc2 + 6, { 0.22f, 0.44f, 0.72f, 0.88f });
                DrawTextFitted(x + 8, yy, mw - 48.0f, tsc2, (sel ? "> " : "  ") + label, sel ? XMFLOAT4{ 1, 0.95f, 0.65f, 1 } : XMFLOAT4{ 0.92f, 0.94f, 0.98f, 1 });
            };
            prepRow(mx + 16, yy, mw - 32, p.menuCursor == 0, "DINO < " + sp.name + (d.isRental ? " (STARTER RENTAL)" : "") + " >   " + std::to_string(di + 1) + "/" + std::to_string(p.dinos.size()), tsc); yy += st;
            DrawTextFitted(mx + 30, yy, mw - 54.0f, tsc * 0.72f, "BATTLE LV " + std::to_string(d.trainerLevel) + "/50   XP " + std::to_string(d.trainerXp) + "/" + std::to_string(gp.PkXpForNextLevel(d.trainerLevel)) + "   BOND " + std::to_string(d.bond) + "/100   TYPE " + std::string(GameplayState::PkOfficialTypeName(GameplayState::PkOfficialType1(d.speciesIdx))) + "/" + GameplayState::PkOfficialTypeName(GameplayState::PkOfficialType2(d.speciesIdx)) + "   IV " + std::to_string(d.ivAtk) + "   EV " + std::to_string(d.evAtk + d.evHp + d.evDef + d.evSpA + d.evSpD + d.evSpe) + "/510", { 0.95f, 0.88f, 0.55f, 1 }); yy += st * 0.85f;
            DrawText(mx + 30, yy, tsc * 0.72f, "TRAINING  HP+" + std::to_string(d.trainHp) + "  ATK+" + std::to_string(d.trainAtk) + "  DEF+" + std::to_string(d.trainDef) + "  SPD+" + std::to_string(d.trainSpd), { 0.75f, 0.90f, 1.0f, 1 }); yy += st;
            prepRow(mx + 16, yy, mw - 32, p.menuCursor == 1, "TRAINING DRILL ($60)  - RAISES A STAT + BOND", tsc); yy += st;
            prepRow(mx + 16, yy, mw - 32, p.menuCursor == 2, "FEED TREAT  - BOND UP   (TREATS: " + std::to_string(p.treats) + ")", tsc); yy += st;
            prepRow(mx + 16, yy, mw - 32, p.menuCursor == 3, std::string("ARMOR < ") + GameplayState::PkArmorName(d.battleArmor) + " >   UNLOCKED T" + std::to_string(d.armorUnlocked) + (d.armorUnlocked < 3 ? "   A: BUY NEXT ($" + std::to_string(GameplayState::PkArmorCost(d.armorUnlocked + 1)) + ")" : ""), tsc); yy += st;
            prepRow(mx + 16, yy, mw - 32, p.menuCursor == 4, std::string("SPECIAL ABILITY < ") + gp.PkAbilityName(d.speciesIdx, d.abilitySlot) + " >   A: UNLOCK NEXT", tsc); yy += st;
            prepRow(mx + 16, yy, mw - 32, p.menuCursor == 5, std::string("MOUNTED WEAPON < ") + GameplayState::PkWeaponName(d.weaponSlot) + " >   A: UNLOCK NEXT", tsc); yy += st;
            prepRow(mx + 16, yy, mw - 32, p.menuCursor == 6, (p.pkInBattle && gp.pk.active) ? ((gp.pk.phase == 5 || p.pkPrepReturn == 1) ? "BACK TO POST-BATTLE" : "BACK TO BATTLE") : (p.pkInBattle ? "LEAVE ARENA" : "START POKEMON-STYLE DINO BATTLE"), tsc); yy += st;
            prepRow(mx + 16, yy, mw - 32, p.menuCursor == 7, "BACK", tsc);
            DrawText(mx + 22, my + mh - 26, tsc * 0.60f, "UP/DN: PICK   LT/RT: CHANGE DINO / EQUIP   A: TRAIN / BUY   B: BACK", { 0.95f, 0.92f, 0.65f, 1 });
            return;
        }
        if (gp.pk.active)
        {
            // v4.5.0: Unobstructed 3D Arena Battle HUD — compact translucent corner HP cards + bottom move strip, ZERO center black box!
            float tsc = compact ? 1.25f : 1.55f;
            for (int s = 0; s < 2; ++s)
            {
                const PkBattleSide& side = gp.pk.sides[s];
                if (side.team.empty()) continue;
                const PkBattleDino& b = side.team[std::clamp(side.active, 0, static_cast<int>(side.team.size()) - 1)];
                float bw = std::min(vp.w * 0.36f, 380.0f);
                float bx = (s == 0) ? vp.x + 22.0f : vp.x + vp.w - bw - 22.0f;
                float by = vp.y + 18.0f;
                float cardH  = compact ? 124.0f : 148.0f;
                float nameY  = by + (compact ? 22.0f : 28.0f);
                float barY   = by + (compact ? 46.0f : 58.0f);
                float hpY    = barY + (compact ? 14.0f : 16.0f);
                float partyY = barY + (compact ? 32.0f : 38.0f);
                float typeY  = barY + (compact ? 50.0f : 58.0f);
                DrawRect(bx - 12.0f, by - 8.0f, bw + 24.0f, cardH, { 0.03f, 0.05f, 0.09f, 0.72f });
                DrawRect(bx - 12.0f, by - 8.0f, bw + 24.0f, 3.0f, (s == 0) ? XMFLOAT4{ 0.25f, 0.78f, 1.0f, 0.95f } : XMFLOAT4{ 1.0f, 0.42f, 0.36f, 0.95f });
                DrawText(bx, by, tsc * 0.76f, side.trainerName, { 0.82f, 0.90f, 1.0f, 1 });
                DrawText(bx, nameY, tsc, b.name + "  LV " + std::to_string(b.level), { 1.0f, 0.96f, 0.80f, 1 });
                float frac = std::clamp(b.hp / std::max(1.0f, b.maxHp), 0.0f, 1.0f);
                DrawRect(bx, barY, bw, 12, { 0.10f, 0.10f, 0.12f, 0.75f });
                DrawRect(bx, barY, bw * frac, 12, frac > 0.5f ? XMFLOAT4{ 0.25f, 0.90f, 0.35f, 1 } : (frac > 0.2f ? XMFLOAT4{ 0.95f, 0.80f, 0.20f, 1 } : XMFLOAT4{ 0.95f, 0.25f, 0.20f, 1 }));
                DrawTextFitted(bx, hpY, bw, tsc * 0.70f, "HP " + std::to_string(static_cast<int>(b.hp)) + "/" + std::to_string(static_cast<int>(b.maxHp)) + "   " + GameplayState::PkArmorName(b.armor), { 0.92f, 0.95f, 1.0f, 1 });
                int alive = 0; for (const auto& t : side.team) if (!t.fainted) ++alive;
                DrawText(bx, partyY, tsc * 0.66f, "PARTY " + std::to_string(alive) + "/" + std::to_string(side.team.size()), { 0.80f, 0.88f, 1.0f, 1 });
                {
                    // v4.4.0 dual types, status condition, and stat stages (kept strictly inside cardH bounds even at 540p!)
                    std::string types = GameplayState::PkOfficialTypeName(GameplayState::PkOfficialType1(b.speciesIdx));
                    int t2 = GameplayState::PkOfficialType2(b.speciesIdx);
                    if (t2 >= 0) types += std::string(" / ") + GameplayState::PkOfficialTypeName(t2);
                    std::string st = GameplayState::PkStatusName(b.status);
                    auto stageTxt = [](const char* n, int v) { return v == 0 ? std::string() : (std::string(" ") + n + (v > 0 ? "+" : "") + std::to_string(v)); };
                    std::string stages = stageTxt("ATK", b.stageAtk) + stageTxt("DEF", b.stageDef) + stageTxt("SPA", b.stageSpA) + stageTxt("SPD", b.stageSpD) + stageTxt("SPE", b.stageSpe);
                    DrawTextFitted(bx, typeY, bw, tsc * 0.66f, types + (st.empty() ? "" : ("   " + st)) + stages, st.empty() ? XMFLOAT4{ 0.95f, 0.90f, 0.60f, 1 } : XMFLOAT4{ 1.0f, 0.62f, 0.35f, 1 });
                }
            }
            if (gp.pk.bannerTimer > 0.0f && !gp.pk.banner.empty())
            {
                float bsc = tsc * 1.25f;
                float tw = MeasureTextWidth(gp.pk.banner, bsc);
                DrawText(vp.x + (vp.w - tw) * 0.5f, vp.y + vp.h * 0.22f, bsc, gp.pk.banner, { 1.0f, 0.86f, 0.30f, 1 });
            }
            if (gp.pk.logTimer > 0.0f && !gp.pk.logLine.empty())
            {
                float tw = MeasureTextWidth(gp.pk.logLine, tsc);
                DrawText(vp.x + (vp.w - tw) * 0.5f, vp.y + vp.h * 0.30f, tsc, gp.pk.logLine, { 1.0f, 1.0f, 1.0f, 1 });
            }
            for (const auto& dn : gp.pk.dmgNumbers)
            {
                bool west = dn.pos.x < GameplayState::ARENA_INST_X;
                float dx = vp.x + vp.w * (west ? 0.36f : 0.62f);
                float dy = vp.y + vp.h * 0.40f - (1.6f - dn.life) * 30.0f;
                DrawText(dx, dy, tsc * (dn.crit ? 1.6f : 1.35f), "-" + std::to_string(dn.amount), dn.crit ? XMFLOAT4{ 1.0f, 0.45f, 0.20f, 1 } : XMFLOAT4{ 1.0f, 0.95f, 0.55f, 1 });
                if (!dn.label.empty()) DrawText(dx - 20, dy + 34, tsc * 0.75f, dn.label, { 1.0f, 0.70f, 0.35f, 1 });
            }
        }
        if ((p.menu == MenuMode::PokemonBattle || p.menu == MenuMode::PokemonSwitch || p.menu == MenuMode::PokemonBetween) && p.pkInBattle)
        {
            const std::string pkPauseHint = "MENU: PAUSE / FORFEIT";
            const float hsc = compact ? 1.24f : 1.30f;
            DrawText(vp.x + 22.0f, vp.y + vp.h - 30.0f, hsc, pkPauseHint, { 0.92f, 0.94f, 0.98f, 0.85f });
        }
        if (p.menu == MenuMode::PokemonBattle && gp.pk.active && p.pkSide >= 0 && gp.pk.phase == 1)
        {
            const PkBattleSide& side = gp.pk.sides[p.pkSide];
            const PkBattleDino* a = side.team.empty() ? nullptr : &side.team[std::clamp(side.active, 0, static_cast<int>(side.team.size()) - 1)];
            float mw = std::min(vp.w * 0.62f, 720.0f);
            float mh = compact ? 120.0f : 170.0f;
            float mx = vp.x + vp.w - mw - 18.0f;
            float my = vp.y + vp.h - mh - 16.0f;
            DrawRect(mx, my, mw, mh, { 0.04f, 0.055f, 0.09f, 0.78f });
            DrawRect(mx, my, mw, 3, { 0.95f, 0.74f, 0.24f, 0.95f });
            float tsc = compact ? 1.25f : 1.55f;
            std::string labels[4] = { "PHYSICAL ATTACK", a ? std::string(gp.PkAbilityName(a->speciesIdx, a->ability)) : "SPECIAL", a ? std::string(GameplayState::PkWeaponName(a->weapon)) : "WEAPON", "GUARD / POWER UP" };
            std::string subs[4] = {
                a ? ("PHYSICAL  PP " + std::to_string(a->ppMove[0]) + "/" + std::to_string(a->ppMax[0])) : "BITE / CHARGE / TAIL",
                a ? ("SPECIAL  PP " + std::to_string(a->ppMove[1]) + "/" + std::to_string(a->ppMax[1])) : "",
                a ? ("SPECIAL  PP " + std::to_string(a->ppMove[2]) + "/" + std::to_string(a->ppMax[2])) : "",
                a ? ("STATUS  PP " + std::to_string(a->ppMove[3]) + "/" + std::to_string(a->ppMax[3]) + "  +DEF +ATK") : "HALVES NEXT HIT, +ATK" };
            float cw = (mw - 30) * 0.5f, ch = (mh - 44) * 0.5f;
            for (int i = 0; i < 4; ++i)
            {
                float cx = mx + 10 + (i % 2) * (cw + 10);
                float cy = my + 10 + (i / 2) * (ch + 6);
                bool sel = (side.cursor == i) && side.pendingCmd < 0;
                DrawRect(cx, cy, cw, ch, sel ? XMFLOAT4{ 0.22f, 0.44f, 0.72f, 0.92f } : XMFLOAT4{ 0.10f, 0.13f, 0.19f, 0.82f });
                DrawText(cx + 10, cy + 4, tsc * 0.85f, labels[i], sel ? XMFLOAT4{ 1, 0.95f, 0.65f, 1 } : XMFLOAT4{ 0.92f, 0.94f, 0.98f, 1 });
                if (!compact) DrawText(cx + 10, cy + ch * 0.55f, tsc * 0.55f, subs[i], { 0.72f, 0.82f, 0.92f, 1 });
            }
            std::string hint = side.pendingCmd >= 0 ? "WAITING FOR OPPONENT..." : (p.playerIndex != side.trainerPlayer ? "TEAMMATE IS COMMANDING" : "D-PAD: PICK   A: USE   X: SWITCH DINO   Y: GUARD");
            DrawText(mx + 12, my + mh - 24, tsc * 0.58f, hint, { 0.95f, 0.92f, 0.65f, 1 });
        }
        if (p.menu == MenuMode::PokemonSwitch && gp.pk.active && p.pkSide >= 0)
        {
            const PkBattleSide& side = gp.pk.sides[p.pkSide];
            float mw = std::min(vp.w * 0.50f, 560.0f);
            float mh = std::min(vp.h * 0.60f, 380.0f);
            float mx = vp.x + (vp.w - mw) * 0.5f, my = vp.y + (vp.h - mh) * 0.5f;
            DrawRect(mx, my, mw, mh, { 0.04f, 0.055f, 0.09f, 0.84f });
            float tsc = compact ? 1.25f : 1.55f;
            DrawText(mx + 18, my + 12, tsc, side.forcedSwitch ? "YOUR DINO FAINTED - SEND OUT THE NEXT!" : "SWITCH DINO", { 1.0f, 0.86f, 0.30f, 1 });
            float yy = my + 52;
            for (size_t i = 0; i < side.team.size(); ++i)
            {
                const PkBattleDino& b = side.team[i];
                std::string lbl = b.name + "  LV " + std::to_string(b.level) + "  HP " + std::to_string(static_cast<int>(b.hp)) + "/" + std::to_string(static_cast<int>(b.maxHp)) + (b.fainted ? "  (FAINTED)" : (static_cast<int>(i) == side.active ? "  (ACTIVE)" : ""));
                row(mx + 12, yy, mw - 24, side.switchCursor == static_cast<int>(i), lbl, tsc * 0.85f);
                yy += 15.0f * tsc;
            }
        }
        if (p.menu == MenuMode::PokemonBetween)
        {
            float mw = std::min(vp.w * 0.60f, 640.0f);
            float mh = std::min(vp.h * 0.50f, 300.0f);
            float mx = vp.x + (vp.w - mw) * 0.5f, my = vp.y + (vp.h - mh) * 0.5f;
            DrawRect(mx, my, mw, mh, { 0.04f, 0.055f, 0.09f, 0.84f });
            float tsc = compact ? 1.25f : 1.60f;
            DrawText(mx + 18, my + 14, tsc * 1.05f, "BETWEEN BATTLES", { 1.0f, 0.86f, 0.30f, 1 });
            float yy = my + 64;
            row(mx + 12, yy, mw - 24, p.menuCursor == 0, "DINO TRAINER PREP / LOADOUT", tsc); yy += 17 * tsc;
            row(mx + 12, yy, mw - 24, p.menuCursor == 1, gp.pk.pvp ? "REMATCH" : "NEXT RIVAL BATTLE", tsc); yy += 17 * tsc;
            row(mx + 12, yy, mw - 24, p.menuCursor == 2, "LEAVE ARENA", tsc);
        }
        return;
    }


    // v4.4.0: High-contrast 70-inch TV couch-readable Pause & Modal Menu overhaul!
    const bool isPauseFamily = (p.menu == MenuMode::Pause || p.menu == MenuMode::Settings || p.menu == MenuMode::Customize);
    const bool compactMenu   = (vp.h < 600.0f);
    // Full-viewport dark charcoal/navy backdrop scrim (0.86 alpha) so bright OKC streets never wash out menu text
    DrawRect(vp.x, vp.y, vp.w, vp.h, { 0.02f, 0.03f, 0.06f, 0.86f });

    float pw = isPauseFamily ? std::min(vp.w * 0.84f, 940.0f) : std::min(vp.w * 0.80f, 760.0f);
    float ph = isPauseFamily ? std::min(vp.h * 0.86f, 700.0f) : std::min(vp.h * 0.78f, 520.0f);
    float px = vp.x + (vp.w - pw) * 0.5f;
    float py = vp.y + (vp.h - ph) * 0.5f;
    float baseMenuSc = 2.45f; // v4.3.0: 70-inch TV
    float sc = compactMenu ? (isPauseFamily ? 2.05f : 1.85f) : (isPauseFamily ? 3.05f : std::max(baseMenuSc, 2.60f));

    DrawRect(px - 2, py - 2, pw + 4, ph + 4, { 0.85f, 0.90f, 1.0f, 0.28f });
    DrawRect(px, py, pw, ph, { 0.035f, 0.05f, 0.085f, 0.90f });
    DrawRect(px, py, pw, 5.0f, { 0.98f, 0.78f, 0.22f, 1.0f });

    auto drawRow = [&](int idx, float y, const std::string& label) {
        bool sel = (idx == p.menuCursor);
        float rowH = std::max(34.0f, 13.5f * sc);
        if (sel)
        {
            DrawRect(px + 18, y - 6, pw - 36, rowH, { 0.14f, 0.40f, 0.76f, 0.96f });
            DrawRect(px + 18, y - 6, 7.0f, rowH, { 1.00f, 0.82f, 0.20f, 1.0f });
        }
        else
        {
            DrawRect(px + 18, y - 6, pw - 36, rowH, { 0.07f, 0.10f, 0.16f, 0.55f });
        }
        std::string txt = (sel ? "> " : "  ") + label;
        float maxW = pw - 58.0f;
        // Crisp dark drop-shadow + high-contrast pure white / warm gold text
        DrawTextFitted(px + 30, y,     maxW, sc, txt, sel ? XMFLOAT4{ 1.0f, 0.96f, 0.62f, 1.0f } : XMFLOAT4{ 0.95f, 0.97f, 1.0f, 1.0f });
    };

    float y = py + 18.0f;
    float step = 14.0f * sc;

    if (p.menu == MenuMode::Inventory)
    {
        std::vector<std::string> invRows;
        invRows.push_back("COINS: " + std::to_string(p.coins) + "   WOOD: " + std::to_string(p.wood) + "   MINERALS: " + std::to_string(p.minerals));
        invRows.push_back("DINO TREATS: " + std::to_string(p.treats) + "   MEDKITS: " + std::to_string(p.medkits));
        invRows.push_back("TAMING ROPES: " + std::to_string(p.ropes) + "   TRANQ ARROWS: " + std::to_string(p.tranqAmmo));
        invRows.push_back("SADDLES: " + std::to_string(p.saddles) + "   HOUSE STAGE: " + std::to_string(p.houseLevel) + "/3");
        invRows.push_back("ARMOR TOKENS T1:" + std::to_string(p.armorTokens[0]) + " T2:" + std::to_string(p.armorTokens[1]) + " T3:" + std::to_string(p.armorTokens[2]));
        invRows.push_back("OWNED DINOSAURS: " + std::to_string(p.dinos.size()) + " (D-PAD DOWN: CARE)");
        for (size_t di = 0; di < p.dinos.size(); ++di)
        {
            const auto& d = p.dinos[di];
            const auto& sp = SafeSpecies(gp, d.speciesIdx);
            invRows.push_back("  #" + std::to_string(di + 1) + " " + sp.name + (d.isEgg ? " (EGG)" : (" HP:" + std::to_string((int)d.hp) + "/" + std::to_string((int)d.maxHp))));
        }
        invRows.push_back("[CLOSE INVENTORY] (OR PRESS B)");

        constexpr int kInvVisibleRows = 6;
        int totalRows = static_cast<int>(invRows.size());
        int scroll = std::clamp(p.menuScroll, 0, std::max(0, totalRows - kInvVisibleRows));
        int endRow = std::min(totalRows, scroll + kInvVisibleRows);

        std::string hdr = "INVENTORY & SADDLEBAGS [" + std::to_string(scroll + 1) + "-" + std::to_string(endRow) + "/" + std::to_string(totalRows) + "]";
        DrawText(px + 18, y, sc * 1.1f, hdr, { 0.98f, 0.82f, 0.35f, 1 });
        y += step * 1.35f;
        for (int ri = scroll; ri < endRow; ++ri)
        {
            drawRow(ri, y, invRows[ri]);
            y += step;
        }
        if (scroll > 0 || endRow < totalRows)
            DrawText(px + 20, y + 2.0f, sc * 0.75f, "UP/DOWN TO SCROLL   B: CLOSE", { 0.65f, 0.88f, 1.0f, 1 });
    }
    else if (p.menu == MenuMode::DinoCare && !p.dinos.empty())
    {
        const auto& d = p.dinos[std::clamp(p.activeDinoIdx, 0, (int)p.dinos.size() - 1)];
        const auto& sp = SafeSpecies(gp, d.speciesIdx);
        static const EvolutionStageDef kFallbackStage = [] { EvolutionStageDef e; e.name = "Dino"; return e; }();
        const auto& st = gp.stages.empty() ? kFallbackStage : gp.stages[std::clamp(d.stage, 0, (int)gp.stages.size() - 1)];
        DrawText(px + 18, y, sc * 1.1f, "DINO CARE [LB/RB SWITCH, A SELECT, B CLOSE]", { 0.55f, 0.98f, 0.62f, 1 });
        y += step * 1.25f;
        DrawText(px + 20, y, sc, sp.name + " (" + (d.knockedOut ? "KO" : (d.isEgg ? "EGG" : st.name)) + ") HP:" + std::to_string((int)d.hp) + "/" + std::to_string((int)d.maxHp), d.knockedOut ? XMFLOAT4{ 1.0f, 0.35f, 0.30f, 1 } : XMFLOAT4{ 1, 1, 1, 1 });
        y += step;
        DrawText(px + 20, y, sc, "HUNGER:" + std::to_string((int)d.hunger) + "%  REST:" + std::to_string((int)d.rest) + "%  XP:" + std::to_string(d.xp), { 0.85f, 0.95f, 1, 1 });
        y += step;
        DrawText(px + 20, y, sc, "ARMOR: " + (sp.armorTiers.empty() ? std::string("None") : sp.armorTiers[std::clamp(d.armorTier, 0, (int)sp.armorTiers.size() - 1)]), { 0.98f, 0.85f, 0.5f, 1 });
        y += step * 1.2f;
        drawRow(0, y, d.isEgg ? "HATCH EGG NOW" : ("FEED TREAT (" + std::to_string(p.treats) + ")")); y += step;
        drawRow(1, y, "REST (+100% REST & +25% HP)"); y += step;
        drawRow(2, y, d.knockedOut ? ("REVIVE KNOCKED-OUT DINO (" + std::to_string(gp.GetDinoReviveCost(d)) + " COINS)") : ("HEAL MEDKIT (" + std::to_string(p.medkits) + ")")); y += step;
        drawRow(3, y, "PET (+" + std::to_string(gp.ScaleDinoGrowthXp(25)) + " XP)"); y += step;
        float uStep = step * 0.78f;
        auto attrRow = [&](const char* lbl, int lv) -> std::string {
            if (lv >= 5) return std::string(lbl) + " LV 5/5 [MAX]";
            return std::string(lbl) + " LV " + std::to_string(lv) + "/5 (" + std::to_string(gp.GetDinoAttrUpgradeCost(lv)) + "C)";
        };
        drawRow(4,  y, attrRow("UPGRADE SPEED",   d.speedLv));   y += uStep;
        drawRow(5,  y, attrRow("UPGRADE HEALTH",  d.hpLv));      y += uStep;
        drawRow(6,  y, attrRow("UPGRADE ATTACK",  d.attackLv));  y += uStep;
        drawRow(7,  y, attrRow("UPGRADE STAMINA", d.staminaLv)); y += uStep;
        drawRow(8,  y, d.armorTier >= 5 ? "ARMOR: APEX GOLD [MAX]" : (std::string("UPGRADE ARMOR -> ") + GameplayState::GetArmorTierName(d.armorTier + 1) + " (" + std::to_string(gp.GetDinoArmorUpgradeCost(d.armorTier)) + "C)")); y += uStep;
        drawRow(9,  y, d.following ? "FOLLOWING (SET TO STAY)" : "STAYING (SUMMON & FOLLOW)"); y += uStep;
        drawRow(10, y, gp.lastActivePlayers >= 2 ? "TRADE DINOS / ITEMS (SPLIT-SCREEN)" : "TRADE DINOS / ITEMS (2P+ REQUIRED)"); y += uStep;
        drawRow(11, y, "[CLOSE] (OR PRESS B)");
    }
    else if (p.menu == MenuMode::Shop && p.activeShopIdx < static_cast<int>(gp.shops.size()))
    {
        const auto& shop = gp.shops[p.activeShopIdx];
        DrawText(px + 18, y, sc * 1.15f, shop.name + "  COINS: " + std::to_string(p.coins), { 0.35f, 0.92f, 1, 1 });
        y += step * 1.4f;
        for (size_t i = 0; i < shop.items.size(); ++i)
        {
            std::string priceStr = (shop.items[i].price > 0) ? (" - " + std::to_string(shop.items[i].price) + "C") : "";
            drawRow((int)i, y, shop.items[i].name + priceStr);
            y += step * 0.86f;
        }
        drawRow(static_cast<int>(shop.items.size()), y + 2.0f, "[EXIT SHOP] (OR PRESS B)");
    }
    else if (p.menu == MenuMode::RaceSetup)
    {
        DrawText(px + 18, y, sc * 1.15f, "OKC STREET DINOSAUR RACE [A: START, B: CLOSE]", { 0.25f, 0.96f, 1.0f, 1 });
        y += step * 1.5f;
        drawRow(0, y, "RACE VS AI DINOSAURS  (1ST: +250C / +120 XP)"); y += step * 1.1f;
        drawRow(1, y, "SPLIT-SCREEN PVP RACE"); y += step * 1.1f;
        drawRow(2, y, "MIXED RACE (PLAYERS + AI RACERS)"); y += step * 1.1f;
        drawRow(3, y, "[CANCEL]");
    }
    else if (p.menu == MenuMode::BankAtm)
    {
        DrawText(px + 18, y, sc * 1.15f, "FIRST OKC BANK ATM  [A: SELECT  B: CLOSE]", { 0.34f, 0.96f, 0.62f, 1 });
        y += step * 1.35f;
        DrawText(px + 18, y, sc * 1.05f, "WALLET: " + std::to_string(p.coins) + "C   |   BANK ACCOUNT: " + std::to_string(p.bankBalance) + "C", { 1.0f, 0.90f, 0.42f, 1 });
        y += step * 1.35f;
        drawRow(0, y, "DEPOSIT 50C INTO BANK"); y += step;
        drawRow(1, y, "DEPOSIT ALL WALLET CASH (" + std::to_string(p.coins) + "C)"); y += step;
        drawRow(2, y, "WITHDRAW 50C FROM BANK"); y += step;
        drawRow(3, y, "WITHDRAW ALL BANK FUNDS (" + std::to_string(p.bankBalance) + "C)"); y += step;
        drawRow(4, y, "[CLOSE ATM]");
    }
    else if (p.menu == MenuMode::HouseStorage && p.activeHouseIdx >= 0 && p.activeHouseIdx < static_cast<int>(gp.houses.size()))
    {
        const auto& h = gp.houses[p.activeHouseIdx];
        DrawText(px + 18, y, sc * 1.1f, h.name + " STORAGE [L:WITHDRAW  R:DEPOSIT]", { 1.0f, 0.88f, 0.32f, 1 });
        y += step * 1.35f;
        drawRow(0, y, "COINS:    YOU " + std::to_string(p.coins)    + "  |  HOUSE " + std::to_string(h.storedCoins));    y += step;
        drawRow(1, y, "MEDKITS:  YOU " + std::to_string(p.medkits)  + "  |  HOUSE " + std::to_string(h.storedMedkits));  y += step;
        drawRow(2, y, "TREATS:   YOU " + std::to_string(p.treats)   + "  |  HOUSE " + std::to_string(h.storedTreats));   y += step;
        drawRow(3, y, "WOOD:     YOU " + std::to_string(p.wood)     + "  |  HOUSE " + std::to_string(h.storedWood));     y += step;
        drawRow(4, y, "ORE:      YOU " + std::to_string(p.minerals) + "  |  HOUSE " + std::to_string(h.storedMinerals)); y += step;
        drawRow(5, y, "REST AT HOME (FULL HP & STAMINA FOR YOU + DINO)"); y += step;
        drawRow(6, y, "[CLOSE]");
    }
    else if (p.menu == MenuMode::Trade && gp.trade.active)
    {
        int side = gp.GetTradeSide(p.playerIndex);
        if (side >= 0)
        {
            const auto& myO  = gp.trade.offers[side];
            const auto& othO = gp.trade.offers[1 - side];
            int othIdx = (side == 0) ? gp.trade.pB : gp.trade.pA;
            DrawText(px + 18, y, sc * 1.05f, "TRADE WITH P" + std::to_string(othIdx + 1) + " [A:TOGGLE DINO/READY  L/R:AMOUNT]", { 0.35f, 0.96f, 0.65f, 1 });
            y += step * 1.15f;
            int nDinos = static_cast<int>(p.dinos.size());
            float ts = step * 0.78f;
            for (int di = 0; di < nDinos; ++di)
            {
                bool selD = (di < static_cast<int>(myO.dinoMask.size()) && myO.dinoMask[di]);
                drawRow(di, y, std::string(selD ? "[X] " : "[ ] ") + SafeSpecies(gp, p.dinos[di].speciesIdx).name);
                y += ts;
            }
            drawRow(nDinos + 0, y, "OFFER COINS:   " + std::to_string(myO.coins)    + " / " + std::to_string(p.coins)    + "   (THEM: " + std::to_string(othO.coins) + ")"); y += ts;
            drawRow(nDinos + 1, y, "OFFER MEDKITS: " + std::to_string(myO.medkits)  + " / " + std::to_string(p.medkits)  + "   (THEM: " + std::to_string(othO.medkits) + ")"); y += ts;
            drawRow(nDinos + 2, y, "OFFER TREATS:  " + std::to_string(myO.treats)   + " / " + std::to_string(p.treats)   + "   (THEM: " + std::to_string(othO.treats) + ")"); y += ts;
            drawRow(nDinos + 3, y, "OFFER WOOD:    " + std::to_string(myO.wood)     + " / " + std::to_string(p.wood)     + "   (THEM: " + std::to_string(othO.wood) + ")"); y += ts;
            drawRow(nDinos + 4, y, "OFFER ORE:     " + std::to_string(myO.minerals) + " / " + std::to_string(p.minerals) + "   (THEM: " + std::to_string(othO.minerals) + ")"); y += ts;
            drawRow(nDinos + 5, y, std::string(myO.ready ? "[READY!] " : "[ACCEPT / READY] ") + (othO.ready ? "(PARTNER READY!)" : "(WAITING...)")); y += ts;
            drawRow(nDinos + 6, y, "[CANCEL TRADE]");
        }
    }
    else if (p.menu == MenuMode::QuestBoard)
    {
        DrawText(px + 18, y, sc * 1.15f, "CAREER & CITY QUESTS [B CLOSE]", { 0.98f, 0.82f, 0.35f, 1 });
        y += step * 1.25f;
        if (gp.careerChapter >= 0 && gp.careerChapter < static_cast<int>(gp.careerChapters.size()))
        {
            const auto& ch = gp.careerChapters[gp.careerChapter];
            DrawText(px + 18, y, sc * 0.92f, "CAREER (GOLD MARKER): " + ch.title, { 1.0f, 0.86f, 0.25f, 1 });
            y += step * 0.92f;
            DrawText(px + 18, y, sc * 0.82f, "  " + ch.objective, { 0.92f, 0.94f, 0.82f, 1 });
            y += step * 1.05f;
        }
        else
        {
            DrawText(px + 18, y, sc * 0.92f, "CAREER COMPLETE! FREE ROAM CHAMPION", { 0.5f, 1.0f, 0.6f, 1 });
            y += step * 1.05f;
        }
        for (size_t i = 0; i < gp.quests.size() && i < gp.questProgress.size(); ++i)
        {
            std::string status = gp.questProgress[i].completed ? "[DONE] " : ("[" + std::to_string(gp.questProgress[i].count) + "/" + std::to_string(gp.quests[i].targetCount) + "] ");
            DrawText(px + 18, y, sc * 0.9f, status + gp.quests[i].title, gp.questProgress[i].completed ? XMFLOAT4{ 0.45f, 1, 0.55f, 1 } : XMFLOAT4{ 1, 1, 1, 1 });
            y += step * 0.90f;
        }
        drawRow(0, y + 2.0f, "[CLOSE QUESTS] (OR PRESS B)");
    }
    else if (p.menu == MenuMode::ArenaSetup)
    {
        const char* modeNames[3] = { "VS NPC DINOSAUR", "LOCAL PVP", "MIXED PLAYERS + NPCS" };
        const char* diffNames[4] = { "ROOKIE", "PRO", "VETERAN", "APEX CHAMPION" };
        DrawText(px + 18, y, sc * 1.12f, "BATTLE ARENA - PICK MODE & FIGHT!", { 1.0f, 0.35f, 0.68f, 1 });
        y += step * 1.22f;
        drawRow(0, y, std::string("MODE: < ") + modeNames[p.arenaBattleType % 3] + " >"); y += step * 0.86f;
        drawRow(1, y, "OPPONENT: < " + SafeSpecies(gp, p.arenaNpcSpeciesIdx).name + " >"); y += step * 0.86f;
        drawRow(2, y, "NPC FIGHTERS: < " + std::to_string(p.arenaNpcCount) + " >"); y += step * 0.86f;
        drawRow(3, y, std::string("DIFFICULTY: < ") + diffNames[std::clamp(p.arenaDifficulty, 0, 3)] + " >"); y += step * 0.86f;
        drawRow(4, y, ">>> START FIGHT! <<<"); y += step * 0.86f;
        drawRow(5, y, "CLOSE"); y += step * 0.95f;
        DrawText(px + 18, y, sc * 0.70f, "UP/DN: PICK | LT/RT: CHANGE | A: FIGHT! | B: CLOSE", { 0.95f, 0.92f, 0.65f, 1 });
    }
    else if (p.menu == MenuMode::CarModGarage && p.drivingVehicleIdx >= 0 && p.drivingVehicleIdx < static_cast<int>(gp.vehicles.size()))
    {
        const auto& v = gp.vehicles[p.drivingVehicleIdx];
        DrawText(px + 18, y, sc * 1.10f, "OKC CUSTOMS GARAGE  [COINS: $" + std::to_string(p.coins) + "]", { 0.98f, 0.82f, 0.28f, 1 });
        y += step * 1.18f;
        drawRow(0, y, v.engineTier < 3 ? ("ENGINE UPGRADE T" + std::to_string(v.engineTier + 1) + "  ($" + std::to_string((v.engineTier + 1) * 400) + ")  [+SPEED/TORQUE]") : "ENGINE UPGRADE  [MAXED T3]"); y += step * 0.88f;
        drawRow(1, y, v.turboTier  < 3 ? ("TURBO / NITROUS T" + std::to_string(v.turboTier + 1)  + "  ($" + std::to_string((v.turboTier + 1) * 350)  + ")  [+ACCEL]")        : "TURBO / NITROUS [MAXED T3]"); y += step * 0.88f;
        drawRow(2, y, v.armorTier  < 3 ? ("ARMOR PLATING T"  + std::to_string(v.armorTier + 1)  + "  ($" + std::to_string((v.armorTier + 1) * 400)  + ")  [+40 MAX HP]")    : "ARMOR PLATING   [MAXED T3]"); y += step * 0.88f;
        drawRow(3, y, v.tireTier   < 3 ? ("SPORT TIRES T"    + std::to_string(v.tireTier + 1)   + "  ($" + std::to_string((v.tireTier + 1) * 300)   + ")  [+GRIP/DRIFT]")   : "SPORT TIRES     [MAXED T3]"); y += step * 0.88f;
        drawRow(4, y, "CUSTOM METALLIC PAINT JOB  ($150)"); y += step * 0.88f;
        drawRow(5, y, "FULL BODY & ENGINE REPAIR  ($120)  [HP:" + std::to_string((int)v.hp) + "/" + std::to_string((int)v.maxHp) + "]"); y += step * 0.88f;
        drawRow(6, y, "EXIT GARAGE  (OR PRESS B)");
    }
    else if (p.menu == MenuMode::Pause)
    {
        float pStep = compactMenu ? 36.0f : 54.0f;
        float pyCur = py + (compactMenu ? 18.0f : 26.0f);
        DrawTextFitted(px + 26, pyCur + 2, pw - 52, sc * 1.25f, "PAUSE MENU  -  OKC 1:1 (v4.5.1)", { 0.0f, 0.0f, 0.0f, 0.92f });
        DrawTextFitted(px + 24, pyCur,     pw - 52, sc * 1.25f, "PAUSE MENU  -  OKC 1:1 (v4.5.1)", { 1.00f, 0.88f, 0.36f, 1.0f });
        pyCur += pStep * 1.18f;
        int rowOff = 0;
        drawRow(0, pyCur, "RESUME GAME"); pyCur += pStep;
        if (p.inInstancedArena) { drawRow(1, pyCur, p.pkInBattle ? "FORFEIT / LEAVE POKEMON BATTLE (RETURN TO OKC)" : "LEAVE BATTLE ARENA (RETURN TO OKC)"); pyCur += pStep; rowOff = 1; }
        else if (p.inInteriorSlot >= 0) { drawRow(1, pyCur, "LEAVE BUILDING (RETURN TO OKC)"); pyCur += pStep; rowOff = 1; }
        drawRow(1 + rowOff, pyCur, "OKC MAP & TELEPORT (WAYPOINT)"); pyCur += pStep;
        drawRow(2 + rowOff, pyCur, "SAVE GAME NOW"); pyCur += pStep;
        drawRow(3 + rowOff, pyCur, "CHECK WI-FI CONTENT UPDATES"); pyCur += pStep;
        drawRow(4 + rowOff, pyCur, "DAY/NIGHT SPEED: " + std::to_string((int)daySpeed) + "X"); pyCur += pStep;
        drawRow(5 + rowOff, pyCur, "SETTINGS (CAMERA & SOUND)"); pyCur += pStep;
        drawRow(6 + rowOff, pyCur, "CUSTOMIZE CHARACTER (P" + std::to_string(p.playerIndex + 1) + ")"); pyCur += pStep;
        drawRow(7 + rowOff, pyCur, "EXIT GAME (SAVE & QUIT)"); pyCur += pStep * 1.08f;
        DrawRect(px + 18, pyCur - 8, pw - 36, 2.0f, { 0.40f, 0.52f, 0.72f, 0.45f });
        DrawTextFitted(px + 24, pyCur, pw - 48, sc * 0.76f, "A:SELECT  B:RESUME  |  JUMP:A  DODGE:B  USE:X  RIDE:Y  AIM:LT  ATK:RT", { 0.90f, 0.94f, 1.0f, 1.0f });
        pyCur += pStep * 0.62f;
        DrawTextFitted(px + 24, pyCur, pw - 48, sc * 0.76f, "DPAD-UP:INVENTORY  DPAD-DN:DINO CARE  |  " + updaterStatus, { 0.72f, 0.94f, 1.0f, 1.0f });
    }
    else if (p.menu == MenuMode::Settings)
    {
        float pStep = compactMenu ? 42.0f : 62.0f;
        float pyCur = py + (compactMenu ? 22.0f : 32.0f);
        DrawTextFitted(px + 24, pyCur, pw - 48, sc * 1.22f, "SETTINGS  [A: TOGGLE  |  B: BACK]", { 0.62f, 0.94f, 1.0f, 1.0f });
        pyCur += pStep * 1.35f;
        int sensPct = static_cast<int>(std::lround(gp.userCameraSensMul * 100.0f));
        int volPct  = static_cast<int>(std::lround(gp.userSoundVolume * 100.0f));
        drawRow(0, pyCur, "CAMERA SENSITIVITY: " + std::to_string(sensPct) + "%"); pyCur += pStep;
        drawRow(1, pyCur, "SOUND VOLUME: " + std::to_string(volPct) + "%"); pyCur += pStep;
        drawRow(2, pyCur, std::string("COMBAT EFFECTS: ") + (gp.userGoreEffects ? "ON" : "OFF")); pyCur += pStep;
        drawRow(3, pyCur, gp.newGameConfirmArmed ? "NEW GAME (RESET SAVE): PRESS A AGAIN TO CONFIRM" : "NEW GAME (RESET SAVE)"); pyCur += pStep;
        drawRow(4, pyCur, "BACK TO PAUSE MENU");
    }
    else if (p.menu == MenuMode::Customize)
    {
        static const char* kSkinNames[6]   = { "LIGHT", "FAIR", "TAN", "OLIVE", "BROWN", "DEEP" };
        static const char* kHairNames[7]   = { "BROWN", "BLACK", "BLONDE", "RED", "PINK", "BLUE", "SILVER" };
        static const char* kJacketNames[10]= { "RED", "BLUE", "GREEN", "BLACK", "WHITE", "GOLD", "PURPLE", "ORANGE", "TEAL", "CRIMSON" };
        static const char* kPantsNames[8]  = { "DENIM", "BLACK", "KHAKI", "GRAY", "OLIVE", "RED", "NAVY", "TAN" };
        static const char* kHatNames[4]    = { "NONE", "BASEBALL CAP", "BEANIE", "COWBOY HAT" };

        float pStep = compactMenu ? 40.0f : 58.0f;
        float pyCur = py + (compactMenu ? 22.0f : 30.0f);
        DrawTextFitted(px + 24, pyCur, pw - 48, sc * 1.18f, "CUSTOMIZE P" + std::to_string(p.playerIndex + 1) + " CHARACTER  [LT/RT OR A  |  B: BACK]", { 1.00f, 0.84f, 0.36f, 1.0f });
        pyCur += pStep * 1.30f;
        drawRow(0, pyCur, std::string("SKIN TONE:    < ") + kSkinNames[std::clamp(p.skinIdx, 0, 5)] + " >"); pyCur += pStep;
        drawRow(1, pyCur, std::string("HAIR COLOR:   < ") + kHairNames[std::clamp(p.hairIdx, 0, 6)] + " >"); pyCur += pStep;
        drawRow(2, pyCur, std::string("JACKET COLOR: < ") + kJacketNames[std::clamp(p.jacketIdx, 0, 9)] + " >"); pyCur += pStep;
        drawRow(3, pyCur, std::string("PANTS COLOR:  < ") + kPantsNames[std::clamp(p.pantsIdx, 0, 7)] + " >"); pyCur += pStep;
        drawRow(4, pyCur, std::string("HAT STYLE:    < ") + kHatNames[std::clamp(p.hatStyle, 0, 3)] + " >"); pyCur += pStep * 1.12f;
        drawRow(5, pyCur, "[BACK TO PAUSE & SAVE]  (OR PRESS B)");
    }
}

void HudRenderer::DrawPlayerViewportHud(
    const ViewportRect& vp,
    const GameplayState& gp,
    const PlayerState& p,
    const PlayerInputState& in,
    const XMMATRIX& viewProj,
    const std::string& updaterStatus,
    float daySpeed,
    int activePlayers)
{
    m_curRangeStart = static_cast<UINT>(m_verts.size());
    float sc = (vp.h < 600.0f) ? 1.65f : 2.30f; // v4.3.0: 70-inch TV couch-readable HUD scaling
    float pad = 14.0f;

    if (p.inCutscene)
    {
        DrawCutsceneOverlay(vp, p);
        UINT curEnd = static_cast<UINT>(m_verts.size());
        if (curEnd > m_curRangeStart)
        {
            D3D11_RECT scRect = { (LONG)std::floor(vp.x), (LONG)std::floor(vp.y), (LONG)std::ceil(vp.x + vp.w), (LONG)std::ceil(vp.y + vp.h) };
            m_ranges.push_back({ m_curRangeStart, curEnd - m_curRangeStart, scRect, true, false });
        }
        return;
    }

    // v3.4.0: Iconic GTA 'WASTED' Death Sequence — hides regular HUD cleanly while Pass 4d desaturates the 3D scene to grayscale,
    // rendering bold centered crimson-red WASTED text unaffected by grayscale!
    if (p.respawnTimer > 0.0f)
    {
        float fadeIn = std::clamp((2.5f - p.respawnTimer) / 0.45f, 0.0f, 1.0f);
        float bandH = std::clamp(vp.h * 0.22f, 76.0f, 150.0f);
        float bandY = vp.y + (vp.h - bandH) * 0.5f;
        DrawRect(vp.x, bandY, vp.w, bandH, { 0.02f, 0.02f, 0.03f, 0.72f * fadeIn });
        DrawRect(vp.x, bandY, vp.w, 2.5f, { 0.86f, 0.10f, 0.10f, 0.85f * fadeIn });
        DrawRect(vp.x, bandY + bandH - 2.5f, vp.w, 2.5f, { 0.86f, 0.10f, 0.10f, 0.85f * fadeIn });

        bool isBusted = (p.respawnBanner.find("BUSTED") != std::string::npos);
        std::string mainWord = isBusted ? "BUSTED" : "WASTED";
        float bigSc = sc * ((vp.h < 600.0f) ? 2.45f : 3.40f);
        float wEst = static_cast<float>(mainWord.size()) * 6.5f * bigSc;
        float wx = vp.x + (vp.w - wEst) * 0.5f;
        float wy = bandY + bandH * 0.22f;
        XMFLOAT4 mainCol = isBusted ? XMFLOAT4{ 0.26f, 0.60f, 1.00f, fadeIn } : XMFLOAT4{ 0.94f, 0.14f, 0.14f, fadeIn };
        DrawText(wx + 3.0f, wy + 3.0f, bigSc, mainWord, { 0.0f, 0.0f, 0.0f, 0.85f * fadeIn });
        DrawText(wx, wy, bigSc, mainWord, mainCol);

        std::string subTxt = p.respawnBanner.empty() ? "RESPAWNING AT OKC HOSPITAL..." : p.respawnBanner;
        float maxW = vp.w - 40.0f;
        float sSc = sc * 0.82f;
        float sEst = static_cast<float>(subTxt.size()) * 6.5f * sSc;
        if (sEst > maxW && sEst > 1.0f) sSc *= (maxW / sEst);
        float sx = vp.x + (vp.w - static_cast<float>(subTxt.size()) * 6.5f * sSc) * 0.5f;
        DrawText(sx, bandY + bandH - 28.0f, sSc, subTxt, { 0.92f, 0.92f, 0.94f, 0.92f * fadeIn });

        UINT curEnd = static_cast<UINT>(m_verts.size());
        if (curEnd > m_curRangeStart)
        {
            D3D11_RECT scRect = { (LONG)std::floor(vp.x), (LONG)std::floor(vp.y), (LONG)std::ceil(vp.x + vp.w), (LONG)std::ceil(vp.y + vp.h) };
            m_ranges.push_back({ m_curRangeStart, curEnd - m_curRangeStart, scRect, true, false });
        }
        return;
    }

    // v3.3.0: Sleek, compact, translucent dark-glass HUD pill (zero chunky blue box or button-hint clutter!)
    bool mounted = (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()));
    bool splitMode = (activePlayers > 1 || vp.h < 600.0f);
    float panelW = splitMode ? 248.0f : 292.0f;
    float panelH = mounted ? (splitMode ? 112.0f : 126.0f) : (splitMode ? 88.0f : 102.0f);
    static const XMFLOAT4 kPAccent[4] = {
        { 0.20f, 0.92f, 0.46f, 0.95f }, { 0.26f, 0.78f, 1.00f, 0.95f },
        { 1.00f, 0.78f, 0.20f, 0.95f }, { 0.96f, 0.40f, 0.76f, 0.95f }
    };
    XMFLOAT4 accent = kPAccent[std::clamp(p.playerIndex, 0, 3)];
    // v4.1.0: Boxless GTA V-style HUD — no rectangular panel box around on-screen HUD text (boxes reserved for Pause/Modal menus!)
    (void)accent;

    // v4.1.0: Crystal-clear player state (ON FOOT vs RIDING <DINO> vs DRIVING) + cash & level
    std::string modeTag = "ON FOOT";
    if (p.drivingVehicleIdx >= 0) modeTag = "DRIVING";
    else if (mounted) modeTag = "RIDING " + SafeSpecies(gp, p.dinos[p.ridingDinoIdx].speciesIdx).name;
    std::string hdrPrefix = "P" + std::to_string(p.playerIndex + 1) + " - " + modeTag;
    std::string cashStr   = "$" + FormatIntWithCommas(p.coins);
    float hdrSc = EffectiveTextScale(sc * (splitMode ? 0.66f : 0.76f));
    float hdrMaxW = panelW - 18.0f;
    float cashW = MeasureTextWidth(cashStr, hdrSc);
    float prefixMaxW = std::max(40.0f, hdrMaxW - cashW - 10.0f);
    DrawTextFitted(vp.x + pad + 10, vp.y + pad + 5, prefixMaxW, hdrSc, hdrPrefix, { 0.98f, 0.92f, 0.52f, 0.98f });
    DrawText(vp.x + pad + 10 + hdrMaxW - cashW, vp.y + pad + 5, hdrSc, cashStr, { 0.52f, 0.98f, 0.64f, 0.98f });

    float barW = panelW - 52.0f;
    float hpFrac = std::clamp(p.hp / std::max(p.maxHp, 1.0f), 0.0f, 1.0f);
    DrawText(vp.x + pad + 10, vp.y + pad + 24, sc * 0.58f, "HP", { 0.82f, 0.96f, 0.84f, 0.95f });
    DrawRect(vp.x + pad + 36, vp.y + pad + 24, barW, 8, { 0.18f, 0.06f, 0.06f, 0.65f });
    DrawRect(vp.x + pad + 36, vp.y + pad + 24, barW * hpFrac, 8, { 0.24f, 0.90f, 0.38f, 0.96f });

    float stFrac = std::clamp(p.stamina / 100.0f, 0.0f, 1.0f);
    DrawText(vp.x + pad + 10, vp.y + pad + 36, sc * 0.58f, "ST", { 0.74f, 0.92f, 1.0f, 0.95f });
    DrawRect(vp.x + pad + 36, vp.y + pad + 36, barW, 6, { 0.06f, 0.12f, 0.20f, 0.65f });
    DrawRect(vp.x + pad + 36, vp.y + pad + 36, barW * stFrac, 6, { 0.30f, 0.78f, 1.0f, 0.96f });

    float nextY = vp.y + pad + 48.0f;
    if (mounted)
    {
        const auto& rd = p.dinos[p.ridingDinoIdx];
        float dHp = std::clamp(rd.hp / std::max(rd.maxHp, 1.0f), 0.0f, 1.0f);
        float dSt = std::clamp(rd.stamina / std::max(rd.maxStamina, 1.0f), 0.0f, 1.0f);
        DrawText(vp.x + pad + 10, nextY, sc * 0.56f, "DINO", { 1.0f, 0.80f, 0.36f, 0.95f });
        DrawRect(vp.x + pad + 48, nextY, barW - 12.0f, 7, { 0.22f, 0.12f, 0.05f, 0.65f });
        DrawRect(vp.x + pad + 48, nextY, (barW - 12.0f) * dHp, 7, { 0.96f, 0.58f, 0.18f, 0.96f });
        DrawRect(vp.x + pad + 48, nextY + 10, barW - 12.0f, 5, { 0.14f, 0.16f, 0.07f, 0.65f });
        DrawRect(vp.x + pad + 48, nextY + 10, (barW - 12.0f) * dSt, 5, { 0.96f, 0.88f, 0.28f, 0.96f });
        nextY += 22.0f;
    }

    DrawText(vp.x + pad + 10, nextY, sc * 0.68f,
        GameplayState::GetToolName(p.equippedTool),
        { 0.94f, 0.97f, 1.0f, 0.96f });
    if (!p.dinos.empty() && !mounted)
    {
        const auto& d = p.dinos[std::clamp(p.activeDinoIdx, 0, (int)p.dinos.size() - 1)];
        static const char* kCmdShort[4] = { "PROT", "STAY", "FLEE", "ATK" };
        // v4.2.0 polish: stance tag is right-aligned so long species names (PACHYCEPHALOSAURUS) never ellipsize it.
        std::string compName = "COMPANION: " + SafeSpecies(gp, d.speciesIdx).name;
        std::string compTag = std::string("[") + kCmdShort[std::clamp(d.command, 0, 3)] + "]";
        float cSc = EffectiveTextScale(sc * 0.58f);
        float compAvail = panelW - 18.0f;
        float tagW = MeasureTextWidth(compTag, cSc);
        // (legacy form kept for reference: DrawTextFitted(vp.x + pad + 10, nextY + 16, panelW - 18.0f, cSc, compTxt, col) - name now yields room for the right-aligned tag)
        DrawTextFitted(vp.x + pad + 10, nextY + 16, std::max(24.0f, panelW - 18.0f - tagW - 6.0f), cSc, compName, { 0.60f, 0.96f, 0.68f, 0.95f });
        DrawText(vp.x + pad + 10 + compAvail - tagW, nextY + 16, cSc, compTag, { 0.60f, 0.96f, 0.68f, 0.95f });
    }

    // v2.4: Bareback Bucking / Rodeo Taming Balance Bar & Progress HUD!
    if (p.tamingWildIdx >= 0 && p.tamingWildIdx < static_cast<int>(gp.wildDinos.size()))
    {
        float bw = std::min(vp.w * 0.56f, 380.0f);
        float bx = vp.x + (vp.w - bw) * 0.5f;
        float by = vp.y + vp.h * 0.68f;
        // v4.3.0: Boxless GTA V tame bar (no dark container box)
        std::string cue = (p.tameBuckDir > 0.0f) ? "<< LEAN LEFT (LS)  [LT/A: GRIP]" : "[LT/A: GRIP]  LEAN RIGHT (LS) >>";
        DrawText(bx, by - 24, 1.45f, cue, { 1.0f, 0.90f, 0.32f, 1 });
        // Balance Track + Green Center Safe Zone ([-0.65, +0.65]) + Moving Needle
        DrawRect(bx, by, bw, 18, { 0.55f, 0.12f, 0.12f, 0.95f });
        DrawRect(bx + bw * 0.175f, by, bw * 0.65f, 18, { 0.14f, 0.68f, 0.28f, 0.95f });
        float nx = bx + std::clamp(0.5f + p.tameBalance * 0.5f, 0.02f, 0.98f) * bw;
        DrawRect(nx - 4, by - 4, 8, 26, { 1.0f, 1.0f, 1.0f, 1.0f });
        // Tame Progress % Bar
        int pct = static_cast<int>(std::clamp(p.tameProgress, 0.0f, 1.0f) * 100.0f);
        DrawText(bx, by + 26, 1.35f, "BAREBACK TAME PROGRESS: " + std::to_string(pct) + "%", { 0.65f, 0.95f, 1.0f, 1 });
        DrawRect(bx, by + 44, bw, 10, { 0.12f, 0.16f, 0.22f, 0.95f });
        DrawRect(bx, by + 44, bw * std::clamp(p.tameProgress, 0.0f, 1.0f), 10, { 0.20f, 0.92f, 0.52f, 1.0f });
    }

    // v2.4: Live OKC Street Dinosaur Race HUD!
    if (gp.race.active && gp.race.playerInRace[std::clamp(p.playerIndex, 0, MAX_LOCAL_PLAYERS - 1)])
    {
        float rx = vp.x + 18.0f, ry = vp.y + 88.0f;
        int rank = gp.GetPlayerRaceRank(p.playerIndex);
        int totalR = static_cast<int>(gp.race.aiRacers.size());
        for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi) if (gp.race.playerInRace[oi]) ++totalR;
        int cp = gp.race.playerCheckpoint[p.playerIndex];
        int totalCp = std::max(1, static_cast<int>(gp.race.checkpoints.size()) - 1);
        // v4.3.0: Boxless GTA V race HUD
        DrawText(rx, ry, 1.55f, "RACE POS: " + std::to_string(rank) + " / " + std::to_string(totalR) + "   CP: " + std::to_string(std::min(cp, totalCp)) + "/" + std::to_string(totalCp), { 1.0f, 0.88f, 0.28f, 1 });
        char tbuf[32]; std::snprintf(tbuf, sizeof(tbuf), "TIME: %.1fs", gp.race.elapsed);
        DrawText(rx, ry + 24, 1.45f, tbuf, { 0.72f, 0.96f, 1.0f, 1 });
        if (gp.race.countdown > 0.0f)
        {
            int cd = static_cast<int>(std::ceil(gp.race.countdown));
            DrawText(vp.x + vp.w * 0.45f, vp.y + vp.h * 0.35f, 4.0f, cd > 0 ? std::to_string(cd) : "GO!", { 1.0f, 0.92f, 0.22f, 1 });
        }
    }
    if (gp.race.finishBannerTimer > 0.0f && !gp.race.finishBanner.empty())
    {
        // v4.3.0: Boxless GTA V race finish banner
        DrawText(vp.x + vp.w * 0.18f, vp.y + 56.0f, 1.6f, gp.race.finishBanner, { 1.0f, 0.94f, 0.42f, 1 });
    }

    DrawMiniMap(vp, gp, p);

    if (p.howToTipTimer > 0.0f && !p.howToTipText.empty())
    {
        float tw = std::min(vp.w - 40.0f, static_cast<float>(p.howToTipText.size()) * 6.2f * sc * 0.78f + 26.0f);
        float tx = vp.x + (vp.w - tw) * 0.5f;
        float ty = vp.y + vp.h - ((p.toastTimer > 0.0f && !p.toastText.empty()) ? 114.0f : 86.0f);
        DrawText(tx + 12.0f, ty + 7.0f, sc * 0.88f, p.howToTipText, { 0.92f, 0.98f, 1.0f, 1.0f });
    }

    // v4.5.0: Auto-parachute prompt when jumping off a flying dinosaur (boxless crisp TrueType text)
    if (p.menu == MenuMode::None && p.hasParachute && !p.grounded && p.ridingDinoIdx < 0 && p.drivingVehicleIdx < 0 && p.pos.y > 3.0f)
    {
        std::string pTxt = p.parachuteOpen ? "PARACHUTE OPEN  [LS: GLIDE]  SAFE LANDING" : "[A] / [X] OPEN PARACHUTE";
        float pSc = (vp.h < 600.0f) ? 1.45f : 1.95f;
        float tw = MeasureTextWidth(pTxt, pSc);
        DrawText(vp.x + (vp.w - tw) * 0.5f, vp.y + vp.h * 0.74f, pSc, pTxt,
            p.parachuteOpen ? XMFLOAT4{ 0.45f, 0.98f, 0.68f, 1.0f } : XMFLOAT4{ 1.0f, 0.92f, 0.36f, 1.0f });
    }

    // v3.2.0: Minimalist solid white center-dot reticle while aiming (with subtle recoil bloom)
    if (in.holdLT && p.menu == MenuMode::None && p.drivingVehicleIdx < 0)
    {
        float cx = vp.x + vp.w * 0.5f;
        float cy = vp.y + vp.h * 0.5f;
        float dotR = 2.2f + p.weaponRecoil * 1.4f;
        // Subtle dark halo for crisp contrast against bright sky/concrete
        DrawRect(cx - dotR - 1.0f, cy - dotR - 1.0f, (dotR + 1.0f) * 2.0f, (dotR + 1.0f) * 2.0f, { 0.0f, 0.0f, 0.0f, 0.55f });
        DrawRect(cx - dotR, cy - dotR, dotR * 2.0f, dotR * 2.0f, { 1.0f, 1.0f, 1.0f, 0.98f });
    }

    // v3.2.0: Clean top-right weapon icon + magazine / reserve ammo counter (positioned neatly below Wanted Stars if active)
    if (p.menu == MenuMode::None && p.drivingVehicleIdx < 0)
    {
        int mIdx = GameplayState::GetWeaponMagIndex(p.equippedTool);
        if (mIdx >= 0)
        {
            float boxW = 148.0f * std::clamp(sc * 0.62f, 0.78f, 1.25f);
            float boxH = 44.0f;
            float wx = vp.x + vp.w - 16.0f - boxW;
            float wy = vp.y + ((p.wantedStars > 0) ? 66.0f : 14.0f);
            // v4.1.0: Boxless GTA V ammo readout (no dark rectangle panel behind ammo counter!)
            // Minimalist geometric weapon silhouette badge on left of pill
            DrawRect(wx + 10.0f, wy + 15.0f, 24.0f, 6.0f, { 0.92f, 0.95f, 1.0f, 0.95f });
            DrawRect(wx + 13.0f, wy + 20.0f, 7.0f, 11.0f, { 0.85f, 0.88f, 0.94f, 0.95f });
            int curM = p.magAmmo[mIdx];
            int resM = p.reserveAmmo[std::clamp(mIdx, 0, 5)];
            std::string ammoStr = std::to_string(curM) + "  " + std::to_string(resM);
            DrawText(wx + 42.0f, wy + 12.0f, sc * 0.96f, ammoStr,
                curM == 0 ? XMFLOAT4{ 1.0f, 0.36f, 0.32f, 1.0f } : XMFLOAT4{ 1.0f, 1.0f, 1.0f, 0.98f });
        }
    }

    // World-projected Look-At Prompt (only when looking at an interactable!)
    if (p.menu == MenuMode::None && p.promptKind != PromptKind::None)
    {
        XMVECTOR wp = XMVectorSet(p.promptWorldPos.x, p.promptWorldPos.y, p.promptWorldPos.z, 1.0f);
        XMVECTOR clip = XMVector4Transform(wp, viewProj);
        float w = XMVectorGetW(clip);
        if (w > 0.2f)
        {
            float ndcX = XMVectorGetX(clip) / w;
            float ndcY = XMVectorGetY(clip) / w;
            float sx = vp.x + (ndcX * 0.5f + 0.5f) * vp.w;
            float sy = vp.y + (0.5f - ndcY * 0.5f) * vp.h;
            float bw = std::min(vp.w - 32.0f, MeasureTextWidth(p.promptText, sc) + 12.0f);
            sx = std::clamp(sx - bw * 0.5f, vp.x + 12.0f, vp.x + vp.w - bw - 12.0f);
            sy = std::clamp(sy - 26.0f, vp.y + 40.0f, vp.y + vp.h - 48.0f);
            DrawTextFitted(sx + 6, sy + 7, bw - 12.0f, sc, p.promptText, { 1.0f, 0.94f, 0.52f, 1.0f });
        }
    }

    // Active Battle Arena Opponent Health Bar (strictly inside battling player's viewport!)
    if (p.arenaActive && p.arenaBattleType == 1)
    {
        float bw = std::min(vp.w * 0.45f, 360.0f);
        float bx = vp.x + (vp.w - bw) * 0.5f;
        float by = vp.y + 20.0f;
        // v4.3.0: Boxless GTA V PVP arena title
        DrawText(bx, by, sc * 0.9f, "LOCAL PVP: DEFEAT THE OTHER PLAYERS", { 0.65f, 0.85f, 1.0f, 1 });
    }
    else if (p.arenaActive)
    {
        float bw = std::min(vp.w * 0.45f, 360.0f);
        float bx = vp.x + (vp.w - bw) * 0.5f;
        float by = vp.y + 20.0f;
        float frac = std::clamp(p.arenaNpcHp / std::max(p.arenaNpcMaxHp, 1.0f), 0.0f, 1.0f);
        // v4.3.0: Boxless GTA V arena boss header
        int aliveNpcs = 0;
        for (const auto& nf : p.arenaNpcs) if (nf.hp > 0.0f) ++aliveNpcs;
        std::string arenaTitle = (p.arenaNpcs.size() > 1)
            ? ("ARENA WAVE: " + std::to_string(aliveNpcs) + "/" + std::to_string(p.arenaNpcs.size()) + " DINOS LEFT")
            : ("ARENA OPPONENT: " + SafeSpecies(gp, p.arenaNpcSpeciesIdx).name);
        DrawText(bx, by, sc * 0.9f, arenaTitle, { 1.0f, 0.65f, 0.55f, 1 });
        DrawRect(bx, by + 20, bw, 12, { 0.3f, 0.08f, 0.08f, 1 });
        DrawRect(bx, by + 20, bw * frac, 12, { 0.96f, 0.24f, 0.18f, 1 });
    }

    // v3.3.0: Soft, layered translucent crimson edge vignette strictly clipped to this player's viewport
    if (gp.userGoreEffects && (p.damageFlashTimer > 0.0f || (p.hp > 0.0f && p.hp < p.maxHp * 0.30f)))
    {
        float lowFrac = (p.hp < p.maxHp * 0.30f) ? (0.30f - p.hp / std::max(p.maxHp, 1.0f)) : 0.0f;
        float alpha = std::clamp(p.damageFlashTimer * 0.48f + lowFrac * 0.72f, 0.0f, 0.34f);
        float e1 = std::min(vp.w, vp.h) * 0.028f;
        float e2 = e1 * 1.8f;
        XMFLOAT4 redOut = { 0.76f, 0.04f, 0.04f, alpha };
        XMFLOAT4 redIn  = { 0.76f, 0.04f, 0.04f, alpha * 0.38f };
        DrawRect(vp.x, vp.y, vp.w, e1, redOut);
        DrawRect(vp.x, vp.y + vp.h - e1, vp.w, e1, redOut);
        DrawRect(vp.x, vp.y + e1, e1, vp.h - e1 * 2.0f, redOut);
        DrawRect(vp.x + vp.w - e1, vp.y + e1, e1, vp.h - e1 * 2.0f, redOut);
        DrawRect(vp.x + e1, vp.y + e1, vp.w - e1 * 2.0f, e2 - e1, redIn);
        DrawRect(vp.x + e1, vp.y + vp.h - e2, vp.w - e1 * 2.0f, e2 - e1, redIn);
    }

    // Per-player Respawn Banner (auto-scaled to never overflow 4P split-screen!)
    if (p.respawnTimer > 0.0f)
    {
        std::string rTxt = p.respawnBanner.empty() ? "KNOCKED OUT! RESPAWNING..." : p.respawnBanner;
        float maxW = vp.w - 36.0f;
        float rSc = sc * 0.98f;
        float estW = static_cast<float>(rTxt.size()) * 6.5f * rSc + 32.0f;
        if (estW > maxW && estW > 1.0f) rSc *= (maxW / estW);
        float bw = std::min(maxW, static_cast<float>(rTxt.size()) * 6.5f * rSc + 32.0f);
        float bx = vp.x + (vp.w - bw) * 0.5f;
        float by = vp.y + vp.h * 0.42f;
        // v4.3.0: Boxless GTA V WASTED/BUSTED banner (no rectangular box!)
        DrawText(bx + 16, by + 15, rSc, rTxt, { 1.0f, 0.90f, 0.86f, 1.0f });
    }

    // v4.1.0: Clean styled bottom-center toast banner with smooth fade-out (never blocks center crosshair!)
    if (p.toastTimer > 0.0f && !p.toastText.empty())
    {
        float tFade = std::clamp(p.toastTimer / 0.45f, 0.0f, 1.0f);
        float maxW = vp.w - 28.0f;
        float tSc = sc * 0.86f;
        float estW = static_cast<float>(p.toastText.size()) * 6.5f * tSc + 24.0f;
        if (estW > maxW && estW > 1.0f) tSc *= (maxW / estW);
        float tw = std::min(maxW, static_cast<float>(p.toastText.size()) * 6.5f * tSc + 24.0f);
        float tx = vp.x + (vp.w - tw) * 0.5f;
        float ty = vp.y + vp.h - 46.0f;
        DrawText(tx + 12, ty + 6, tSc, p.toastText, { 1.0f, 0.94f, 0.56f, tFade });
    }

    // v2.5: Classic GTA Wanted Stars cleanly in the TOP-RIGHT corner of the player's viewport when active!
    if (p.wantedStars > 0)
    {
        float starStep = 24.0f * std::clamp(sc * 0.65f, 0.75f, 1.25f);
        float boxW = starStep * 5.0f + 18.0f;
        float sx0 = vp.x + vp.w - 16.0f - boxW;
        float sy0 = vp.y + 12.0f;
        bool flashR = (static_cast<int>(p.wantedDecayTimer * 6.0f + p.animTime * 4.0f) % 2 == 0);
        // v4.1.0: Boxless GTA V-style floating wanted stars (clean dark star outline, no dark box!)
        (void)flashR;
        for (int si = 0; si < 5; ++si)
        {
            bool lit = (si < p.wantedStars);
            XMFLOAT4 sCol = lit ? XMFLOAT4{ 1.0f, 0.84f, 0.16f, 1.0f } : XMFLOAT4{ 0.28f, 0.32f, 0.40f, 0.45f };
            DrawStar5(sx0 + 14.0f + si * starStep, sy0 + 17.0f, 9.5f, 4.3f, sCol);
        }
        if (p.wantedStars == 1 && p.bustProgress > 0.02f)
        {
            DrawRect(sx0, sy0 + 34.0f, boxW, 13.0f, { 0.12f, 0.04f, 0.04f, 0.92f });
            DrawRect(sx0, sy0 + 34.0f, boxW * p.bustProgress, 13.0f, { 0.96f, 0.22f, 0.20f, 1.0f });
            DrawText(sx0 + 16.0f, sy0 + 35.0f, sc * 0.58f, "BUSTING...", { 1, 1, 1, 1 });
        }
    }

    // v2.5: Real OKC Street & District Compass Pill (bottom-right sleek dark-glass badge)
    {
        std::string streetLbl = physics::GetOkcStreetAndDistrict(p.pos.x, p.pos.z, p.pos.y);
        float sw = std::min(vp.w * 0.55f, static_cast<float>(streetLbl.size()) * 6.2f * sc + 20.0f);
        float sx = vp.x + vp.w - sw - 12.0f;
        float sy = vp.y + vp.h - 34.0f;
        DrawText(sx + 8.0f, sy + 4.0f, sc * 0.92f, streetLbl, { 0.96f, 0.98f, 1.0f, 1.0f });
    }

    // v4.0.0: Live 5-Chapter Co-Op OKC Campaign Mission HUD Banner (strictly non-overlapping with HP/ST, Wanted Stars, Minimap & GPS across 1P-4P!)
    if (p.menu == MenuMode::None)
    {
        if (const CareerStageDef* st = gp.GetActiveCareerStage())
        {
            float dxM = st->markerPos.x - p.pos.x, dzM = st->markerPos.z - p.pos.z;
            int distM = static_cast<int>(std::sqrt(dxM * dxM + dzM * dzM));
            bool compactSplit = (vp.w < 1020.0f);
            float mapSizeHud = std::clamp(std::min(vp.w, vp.h) * 0.22f, 110.0f, 190.0f);
            float wantedBoxW = (p.wantedStars > 0) ? (24.0f * std::clamp(sc * 0.65f, 0.75f, 1.25f) * 5.0f + 18.0f) : 0.0f;
            float leftSafe = vp.x + pad + panelW + 10.0f;
            float rightReserve = std::max(mapSizeHud + 26.0f, (p.wantedStars > 0) ? (wantedBoxW + 26.0f) : 26.0f);
            float rightSafe = vp.x + vp.w - rightReserve;
            float gapW = rightSafe - leftSafe;
            bool placeBelowHp = (gapW < 260.0f);
            float availW = placeBelowHp ? std::max(180.0f, vp.w - pad - rightReserve) : gapW;
            const std::string& chTitle = (gp.careerChapter >= 0 && gp.careerChapter < static_cast<int>(gp.careerChapters.size()))
                ? gp.careerChapters[gp.careerChapter].title : std::string("OKC CAMPAIGN");
            std::string mLine = compactSplit
                ? (st->objective + " (" + std::to_string(gp.careerProgress) + "/" + std::to_string(st->targetCount) + ") " + std::to_string(distM) + "M")
                : (chTitle + "  |  " + st->objective + " (" + std::to_string(gp.careerProgress) + "/" + std::to_string(st->targetCount) + ") " + std::to_string(distM) + "M");
            float mSc = EffectiveTextScale(sc * (compactSplit ? 0.70f : 0.82f));
            float textMaxW = std::max(80.0f, availW - 16.0f);
            float mwB = std::min(availW, MeasureTextWidth(mLine, mSc) + 16.0f);
            float mxB = placeBelowHp ? (vp.x + pad) : (leftSafe + std::max(0.0f, (gapW - mwB) * 0.5f));
            float myB = placeBelowHp ? (vp.y + pad + panelH + 10.0f) : (vp.y + 10.0f);
            DrawTextFitted(mxB + 8.0f, myB + (compactSplit ? 4.0f : 5.0f), textMaxW, mSc, mLine, { 1.0f, 0.92f, 0.56f, 1.0f });
        }

        // v4.0.0: Pack Scent HUD readout (nearest rare egg / cash stash distance & compass bearing while active!)
        if (p.packScentTimer > 0.0f)
        {
            float bestD = 1e9f;
            XMFLOAT3 bestPos = p.pos;
            std::string bestLabel = "OBJECTIVE";
            for (const auto& eg : gp.eggs)
            {
                if (eg.collected) continue;
                float d = physics::Dist2D(p.pos, eg.pos);
                if (d < bestD) { bestD = d; bestPos = eg.pos; bestLabel = "RARE EGG"; }
            }
            for (const auto& cp : gp.cashPickups)
            {
                if (cp.collected || !cp.isStash) continue;
                float d = physics::Dist2D(p.pos, cp.pos);
                if (d < bestD) { bestD = d; bestPos = cp.pos; bestLabel = "CASH STASH"; }
            }
            std::string scentTxt = "PACK SCENT (" + std::to_string(static_cast<int>(std::ceil(p.packScentTimer))) + "S): ";
            if (bestD < 1e8f)
            {
                float ang = std::atan2(bestPos.x - p.pos.x, bestPos.z - p.pos.z);
                static const char* kDirs[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
                int di8 = (static_cast<int>(std::floor((ang + 0.3927f) / 0.7854f)) % 8 + 8) % 8;
                scentTxt += bestLabel + " " + std::to_string(static_cast<int>(bestD)) + "M [" + kDirs[di8] + "]";
            }
            else
            {
                scentTxt += "SCANNING OKC...";
            }
            float sSc = sc * (vp.w < 1020.0f ? 0.66f : 0.74f);
            float swP = vp.w * 0.56f;
            float sxP = vp.x + 14.0f;
            float syP = vp.y + vp.h - 88.0f;
            (void)swP;
            DrawRect(sxP, syP, 3.0f, 20.0f, { 1.0f, 0.88f, 0.22f, 1.0f });
            DrawText(sxP + 8.0f, syP + 4.0f, sSc, scentTxt, { 1.0f, 0.94f, 0.55f, 1.0f });
        }

        // v4.0.0: Active Dino Field Ability & Evolution Stage Pill + Aerodynamic Thermal/Flare Cues
        if (!p.dinos.empty() && p.drivingVehicleIdx < 0)
        {
            int di = (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
                ? p.ridingDinoIdx : std::clamp(p.activeDinoIdx, 0, static_cast<int>(p.dinos.size()) - 1);
            const OwnedDino& ad = p.dinos[di];
            if (!ad.isEgg && !ad.knockedOut)
            {
                DinoFieldAbility ab = gp.GetDinoFieldAbility(ad.speciesIdx);
                const char* stgName = (ad.stage >= 0 && ad.stage < static_cast<int>(gp.stages.size()))
                    ? gp.stages[ad.stage].name.c_str() : "JUVENILE";
                std::string abTxt = std::string("[X/LB+RB] ") + GameplayState::GetFieldAbilityName(ab) + "  |  " + stgName;
                if (p.fieldAbilityCooldown > 0.05f)
                    abTxt += " (" + std::to_string(static_cast<int>(std::ceil(p.fieldAbilityCooldown))) + "S)";
                else
                    abTxt += " READY";
                float aSc = sc * (vp.w < 1020.0f ? 0.68f : 0.78f);
                float aw = std::min(vp.w * 0.56f, static_cast<float>(abTxt.size()) * 6.2f * aSc + 20.0f);
                float ax = vp.x + 14.0f;
                float ay = vp.y + vp.h - 62.0f;
                bool ready = (p.fieldAbilityCooldown <= 0.05f);
                // v4.3.0: Boxless GTA V dino field ability text (no bottom-left dark box!)
                DrawRect(ax, ay, 3.0f, 22.0f, ready ? XMFLOAT4{ 0.22f, 0.96f, 0.55f, 1.0f } : XMFLOAT4{ 0.95f, 0.55f, 0.18f, 1.0f });
                DrawText(ax + 8.0f, ay + 5.0f, aSc, abTxt, ready ? XMFLOAT4{ 0.85f, 1.0f, 0.90f, 1.0f } : XMFLOAT4{ 0.95f, 0.82f, 0.65f, 1.0f });
            }
            if (p.isFlying && (p.inThermalUpdraft || p.landingFlareActive))
            {
                const char* flCue = p.inThermalUpdraft ? "DEVON THERMAL UPDRAFT (+LIFT)" : "AUTO TALON LANDING FLARE";
                float fw = 220.0f * std::clamp(sc * 0.85f, 0.7f, 1.1f);
                float fx = vp.x + (vp.w - fw) * 0.5f;
                float fy = vp.y + vp.h - 104.0f;
                // v4.3.0: Boxless GTA V flight cue
                DrawText(fx + 10.0f, fy + 4.0f, sc * 0.74f, flCue, { 0.55f, 0.95f, 1.0f, 1.0f });
            }
        }
        if (p.climbing)
        {
            // v4.3.0: Boxless GTA V climbing cue
            DrawText(vp.x + vp.w * 0.5f - 98.0f, vp.y + vp.h - 74.0f, sc * 0.85f, "CLIMBING  [A:KICK  B:DROP]", { 0.72f, 0.96f, 1.0f, 1.0f });
        }
        else if (p.swimming)
        {
            // v4.3.0: Boxless GTA V swimming cue
            DrawText(vp.x + vp.w * 0.5f - 96.0f, vp.y + vp.h - 74.0f, sc * 0.85f, "SWIMMING  [LS:FAST  A:CLIMB]", { 0.55f, 0.92f, 1.0f, 1.0f });
        }
        else if (p.drivingVehicleIdx >= 0 && p.drivingVehicleIdx < static_cast<int>(gp.vehicles.size()))
        {
            const auto& dv = gp.vehicles[p.drivingVehicleIdx];
            float liveSpdMps = std::sqrt(dv.velX * dv.velX + dv.velZ * dv.velZ);
            int mph = static_cast<int>(std::lround(liveSpdMps * 2.23694f));
            const char* gearStr = (dv.currentGear < 0) ? "R" : (dv.currentGear == 0 ? "N" : nullptr);
            std::string gTxt = gearStr ? std::string("GEAR: ") + gearStr : ("GEAR: " + std::to_string(std::clamp(dv.currentGear, 1, 6)));
            std::string mTxt = std::to_string(mph) + " MPH";
            float spW = 196.0f * sc, spH = 54.0f * sc;
            float spX = vp.x + vp.w - spW - 12.0f;
            float spY = vp.y + vp.h - 38.0f - spH - 6.0f;
            // v4.3.0: Boxless GTA V MPH speedometer (no bottom-right black box!)
            DrawText(spX + 10.0f, spY + 8.0f * sc, sc * 0.92f, gTxt, { 0.78f, 0.88f, 0.98f, 1.0f });
            DrawText(spX + 94.0f * sc, spY + 6.0f * sc, sc * 1.25f, mTxt, { 0.98f, 0.99f, 1.0f, 1.0f });
            float rpmFrac = std::clamp((dv.engineRpm - 850.0f) / 6200.0f, 0.0f, 1.0f);
            float barX = spX + 10.0f, barY = spY + spH - 14.0f * sc, barW = spW - 20.0f, barH = 7.0f * sc;
            DrawRect(barX, barY, barW, barH, { 0.14f, 0.18f, 0.24f, 0.92f });
            XMFLOAT4 rpmCol = (rpmFrac > 0.84f) ? XMFLOAT4{ 0.98f, 0.22f, 0.18f, 1.0f }
                            : (rpmFrac > 0.62f ? XMFLOAT4{ 1.0f, 0.76f, 0.16f, 1.0f } : XMFLOAT4{ 0.22f, 0.86f, 1.0f, 1.0f });
            DrawRect(barX, barY, barW * rpmFrac, barH, rpmCol);
            if (dv.slipIntensity > 0.35f)
            {
                // v4.3.0: Boxless GTA V DRIFT text
                DrawText(vp.x + vp.w * 0.5f - 36.0f, vp.y + vp.h - 75.0f, sc * 1.05f, "DRIFT!", { 1.0f, 0.84f, 0.24f, 1.0f });
            }
        }
    }

    // Modal overlay: in multiplayer (activePlayers >= 2), WorldMap opens inside YOUR OWN split-screen pane by default!
    // Press [Y] to widen to full-screen (handled by DrawFullScreenWorldMapIfOpen).
    // v4.3.0: Smooth GTA fade-to-black overlay during BUSTED / WASTED respawn transitions!
    if (p.respawnFadeAlpha > 0.01f)
        DrawRect(vp.x, vp.y, vp.w, vp.h, { 0.0f, 0.0f, 0.0f, std::clamp(p.respawnFadeAlpha, 0.0f, 1.0f) });

    bool deferFullWorldMap = (p.menu == MenuMode::WorldMap && (activePlayers <= 1 || p.worldMapFullScreen));
    if (p.menu != MenuMode::None && !deferFullWorldMap)
        DrawMenuOverlay(vp, gp, p, updaterStatus, daySpeed);

    // Record this player's vertex range with a scissor rect equal to their viewport,
    // so long toasts/menus can never bleed into another split-screen quadrant.
    HudRange rg;
    rg.start = m_curRangeStart;
    rg.count = static_cast<UINT>(m_verts.size()) - m_curRangeStart;
    rg.rect.left = static_cast<LONG>(std::floor(std::max(0.0f, vp.x)));
    rg.rect.top = static_cast<LONG>(std::floor(std::max(0.0f, vp.y)));
    rg.rect.right = static_cast<LONG>(std::ceil(std::min(m_screenW, vp.x + vp.w)));
    rg.rect.bottom = static_cast<LONG>(std::ceil(std::min(m_screenH, vp.y + vp.h)));
    rg.useScissor = true;
    if (rg.count > 0) m_ranges.push_back(rg);
}

void HudRenderer::DrawSplitDividers(float screenW, float screenH, int activePlayers)
{
    const UINT rangeStart = static_cast<UINT>(m_verts.size());
    XMFLOAT4 lineCol = { 0.04f, 0.06f, 0.09f, 1.0f };
    if (activePlayers == 2)
    {
        DrawRect(0, screenH * 0.5f - 2.0f, screenW, 4.0f, lineCol);
    }
    else if (activePlayers >= 3)
    {
        DrawRect(0, screenH * 0.5f - 2.0f, screenW, 4.0f, lineCol);
        DrawRect(screenW * 0.5f - 2.0f, 0, 4.0f, screenH, lineCol);
    }
    HudRange rg;
    rg.start = rangeStart;
    rg.count = static_cast<UINT>(m_verts.size()) - rangeStart;
    rg.useScissor = false;
    if (rg.count > 0) m_ranges.push_back(rg);
}

void HudRenderer::DrawThirdPlayerOverviewPanel(const ViewportRect& vp, const GameplayState& gp)
{
    // v2.5: Cinema-styled Live OKC Tactical Overview Panel in the 4th quadrant during 3P split-screen!
    m_curRangeStart = static_cast<UINT>(m_verts.size());
    DrawRect(vp.x, vp.y, vp.w, vp.h, { 0.04f, 0.06f, 0.10f, 1.0f });
    DrawRect(vp.x, vp.y, vp.w, 30.0f, { 0.08f, 0.16f, 0.28f, 1.0f });
    DrawText(vp.x + 14.0f, vp.y + 8.0f, 1.25f, "OKC LIVE TACTICAL OVERVIEW  (3-PLAYER CO-OP)", { 0.98f, 0.88f, 0.42f, 1.0f });

    float radSz = std::min(vp.w * 0.44f, vp.h - 54.0f);
    float rx = vp.x + 16.0f, ry = vp.y + 42.0f;
    DrawRect(rx - 3, ry - 3, radSz + 6, radSz + 6, { 0.14f, 0.26f, 0.42f, 0.95f });
    if (m_mapSRV) DrawMapImageQuad(vp, rx, ry, radSz, radSz, 0.0f, 0.0f, 1.0f, 1.0f);
    else DrawRect(rx, ry, radSz, radSz, { 0.10f, 0.14f, 0.20f, 1.0f });

    static const XMFLOAT4 pCols[3] = { { 0.25f, 0.95f, 0.45f, 1 }, { 0.30f, 0.72f, 1.0f, 1 }, { 1.0f, 0.42f, 0.72f, 1 } };
    for (int i = 0; i < 3; ++i)
    {
        float px = rx + std::clamp((gp.players[i].pos.x + 1150.0f) / 2300.0f, 0.02f, 0.98f) * radSz;
        float py = ry + std::clamp((gp.players[i].pos.z + 1450.0f) / 2170.0f, 0.02f, 0.98f) * radSz;
        DrawRect(px - 5, py - 5, 10, 10, { 0.02f, 0.03f, 0.05f, 1.0f });
        DrawRect(px - 3, py - 3, 6, 6, pCols[i]);
    }
    if (const CareerStageDef* st = gp.GetActiveCareerStage())
    {
        float sx = rx + std::clamp((st->markerPos.x + 1150.0f) / 2300.0f, 0.02f, 0.98f) * radSz;
        float sy = ry + std::clamp((st->markerPos.z + 1450.0f) / 2170.0f, 0.02f, 0.98f) * radSz;
        DrawRect(sx - 4, sy - 4, 8, 8, { 1.0f, 0.86f, 0.18f, 1.0f });
    }

    float cx = rx + radSz + 20.0f;
    float cy = ry + 4.0f;
    float tod = std::fmod(gp.lastTimeOfDay * 24.0f + 24.0f, 24.0f);
    int hr = static_cast<int>(tod) % 24;
    int mn = static_cast<int>((tod - std::floor(tod)) * 60.0f);
    char clk[64]; std::snprintf(clk, sizeof(clk), "TIME %02d:%02d  WEATHER: %s", hr, mn, GameplayState::GetWeatherName(gp.weather.kind));
    DrawText(cx, cy, 1.15f, clk, { 0.85f, 0.94f, 1.0f, 1.0f }); cy += 28.0f;
    for (int i = 0; i < 3; ++i)
    {
        const auto& pl = gp.players[i];
        DrawRect(cx, cy, vp.x + vp.w - cx - 14.0f, 44.0f, { 0.08f, 0.12f, 0.18f, 0.94f });
        DrawRect(cx, cy, 4.0f, 44.0f, pCols[i]);
        std::string row1 = "P" + std::to_string(i + 1) + "  $" + std::to_string(pl.coins) + "  DINOS:" + std::to_string(pl.dinos.size());
        std::string row2 = "HP:" + std::to_string((int)pl.hp) + "  WANTED:" + std::to_string(pl.wantedStars) + "*";
        DrawText(cx + 10.0f, cy + 6.0f,  1.10f, row1, { 0.96f, 0.98f, 1.0f, 1.0f });
        DrawText(cx + 10.0f, cy + 24.0f, 1.00f, row2, { 0.72f, 0.84f, 0.95f, 1.0f });
        cy += 52.0f;
    }

    HudRange rg;
    rg.start = m_curRangeStart;
    rg.count = static_cast<UINT>(m_verts.size()) - m_curRangeStart;
    rg.rect = { static_cast<LONG>(vp.x), static_cast<LONG>(vp.y), static_cast<LONG>(vp.x + vp.w), static_cast<LONG>(vp.y + vp.h) };
    rg.useScissor = true;
    rg.useMapTex = false;
    if (rg.count > 0) m_ranges.push_back(rg);
    m_curRangeStart = static_cast<UINT>(m_verts.size());
}

void HudRenderer::DrawFullScreenWorldMapIfOpen(const GameplayState& gp, int activePlayers, const std::string& updaterStatus, float daySpeed)
{
    int count = std::clamp(activePlayers, 1, static_cast<int>(MAX_LOCAL_PLAYERS));
    for (int pi = 0; pi < count; ++pi)
    {
        if (gp.players[pi].menu == MenuMode::WorldMap && (count <= 1 || gp.players[pi].worldMapFullScreen))
        {
            // CRITICAL v2.5 FIX: Sync m_curRangeStart BEFORE DrawMenuOverlay and flush ONLY the tail
            // AFTER DrawMapImageQuad so the OKC satellite map quad is NEVER overdrawn with the font atlas!
            m_curRangeStart = static_cast<UINT>(m_verts.size());
            ViewportRect fullVp = { 0.0f, 0.0f, m_screenW, m_screenH };
            DrawMenuOverlay(fullVp, gp, gp.players[pi], updaterStatus, daySpeed);
            HudRange rg;
            rg.start = m_curRangeStart;
            rg.count = static_cast<UINT>(m_verts.size()) - m_curRangeStart;
            rg.useScissor = false;
            rg.useMapTex = false;
            if (rg.count > 0) m_ranges.push_back(rg);
            m_curRangeStart = static_cast<UINT>(m_verts.size());
            break;
        }
    }
}

void HudRenderer::EndFrame(ID3D11DeviceContext* ctx)
{
    if (m_verts.empty() || !m_vb || !m_vs || !m_ps) return;

    HudCB hcb = { { m_screenW, m_screenH }, { 0, 0 } };
    ctx->UpdateSubresource(m_cb.Get(), 0, nullptr, &hcb, 0, 0);

    D3D11_MAPPED_SUBRESOURCE mapped = {};
    if (SUCCEEDED(ctx->Map(m_vb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
    {
        std::memcpy(mapped.pData, m_verts.data(), m_verts.size() * sizeof(HudVertex));
        ctx->Unmap(m_vb.Get(), 0);
    }

    D3D11_VIEWPORT vp = { 0, 0, m_screenW, m_screenH, 0.0f, 1.0f };
    ctx->RSSetViewports(1, &vp);
    ctx->IASetInputLayout(m_layout.Get());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    UINT stride = sizeof(HudVertex), offset = 0;
    ID3D11Buffer* vb = m_vb.Get();
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);

    ctx->VSSetShader(m_vs.Get(), nullptr, 0);
    ctx->PSSetShader(m_ps.Get(), nullptr, 0);
    ID3D11Buffer* cbs[1] = { m_cb.Get() };
    ctx->VSSetConstantBuffers(0, 1, cbs);
    ID3D11ShaderResourceView* srvs[1] = { m_fontSRV.Get() };
    ctx->PSSetShaderResources(0, 1, srvs);
    ID3D11SamplerState* samps[1] = { m_pointSampler.Get() };
    ctx->PSSetSamplers(0, 1, samps);

    float blendFactor[4] = { 0, 0, 0, 0 };
    ctx->OMSetBlendState(m_alphaBlend.Get(), blendFactor, 0xFFFFFFFF);
    ctx->OMSetDepthStencilState(m_noDepth.Get(), 0);

    if (m_rsScissor && !m_ranges.empty())
    {
        ctx->RSSetState(m_rsScissor.Get());
        D3D11_RECT full = { 0, 0, static_cast<LONG>(std::ceil(m_screenW)), static_cast<LONG>(std::ceil(m_screenH)) };
        for (const auto& rg : m_ranges)
        {
            if (rg.count == 0) continue;
            ID3D11ShaderResourceView* tex = (rg.useMapTex && m_mapSRV) ? m_mapSRV.Get() : m_fontSRV.Get();
            ID3D11SamplerState* smp = ((rg.useMapTex || m_hasHiResFont) && m_linearSampler) ? m_linearSampler.Get() : m_pointSampler.Get();
            ctx->PSSetShaderResources(0, 1, &tex);
            ctx->PSSetSamplers(0, 1, &smp);
            D3D11_RECT rc = rg.useScissor ? rg.rect : full;
            if (rc.right < rc.left) rc.right = rc.left;
            if (rc.bottom < rc.top) rc.bottom = rc.top;
            ctx->RSSetScissorRects(1, &rc);
            ctx->Draw(rg.count, rg.start);
        }
        ctx->RSSetState(nullptr);
    }
    else
    {
        ctx->RSSetState(nullptr);
        ctx->Draw(static_cast<UINT>(m_verts.size()), 0);
    }

    ctx->OMSetBlendState(nullptr, blendFactor, 0xFFFFFFFF);
    ctx->OMSetDepthStencilState(nullptr, 0);
}
