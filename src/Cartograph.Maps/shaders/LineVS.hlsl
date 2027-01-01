#include "Map.hlsli"
void main(int2 p : POSITION, uint4 q : DATA, out float2 across : ACROSS, out float4 o : SV_Position)
{
	const float4 v = ((float4)q - 128) / 63;
	across = v.zw;
	o = Project(p + v.xy * size.x);
}
