/* Shared by every GS program: the b0 constant block the C++ side fills as
   DirectShaderConstants, the two texture slots, and the vertex/pixel
   signatures the direct, EVM and MDB vertex stages all produce.

   Constant-buffer slots, once, for all five programs:
     b0 DirectConstants   b1 EvmJointConstants / MonoConstants
     b2 EvmInitConstants  b3 EvmLocalConstants
     b4 EvmDrawConstants  b5 MdbConstants                        */

cbuffer DirectConstants : register(b0)
{
	float2 LogicalSize;
	float ForceRgbWhite;
	float UseTexture;
	float AlphaReference;
	uint AlphaFunction;
	uint AlphaSelection;
	uint TextureFunction;
	uint TextureAlpha;
	uint PositionMode;
	uint ScreenFilterMode;
	uint SourceContribution;
	float4 FogColor;
	float4 FogParameters;
	uint UseFog;
	uint PrecomputedFog;
	uint ScanMask;
	uint PhysicalHeight;
	uint FilterDepthTest;
	uint FilterDepthFunction;
	uint2 FilterDepthPadding;
};
Texture2D DirectTexture : register(t0);
Texture2D FilterDepthTexture : register(t1);
SamplerState DirectSampler : register(s0);
struct VertexInput
{
	float4 position : POSITION;
	float2 uv : TEXCOORD0;
	float4 color : COLOR0;
	float fog : TEXCOORD1;
};
struct PixelInput
{
	float4 position : SV_Position;
	float2 uv : TEXCOORD0;
	float4 color : COLOR0;
	float fog : TEXCOORD1;
};
void ApplyGsScanMask(PixelInput input)
{
	if (ScanMask != 0u)
	{
		/* SCANMSK is expressed in logical GS scanlines, while SV_Position is
		   in the scaled native render target. */
		float physicalHeight = max(1.0, (float)PhysicalHeight);
		uint scanline = (uint)floor(input.position.y * LogicalSize.y /
			physicalHeight);
		if ((ScanMask & (1u << (scanline & 1u))) != 0u) discard;
	}
}
