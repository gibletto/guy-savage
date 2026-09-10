#include "gs_common.hlsli"

PixelInput VSMain(VertexInput input)
{
	PixelInput output;
	output.position = PositionMode != 0 ? input.position :
		float4(input.position.x * (2.0 / LogicalSize.x) - 1.0,
			1.0 - input.position.y * (2.0 / LogicalSize.y), input.position.z, 1.0);
	output.uv = input.uv;
	output.color = input.color;
	float fogAmount = PrecomputedFog != 0 ? saturate(input.fog) :
		saturate(output.position.w * FogParameters.x + FogParameters.y);
	output.fog = UseFog != 0 ? max(min(fogAmount, FogParameters.w),
		FogParameters.z) : 0.0;
	return output;
}
float4 PSMain(PixelInput input) : SV_Target
{
	ApplyGsScanMask(input);
	if (FilterDepthTest != 0u)
	{
		uint width, height;
		FilterDepthTexture.GetDimensions(width, height);
		uint2 logical = (uint2)(input.position.xy * LogicalSize / float2(width, height));
		uint2 address = GsFilterDepthAddress(logical);
		int2 location = (int2)((float2(address) + 0.5) * float2(width, height) / LogicalSize);
		uint3 bytes = (uint3)round(FilterDepthTexture.Load(int3(location, 0)).rgb * 255.0);
		uint destination = bytes.r | (bytes.g << 8u) | (bytes.b << 16u);
		if (!GsFilterDepthPasses(GsFilterPackDepth(input.position.z), destination,
			FilterDepthFunction)) discard;
	}
	/* screen_filter_create_upload (0x2402B8) draws system texture 9, whose
	   TEX0 is the active PSMZ24 page, into the PSMZ24 FRAME page at 0x1c0.
	   A D3D depth SRV is not a colour texture: preserve the PS2 depth byte
	   packing in the host's PSMCT32 alias. The sorted tail then reads the
	   same 0x1c0 page as ZBUF, undoing that block-index xor above. */
	if (ScreenFilterMode == 1)
	{
		uint width;
		uint height;
		DirectTexture.GetDimensions(width, height);
		int2 colourLocation = int2(input.position.xy *
			float2(2.0 * LogicalSize.x / width, 2.0 * LogicalSize.y / height));
		uint2 zLocation = GsFilterDepthAddress((uint2)colourLocation);
		int2 sourceLocation = int2((float2(zLocation) + 0.5) *
			float2(width / LogicalSize.x, height / LogicalSize.y));
		sourceLocation = clamp(sourceLocation, int2(0, 0),
			int2(width - 1, height - 1));
		float sourceDepth = DirectTexture.Load(int3(sourceLocation, 0)).r;
		uint depth = GsFilterPackDepth(sourceDepth);
		return float4(float3(depth & 255, (depth >> 8) & 255,
			(depth >> 16) & 255) / 255.0, 128.0 / 255.0);
	}
	float4 result = input.color;
	if (UseTexture != 0.0)
	{
		float4 texel = GsResolveTextureAlpha(
			DirectTexture.Sample(DirectSampler, input.uv), TextureAlpha);
		if (TextureFunction == 0)
		{
			float4 modulated = SourceContribution != 0 ? GsModulate(texel, input.color) :
				saturate(texel * input.color * 2.0);
			result.rgb = modulated.rgb;
			result.a = TextureAlpha != 0 ? modulated.a : input.color.a;
		}
		else if (TextureFunction == 1)
		{
			result.rgb = TextureAlpha != 0 ?
				lerp(input.color.rgb, texel.rgb, texel.a) : texel.rgb;
			result.a = input.color.a;
		}
		else
		{
			result.rgb = saturate(texel.rgb * input.color.rgb * 2.0 +
				input.color.a);
			result.a = TextureAlpha != 0 ?
				(TextureFunction == 2 ? saturate(texel.a + input.color.a) :
					texel.a) : input.color.a;
		}
	}
	result.rgb = lerp(result.rgb, FogColor.rgb, input.fog);
	result.rgb = lerp(result.rgb, float3(1.0, 1.0, 1.0), ForceRgbWhite);
	if (AlphaSelection != 0)
	{
		bool passes = GsAlphaPasses(result.a, AlphaFunction, AlphaReference);
		if ((AlphaSelection == 1 && !passes) ||
			(AlphaSelection == 2 && passes)) discard;
	}
	if (SourceContribution != 0) result.rgb = GsSourceContribution(result.rgb,
		result.a, SourceContribution);
	/* TEST uses raw alpha; only the subsequent blend consumes alpha/128. */
	result.a *= 2.0;
	return result;
}
