// Everything runs at Direct3D feature level 9_3, the level of the Lumia 430 and 520.
cbuffer Draw : register(b0)
{
	float4 row0, row1, row2;  // to clip space x, y, w
	float4 color;             // line color; for names the halo's
	float4 size;              // line: x = half width in tile units. Names: x = scale, yz = shift of the anchors
	float4 turn;              // names: cos and sin of the turn since they were placed, pixel to clip x and y
	float4 palette[6];        // fills, or the colors of names
};

float4 Project(float2 p)
{
	float3 const q = float3(p, 1);
	float const w = dot(row2.xyz, q);
	return float4(dot(row0.xyz, q), dot(row1.xyz, q), 0.5 * w, w);
}
