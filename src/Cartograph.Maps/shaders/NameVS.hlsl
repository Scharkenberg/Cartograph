#include "Map.hlsli"
void main(float2 anchor : POSITION, float2 offset : OFFSET, float2 uv : TEXCOORD, uint4 q : DATA,
	out float3 uvOut : TEXCOORD, out float4 c : COLOR, out float4 o : SV_Position)
{
	const float2 turned = float2(offset.x * turn.x + offset.y * turn.y, offset.y * turn.x - offset.x * turn.y);
	const float2 at = lerp(offset, turned, (float)q.x);
	o = Project(anchor * size.x + size.yz);
	o.xy += at * turn.zw * o.w;
	uvOut = float3(uv, (float)q.z);
	c = palette[q.y];
	c.a *= lerp(1, size.w, (float)q.w);
}
