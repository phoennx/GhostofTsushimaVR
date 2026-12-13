// The renderer keeps the original PSO. Select a private variant only for the
// exact captured particle programs when rendering stereo source views.
namespace stereoParticles {
#include "particle_spark_phase.inc"
#include "particle_rain_phase.inc"
using Resolve = ID3D12PipelineState *(*)(u8 *);
using Describe = void (*)(u8 *,u8 *,ID3D12RootSignature *,u8 *,D3D12_GRAPHICS_PIPELINE_STATE_DESC *);
static Resolve resolveNative = nullptr;

static constexpr u8 sparkVertexHash[16] = {0x8c,0x2b,0xc6,0xa5,0x96,0x55,0xd1,0xa2,0x24,0xd2,0x9c,0x5f,0x0a,0x09,0x9f,0x32};
static constexpr u8 sparkPixelHash[16] = {0xa2,0x66,0x8d,0x61,0xf6,0x9d,0x95,0xe4,0xcb,0xe1,0x73,0x8c,0xaa,0x63,0x09,0x88};
static constexpr u8 rainVertexHash[16] = {0x86, 0x48, 0x62, 0xb3, 0xc3, 0x3b, 0x8e, 0x4e, 0x5a, 0x74, 0xed, 0xd4, 0x2f, 0x6c, 0xa5, 0xc0};
static constexpr u8 rainPixelHash[16] = {0x18, 0x4f, 0xc8, 0x3d, 0xb8, 0xae, 0x2d, 0x60, 0x37, 0xb8, 0x53, 0xc9, 0x1c, 0xa4, 0x9a, 0xd6};
static constexpr u8 rainHullHash[16] = {0xea, 0xdb, 0xef, 0x62, 0xb8, 0xf2, 0xf7, 0x8b, 0x6f, 0xa2, 0xf5, 0xf5, 0x52, 0x6f, 0xb6, 0x40};
static constexpr u8 rainDomainHash[16] = {0xaa, 0x7d, 0xb5, 0xb0, 0xcf, 0x31, 0xc1, 0x63, 0x26, 0xc1, 0x9a, 0xc2, 0x74, 0xb1, 0xb6, 0x3c};
static bool matches(D3D12_SHADER_BYTECODE code,SIZE_T size,const u8 (&digest)[16]) {
    if(code.BytecodeLength!=size || !code.pShaderBytecode || !readable(code.pShaderBytecode,32)) return false;
    const auto *p=static_cast<const u8 *>(code.pShaderBytecode);
    u32 length=0;
    memcpy(&length,p+24,sizeof length);
    return length==size && !memcmp(p,"DXBC",4) && !memcmp(p+4,digest,sizeof digest);
}

// The verified graphics bind calls this factory with its actual context + 8.
// On return that context owns the returned PSO. Reusing the last RT bind on
// a recording thread could instead pair a draw with a different command list.
using BoundProgram=u8 *(*)(u8 *);
static BoundProgram nativeProgram=nullptr;
__attribute__((noinline)) static u8 *boundProgram(u8 *state) {
    const void *caller=__builtin_return_address(0);
    u8 *object=nativeProgram(state);
    if(caller!=g_base+GV_RVA(0x4f7f7b) || !taa::rainColor::enabled || !object || !state) return object;
    u8 *ctx=state-8;
    u8 *attachment=*reinterpret_cast<u8 **>(ctx+0x2c8);
    if(!attachment) return object;
    auto *record=rd<u8 *>(attachment+0x18);
    if(!record || record!=*reinterpret_cast<u8 **>(g_base+RVA_AA_OBJ+0x193b8)) return object;
    static constexpr u8 copyVs[16]={0x2a,0x88,0x09,0xb9,0x0b,0xc4,0x9b,0x41,0x67,0x1f,0x7b,0x55,0xa4,0x78,0xf0,0xaf};
    static constexpr u8 copyPs[16]={0x7c,0x7f,0xb0,0x80,0x10,0x5e,0x74,0xbc,0x84,0x13,0x25,0xf2,0x41,0xa3,0x82,0x38};
    const bool copy=*reinterpret_cast<u8 **>(object)==g_base+GV_RVA(0x111a150) &&
        *reinterpret_cast<u8 **>(state+0x120)==object &&
        matches(*reinterpret_cast<const D3D12_SHADER_BYTECODE *>(object+0xe8),2124,copyVs) &&
        matches(*reinterpret_cast<const D3D12_SHADER_BYTECODE *>(object+0xf8),2592,copyPs);
    taa::rainColor::writer(record,copy);
    return object;
}

static constexpr D3D12_INPUT_ELEMENT_DESC inputs[] = {
    {"TEXCOORD",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
    {"TEXCOORD",1,DXGI_FORMAT_R32G32B32_FLOAT,1,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
    {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,2,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
    {"TEXCOORD",2,DXGI_FORMAT_R10G10B10A2_UNORM,3,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
    {"TEXCOORD",3,DXGI_FORMAT_R32G32B32A32_SINT,4,0,D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA,0},
    {"TEXCOORD",4,DXGI_FORMAT_R32G32B32_FLOAT,4,0,D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA,0}
};
static bool sameInputs(const u8 *object) {
    // The native factory expands six packed eight-byte input records after
    // building the descriptor. Verify them before reusing this captured layout.
    if(object[0x2e]!=6) return false;
    const auto names=reinterpret_cast<const char *const *>(g_base+GV_RVA(0x1487ef0));
    for(unsigned i=0;i<6;++i) {
        const u8 *r=object+0x30+i*8;
        const auto &want=inputs[i];
        u32 packed=0;
        memcpy(&packed,r+4,sizeof packed);
        if(r[1]!=want.SemanticIndex || r[2]!=want.Format || r[3]!=want.InputSlot ||
           (packed&0x3fffffffu)!=want.AlignedByteOffset || ((packed>>30)&1u)!=want.InputSlotClass ||
           (packed>>31)!=want.InstanceDataStepRate) return false;
        const char *name=names[r[0]];
        const size_t size=strlen(want.SemanticName)+1;
        if(!name || !readable(name,size) || memcmp(name,want.SemanticName,size)) return false;
    }
    return true;
}

struct Variant {
    std::atomic<ID3D12PipelineState *> original{nullptr};
    ID3D12PipelineState *paired=nullptr;
};
// The native references pin the identities. A late asset reload cannot recycle
// a remembered pointer for different geometry. The cache is bounded per process.
static Variant cache[16];
static SRWLOCK cacheLock=SRWLOCK_INIT;

static ID3D12PipelineState *build(u8 *object,ID3D12PipelineState *original) {
    const auto vs=*reinterpret_cast<const D3D12_SHADER_BYTECODE *>(object+0xe8);
    const auto ps=*reinterpret_cast<const D3D12_SHADER_BYTECODE *>(object+0xf8);
    const bool spark=matches(vs,6748,sparkVertexHash) && matches(ps,5556,sparkPixelHash);
    const bool rain=matches(vs,4188,rainVertexHash) && matches(ps,12412,rainPixelHash);
    if(!spark && !rain) return nullptr;
    if(spark ? !sameInputs(object) : object[0x2e]!=0) return nullptr;
    auto *root=*reinterpret_cast<ID3D12RootSignature **>(g_base+GV_RVA(0x1cdf708));
    if(!root) return nullptr;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    static_assert(sizeof(desc)==0x290,"native graphics descriptor size");
    reinterpret_cast<Describe>(g_base+GV_RVA(0x50c210))(g_base+GV_RVA(0x1487990),object+0x20,root,object+0xe8,&desc);
    if(desc.pRootSignature!=root || desc.VS.pShaderBytecode!=vs.pShaderBytecode ||
       desc.PS.pShaderBytecode!=ps.pShaderBytecode || desc.GS.BytecodeLength ||
       desc.StreamOutput.NumEntries || desc.SampleDesc.Count!=1) return nullptr;
    if(spark) {
        if(desc.HS.BytecodeLength || desc.DS.BytecodeLength ||
           desc.PrimitiveTopologyType!=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE ||
           desc.NumRenderTargets!=6 || desc.RTVFormats[5]!=DXGI_FORMAT_R16G16B16A16_FLOAT) return nullptr;
        desc.InputLayout={inputs,6};
        desc.GS={sparkPhaseShader,sizeof sparkPhaseShader};
    } else {
        if(!matches(desc.HS,15852,rainHullHash) || !matches(desc.DS,12192,rainDomainHash) ||
           desc.PrimitiveTopologyType!=D3D12_PRIMITIVE_TOPOLOGY_TYPE_PATCH ||
           desc.NumRenderTargets!=1 || desc.RTVFormats[0]!=DXGI_FORMAT_R16G16B16A16_FLOAT ||
           desc.DSVFormat!=DXGI_FORMAT_D32_FLOAT_S8X24_UINT) return nullptr;
        // The native vertex shader generates four control points from the
        // instance and vertex IDs. Other materials in this PSO pass through.
        desc.InputLayout={nullptr,0};
        desc.GS={rainPhaseShader,sizeof rainPhaseShader};
    }
    desc.CachedPSO={};
    ID3D12Device *device=nullptr;
    if(FAILED(original->GetDevice(IID_PPV_ARGS(&device))) || !device) return nullptr;
    ID3D12PipelineState *paired=nullptr;
    const HRESULT hr=device->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(&paired));
    device->Release();
    const char *effect=spark?"fire sparks":"near rain";
    if(FAILED(hr)) { logf("STEREO PARTICLES: %s pipeline 0x%08lx, using native material",effect,(unsigned long)hr); return nullptr; }
    logf("STEREO PARTICLES: paired sampling ready for %s",effect);
    return paired;
}

static ID3D12PipelineState *resolve(u8 *object) {
    auto *original=resolveNative(object);
    if(!original || g_flatRender.load(std::memory_order_relaxed) ||
       *reinterpret_cast<u8 **>(object)!=g_base+GV_RVA(0x111a150)) return original;
    const auto vsBytes=*reinterpret_cast<const SIZE_T *>(object+0xf0);
    const auto psBytes=*reinterpret_cast<const SIZE_T *>(object+0x100);
    if((vsBytes!=6748 || psBytes!=5556) && (vsBytes!=4188 || psBytes!=12412)) return original;
    // AFW advances simulation at every source render. These geometry shaders
    // correct only the current draw's subpixel phase using its own view constants.
    // Never share particle state, origin or a previous tick's transform here.
    if(g_afw.load(std::memory_order_relaxed) && taa::rainColor::mode()!=3) return original;
    for(auto &v:cache) {
        auto *key=v.original.load(std::memory_order_acquire);
        if(key==original) return v.paired?v.paired:original;
        if(!key) break;
    }
    AcquireSRWLockExclusive(&cacheLock);
    ID3D12PipelineState *result=original;
    for(auto &v:cache) {
        auto *key=v.original.load(std::memory_order_relaxed);
        if(!key) {
            v.paired=build(object,original);
            original->AddRef();
            v.original.store(original,std::memory_order_release);
            key=original;
        }
        if(key==original) { if(v.paired) result=v.paired; break; }
    }
    ReleaseSRWLockExclusive(&cacheLock);
    return result;
}

static void install() {
    static const Sig boundaries[]={
        {"pipeline resolve",GV_RVA(0x501d60),"40 53 48 83 EC 20 48 83 B9 38 01 00 00 00 48 8B D9 75"},
        {"pipeline bind",GV_RVA(0x4f7f76),"E8 45 99 00 00 48 8B C8 E8 DD 9D 00 00"},
        {"graphics stages",GV_RVA(0x4f733f),(game_layout::updated ? "4C 8B 05 D2 D2 7F 01 4C 8D 89 E8 00 00 00" : "4C 8B 05 C2 83 7E 01 4C 8D 89 E8 00 00 00")},
        {"graphics description context",GV_RVA(0x4f7350),(game_layout::updated ? "48 8D 51 20 48 8D 44 24 30 48 8D 0D 30 58 FA 00 48 89 44 24 20" : "48 8D 51 20 48 8D 44 24 30 48 8D 0D 30 06 F9 00 48 89 44 24 20")},
        {"graphics description call",GV_RVA(0x4f7365),"E8 A6 4E 01 00"},
        {"graphics input layout",GV_RVA(0x4f739c),(game_layout::updated ? "48 8D 84 24 C8 02 00 00 4C 8B C9 4C 8D 43 31 4C 8D 15 3E 5D FA 00" : "48 8D 84 24 C8 02 00 00 4C 8B C9 4C 8D 43 31 4C 8D 15 3E 0B F9 00")},
        {"graphics descriptor fields",GV_RVA(0x50c2c9),"48 89 1F 33 DB 48 8B 46 08 48 89 47 10"}
    };
    for(const auto &entry:boundaries) if(!checkSig(entry)) return;
    if(reinterpret_cast<void **>(g_base+GV_RVA(0x111a150))[1]!=g_base+GV_RVA(0x4f7320)) return;
    const auto status=MH_CreateHook(g_base+GV_RVA(0x501d60),(void *)resolve,(void **)&resolveNative);
    logf("STEREO PARTICLES: native material pipeline hook %s",MH_StatusToString(status));
    if(status==MH_OK) taa::rainColor::install((void *)boundProgram,(void **)&nativeProgram);
}
} // namespace stereoParticles

