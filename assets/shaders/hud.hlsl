// Native D3D11 2D HUD & Bitmap Font Shader (renders directly in sRGB screen space)

cbuffer HudCB : register(b0)
{
    float2 gScreenSize;
    float2 gPad;
};

Texture2D gHudTex : register(t0);
SamplerState gPointClamp : register(s0);

struct HudVSIn
{
    float2 pos   : POSITION;
    float2 uv    : TEXCOORD0;
    float4 color : COLOR0;
};

struct HudVSOut
{
    float4 posH  : SV_POSITION;
    float2 uv    : TEXCOORD0;
    float4 color : COLOR0;
};

HudVSOut HudVS(HudVSIn input)
{
    HudVSOut o;
    float2 ndc;
    ndc.x = (input.pos.x / max(gScreenSize.x, 1.0f)) * 2.0f - 1.0f;
    ndc.y = 1.0f - (input.pos.y / max(gScreenSize.y, 1.0f)) * 2.0f;
    o.posH  = float4(ndc, 0.0f, 1.0f);
    o.uv    = input.uv;
    o.color = input.color;
    return o;
}

float4 HudPS(HudVSOut input) : SV_TARGET
{
    float4 tex = gHudTex.Sample(gPointClamp, input.uv);
    return tex * input.color;
}
