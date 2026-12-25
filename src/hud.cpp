#include "hud.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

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

static bool LoadShaderBytes(const std::string& csoPath, const std::string& hlslPath, const char* entry, const char* target, std::vector<uint8_t>& outBytes)
{
    std::ifstream cf(csoPath, std::ios::binary | std::ios::ate);
    if (cf)
    {
        auto sz = cf.tellg();
        if (sz > 0)
        {
            outBytes.resize(static_cast<size_t>(sz));
            cf.seekg(0);
            cf.read(reinterpret_cast<char*>(outBytes.data()), sz);
            return true;
        }
    }
    std::string src;
    if (!AssetResolver::ReadTextFile(hlslPath, src)) return false;
    ComPtr<ID3DBlob> blob, err;
    if (FAILED(D3DCompile(src.data(), src.size(), hlslPath.c_str(), nullptr, nullptr, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &err)))
        return false;
    outBytes.resize(blob->GetBufferSize());
    std::memcpy(outBytes.data(), blob->GetBufferPointer(), outBytes.size());
    return true;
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
    m_pointSampler.Reset();
    m_alphaBlend.Reset();
    m_noDepth.Reset();
    m_rsScissor.Reset();
    m_ranges.clear();
    m_verts.clear();
}

bool HudRenderer::Init(ID3D11Device* device, ID3D11DeviceContext* /*ctx*/, const AssetResolver& resolver)
{
    Reset(); // start from clean ComPtrs if re-initialized on a fresh device

    std::vector<uint8_t> vsBytes, psBytes;
    if (!LoadShaderBytes(resolver.Resolve("shaders/HudVS.cso"), resolver.Resolve("shaders/hud.hlsl"), "HudVS", "vs_5_0", vsBytes)) return false;
    if (!LoadShaderBytes(resolver.Resolve("shaders/HudPS.cso"), resolver.Resolve("shaders/hud.hlsl"), "HudPS", "ps_5_0", psBytes)) return false;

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

    BuildFontTexture(device);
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
    PushQuad(x, y, x + w, y + h, 122.0f / 128.0f, 58.0f / 64.0f, 126.0f / 128.0f, 62.0f / 64.0f, color);
}

void HudRenderer::DrawText(float x, float y, float scale, const std::string& text, const XMFLOAT4& color)
{
    float cx = x;
    float adv = 6.5f * scale;
    float gw = 7.0f * scale;
    float gh = 8.0f * scale;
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
        PushQuad(cx, y, cx + gw, y + gh, u0, v0, u1, v1, color);
        cx += adv;
    }
}

void HudRenderer::DrawMiniMap(const ViewportRect& vp, const GameplayState& gp, const PlayerState& p)
{
    float mapSize = std::clamp(std::min(vp.w, vp.h) * 0.22f, 110.0f, 190.0f);
    float mx = vp.x + vp.w - mapSize - 16.0f;
    float my = vp.y + 16.0f;

    // Satellite-style map backing
    DrawRect(mx - 3, my - 3, mapSize + 6, mapSize + 6, { 0.08f, 0.12f, 0.16f, 0.90f });
    DrawRect(mx, my, mapSize, mapSize, { 0.16f, 0.22f, 0.20f, 0.92f });

    auto toMap = [&](float wx, float wz) -> XMFLOAT2 {
        float u = (wx + 115.0f) / 230.0f;
        float v = (wz + 115.0f) / 230.0f;
        return { mx + std::clamp(u, 0.02f, 0.98f) * mapSize, my + std::clamp(v, 0.02f, 0.98f) * mapSize };
    };

    // Roads cross
    XMFLOAT2 c = toMap(0, 0);
    DrawRect(mx, c.y - 4, mapSize, 8, { 0.28f, 0.30f, 0.33f, 0.9f });
    DrawRect(c.x - 4, my, 8, mapSize, { 0.28f, 0.30f, 0.33f, 0.9f });

    // Central Dinosaur Park Plaza (green)
    float parkS = mapSize * (36.0f / 230.0f);
    DrawRect(c.x - parkS * 0.5f, c.y - parkS * 0.5f, parkS, parkS, { 0.20f, 0.52f, 0.24f, 0.95f });

    // 4x Colosseum Battle Arena (gold/stone)
    XMFLOAT2 ar = toMap(gp.arenaCenter.x, gp.arenaCenter.z);
    float arS = mapSize * (48.0f / 230.0f);
    DrawRect(ar.x - arS * 0.5f, ar.y - arS * 0.5f, arS, arS, { 0.72f, 0.58f, 0.32f, 0.95f });

    // Shops (cyan dots)
    for (const auto& s : gp.shops)
    {
        XMFLOAT2 sp = toMap(s.worldPos.x, s.worldPos.z);
        DrawRect(sp.x - 3, sp.y - 3, 6, 6, { 0.2f, 0.85f, 0.95f, 1.0f });
    }

    // House plot (yellow)
    XMFLOAT2 hp = toMap(gp.housePlotPos.x, gp.housePlotPos.z);
    DrawRect(hp.x - 3, hp.y - 3, 6, 6, { 0.95f, 0.85f, 0.25f, 1.0f });

    // Wild dinos (orange)
    for (const auto& wd : gp.wildDinos)
    {
        if (wd.tamed) continue;
        XMFLOAT2 wp = toMap(wd.pos.x, wd.pos.z);
        DrawRect(wp.x - 2, wp.y - 2, 4, 4, { 0.95f, 0.52f, 0.15f, 1.0f });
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

    // Player marker (white)
    XMFLOAT2 pp = toMap(p.pos.x, p.pos.z);
    DrawRect(pp.x - 3.5f, pp.y - 3.5f, 7, 7, { 1.0f, 1.0f, 1.0f, 1.0f });
}

void HudRenderer::DrawMenuOverlay(
    const ViewportRect& vp,
    const GameplayState& gp,
    const PlayerState& p,
    const std::string& updaterStatus,
    float daySpeed)
{
    float pw = std::min(vp.w * 0.72f, 520.0f);
    float ph = std::min(vp.h * 0.72f, 360.0f);
    float px = vp.x + (vp.w - pw) * 0.5f;
    float py = vp.y + (vp.h - ph) * 0.5f;
    float sc = (vp.h < 600.0f) ? 1.5f : 2.0f;

    DrawRect(px, py, pw, ph, { 0.06f, 0.09f, 0.14f, 0.92f });
    DrawRect(px, py, pw, 4.0f, { 0.95f, 0.72f, 0.22f, 1.0f });

    auto drawRow = [&](int idx, float y, const std::string& label) {
        bool sel = (idx == p.menuCursor);
        if (sel) DrawRect(px + 14, y - 3, pw - 28, 12.0f * sc, { 0.22f, 0.44f, 0.72f, 0.85f });
        DrawText(px + 20, y, sc, (sel ? "> " : "  ") + label, sel ? XMFLOAT4{ 1, 0.95f, 0.65f, 1 } : XMFLOAT4{ 0.9f, 0.92f, 0.96f, 1 });
    };

    float y = py + 18.0f;
    float step = 14.0f * sc;

    if (p.menu == MenuMode::Inventory)
    {
        DrawText(px + 18, y, sc * 1.15f, "INVENTORY & SADDLEBAGS [X/B CLOSE]", { 0.98f, 0.82f, 0.35f, 1 });
        y += step * 1.4f;
        DrawText(px + 20, y, sc, "COINS: " + std::to_string(p.coins) + "   WOOD: " + std::to_string(p.wood) + "   MINERALS: " + std::to_string(p.minerals), { 1, 1, 1, 1 }); y += step;
        DrawText(px + 20, y, sc, "DINO TREATS: " + std::to_string(p.treats) + "   MEDKITS: " + std::to_string(p.medkits), { 0.85f, 1, 0.85f, 1 }); y += step;
        DrawText(px + 20, y, sc, "TAMING ROPES: " + std::to_string(p.ropes) + "   TRANQ ARROWS: " + std::to_string(p.tranqAmmo), { 0.85f, 0.95f, 1, 1 }); y += step;
        DrawText(px + 20, y, sc, "SADDLES: " + std::to_string(p.saddles) + "   HOUSE STAGE: " + std::to_string(p.houseLevel) + "/3", { 1, 0.9f, 0.7f, 1 }); y += step;
        DrawText(px + 20, y, sc, "ARMOR TOKENS T1:" + std::to_string(p.armorTokens[0]) + " T2:" + std::to_string(p.armorTokens[1]) + " T3:" + std::to_string(p.armorTokens[2]), { 0.95f, 0.8f, 1, 1 }); y += step;
        DrawText(px + 20, y, sc, "OWNED DINOSAURS: " + std::to_string(p.dinos.size()) + " (PRESS Y FOR DINO CARE)", { 0.6f, 0.95f, 0.65f, 1 });
    }
    else if (p.menu == MenuMode::DinoCare && !p.dinos.empty())
    {
        const auto& d = p.dinos[std::clamp(p.activeDinoIdx, 0, (int)p.dinos.size() - 1)];
        const auto& sp = SafeSpecies(gp, d.speciesIdx);
        static const EvolutionStageDef kFallbackStage = [] { EvolutionStageDef e; e.name = "Dino"; return e; }();
        const auto& st = gp.stages.empty() ? kFallbackStage : gp.stages[std::clamp(d.stage, 0, (int)gp.stages.size() - 1)];
        DrawText(px + 18, y, sc * 1.1f, "DINO CARE [LB/RB SWITCH, A SELECT, B CLOSE]", { 0.55f, 0.98f, 0.62f, 1 });
        y += step * 1.25f;
        DrawText(px + 20, y, sc, sp.name + " (" + (d.isEgg ? "EGG" : st.name) + ") HP:" + std::to_string((int)d.hp) + "/" + std::to_string((int)d.maxHp), { 1, 1, 1, 1 });
        y += step;
        DrawText(px + 20, y, sc, "HUNGER:" + std::to_string((int)d.hunger) + "%  REST:" + std::to_string((int)d.rest) + "%  XP:" + std::to_string(d.xp), { 0.85f, 0.95f, 1, 1 });
        y += step;
        DrawText(px + 20, y, sc, "ARMOR: " + (sp.armorTiers.empty() ? std::string("None") : sp.armorTiers[std::clamp(d.armorTier, 0, (int)sp.armorTiers.size() - 1)]), { 0.98f, 0.85f, 0.5f, 1 });
        y += step * 1.2f;
        drawRow(0, y, d.isEgg ? "HATCH EGG NOW" : ("FEED TREAT (" + std::to_string(p.treats) + ")")); y += step;
        drawRow(1, y, "REST (+100% REST & +25% HP)"); y += step;
        drawRow(2, y, "HEAL MEDKIT (" + std::to_string(p.medkits) + ")"); y += step;
        drawRow(3, y, "PET (+25 XP)"); y += step;
        drawRow(4, y, "EQUIP NEXT SPECIES ARMOR"); y += step;
        drawRow(5, y, d.following ? "FOLLOWING (SET TO STAY)" : "STAYING (SUMMON & FOLLOW)");
    }
    else if (p.menu == MenuMode::Shop && p.activeShopIdx < static_cast<int>(gp.shops.size()))
    {
        const auto& shop = gp.shops[p.activeShopIdx];
        DrawText(px + 18, y, sc * 1.15f, shop.name + "  COINS: " + std::to_string(p.coins), { 0.35f, 0.92f, 1, 1 });
        y += step * 1.4f;
        for (size_t i = 0; i < shop.items.size(); ++i)
        {
            drawRow((int)i, y, shop.items[i].name + " - " + std::to_string(shop.items[i].price) + "C");
            y += step;
        }
    }
    else if (p.menu == MenuMode::QuestBoard)
    {
        DrawText(px + 18, y, sc * 1.15f, "CITY QUEST BOARD [B CLOSE]", { 0.98f, 0.82f, 0.35f, 1 });
        y += step * 1.35f;
        for (size_t i = 0; i < gp.quests.size() && i < gp.questProgress.size(); ++i)
        {
            std::string status = gp.questProgress[i].completed ? "[DONE] " : ("[" + std::to_string(gp.questProgress[i].count) + "/" + std::to_string(gp.quests[i].targetCount) + "] ");
            DrawText(px + 18, y, sc * 0.9f, status + gp.quests[i].title, gp.questProgress[i].completed ? XMFLOAT4{ 0.45f, 1, 0.55f, 1 } : XMFLOAT4{ 1, 1, 1, 1 });
            y += step * 0.95f;
        }
    }
    else if (p.menu == MenuMode::ArenaSetup)
    {
        const char* modeNames[3] = { "VS NPC DINOSAUR", "LOCAL PVP", "MIXED PLAYERS + NPCS" };
        DrawText(px + 18, y, sc * 1.15f, "4X COLOSSEUM BATTLE ARENA SETUP", { 1.0f, 0.65f, 0.25f, 1 });
        y += step * 1.4f;
        drawRow(0, y, std::string("BATTLE MODE: ") + modeNames[p.arenaBattleType % 3]); y += step;
        drawRow(1, y, "OPPONENT: " + SafeSpecies(gp, p.arenaNpcSpeciesIdx).name); y += step;
        drawRow(2, y, "START ARENA BATTLE!"); y += step;
        drawRow(3, y, "EXIT SETUP");
    }
    else if (p.menu == MenuMode::Pause)
    {
        DrawText(px + 18, y, sc * 1.15f, "PAUSE MENU (V2.1.0.0 XBOX SERIES S)", { 0.95f, 0.85f, 0.45f, 1 });
        y += step * 1.35f;
        drawRow(0, y, "RESUME GAME"); y += step;
        drawRow(1, y, "SAVE GAME NOW"); y += step;
        drawRow(2, y, "CHECK WI-FI CONTENT UPDATES"); y += step;
        drawRow(3, y, "DAY/NIGHT SPEED: " + std::to_string((int)daySpeed) + "X"); y += step * 1.3f;
        DrawText(px + 18, y, sc * 0.85f, "UPDATER: " + updaterStatus, { 0.65f, 0.90f, 1.0f, 1 });
    }
}

void HudRenderer::DrawPlayerViewportHud(
    const ViewportRect& vp,
    const GameplayState& gp,
    const PlayerState& p,
    const PlayerInputState& in,
    const XMMATRIX& viewProj,
    const std::string& updaterStatus,
    float daySpeed)
{
    const UINT rangeStart = static_cast<UINT>(m_verts.size());
    float sc = (vp.h < 600.0f) ? 1.45f : 1.9f;
    float pad = 16.0f;

    // Top-left compact player panel
    DrawRect(vp.x + pad, vp.y + pad, 290.0f, 92.0f, { 0.05f, 0.08f, 0.13f, 0.78f });
    DrawText(vp.x + pad + 10, vp.y + pad + 8, sc,
        "P" + std::to_string(p.playerIndex + 1) + " LV" + std::to_string(p.level) + "  COINS:" + std::to_string(p.coins),
        { 0.98f, 0.88f, 0.45f, 1 });

    // HP bar
    float hpFrac = std::clamp(p.hp / std::max(p.maxHp, 1.0f), 0.0f, 1.0f);
    DrawRect(vp.x + pad + 10, vp.y + pad + 32, 160, 10, { 0.25f, 0.08f, 0.08f, 0.9f });
    DrawRect(vp.x + pad + 10, vp.y + pad + 32, 160 * hpFrac, 10, { 0.22f, 0.86f, 0.35f, 1.0f });

    // Stamina bar
    float stFrac = std::clamp(p.stamina / 100.0f, 0.0f, 1.0f);
    DrawRect(vp.x + pad + 10, vp.y + pad + 46, 160, 8, { 0.10f, 0.16f, 0.25f, 0.9f });
    DrawRect(vp.x + pad + 10, vp.y + pad + 46, 160 * stFrac, 8, { 0.28f, 0.72f, 0.98f, 1.0f });

    // Equipped tool & active dino
    DrawText(vp.x + pad + 10, vp.y + pad + 60, sc * 0.82f,
        std::string("TOOL[LB/RB]: ") + GameplayState::GetToolName(p.equippedTool),
        { 0.90f, 0.95f, 1.0f, 1 });

    if (!p.dinos.empty())
    {
        const auto& d = p.dinos[std::clamp(p.activeDinoIdx, 0, (int)p.dinos.size() - 1)];
        DrawText(vp.x + pad + 10, vp.y + pad + 76, sc * 0.78f,
            "DINO[Y]: " + SafeSpecies(gp, d.speciesIdx).name + (d.isEgg ? " (EGG)" : ""),
            { 0.58f, 0.96f, 0.65f, 1 });
    }

    // Top-right Satellite Mini-Map
    DrawMiniMap(vp, gp, p);

    // LT Aim Reticle
    if (in.holdLT && p.menu == MenuMode::None)
    {
        float cx = vp.x + vp.w * 0.5f;
        float cy = vp.y + vp.h * 0.5f;
        XMFLOAT4 rc = { 1.0f, 0.95f, 0.45f, 0.95f };
        DrawRect(cx - 14, cy - 1.5f, 10, 3, rc);
        DrawRect(cx + 4,  cy - 1.5f, 10, 3, rc);
        DrawRect(cx - 1.5f, cy - 14, 3, 10, rc);
        DrawRect(cx - 1.5f, cy + 4,  3, 10, rc);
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
            float bw = static_cast<float>(p.promptText.size()) * 6.5f * sc + 20.0f;
            sx = std::clamp(sx - bw * 0.5f, vp.x + 12.0f, vp.x + vp.w - bw - 12.0f);
            sy = std::clamp(sy - 26.0f, vp.y + 40.0f, vp.y + vp.h - 48.0f);
            DrawRect(sx, sy, bw, 28.0f, { 0.05f, 0.09f, 0.14f, 0.86f });
            DrawText(sx + 10, sy + 7, sc, p.promptText, { 1.0f, 0.94f, 0.52f, 1.0f });
        }
    }

    // Active Battle Arena Opponent Health Bar (strictly inside battling player's viewport!)
    if (p.arenaActive && p.arenaBattleType == 1)
    {
        float bw = std::min(vp.w * 0.45f, 360.0f);
        float bx = vp.x + (vp.w - bw) * 0.5f;
        float by = vp.y + 20.0f;
        DrawRect(bx - 6, by - 6, bw + 12, 30, { 0.05f, 0.05f, 0.12f, 0.88f });
        DrawText(bx, by, sc * 0.9f, "LOCAL PVP: DEFEAT THE OTHER PLAYERS", { 0.65f, 0.85f, 1.0f, 1 });
    }
    else if (p.arenaActive)
    {
        float bw = std::min(vp.w * 0.45f, 360.0f);
        float bx = vp.x + (vp.w - bw) * 0.5f;
        float by = vp.y + 20.0f;
        float frac = std::clamp(p.arenaNpcHp / std::max(p.arenaNpcMaxHp, 1.0f), 0.0f, 1.0f);
        DrawRect(bx - 6, by - 6, bw + 12, 42, { 0.12f, 0.05f, 0.05f, 0.88f });
        DrawText(bx, by, sc * 0.9f, "ARENA OPPONENT: " + SafeSpecies(gp, p.arenaNpcSpeciesIdx).name, { 1.0f, 0.65f, 0.55f, 1 });
        DrawRect(bx, by + 20, bw, 12, { 0.3f, 0.08f, 0.08f, 1 });
        DrawRect(bx, by + 20, bw * frac, 12, { 0.96f, 0.24f, 0.18f, 1 });
    }

    // Bottom toast notification
    if (p.toastTimer > 0.0f && !p.toastText.empty())
    {
        float tw = static_cast<float>(p.toastText.size()) * 6.5f * sc + 24.0f;
        float tx = vp.x + (vp.w - tw) * 0.5f;
        float ty = vp.y + vp.h - 46.0f;
        DrawRect(tx, ty, tw, 30.0f, { 0.06f, 0.10f, 0.16f, 0.86f });
        DrawText(tx + 12, ty + 7, sc, p.toastText, { 0.95f, 0.98f, 1.0f, 1.0f });
    }

    // Modal overlay if open
    if (p.menu != MenuMode::None)
        DrawMenuOverlay(vp, gp, p, updaterStatus, daySpeed);

    // Record this player's vertex range with a scissor rect equal to their viewport,
    // so long toasts/menus can never bleed into another split-screen quadrant.
    HudRange rg;
    rg.start = rangeStart;
    rg.count = static_cast<UINT>(m_verts.size()) - rangeStart;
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
