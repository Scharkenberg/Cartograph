#include "Map.hlsli"
void main(int2 p : POSITION, uint4 q : DATA, out float3 at : AT, out float4 o : SV_Position)
{
	const float meters = ((float)q.x + 256 * (float)q.y) * 0.1;
	at = float3(p, meters * size.x);
	o = Project(p);
	o.xyw += float3(row0.w, row1.w, row2.w) * meters;
	o.z = o.w - size.y;
}
