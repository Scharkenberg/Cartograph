#include "Map.hlsli"
Texture2D atlas : register(t0);
SamplerState linearClamp : register(s0);
float4 main(float2 uv : TEXCOORD, float4 c : COLOR) : SV_Target
{
	// The distance to the letter's outline: 0.5 on it, more inside.
	const float d = atlas.Sample(linearClamp, uv).a;
	const float edge = max(fwidth(d), 0.004);
	const float ink = saturate((d - 0.5) / edge + 0.5), halo = saturate((d - 0.28) / edge + 0.5);
	return float4(lerp(color.rgb, c.rgb, ink), halo * c.a);
}
