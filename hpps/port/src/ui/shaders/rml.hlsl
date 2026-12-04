struct Push {
    float4 c0, c1, c2, c3;
    float2 translate;
};
[[vk::push_constant]] Push pc;

struct VsIn {
    [[vk::location(0)]] float2 pos : POSITION;
    [[vk::location(1)]] float4 col : COLOR;
    [[vk::location(2)]] float2 uv : TEXCOORD;
};
struct VsOut {
    float4 pos : SV_Position;
    [[vk::location(0)]] float4 col : COLOR;
    [[vk::location(1)]] float2 uv : TEXCOORD;
};

VsOut vs_main(VsIn i) {
    VsOut o;
    float2 p = i.pos + pc.translate;
    o.pos = pc.c0 * p.x + pc.c1 * p.y + pc.c3;
    o.col = i.col;
    o.uv = i.uv;
    return o;
}

[[vk::combinedImageSampler]] [[vk::binding(0, 0)]] Texture2D tex;
[[vk::combinedImageSampler]] [[vk::binding(0, 0)]] SamplerState smp;

float4 ps_main(VsOut i) : SV_Target {
    return tex.Sample(smp, i.uv) * i.col;
}
