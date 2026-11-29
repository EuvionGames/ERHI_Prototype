struct Constants {
    float4x4 mvp;
};
[[vk::push_constant]] ConstantBuffer<Constants> constants;

Texture2D albedo;
SamplerState albedoSampler;

struct VSIn {
    float3 position : POSITION;
    float2 uv : TEXCOORD0;
};

struct VSOut {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

[shader("vertex")]
VSOut vsMain(VSIn i) {
    VSOut o;
    o.position = mul(constants.mvp, float4(i.position, 1.0));
    o.uv = i.uv;
    return o;
}

[shader("fragment")]
float4 fsMain(VSOut i) : SV_Target {
    return albedo.Sample(albedoSampler, i.uv);
}
