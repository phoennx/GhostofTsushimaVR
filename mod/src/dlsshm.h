// dlsshm.h - GoTVR 0.22.184 (R3-3 last step; guide trap 21; reopened from 4621105 / N-DLSS-M with audit 1921 notes 7-9): the drawn hero mask as
// DLSS's bias-current-colour mask (NVSDK_NGX_Parameter_DLSS_Input_Bias_Current_Color_Mask, R8 at render size, 1 = trust this frame's colour).
// gotvr.ini dlss_hero_bias, default 0 (no default changes without a capture number); near.txt "hbias N" live:
//   0 off;
//   1 the guide's rule - this tick's hero texels (twin A, nhero.h: Jin's batches drawn again on this eye's depth raster), no dilation;
//   2 1 + the trail band: where this eye's previous mask was, carried along the vectors DLSS is given to where that history lands now, minus
//     this tick's hero (audit 1921 note 8b: the texels the hand just left) - only when the vectors are mvfix's own (a known state);
//   3 / 4 research: 2 on the left / right eye only (the other eye is the control inside one capture);
//   5 the negative control (audit 1921 note 8c): the mask all 1, bias current colour everywhere.
//     This optional NGX input is not a guaranteed history reset; verify its effect in captures.
// The occlusion test (twin A at least as near as the scene depth DLSS is given) needs that depth at the twin's size; a depth of another size is
// REFUSED (no mask: audit 1921 note 7), its size / format logged once. The twins are read under nh::lk (shared; note 9). The beat line logs
// per-10 s differences (note 9: the GPU counters are cumulative u32s).
namespace hbm {
static std::atomic<int> mode{0}; static int iniMode = 0;
static ID3D12Device *dev = nullptr; static ID3D12RootSignature *rs = nullptr; static ID3D12PipelineState *pso = nullptr; static ID3D12DescriptorHeap *heap = nullptr; static u32 step = 0;
static bool tried = false, ready = false; static ID3D12Resource *mask[2] = {}, *prev[2][2] = {}, *stB = nullptr, *rbB = nullptr, *dummy = nullptr; static u32 *rbP = nullptr; static u32 mw = 0, mh = 0;
static D3D12_RESOURCE_STATES maskSt[2] = {D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS}; static bool prevValid[2] = {false, false}; static int prevCur[2] = {0, 0};   /* ping-pong: prev[e][prevCur] holds the newest mask */
static std::atomic<u64> nEval{0}, nSet{0}, nOff{0}, nNoTwin{0}, nOtherEye{0}, nOldTick{0}, nSize{0}, nNoInit{0}, nNoOccl{0}, nSetFail{0}, nNoPrev{0}, nBadParams{0}, nNoReproj{0}; static std::atomic<bool> sizeLogged{false}; static u32 setIdx = 0;
// The motion vectors cover two alternating renders of one eye. The
// previous raw mask must belong to exactly that render and camera history.
struct Prior {nh::RasterTag tag;float px[2];};
static Prior history[2]{};
static const char *kName = "DLSS.Input.Bias.Current.Color.Mask";
static const char kCs[] =
    "cbuffer K : register(b0) { uint4 sz; float4 prm; };\n"   // sz = w, h, stats/occlusion flags, mode; prm = tolerance, use previous, previous minus current jitter in pixels
    "Texture2D<float> TA : register(t0); Texture2D<float> ZS : register(t1); Texture2D<float> PO : register(t2); Texture2D<float2> MV : register(t3);\n"
    "RWTexture2D<unorm float> M : register(u0); RWTexture2D<unorm float> P : register(u1); RWBuffer<uint> ST : register(u2);\n"
    "bool hero(int2 p) { float za = TA.Load(int3(p, 0)); if (!(za > 1e-7)) return false; if ((sz.z & 2u) == 0u) return true; float zs = ZS.Load(int3(p, 0)); return za >= zs * (1.0 - prm.x); }\n"
    "[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {\n"
    "  if (id.x >= sz.x || id.y >= sz.y) return; int2 mx = int2(sz.xy) - 1;\n"
    "  float c = hero(int2(id.xy)) ? 1.0 : 0.0;\n"   // audit 1921 note 8b: no dilation
    "  float pv = 0.0; if (prm.y > 0.5) { float2 mv = MV.Load(int3(id.xy, 0)); int2 q = int2(floor(float2(id.xy) + 0.5 - mv * float2(sz.xy) + prm.zw));\n"   // mvfix's vectors: this - previous in uv; the history at p came from p - mv
    "    if (all(q >= 0) && all(q <= mx)) pv = PO.Load(int3(q, 0)); }\n"
    "  float trail = (pv > 0.5 && c < 0.5) ? 1.0 : 0.0; float m = sz.w == 5u ? 1.0 : sz.w == 1u ? c : max(c, trail); M[id.xy] = m; P[id.xy] = c;\n"
    "  if ((sz.z & 1u) != 0u && ((id.x | id.y) & 7u) == 0u) { uint o; InterlockedAdd(ST[0], 1u, o); if (c > 0.5) InterlockedAdd(ST[1], 1u, o); if (m > 0.5) InterlockedAdd(ST[2], 1u, o); if (trail > 0.5) InterlockedAdd(ST[3], 1u, o);\n"
    "    if (TA.Load(int3(id.xy, 0)) > 1e-7) InterlockedAdd(ST[4], 1u, o); } }\n";   // 1 texel in 8 x 8: sampled, hero now, masked, the trail band (hero before, not now), twin A drawn at all
static void barrier(ID3D12GraphicsCommandList *gl, ID3D12Resource *r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) { if (a == b || !r) return; D3D12_RESOURCE_BARRIER br{}; br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; br.Transition.pResource = r; br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; br.Transition.StateBefore = a; br.Transition.StateAfter = b; gl->ResourceBarrier(1, &br); }
static DXGI_FORMAT srvOfDepth(DXGI_FORMAT f) { switch (f) { case DXGI_FORMAT_R32G8X24_TYPELESS: case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: return DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; case DXGI_FORMAT_D32_FLOAT: return DXGI_FORMAT_R32_FLOAT; case DXGI_FORMAT_R32_TYPELESS: case DXGI_FORMAT_R32_FLOAT: return DXGI_FORMAT_R32_FLOAT;
    case DXGI_FORMAT_R24G8_TYPELESS: return DXGI_FORMAT_R24_UNORM_X8_TYPELESS; case DXGI_FORMAT_R16_TYPELESS: case DXGI_FORMAT_R16_UNORM: return DXGI_FORMAT_R16_UNORM; default: return DXGI_FORMAT_UNKNOWN; } }
static void loadCfg() { wchar_t ini[MAX_PATH]; swprintf(ini, MAX_PATH, L"%ls\\gotvr.ini", g_dir); wchar_t q[16];
    if (!GetPrivateProfileStringW(L"gotvr", L"dlss_hero_bias", L"", q, 16, ini)) WritePrivateProfileStringW(L"gotvr", L"dlss_hero_bias", L"0", ini);
    iniMode = GetPrivateProfileIntW(L"gotvr", L"dlss_hero_bias", 0, ini); if (iniMode < 0 || iniMode > 5) iniMode = 0; mode = iniMode;
    logf("DLSSHM: the hero mask as DLSS's bias-current-colour mask %s (dlss_hero_bias %d)", iniMode ? "ON" : "off", iniMode); }
static bool tex(ID3D12Resource *&r, u32 w, u32 h, DXGI_FORMAT f, D3D12_RESOURCE_STATES st) { D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = f; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    return SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, st, nullptr, IID_PPV_ARGS(&r))); }
static bool init(ID3D12Device *d) {
    if (ready) return true; if (tried) return false; tried = true; dev = d;
    HMODULE dc = LoadLibraryW(L"d3dcompiler_47.dll"); trans::FnCompile comp = dc ? (trans::FnCompile)(void *)GetProcAddress(dc, "D3DCompile") : nullptr;
    HMODULE d12 = GetModuleHandleW(L"d3d12.dll"); trans::FnSerialize ser = d12 ? (trans::FnSerialize)(void *)GetProcAddress(d12, "D3D12SerializeRootSignature") : nullptr;
    if (!comp || !ser) { logf("DLSSHM: d3dcompiler_47 / D3D12SerializeRootSignature not found - off"); return false; }
    ID3DBlob *bl = nullptr, *err = nullptr;
    if (FAILED(comp(kCs, sizeof kCs - 1, "dlsshm", nullptr, nullptr, "main", "cs_5_0", 0, 0, &bl, &err))) { logf("DLSSHM: shader compile failed (%s) - off", err ? (const char *)err->GetBufferPointer() : "?"); if (err) err->Release(); return false; }
    if (err) err->Release();
    D3D12_DESCRIPTOR_RANGE rg[2]{}; rg[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; rg[0].NumDescriptors = 4; rg[0].OffsetInDescriptorsFromTableStart = 0; rg[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV; rg[1].NumDescriptors = 3; rg[1].OffsetInDescriptorsFromTableStart = 4;
    D3D12_ROOT_PARAMETER rp[2]{}; rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; rp[0].Constants.Num32BitValues = 8; rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[1].DescriptorTable.NumDescriptorRanges = 2; rp[1].DescriptorTable.pDescriptorRanges = rg; rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC rd{}; rd.NumParameters = 2; rd.pParameters = rp; ID3DBlob *sg = nullptr, *e2 = nullptr;
    if (FAILED(ser(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sg, &e2)) || FAILED(d->CreateRootSignature(0, sg->GetBufferPointer(), sg->GetBufferSize(), IID_PPV_ARGS(&rs)))) {
        logf("DLSSHM: root signature failed (%s) - off", e2 ? (const char *)e2->GetBufferPointer() : "?"); if (sg) sg->Release(); if (e2) e2->Release(); bl->Release(); rs = nullptr; return false; }
    sg->Release(); D3D12_COMPUTE_PIPELINE_STATE_DESC cd{}; cd.pRootSignature = rs; cd.CS = {bl->GetBufferPointer(), bl->GetBufferSize()}; const HRESULT hr = d->CreateComputePipelineState(&cd, IID_PPV_ARGS(&pso)); bl->Release();
    if (FAILED(hr)) { logf("DLSSHM: pipeline failed 0x%08lx - off", (unsigned long)hr); pso = nullptr; return false; }
    D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; hd.NumDescriptors = 8 * 7; hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(d->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap)))) { logf("DLSSHM: descriptor heap failed - off"); heap = nullptr; return false; }
    step = d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    auto buf = [&](D3D12_HEAP_TYPE ht, UINT64 n, D3D12_RESOURCE_STATES st, D3D12_RESOURCE_FLAGS fl) { D3D12_HEAP_PROPERTIES hp{}; hp.Type = ht; D3D12_RESOURCE_DESC dd{}; dd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; dd.Width = n; dd.Height = 1; dd.DepthOrArraySize = 1; dd.MipLevels = 1; dd.SampleDesc.Count = 1; dd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; dd.Flags = fl;
        ID3D12Resource *r = nullptr; return SUCCEEDED(d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &dd, st, nullptr, IID_PPV_ARGS(&r))) ? r : nullptr; };
    stB = buf(D3D12_HEAP_TYPE_DEFAULT, 256, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS); rbB = buf(D3D12_HEAP_TYPE_READBACK, 256, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE);
    void *q = nullptr; if (rbB && SUCCEEDED(rbB->Map(0, nullptr, &q)) && q) { rbP = (u32 *)q; memset(rbP, 0, 256); }
    { D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC dd{}; dd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; dd.Width = 1; dd.Height = 1; dd.DepthOrArraySize = 1; dd.MipLevels = 1; dd.Format = DXGI_FORMAT_R32_FLOAT; dd.SampleDesc.Count = 1;
      if (FAILED(d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &dd, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&dummy)))) dummy = nullptr; }
    if (!stB || !rbP || !dummy) { logf("DLSSHM: buffers failed - off"); return false; }
    ready = true; logf("DLSSHM: ready"); return true; }
static D3D12_RESOURCE_STATES prevSt[2][2] = {};
static bool sized(u32 w, u32 h) {
    if (mask[0] && mw == w && mh == h) return true;
    for (int e = 0; e < 2; e++) { if (mask[e]) { taa::bury(mask[e]); mask[e] = nullptr; } for (int q = 0; q < 2; q++) { if (prev[e][q]) { taa::bury(prev[e][q]); prev[e][q] = nullptr; } prevSt[e][q] = D3D12_RESOURCE_STATE_UNORDERED_ACCESS; } prevValid[e] = false; maskSt[e] = D3D12_RESOURCE_STATE_UNORDERED_ACCESS; }
    mw = mh = 0; for (int e = 0; e < 2; e++) if (!tex(mask[e], w, h, DXGI_FORMAT_R8_UNORM, D3D12_RESOURCE_STATE_UNORDERED_ACCESS) || !tex(prev[e][0], w, h, DXGI_FORMAT_R8_UNORM, D3D12_RESOURCE_STATE_UNORDERED_ACCESS) || !tex(prev[e][1], w, h, DXGI_FORMAT_R8_UNORM, D3D12_RESOURCE_STATE_UNORDERED_ACCESS)) { logf("DLSSHM: the masks %ux%u failed", w, h); return false; }
    mw = w; mh = h; logf("DLSSHM: masks %ux%u (R8) per eye, two previous each", w, h); return true; }
// struct Tok: declared in gotvr.cpp before the evaluate hook
typedef int (*FnGetR)(void *, const char *, ID3D12Resource **); typedef void (*FnSetR)(void *, const char *, ID3D12Resource *);
static bool getImg(void *params, void **vt, const char *key, ID3D12Resource *&out, bool sl) {
    if (!sl) return vt[9] && ((FnGetR)vt[9])(params, key, &out) == 1;
    typedef int (*FnGetV)(void *, const char *, void **);
    void *p = nullptr;
    if (!vt[8] || ((FnGetV)vt[8])(params, key, &p) != 1) return false;
    out = static_cast<ID3D12Resource *>(p);
    return true;
}
static void setImg(void *params, void **vt, const char *key, ID3D12Resource *img, bool sl) {
    if (!sl) { if (vt[1]) ((FnSetR)vt[1])(params, key, img); }
    else if (vt[0]) { typedef void (*FnSetV)(void *, const char *, void *); ((FnSetV)vt[0])(params, key, static_cast<void *>(img)); }
}
// the evaluate (render thread), right before oNgxEval for eye e
static Tok before(void *cmd, void *params, int e, bool mvOurs, bool sl = false) {   // mvOurs: the "MotionVectors" parameter is mvfix's own output (NON_PIXEL_SHADER_RESOURCE, this - previous in uv)
    Tok t; const int md = mode.load(); if (e < 0 || e > 1) return t; nEval++;
    if (!md || (md == 3 && e != 0) || (md == 4 && e != 1)) { nOff++; prevValid[e] = false; return t; }   // research 3 / 4: the left / right eye only (a paired A/B inside one capture)
    if (!cmd || !params || !readable(params, 8)) { nBadParams++; return t; } void **vt = *(void ***)params; if (!vt || !readable(vt, 16 * 8)) { nBadParams++; return t; }
    ID3D12GraphicsCommandList *gl = (ID3D12GraphicsCommandList *)cmd;
    // The private depth's write state and the sampled output's graphics
    // state both require a DIRECT list. Never transition either on compute.
    if(gl->GetType()!=D3D12_COMMAND_LIST_TYPE_DIRECT){nBadParams++;prevValid[e]=false;return t;}
    if (!ready) { ID3D12Device *d = nullptr; if (FAILED(gl->GetDevice(IID_PPV_ARGS(&d))) || !d) { nNoInit++; return t; } const bool ok = init(d); d->Release(); if (!ok) { nNoInit++; return t; } }
    AcquireSRWLockShared(&nh::lk);   // audit 1921 note 9: the twins are replaced under nh::lk by the batch jobs
    struct Un { ~Un() { ReleaseSRWLockShared(&nh::lk); } } un;
    if (!nh::twOk.load() || !nh::twin[1]) { nNoTwin++; prevValid[e] = false; return t; }
    if (nh::repFrame.load() != frameCtr()) { nOldTick++; prevValid[e] = false; return t; }   // no hero draw this tick (AER, a probe tick, no set)
    if (nh::eyeA != e) { nOtherEye++; prevValid[e] = false; return t; }
    const u32 w = (u32)nh::twDesc.Width, h = nh::twDesc.Height;
    ID3D12Resource *zs = nullptr; getImg(params, vt, "Depth", zs, sl);
    DXGI_FORMAT zf = DXGI_FORMAT_UNKNOWN;
    if (zs) { const D3D12_RESOURCE_DESC zd = zs->GetDesc();
        if (zd.Width != w || zd.Height != h) { if (!sizeLogged.exchange(true)) logf("DLSSHM: DLSS's depth is %llux%u (format %d), the twin %ux%u - refused, no mask (audit 1921 note 7)", (unsigned long long)zd.Width, zd.Height, (int)zd.Format, w, h); nSize++; prevValid[e] = false; return t; }
        zf = srvOfDepth(zd.Format); if (zf == DXGI_FORMAT_UNKNOWN && !sizeLogged.exchange(true)) logf("DLSSHM: DLSS's depth format %d has no view here - the mask without the occlusion test", (int)zd.Format); }
    if (zf == DXGI_FORMAT_UNKNOWN) nNoOccl++;
    if (md == 5) zf = DXGI_FORMAT_UNKNOWN;   // the negative control: all 1 - no test needed
    if (!sized(w, h)) { nSize++; return t; }
    ID3D12Resource *mv = nullptr; const bool wantPrev = md == 2 || md == 3 || md == 4; if (wantPrev && mvOurs) getImg(params, vt, "MotionVectors", mv, sl);
    if (wantPrev && !mv) nNoReproj++;
    const auto& tag=nh::rasterTag;
    const float x=nh::rasterA[0]*w*.5f,y=-nh::rasterA[1]*h*.5f;
    const bool current=tag.known && !tag.fixed && tag.frame==nh::repFrame.load() &&
        afw_source_view::validOffset(x,y) && zf!=DXGI_FORMAT_UNKNOWN;
    const Prior& old=history[e];
    bool usePrev=wantPrev && mv && current && prevValid[e] &&
        tag.frame-old.tag.frame==2u && tag.phase==old.tag.phase &&
        tag.epoch==old.tag.epoch && tag.cut==old.tag.cut;
    if(usePrev) {
        const auto d=mv->GetDesc();
        usePrev=d.Dimension==D3D12_RESOURCE_DIMENSION_TEXTURE2D && d.Width==w && d.Height==h &&
            d.SampleDesc.Count==1 && d.DepthOrArraySize==1 &&
            (d.Format==DXGI_FORMAT_R16G16_FLOAT || d.Format==DXGI_FORMAT_R16G16_TYPELESS);
    }
    if(wantPrev && mv && !usePrev) nNoPrev++;
    const int rd = prevCur[e], wr = 1 - rd;   // read the newest previous, write this one into the other
    const u32 set = (setIdx++ % 8) * 7; D3D12_CPU_DESCRIPTOR_HANDLE h0 = heap->GetCPUDescriptorHandleForHeapStart(); h0.ptr += (SIZE_T)set * step; auto at = [&](u32 i) { D3D12_CPU_DESCRIPTOR_HANDLE hh = h0; hh.ptr += (SIZE_T)i * step; return hh; };
    D3D12_SHADER_RESOURCE_VIEW_DESC sv{}; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = 1;
    sv.Format = nh::srvFmt; dev->CreateShaderResourceView(nh::twin[1], &sv, at(0));
    if (zf != DXGI_FORMAT_UNKNOWN) { sv.Format = zf; dev->CreateShaderResourceView(zs, &sv, at(1)); } else { sv.Format = DXGI_FORMAT_R32_FLOAT; dev->CreateShaderResourceView(dummy, &sv, at(1)); }
    sv.Format = DXGI_FORMAT_R8_UNORM; dev->CreateShaderResourceView(prev[e][rd], &sv, at(2));
    if (usePrev) { sv.Format = DXGI_FORMAT_R16G16_FLOAT; dev->CreateShaderResourceView(mv, &sv, at(3)); } else { sv.Format = DXGI_FORMAT_R32_FLOAT; dev->CreateShaderResourceView(dummy, &sv, at(3)); }
    D3D12_UNORDERED_ACCESS_VIEW_DESC uv{}; uv.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; uv.Format = DXGI_FORMAT_R8_UNORM; dev->CreateUnorderedAccessView(mask[e], nullptr, &uv, at(4)); dev->CreateUnorderedAccessView(prev[e][wr], nullptr, &uv, at(5));
    D3D12_UNORDERED_ACCESS_VIEW_DESC ub{}; ub.ViewDimension = D3D12_UAV_DIMENSION_BUFFER; ub.Format = DXGI_FORMAT_R32_UINT; ub.Buffer.NumElements = 16; dev->CreateUnorderedAccessView(stB, nullptr, &ub, at(6));
    barrier(gl, nh::twin[1], nh::twinState, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); barrier(gl, mask[e], maskSt[e], D3D12_RESOURCE_STATE_UNORDERED_ACCESS); maskSt[e] = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    barrier(gl, prev[e][rd], prevSt[e][rd], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); prevSt[e][rd] = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    barrier(gl, prev[e][wr], prevSt[e][wr], D3D12_RESOURCE_STATE_UNORDERED_ACCESS); prevSt[e][wr] = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    ID3D12DescriptorHeap *hs[1] = {heap}; gl->SetDescriptorHeaps(1, hs); gl->SetComputeRootSignature(rs); gl->SetPipelineState(pso);
    // Motion is in unjittered UV. Remove the current raster shift before
    // projecting back, then add the previous shift once on its own grid.
    float k[8]; u32 *ku=(u32*)k;ku[0]=w;ku[1]=h;ku[2]=zf!=DXGI_FORMAT_UNKNOWN ? 3u : 1u;
    ku[3]=(u32)(md==5?5:md==1?1:2);k[4]=.002f;k[5]=usePrev?1.f:0.f;
    k[6]=usePrev?old.px[0]-x:0.f;k[7]=usePrev?old.px[1]-y:0.f;
    gl->SetComputeRoot32BitConstants(0, 8, k, 0); D3D12_GPU_DESCRIPTOR_HANDLE g0 = heap->GetGPUDescriptorHandleForHeapStart(); g0.ptr += (UINT64)set * step; gl->SetComputeRootDescriptorTable(1, g0);
    gl->Dispatch((w + 7) / 8, (h + 7) / 8, 1);
    D3D12_RESOURCE_BARRIER ua[2]{}; ua[0].Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; ua[0].UAV.pResource = mask[e]; ua[1].Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; ua[1].UAV.pResource = prev[e][wr]; gl->ResourceBarrier(2, ua);
    barrier(gl, nh::twin[1], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, nh::twinState);
    barrier(gl, mask[e], D3D12_RESOURCE_STATE_UNORDERED_ACCESS, (D3D12_RESOURCE_STATES)(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)); maskSt[e] = (D3D12_RESOURCE_STATES)(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    barrier(gl, stB, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE); gl->CopyBufferRegion(rbB, 0, stB, 0, 64); barrier(gl, stB, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    prevValid[e]=current; prevCur[e]=wr; history[e]={tag,{x,y}};
    ID3D12Resource *was = nullptr; const bool hadOld = getImg(params, vt, kName, was, sl);
    setImg(params, vt, kName, mask[e], sl); ID3D12Resource *chk = nullptr;
    if (getImg(params, vt, kName, chk, sl) && chk == mask[e]) { t.set = true; t.was = hadOld ? was : nullptr; nSet++; } else nSetFail++;
    return t; }
static void after(void *params, const Tok &t, bool sl = false) { if (!t.set || !params) return; void **vt = *(void ***)params; setImg(params, vt, kName, t.was, sl); }
static void log10s() {
    static u64 lastAt = 0; const u64 now = GetTickCount64(); if (lastAt && now - lastAt < 9500) return; lastAt = now;   // called every second
    static u64 l[13]; const u64 c[13] = {nEval.load(), nSet.load(), nOff.load(), nNoTwin.load(), nOldTick.load(), nOtherEye.load(), nNoOccl.load(), nSize.load(), nNoInit.load(), nSetFail.load(), nNoPrev.load(), nBadParams.load(), nNoReproj.load()};
    u64 d[13]; for (int i = 0; i < 13; i++) { d[i] = c[i] - l[i]; l[i] = c[i]; }
    if (!d[0] && !mode.load()) return;
    static u32 g0[5]; u32 g[5]; for (int i = 0; i < 5; i++) { const u32 v = rbP ? rbP[i] : 0; g[i] = v - g0[i]; g0[i] = v; }   // audit 1921 note 9: per-10 s differences (u32 wrap safe)
    logf("   DLSSHM/10s: hero bias mode %d - evaluates %llu, mask set %llu | refused: off %llu, parameters unreadable %llu, no twin %llu, no hero draw this tick %llu, the other eye's twin %llu, depth size %llu, no pipeline %llu, set refused %llu | no occlusion test %llu, the trail without mvfix's vectors %llu, no previous %llu | sampled %u: hero %u (%.1f %%), masked %u (%.1f %%), the trail band %u, twin drawn %u",
         mode.load(), (unsigned long long)d[0], (unsigned long long)d[1], (unsigned long long)d[2], (unsigned long long)d[11], (unsigned long long)d[3], (unsigned long long)d[4], (unsigned long long)d[5], (unsigned long long)d[7], (unsigned long long)d[8], (unsigned long long)d[9],
         (unsigned long long)d[6], (unsigned long long)d[12], (unsigned long long)d[10], g[0], g[1], g[0] ? 100.0 * g[1] / g[0] : 0.0, g[2], g[0] ? 100.0 * g[2] / g[0] : 0.0, g[3], g[4]); }
} // namespace hbm
