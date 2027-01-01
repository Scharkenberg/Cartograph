#include "Map.hlsli"
Texture2D atlas : register(t0);
SamplerState linearClamp : register(s0);
float4 main(float2 uv : TEXCOORD, float4 c : COLOR) : SV_Target
{
	// The distance to the letter's outline: 0.5 on it, more inside.
	const float d = atlas.Sample(linearClamp, uv).a;
	// How much the field changes over one pixel of the screen: 1/16 per pixel of the texture, which is 1024 wide. Taken from
	// the texture's scale and not from d, whose slope is uneven in thin strokes. A little less than a pixel looks crisper.
	const float edge = max(0.8 * 64 * max(length(ddx(uv)), length(ddy(uv))), 0.004);
	const float ink = saturate((d - 0.5) / edge + 0.5), halo = saturate((d - 0.28) / edge + 0.5);
	return float4(lerp(color.rgb, c.rgb, ink), halo * c.a);
}
