// Alternating-eye specular test. Analytic colored stripe on a moving plane.
// The covered moving part has two deliberately different eye colors, with
// the old eye's stripe displaced along with its geometry. A correct resolve
// moves the stripe back to the current point. Lighting MUST NOT move depth.
namespace afw_light_test {
int run(GPU& gpu,Shader& ps,u32 flags) {
    int bad=0,total=0,staleBad=0,staleCount=0;
    constexpr int W=240,H=128;
    for(int div:{1,2}) {
        Pass p(gpu,W,H,W/div,H/div);
        for(int side:{-1,1})for(int hz:{60,72,80,90,120,144})for(int sample=0;sample<=29;sample++) {
            // Keep the pre-roll fabric controls as a second run of 18/19.
            // An expired pose cannot switch the stripe to tracked wrist lighting.
            const bool stale=sample>=28;
            const int mode=stale ? sample-10 : sample;
            // 21..27 test an attachment moving below the motion-mask
            // threshold. 22 is an adjacent flat surface, 23 subpixel
            // jitter, 24 the transition, 25 large displacement, 26 auto
            // attenuation near its upper limit, and 27 a settled grip.
            const bool unmarked=mode>=21;
            const bool steel=unmarked || mode==2 || mode==5 || mode==6 || mode==9 || (mode>=10 && mode<=17);
            const bool stationary=mode==0;
            // Transport is continuous on tracked steel through the previous
            // 4.58 degree boundary. Check both sides, and the soft limit
            // on flexible cloth. Steel spins around X, fabric turns
            // in the plane around the measured sample. The last scene
            // tilts fabric off the plane, where the exact stationary
            // match must veto the less accurate rig transform.
            const bool accept=mode<3 || (mode>=10 && mode<20) || (unmarked && mode!=22 && mode!=23 && mode!=25);
            constexpr float tilt[]={.090f,.003f,.020f,.0399f,.0401f,.058f,.076f,.099f,.031f,.034f,.034f};
            const float half=unmarked ? 0.f : mode>=10 ? tilt[mode-10]:.09f;
            float k[128]{},skin[76]{};
            const float metres=.5f/128;
            const float shift=mode==23?.15f:mode==24?.75f:mode==25?10.f:mode==26?7.25f:(.72f/hz)/metres;
            const float travel=stationary?0:float(side)*shift*metres;
            for(int i=0;i<3;i++) {
                float* v=k+20*i;
                v[3]=.08f;v[4]=v[9]=v[14]=1;
                v[0]=i==0?.064f*side:0;
                v[16]=-W/256.f;v[17]=W/256.f;v[18]=H/256.f;v[19]=-H/256.f;
            }
            k[60]=W;k[61]=H;for(int i=62;i<68;i++)k[i]=float((i&1)?p.dh:p.dw);
            k[11]=side*.21f/p.dw;k[15]=-.18f/p.dh;
            k[31]=-side*.18f/p.dw;k[35]=.31f/p.dh;
            k[68]=.03f;k[70]=1;k[71]=128;k[75]=1;k[78]=1;k[83]=1;k[84]=.53f;k[95]=1;k[99]=.5f;
            k[103]=k[115]=1;k[107]=1.2f;k[111]=3;
            k[104]=k[108]=-.4f;k[116]=k[124]=.4f;k[106]=k[110]=k[118]=k[126]=-.5f;
            k[123]=mode==27?-1.f:0.f;k[127]=8.f;
            auto place=[&](int j,float x,float y) {
                float* r=skin+j*12;r[3]=r[7]=1;r[4]=x;r[8]=x+travel;
                r[5]=r[9]=y;r[6]=r[10]=-.5f;
            };
            skin[11]=stale ? 51.f : 1000.f/hz;skin[75]=1;
            place(0,0,0);place(4,0,-.25f);place(2,0,.2f);
            if(mode!=5)place(3,-.2f,0);
            skin[72]=.4f;skin[74]=-.5f;
            if(mode==6)skin[41]=skin[45]=skin[73]=.15f;
            if(mode==7) {place(1,0,0);place(5,0,-.25f);}
            if(mode==8||mode>=10) {
                const int offset=(steel?3:0)*12;
                if(mode==18 || mode==19)place(0,metres*.5f,-metres*.5f);
                skin[offset+((mode==18 || mode==19)?2:0)]=sinf(half);
                skin[offset+3]=cosf(half);
            }
            for(int b=0;b<2;b++) {
                const float z=b && (mode==3 || mode==9) ? .39f:.50f;
                const float raw=.08f/z;u32 value;memcpy(&value,&raw,4);
                value=(value&~63u)|(steel || (mode==4 && b) ? 0u:32u)|(stationary || unmarked?0u:16u);
                std::vector<u32> depths(p.pitch*(p.dh+3),0x3f700020u);
                std::vector<float> rgb(W*H*4,0);
                for(int i=0;i<p.dh;i++)std::fill_n(depths.data()+i*p.pitch,p.dw,value);
                if(unmarked && mode!=22) {
                    // Depth support around the sample, a visible end just
                    // beyond. Both the full and half resolution fixtures
                    // keep one depth texel of support in all directions.
                    for(int i=p.dh/2+2;i<p.dh;i++)
                        std::fill_n(depths.data()+i*p.pitch,p.dw,0x3d800000u);
                }
                for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
                    float* point=rgb.data()+(x+y*W)*4;
                    point[0]=b?.10f:.85f;
                    point[1]=b?.82f+.04f*((x-W/2)-travel/metres):.07f;
                    point[2]=.1f;point[3]=1;
                }
                auto ctx=p.g.c.Get();
                ctx->UpdateSubresource(p.color[b].t.Get(),0,nullptr,rgb.data(),W*16,0);
                ctx->UpdateSubresource(p.depth[b].t.Get(),0,nullptr,depths.data(),p.pitch*4,0);
            }
            k[127]=0;p.run(ps,k,flags,skin);auto old=p.read(0),z0=p.read(1);
            k[127]=8;p.run(ps,k,flags,skin);auto rgb=p.read(0),z1=p.read(1);
            const int i=(W/2+W*H/2)*4;
            const float t=std::sin(half)*std::sin(half);
            auto cubic=[](float t,float lo,float hi) {
                const float a=std::max(0.f,std::min(1.f,(t-lo)/(hi-lo)));
                return a*a*(3-2*a);
            };
            // The center sample sits on the wrist, with no depth slope,
            // no elbow weight and a full ring of opaque neighbors. At both
            // angles roll is saturated. Preserve more current-eye light as
            // rotation increases. The stale controls retain the cloth fade.
            const bool palm=!stale && (mode==18 || mode==19);
            const float mix=palm ? .72f-.37f*cubic(t,.0005f,.0025f) :
                            unmarked ? (accept ? (mode==27?1.f:.875f)*cubic(shift*shift,.0625f,1.44f)*
                                             (1-cubic(shift*shift,36.f,81.f)):0.f) :
                                      mode>=10 && accept ? (steel?.875f-.40f*cubic(t,.0004f,.0100f)
                                                  :1.f-cubic(t,.00072f,.0016f))
                                     :(accept ? (steel?.875f:1.f):0.f);
            const float expected=mix*.82f+(1-mix)*old[i+1];
            const bool ok=(unmarked?old[i]<.15f:old[i]>.8f) && std::abs(rgb[i+1]-expected)<.003f &&
                (accept || old[i]==rgb[i]) && z0==z1;
            ++(stale ? staleCount : total);
            if(!ok) {
                ++(stale ? staleBad : bad);
                if(bad+staleBad<10)printf("material mode=%d %dHz side=%d div=%d old=%.4f,%.4f new=%.4f,%.4f expected=%.4f Z=%d\n",mode,hz,side,div,old[i],old[i+1],rgb[i],rgb[i+1],expected,int(z0==z1));
            }
        }
    }
    printf("AFW expired wrist controls %d/%d passed\n",staleCount-staleBad,staleCount);
    printf("AFW material GPU %d/%d scenes passed\n",total-bad,total);return bad+staleBad;
}
}
