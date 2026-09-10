#ifndef GUY_SAVAGE_NATIVE_GS_COLOR_SHADER_H
#define GUY_SAVAGE_NATIVE_GS_COLOR_SHADER_H

#define GS_NATIVE_GS_COLOR_SHADER R"(
float4 GsResolveTextureAlpha(float4 texel, uint mode)
{
	/* Render targets hold the raw GS alpha byte, same as uploaded
	   textures, so nothing to rescale on the way back in. */
	return texel;
}
float4 GsModulate(float4 texel, float4 vertex)
{
	uint4 textureBytes = (uint4)floor(saturate(texel) * 255.0 + 0.5);
	uint4 vertexBytes = (uint4)floor(saturate(vertex) * 255.0 + 0.5);
	return min((textureBytes * vertexBytes) >> 7, 255u) / 255.0;
}
float3 GsSourceContribution(float3 color, float alpha, uint mode)
{
	uint3 colorBytes = (uint3)floor(saturate(color) * 255.0 + 0.5);
	uint alphaByte = (uint)floor(saturate(alpha) * 255.0 + 0.5);
	if ((mode & 4u) != 0) alphaByte = (mode >> 8) & 255u;
	uint3 product = colorBytes * alphaByte;
	// The GS signed shift rounds a negative product down, not toward zero.
	if ((mode & 3u) == 2) product += 127u;
	return (product >> 7) / 255.0;
}
bool GsAlphaPasses(float alpha, uint function, float reference)
{
	uint value = (uint)floor(saturate(alpha) * 255.0 + 0.5);
	uint limit = (uint)floor(saturate(reference) * 255.0 + 0.5);
	switch (function)
	{
	case 0: return false;
	case 1: return true;
	case 2: return value < limit;
	case 3: return value <= limit;
	case 4: return value == limit;
	case 5: return value >= limit;
	case 6: return value > limit;
	case 7: return value != limit;
	}
	return false;
}
)"

#endif
