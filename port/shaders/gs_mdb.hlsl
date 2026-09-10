#include "gs_common.hlsli"

cbuffer MdbConstants : register(b5)
{
	row_major float4x4 MdbModel;
	row_major float4x4 MdbWorld;
	row_major float4x4 MdbPerspective;
	row_major float4x4 MdbLightDirection;
	row_major float4x4 MdbLightColor;
	float4 MdbUvTransform;
	float4 MdbTextureExtent;
	float4 MdbTexelOrigin;
	float4 MdbTexelSize;
	float4 MdbPolyAlpha;
};
struct MdbVertexInput
{
	float3 position : POSITION;
	float3 normal : NORMAL;
	float2 uv : TEXCOORD0;
};
PixelInput MdbVSMain(MdbVertexInput input)
{
	float4 model = mul(float4(input.position, 1.0), MdbModel);
	float4 world = mul(model, MdbWorld);
	float4 clip = mul(world, MdbPerspective);
	PixelInput output;
	output.position = float4(clip.x, -clip.y, 0.5 * (clip.z + clip.w), clip.w);
	float2 sourceUv = (MdbUvTransform.xy + input.uv * MdbUvTransform.zw) *
		MdbTextureExtent.xy;
	output.uv = (sourceUv - MdbTexelOrigin.xy) / MdbTexelSize.xy;
	float4 normalWeight = mul(float4(input.normal, 0.0), MdbLightDirection);
	normalWeight.xyz = max(normalWeight.xyz, 0.0);
	float4 lit = mul(float4(normalWeight.xyz, 1.0), MdbLightColor);
	output.color = float4(lit.rgb / 256.0, MdbPolyAlpha.x);
	float fogAmount = saturate(output.position.w * FogParameters.x + FogParameters.y);
	output.fog = UseFog != 0 ? max(min(fogAmount, FogParameters.w),
		FogParameters.z) : 0.0;
	return output;
}
