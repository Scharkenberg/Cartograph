#include "Map.hlsli"
float4 main(float3 at : AT) : SV_Target
{
	// Which way the side faces; x is east, y south, z up. The light comes from the southwest.
	const float3 n = normalize(cross(ddx(at), ddy(at)));
	return float4(color.rgb * (n.z > 0.5 ? 1 : 0.84 + 0.08 * dot(n.xy, float2(-0.8, 0.6))), 1);
}
