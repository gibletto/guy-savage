#ifndef GUY_SAVAGE_NATIVE_FILTER_DEPTH_SHADER_H
#define GUY_SAVAGE_NATIVE_FILTER_DEPTH_SHADER_H

#define GS_NATIVE_FILTER_DEPTH_SHADER R"(
uint GsFilterPackDepth(float depth)
{
	if (depth <= 0.0) return 0u; // the native and PS2 cleared depth
	return (uint)(4096.0 + saturate(depth) * 16769024.0);
}
uint2 GsFilterDepthAddress(uint2 location)
{
	// PSMCT32 and PSMZ24 differ by block index xor 24 within a 64x32 page.
	return location ^ uint2(32u, 16u);
}
bool GsFilterDepthPasses(uint source, uint destination, uint function)
{
	if (function == 0u) return false;
	if (function == 1u) return true;
	if (function == 2u) return source >= destination;
	return source > destination;
}
)"

#endif
