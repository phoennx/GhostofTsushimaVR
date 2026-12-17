// The particle manager samples the game's previous world color through its own
// temporary SRV. Track which eye last wrote that color and which pixels the
// existing TAA copies actually saved (the slot number alone cannot tell us).
static bool sameShape(const D3D12_RESOURCE_DESC &a, const D3D12_RESOURCE_DESC &b);
namespace rainColor {
static bool enabled=false;
static bool readableBank=false;                 // protected by bcs
static particle_color::History ownership;       // protected by bcs
static std::atomic<bool> reported{false};
static const auto readState=static_cast<D3D12_RESOURCE_STATES>(
    D3D12_RESOURCE_STATE_COPY_SOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
    D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
static int mode() {
    return particle_color::route(g_cfg.xr==4 && !g_playFlat && !g_flatRender.load(std::memory_order_relaxed),
                                 sfActive(),g_afw.load(std::memory_order_relaxed)!=0,g_afwFixedEye!=0);
}
// The tag dies with the D3D object. A recycled COM address cannot inherit the
// old writer, and observing a source never pins an engine texture in VRAM.
static u64 backingIdentity(ID3D12Resource *resource) {
    static constexpr GUID key={0xb7ee6440,0x92c0,0x4592,{0xac,0xbc,0xdd,0x95,0x5b,0xa7,0x3e,0x2e}};
    u64 id=0;
    UINT size=sizeof id;
    const HRESULT hr=resource->GetPrivateData(key,&size,&id);
    if(SUCCEEDED(hr)) return size==sizeof id?id:0;
    if(hr!=DXGI_ERROR_NOT_FOUND ||
       BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&id),sizeof id,BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0 || !id) return 0;
    return SUCCEEDED(resource->SetPrivateData(key,sizeof id,&id))?id:0;
}
static bool observe(ID3D12Resource *native) {
    const int m=mode();
    u8 *cam=*reinterpret_cast<u8 **>(g_base+RVA_CAMA);
    const bool cut=!cam || !readable(cam+0x7d8,4) || *reinterpret_cast<const int *>(cam+0x7d8)!=0;
    const u64 id=m && !cut && native?backingIdentity(native):0;
    ownership.observe(id,m,cut,g_renderEpoch.load(std::memory_order_relaxed));
    return id!=0;
}
static u32 frame() { return *reinterpret_cast<volatile u32 *>(g_base+RVA_FRAMECTR); }
static int currentEye() {
    u8 *camera=*reinterpret_cast<u8 **>(g_base+RVA_CAMA);
    const int eye=g_camEye.load(std::memory_order_relaxed);
    if(!camera || (eye!=0 && eye!=1)) return -1;
    Rep packet;
    if(!repFor(camera,packet) || packet.eye!=eye) return -1;
    if(g_afw.load(std::memory_order_relaxed) && !packet.stamp.matches(temporalSample(camera,eye))) return -1;
    return eye;
}
static void writer(u8 *record,bool ownViewCopy) {
    if(!mode()) {
        // The native target can be overwritten in flat/menu or fixed-eye rendering.
        // Forget the old VR colors before a quick return to the same view.
        EnterCriticalSection(&bcs);
        if(ownership.mode) ownership={};
        LeaveCriticalSection(&bcs);
        return;
    }
    const int eye=ownViewCopy?currentEye():-1;
    EnterCriticalSection(&bcs);
    auto *native=nativeRec(record);
    if(observe(native)) ownership.written(eye,frame(),GetTickCount64());
    LeaveCriticalSection(&bcs);
}

// The particle read can precede the TAA hook that adopts a rotated backing.
// A previous eye copy is usable there only on the same device and at the exact
// same extent, format, sample count and mip layout.
static bool compatibleBacking(ID3D12Resource *native,ID3D12Resource *bank) {
    if(!sameShape(native->GetDesc(),bank->GetDesc())) return false;
    ID3D12Device *a=nullptr,*b=nullptr;
    const bool match=SUCCEEDED(native->GetDevice(IID_PPV_ARGS(&a))) && a &&
                     SUCCEEDED(bank->GetDevice(IID_PPV_ARGS(&b))) && a==b;
    if(b) b->Release();
    if(a) a->Release();
    return match;
}
using DescriptorIndex=u32 (*)(u8 *);
static DescriptorIndex original=nullptr;
__attribute__((noinline)) static u32 descriptor(u8 *rt) {
    const void *caller=__builtin_return_address(0);
    // The history patch belongs to this scene-colour call site alone.
    if (caller!=g_base+GV_RVA(0x74a497)) return original(rt);
    const u32 index=original(rt);
    if(!enabled || !mode() || !rt ||
       !index || index>=1000000u || !readable(rt+0x1c,4)) return index;
    u8 *source=g_base+RVA_AA_OBJ+0x193a8;
    u8 *record=resOf(rt);
    if(!record || record!=resOf(source)) return index;
    auto *native=nativeRec(record);
    const int eye=currentEye();
    ID3D12Resource *chosen=nullptr;
    EnterCriticalSection(&bcs);
    if(observe(native) && readableBank) {
        const int slot=ownership.forEye(eye,frame(),GetTickCount64());
        if(slot>=0 && hist.t[slot] && compatibleBacking(native,hist.t[slot])) {
            chosen=hist.t[slot]; chosen->AddRef();
        }
    }
    LeaveCriticalSection(&bcs);
    if(!chosen) return index;
    D3D12_SHADER_RESOURCE_VIEW_DESC desc{};
    using NativeView=void (*)(u8 *,D3D12_SHADER_RESOURCE_VIEW_DESC *,bool);
    reinterpret_cast<NativeView>(g_base+GV_RVA(0x4fc940))(rt,&desc,*reinterpret_cast<u32 *>(record+0x40)==0x14);
    u32 result=index;
    ID3D12Device *device=nullptr;
    if(desc.Format==DXGI_FORMAT_R16G16B16A16_FLOAT && desc.ViewDimension==D3D12_SRV_DIMENSION_TEXTURE2D &&
       desc.Texture2D.MostDetailedMip==0 && desc.Texture2D.MipLevels==1 && desc.Texture2D.PlaneSlice==0 &&
       SUCCEEDED(chosen->GetDevice(IID_PPV_ARGS(&device))) && device) {
        u8 *ring=g_base+GV_RVA(0x1cdf880);
        auto *heap=*reinterpret_cast<ID3D12DescriptorHeap **>(ring);
        const bool dynamic=(*reinterpret_cast<const u32 *>(rt+0x1c)&0x04000000u)!=0;
        u32 dst=0;
        if(dynamic) {
            // Native just allocated this private particle descriptor; it has not returned to the manager yet.
            dst=index;
        } else if(heap) {
            // A permanent view can be shared with the game's TAA. Reserve a fresh transient entry
            // from the same ring as the verified dynamic branch. Never write the permanent entry.
            const auto limits=heap->GetDesc();
            const u32 next=*reinterpret_cast<volatile u32 *>(ring+0xa0);
            if(limits.Type==D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV &&
               (limits.Flags&D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE) && next>0 &&
               next<limits.NumDescriptors && limits.NumDescriptors-next>4096) {
                using Allocate=u32 (*)(u8 *,u32);
                const u32 reserved=reinterpret_cast<Allocate>(g_base+GV_RVA(0x505350))(ring,1);
                if(reserved!=index && reserved<limits.NumDescriptors) dst=reserved;
            }
        }
        if(dst) {
            D3D12_CPU_DESCRIPTOR_HANDLE handle{};
            using CpuHandle=D3D12_CPU_DESCRIPTOR_HANDLE *(*)(u8 *,D3D12_CPU_DESCRIPTOR_HANDLE *,u32);
            reinterpret_cast<CpuHandle>(g_base+GV_RVA(0x4ff430))(ring,&handle,dst);
            if(handle.ptr) {
                device->CreateShaderResourceView(chosen,&desc,handle);
                result=dst;
                if(!reported.exchange(true)) logf("STEREO PARTICLES: using verified same-eye scene color at native particle descriptor (eye %d, %s)",eye,dynamic?"dynamic":"private view");
            }
        }
        device->Release();
    }
    chosen->Release();
    return result;
}
static void install(void *programHook,void **originalProgram) {
    static const Sig signatures[]={
        {"bound graphics program",GV_RVA(0x5018c0),"48 89 5C 24 20 57 48 81 EC 20 01 00 00"},
        {"bound graphics context",GV_RVA(0x4f7f69),"48 8B 06 48 8D 4E 08 48 8B 18 48 8B 3B E8 45 99 00 00 48 8B C8 E8 DD 9D 00 00"},
        {"bound graphics program result",GV_RVA(0x5019c5),"48 8B 87 20 01 00 00 C6 87 69 01 00 00 00"},
        {"particle previous color",GV_RVA(0x74a450),(game_layout::updated ? "0F 10 05 E1 9D C5 02 48 8D 8B C0 20 00 00 0F 11 01" : "0F 10 05 D1 51 C4 02 48 8D 8B C0 20 00 00 0F 11 01")},
        {"particle previous color flags",GV_RVA(0x74a461),(game_layout::updated ? "0F 10 0D E0 9D C5 02 EB 24" : "0F 10 0D D0 51 C4 02 EB 24")},
        {"particle color descriptor caller",GV_RVA(0x74a492),(game_layout::updated ? "E8 59 69 09 00 89 83 E0 20 00 00" : "E8 E9 65 09 00 89 83 E0 20 00 00")},
        {"particle dynamic descriptor",GV_RVA(0x7e0a80),"40 53 48 83 EC 50 F7 41 1C 00 00 00 04 48 8B D9 0F 84 B2 00 00 00"},
        {"particle descriptor allocation",GV_RVA(0x7e0ae0),(game_layout::updated ? "E8 EB B7 D1 FF BA 01 00 00 00 48 8D 0D 2F 36 51 01 E8 EA 41 D2 FF" : "E8 5B BE D1 FF BA 01 00 00 00 48 8D 0D 8F ED 4F 01 E8 5A 48 D2 FF")},
        {"particle descriptor destination",GV_RVA(0x7e0af6),(game_layout::updated ? "44 8B C0 48 8D 54 24 60 48 8D 0D 1B 36 51 01 8B F8 E8 B4 E2 D1 FF" : "44 8B C0 48 8D 54 24 60 48 8D 0D 7B ED 4F 01 8B F8 E8 24 E9 D1 FF")},
        {"particle view fields",GV_RVA(0x4fc940),"48 89 5C 24 08 48 89 6C 24 10 56 57 41 56 48 83 EC 20 45 0F B6 F0"},
        {"particle native view arguments",GV_RVA(0x7e0abc),"83 7E 40 14 48 8D 54 24 20 0F 57 C0 48 8B CB 41 0F 94 C0"},
        {"particle permanent view",GV_RVA(0x7e0b48),(game_layout::updated ? "48 8B D3 48 8D 0D 3E 34 51 01 48 83 C4 50 5B E9 F4 C1 D1 FF" : "48 8B D3 48 8D 0D 9E EB 4F 01 48 83 C4 50 5B E9 64 C8 D1 FF")},
        {"particle descriptor write",GV_RVA(0x7e0b2f),"41 FF 92 90 00 00 00"},
        {"native descriptor cpu address",GV_RVA(0x4ff430),"44 0F AF 81 98 00 00 00 41 8B C0 48 03 41 18 48 89 02 48 8B C2 C3"},
        {"native descriptor ring",GV_RVA(0x505350),"F0 0F C1 91 A0 00 00 00 8B C2 C3"}
    };
    for(const auto &s:signatures) if(!checkSig(s)) return;
    const auto st=MH_CreateHook(g_base+GV_RVA(0x7e0a80),(void *)descriptor,(void **)&original);
    const auto bound=st==MH_OK?MH_CreateHook(g_base+GV_RVA(0x5018c0),programHook,originalProgram):st;
    enabled=st==MH_OK && bound==MH_OK;
    logf("STEREO PARTICLES: native scene-color descriptor %s, bound writer context %s",MH_StatusToString(st),MH_StatusToString(bound));
}
} // namespace rainColor
