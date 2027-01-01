// Distance-field text edge: needs derivatives, which ps_4_0_level_9_3 has.
Texture2D glyphs; SamplerState linearClamp; float4 ink;
float4 main(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
	float d = glyphs.Sample(linearClamp, uv).a;
	float w = fwidth(d);
	return ink * smoothstep(0.75 - w, 0.75 + w, d);
}
