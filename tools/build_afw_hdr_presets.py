"""Build the paired AFW HDR10 presets from the same patches as the SDR programs."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
from pathlib import Path
import re
import subprocess
import sys
import tempfile

# All color decisions use the shared display signal. Keep the original PQ
# samples for output. Repacking an unmodified clipped sample can lose gamut.
LIGHT = """float3 shift=light.xyz*(torsoW*saturate(light.w/3.)/max(light.w,.001));
      [branch] if(any(shift!=0.)) {
        float3 code=afwDecision(c);
        float3 stepPQ=afwDecisionPack(code+shift)-afwDecisionPack(code);
        float limit=2.*max(abs(shift.x),max(abs(shift.y),abs(shift.z)));
        c=saturate(c+clamp(stepPQ,-limit,limit));
      }"""

# The SDR peak detector takes the maximum green from a 2x2 footprint.
# Rec.2020 -> Rec.709 mixes neighboring *channels*. Compute the green of
# each complete tap before reducing, not a grayscale proxy of the maximum.
PEAK = """float r3hdrPeakGreen(bool held,float2 uv) {
  float4 red=held?CB.GatherRed(S0,uv):CA.GatherRed(S0,uv);
  float4 green=held?CB.GatherGreen(S0,uv):CA.GatherGreen(S0,uv);
  float4 blue=held?CB.GatherBlue(S0,uv):CA.GatherBlue(S0,uv);
  float peak=0.;
  [loop] for(int i=0;i<4;++i)
    peak=max(peak,afwDecision(float3(red[i],green[i],blue[i])).g);
  return peak;
}
"""
RING = """        bool older=dot(was-now,float3(54,183,19))>0.;
        float2 center=older?cH.su:cF.su;
        bool outside=!older && (!cF.have || any(cF.su<0.) || any(cF.su>=1.));
        float top=outside?0.:r3hdrPeakGreen(older,center);
        float ring=0.;
        [loop] for(int i=0;i<4 && top-ring>=12./255.;++i) {
          float2 offset=float2((i&1)?5.:-5.,(i&2)?5.:-5.)/sz.xy;
          ring=max(ring,r3hdrPeakGreen(older,center+offset));
        }
        if(top-ring<12./255.)c=afwDecisionLerp(c,own,.7,now,was);"""

def adapt(data, name):
    code = data.decode("utf-8")

    def replace(before, after, expected=1):
        nonlocal code
        if code.count(before) != expected:
            raise ValueError(f"{name} HDR adaptation has stale context: {before[:72]}")
        code = code.replace(before, after)

    # The two named conditions select the paired geometry and branch hints.
    # Explicitly leave #ifdef/#ifndef AFW_R3_SDR in afwPQ and afwDisplay
    # alone, so both signs of the paper-white word retain the shared logic.
    replace("defined(AFW_R3_SDR) && defined(__SHADER_TARGET_MAJOR)",
            "defined(AFW_R3_HDR_PRESET) && defined(__SHADER_TARGET_MAJOR)", 2)
    code = code.replace("AFW_R3_SDR_COMMON", "AFW_R3_HDR_COMMON")
    replace("// Exact cost reductions for the paired-grip SDR SM6 resolves only (material",
            "// Paired-grip HDR SM6 resolves only (material")
    replace("The host selects them on complete ownership. HDR, SM5,",
            "The host selects them on complete ownership. SM5,")
    replace("// Only the measured SDR SM6 resolve variants use the additional\n"
            "// branch hints. Keep SM5, HDR and diagnostic programs unchanged.",
            "// Share the paired geometry specializations in this isolated HDR preset.")
    if name == "siPerf75":
        replace("c=dot(own,y)>dot(c,y)?afwDecisionLerp(c,own,.5):own;",
                "float3 was=afwDecision(own),now=afwDecision(c);\n"
                "      c=dot(was,y)>dot(now,y)?afwDecisionLerp(c,own,.5,now,was):own;")
    elif name in ("siQual85", "siBal78"):
        for mix in ("lerp(c,r3plain(true,ownUV),ownW)", "lerp(c,ownLate,ownFade)",
                    "lerp(even,r3plain(true,from),weight)",
                    "lerp(even,fell>0. ? c:r3plain(true,cH.su),F.w/(F.z+F.w))"):
            replace(mix, mix.replace("lerp(", "afwDecisionLerp("))
        replace("c=afwDecisionPack(afwDecision(c)+light.xyz*(torsoW*saturate(light.w/3.)/max(light.w,.001)));", LIGHT)
        marker = "float3 afwDecisionPack(float3 color) {"
        replace(marker, PEAK + marker)
        first = code.index("        // Stability's stSpareB: raw green")
        last = code.index("c=afwDecisionLerp(c,own,.7,now,was);", first)
        replace(code[first:last+len("c=afwDecisionLerp(c,own,.7,now,was);")], RING)
    else:
        raise ValueError("Unknown HDR preset " + name)
    # Blend the new seam and moving steel corrections in the same display
    # space used by SDR. Leave direct source samples in their original PQ.
    replace("c=.5*(r3plain(wb,wu)+r3plain((bits&16u)!=0u,float2(ou,ov)));",
            "c=afwDecisionLerp(r3plain(wb,wu),r3plain((bits&16u)!=0u,float2(ou,ov)),.5);")
    if name == "siQual85":
        replace("lerp(c,r3plain(true,float2(bladeX,bladeY)),bladeW)",
                "afwDecisionLerp(c,r3plain(true,float2(bladeX,bladeY)),bladeW)")
    if name == "siPerf75":
        replace("lerp(c,r3plain(true,float2(ownX,ownY)),ownW)",
                "afwDecisionLerp(c,r3plain(true,float2(ownX,ownY)),ownW)")
        replace("lerp(c,ownLate,ownFade)", "afwDecisionLerp(c,ownLate,ownFade)")
    for guard in ("#ifndef AFW_R3_SDR\n    if (aR0.w>=40.0) return eyeHDR(float4(c,1),aR0.w).rgb;",
                  "return abs(aR0.w)>=40.;", "#define AFW_R3_PAIR_FAST 1"):
        if guard not in code:
            raise ValueError("Missing HDR condition " + guard)
    return code.encode("utf-8")

def hdr_flags(flags):
    if flags.count("AFW_R3_SDR=1") != 1:
        raise ValueError("Unexpected AFW source definition")
    out = tuple("AFW_R3_HDR_PRESET=1" if f == "AFW_R3_SDR=1" else f for f in flags)
    if any("SDR" in f for f in out):
        raise ValueError("Unexpected SDR macro in HDR compilation")
    return out

def generate(presets, folder, compiler, dxc, workers):
    key = presets.prepare(folder, presets.source(compiler, folder))
    if len(presets.SLOTS) != 8:
        raise ValueError("Expected eight paired AFW slots")
    for name in presets.PRESETS:
        path = folder/name/"source.hlsl"
        path.write_bytes(adapt(path.read_bytes(), name))

    def compile_one(job):
        name, slot = job
        target = folder/name
        args = [dxc, "-T", "ps_6_0", "-HV", "2016", "-E", "ps3", "-O3",
                "-Fo", f"{slot}.bin", "-Qstrip_debug", "-Qstrip_reflect"]
        for flag in hdr_flags(presets.flags_for(slot)):
            args += ["-D", flag]
        subprocess.run(args+["source.hlsl"], cwd=target, check=True)
        blob = (target/f"{slot}.bin").read_bytes()
        presets.base.validate(blob, "ps_6_0")
        print(name, slot, len(blob), hashlib.sha256(blob).hexdigest(), flush=True)

    with ThreadPoolExecutor(max_workers=workers) as pool:
        list(pool.map(compile_one, ((n,i) for n in presets.PRESETS for i in presets.slots_for(n))))
    header = presets.generate(folder, key)
    header = header.replace(b"tools/build_afw_presets.py", b"tools/build_afw_hdr_presets.py")
    header = header.replace(b"kPresetBaseHash", b"kHdrPresetBaseHash")
    header = header.replace(b"kPresetPrograms", b"kHdrPresetPrograms")
    for name in presets.PRESETS:
        symbol = name.encode("ascii")+b"_"
        header = header.replace(b"k_"+symbol, b"k_hdr_"+symbol)
    if header.count(b"static const unsigned char k_hdr_") != sum(len(presets.slots_for(n)) for n in presets.PRESETS):
        raise ValueError("Invalid HDR preset table")
    return header

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--dxc", type=Path, required=True)
    parser.add_argument("--compiler", type=Path, required=True)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--work", type=Path, help="keep files in this fresh build directory")
    parser.add_argument("--workers", type=int, default=4)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    root = args.root.resolve()
    sys.path.insert(0, str(root/"tools"))
    import build_afw_presets as presets
    if presets.SRC.resolve() != (root/"mod/src").resolve():
        raise ValueError("Unexpected AFW source root")
    out = args.output or presets.SRC/"afw_hdr_preset_cache.inc"
    def build(folder):
        return generate(presets, folder, args.compiler.resolve(), args.dxc.resolve(), args.workers)
    if args.work:
        args.work.mkdir(parents=True, exist_ok=True)
        data = build(args.work.resolve())
    else:
        with tempfile.TemporaryDirectory() as tmp:
            data = build(Path(tmp))
    if args.check:
        if data != out.read_bytes():
            raise SystemExit("HDR preset cache mismatch")
    else:
        temp = out.with_suffix(".tmp")
        temp.write_bytes(data)
        temp.replace(out)
    print("HDR preset cache", out, len(data), hashlib.sha256(data).hexdigest())

if __name__ == "__main__":
    main()
