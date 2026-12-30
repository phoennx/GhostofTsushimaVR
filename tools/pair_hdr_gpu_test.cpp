#include "xr_image_fixture.h"

int main(){
    constexpr auto target=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    initTestDevice(1);
    if(!eyeblit::init(target)||!afw::init(target))return 2;
    ID3D12Resource* out=image(target);
    D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.NumDescriptors=1;hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    ID3D12DescriptorHeap* rtv=nullptr;check(dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&rtv)));
    auto handle=rtv->GetCPUDescriptorHandleForHeapStart();dev->CreateRenderTargetView(out,nullptr,handle);
    auto* read=afw::buffer(D3D12_HEAP_TYPE_READBACK,W*H*4,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_FLAG_NONE);
    assert(read);
    const std::vector<float> depth(W*H,.1f);
    texW=W;texH=H;texGen=0;dtex[0]=image(DXGI_FORMAT_R32_FLOAT,depth.data());
    int errors=0,total=0;
    for(float paper:{0.f,40.f,200.f,321.25f,1000.f,0.f}) {
        const bool hdr=paper>0;
        Image pixels(W*H);
        for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
            // High-frequency grays, saturated colors, skin tones and HDR highlights.
            const unsigned a=(x*89+y*7)%820,b=y%3?a:(a+67)%740,c=y%3?a:(a+110)%750;
            pixels[y*W+x]=hdr?(a|(b<<10)|(c<<20)|(3u<<30)):((a&255)|((b&255)<<8)|((c&255)<<16)|0xff000000u);
        }
        texFmt=hdr?DXGI_FORMAT_R10G10B10A2_UNORM:DXGI_FORMAT_R8G8B8A8_UNORM;
        tex[0]=image(texFmt,pixels.data());
        ++texGen;afw::views(texGen,tex,dtex,texFmt);
        afw::Src a{};a.tex=0;a.fence=59;a.colour=tex[0];a.depth=dtex[0];
        a.cam.pose.q[3]=1;a.cam.nearM=.1f;a.cam.dW=W;a.cam.dH=H;
        float fov[]={-.78539816f,.78539816f,.78539816f,-.78539816f};
        memcpy(a.cam.fov,fov,sizeof fov);
        auto draw=[&](bool warp,int offset,int eye){
            auto* cmd=beginCl();
            const float clear[4]={1,0,1,0};
            cmd->ClearRenderTargetView(handle,clear,0,nullptr);
            if(warp){
                GvPose dst=a.cam.pose;dst.p[0]=2.f*offset/W;
                if(!afw::afwp::warp(cmd,ring,eye,a,dst,fov,out,W,H,paper))exit(3);
            }else{
                eyeblit::paperWhite=paper;
                if(!eyeblit::draw(cmd,tex,0,texGen,handle,W,H))exit(3);
            }
            auto b=barrier(out,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
            cmd->ResourceBarrier(1,&b);
            D3D12_TEXTURE_COPY_LOCATION src{out,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}},dst{read,D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}};
            dst.PlacedFootprint.Footprint={target,W,H,1,W*4};
            cmd->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
            std::swap(b.Transition.StateBefore,b.Transition.StateAfter);cmd->ResourceBarrier(1,&b);
            endFrame();void* mapped=nullptr;check(read->Map(0,nullptr,&mapped));
            Image result(W*H);memcpy(result.data(),mapped,W*H*4);read->Unmap(0,nullptr);
            return result;
        };
        const Image expected=hdr?draw(false,0,0):pixels;
        if(expected[0]==expected[1]&&expected[1]==expected[4])return 4;
        for(int e:{0,1})for(int shift:{0,e?2:-2}){
            const Image actual=draw(true,shift,e);
            int peak=0,bad=0;
            for(int y=0;y<int(H);++y)for(int x=0;x<int(W);++x){
                int j=x+shift;u32 ref=j>=0&&j<int(W)?expected[y*W+j]:0xff000000u;
                int delta=0;
                for(int i=0;i<32;i+=8)delta=std::max(delta,std::abs(int((ref>>i)&255)-int((actual[y*W+x]>>i)&255)));
                peak=std::max(peak,delta);if(delta>1)++bad;
            }
            printf("Pair paper %.2f eye %d offset %+d peak %d mismatches %d\n",paper,e,shift,peak,bad);
            errors+=bad;total+=W*H;
        }
        tex[0]->Release();tex[0]=nullptr;
    }
    printf("%s HDR pair and SDR continuity: %d pixels outside 1 LSB out of %d\n",errors?"FAIL":"PASS",errors,total);
    return errors?1:0;
}
