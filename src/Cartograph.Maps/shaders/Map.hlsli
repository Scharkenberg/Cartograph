// Everything runs at Direct3D feature level 9_3, the level of the Lumia 430 and 520.
cbuffer Draw : register(b0)
{
	float4 row0, row1, row2;  // to clip space x, y, w. Walls: the fourth column is what a meter of height adds
	float4 color;             // line color; for names the halo's
	float4 size;              // line: x = half width in tile units. Walls: x = tile units to a meter, y = nearest depth. Names: x = scale, yz = shift of the anchors, w = how much of the fresh ones is there
	float4 turn;              // names: cos and sin of the turn since they were placed, pixel to clip x and y
	float4 palette[36];       // fills, or the colors of names
};

float4 Project(float2 p)
{
	const float3 q = float3(p, 1);
	const float w = dot(row2.xyz, q);
	return float4(dot(row0.xyz, q), dot(row1.xyz, q), 0.5 * w, w);
}
