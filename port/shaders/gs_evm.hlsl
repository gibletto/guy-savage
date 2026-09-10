#include "gs_common.hlsli"

cbuffer EvmJointConstants : register(b1)
{
	row_major float4x4 EvmJoint[512];
};
cbuffer EvmInitConstants : register(b2)
{
	row_major float4x4 EvmPerspective;
};
cbuffer EvmLocalConstants : register(b3)
{
	row_major float4x4 EvmLightDirection;
	row_major float4x4 EvmLightColor;
};
cbuffer EvmDrawConstants : register(b4)
{
	float4 EvmUvTransform;
	float4 EvmTexelOrigin;
	float4 EvmTexelSize;
	float4 EvmPolyAlpha;
	float4 EvmShadeParam;
};
struct EvmVertexInput
{
	float3 position : POSITION;
	float3 normal : NORMAL;
	float2 uv : TEXCOORD0;
	uint4 joints : BLENDINDICES;
	float4 weights : BLENDWEIGHT;
};
PixelInput EvmVSMain(EvmVertexInput input)
{
	float4 local = float4(input.position, 1.0);
	float4 localNormal = float4(input.normal, 0.0);
	/* Skin through a float3x4 and then explicitly constructs
	   float4(world.xyz, 1).  Do not preserve the source matrix's fourth lane:
	   the trailing-chain matrices legitimately carry non-affine w values, and
	   feeding those into the perspective transform projects the chain into a
	   long head-to-horizon wedge. */
	float3 worldPosition = 0.0;
	float3 worldNormal = 0.0;
	[unroll] for (uint influence = 0; influence < 4; ++influence)
	{
		float weight = input.weights[influence];
		if (weight != 0.0)
		{
			worldPosition += mul(local, EvmJoint[input.joints[influence]]).xyz * weight;
			worldNormal += mul(localNormal, EvmJoint[input.joints[influence]]).xyz * weight;
		}
	}
	worldNormal = normalize(worldNormal);
	float4 world = float4(worldPosition, 1.0);
	float4 clip = mul(world, EvmPerspective);
	PixelInput output;
	output.position = float4(clip.x, -clip.y, 0.5 * (clip.z + clip.w), clip.w);
	float2 materialUv = input.uv;
	if (EvmPolyAlpha.y != 0.0)
	{
		uint column = (uint)EvmShadeParam.y;
		float3 shadeLight = normalize(float3(EvmLightDirection[0][column],
			EvmLightDirection[1][column], EvmLightDirection[2][column]));
		materialUv = float2(dot(worldNormal, shadeLight), EvmShadeParam.x);
	}
	float2 mappedUv = materialUv * EvmUvTransform.zw + EvmUvTransform.xy;
	float2 sourceUv = mappedUv * EvmTexelOrigin.zw;
	output.uv = (sourceUv - EvmTexelOrigin.xy) / EvmTexelSize.xy;
	float4 normalWeight = mul(float4(worldNormal, 0.0), EvmLightDirection);
	normalWeight = max(normalWeight, 0.0);
	/* Experiment (GS_EVM_4TH_WEIGHT): the PS2 VU1 lights with all four
	   direction columns; column 3 is the camera-relative EFG vector, so
	   colour row 3 is a view-dependent term rather than flat ambient.
	   By default the port forces that weight to 1. */
	float4 lit = mul(float4(normalWeight.xyz,
		EvmLightMode == 1u ? normalWeight.w : 1.0), EvmLightColor);
	/* mwtrans4 applies minii.xyz against I=255 before ftoi4 and the GS
	   texture-function stage.  Clamping only after texture modulation lets
	   overbright vertices bleach the authored toon ramp. */
	lit.xyz = min(lit.xyz, 255.0);
	/* EVM lighting lands in the PS2 0..128 colour range.
	   Textured vertices divide by 128; only the untextured permutation
	   applies the extra 128/255 conversion. */
	/* Diagnostic overbright dial (GS_GLOW_BOOST / hotkey): scales after the
	   /128 so extra range pushes warm colours toward white, not just the clamp. */
	float glowBoost = GlowBoost > 0.0 ? GlowBoost : 1.0;
	output.color = float4(lit.rgb / (UseTexture != 0.0 ? 128.0 : 255.0) * glowBoost,
		EvmPolyAlpha.x);
	float fogAmount = saturate(output.position.w * FogParameters.x + FogParameters.y);
	output.fog = UseFog != 0 ? max(min(fogAmount, FogParameters.w), FogParameters.z) : 0.0;
	return output;
}
/* The EVM path is intentionally not a generic GS TFX shader.
   Its vertex stage writes alpha one, its pixel stage does one texture
   modulation, then applies the PS2 alpha x2 exactly once.  Keeping this
   separate matters because the ordinary direct path also applies its own
   post-TFX GS alpha normalization. */
PixelOutput EvmPSMain(PixelInput input)
{
	ApplyGsScanMask(input);
	float4 result = input.color;
	if (UseTexture != 0.0)
	{
		float4 texel = DirectTexture.Sample(DirectSampler, input.uv);
		result = texel * input.color;
		/* Experiment (GS_EVM_TFX): honour the material's GS texture function
		   like the direct path does.  input.color.rgb is already lit/128, so
		   HIGHLIGHT adds the vertex alpha (Av/255) without the direct path's x2. */
		if ((EvmLightMode & 2u) != 0u)
		{
			if (TextureFunction == 1)
			{
				result.rgb = texel.rgb;
			}
			else if (TextureFunction >= 2)
			{
				result.rgb = saturate(texel.rgb * input.color.rgb +
					input.color.a * (128.0 / 255.0));
				result.a = TextureFunction == 2 ?
					saturate(texel.a + input.color.a) : texel.a;
			}
		}
		if (EvmPolyAlpha.w != 0.0)
		{
			result = DirectTexture.Sample(DirectSampler, input.uv);
			if (EvmPolyAlpha.w > 1.5)
			{
				result = float4(saturate(input.uv), 0.0, 0.5);
			}
		}
	}
	if (EvmPolyAlpha.z != 0.0)
	{
		result.a = 0.5;
	}
	if (EvmPolyAlpha.w == 0.0)
	{
		result.rgb = lerp(result.rgb, FogColor.rgb, input.fog);
	}
	result.rgb = lerp(result.rgb, float3(1.0, 1.0, 1.0), ForceRgbWhite);
	if (AlphaSelection != 0)
	{
		bool passes = GsAlphaPasses(result.a, AlphaFunction, AlphaReference);
		if ((AlphaSelection == 1 && !passes) ||
			(AlphaSelection == 2 && passes)) discard;
	}
	return GsFinishPixel(result);
}
