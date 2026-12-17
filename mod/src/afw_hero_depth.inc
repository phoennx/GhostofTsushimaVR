static const char kCs[] =
    "cbuffer K : register(b0) { uint4 sz; float4 prm; };\n"   // sz = w, h; prm.x = the visible tolerance (relative)
    "Texture2D<float> TA : register(t0); Texture2D<float> TB : register(t1); RWTexture2D<uint> Z : register(u0); RWTexture2D<float4> LC : register(u1);\n"
    "[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {\n"
    "  if (id.x >= sz.x || id.y >= sz.y) return; float za = TA.Load(int3(id.xy, 0)); uint z = Z[id.xy]; float zs = asfloat(z & ~63u);\n"
    "  bool hv = za > 1e-7 && za <= 1.0 && za >= zs * (1.0 - prm.x);\n"   // a hero texel eye A sees: twin A at least as near as the scene (an occluder in front: not hero)
    // The replay and the scene can still disagree at a silhouette, for
    // instance when an uncalibrated draw falls on sky or a cutout edge.
    // Never publish a foreground tag with the parallax of that background.
    // Retain coverage bits, and leave agreed samples and occluders intact.
    "  if (hv && za * (1.0 - prm.x) > zs) z = (asuint(za) & ~63u) | (z & 31u);\n"
    // The marker temporarily borrowed bit 5. Reserve bit 6 only on
    // eligible, unoccluded world pixels. Leave hero depth bit-exact.
    "  bool fine = prm.y>0 && !hv && (z&31u)==0 && zs*1.81>prm.y && zs*.59<prm.y;\n"
    "  if (fine) z=(z&~64u) | ((z&32u)<<1u);\n"
    "  Z[id.xy] = (z & ~32u) | (hv ? 32u : 0u);\n"
    "  if (sz.z != 0u) { float zb = TB.Load(int3(id.xy, 0)); LC[id.xy] = float4(zb > 1e-7 ? zb : 0.0, 0.0, 0.0, 1.0); } }\n";
