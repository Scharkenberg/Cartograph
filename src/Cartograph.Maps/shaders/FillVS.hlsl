#include "Map.hlsli"
void main(int2 p : POSITION, uint4 q : DATA, out float4 c : COLOR, out float4 o : SV_Position)
{
	c = palette[q.x];
	o = Project(p);
}
