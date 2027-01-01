#include "Map.hlsli"
float4 main(float2 across : ACROSS) : SV_Target
{
	const float d = length(across);
	return float4(color.rgb, color.a * saturate((1 - d) / max(fwidth(d), 0.0001)));
}
