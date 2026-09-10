cbuffer MonoConstants : register(b1)
{
	float4 ColorWeighting;
};
Texture2D MonoSource : register(t0);
Texture2D MonoPalette : register(t1);
SamplerState MonoSourceSampler : register(s0);
struct PixelInput
{
	float4 position : SV_Position;
	float2 uv : TEXCOORD0;
	float4 color : COLOR0;
};
float4 PSMono(PixelInput input) : SV_Target
{
	float4 source = MonoSource.Sample(MonoSourceSampler, input.uv);
	uint index = (uint)round(saturate(dot(source.rgb,
		ColorWeighting.rgb)) * 255.0);
	uint swizzled = (index & 0xe7u) | ((index & 0x08u) << 1) |
		((index & 0x10u) >> 1);
	return MonoPalette.Load(int3(swizzled, 0, 0));
}

