"""Exercise the AFW status handoff with the real callback code and a fake companion.

This CPU-only check verifies initial and non-AFW writes, exact motion policy
timing, publication order during mode changes, failure handling and lifetime
of a DLL that is unloaded while a Windows thread-pool callback is writing.
No real settings, logs, rendering DLLs or headset session are used.
"""
import argparse
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
args = parser.parse_args()
out = args.output.resolve()
out.mkdir(parents=True, exist_ok=True)
src = Path(__file__).resolve().parents[1] / 'mod/src'
game = (src / 'gotvr.cpp').read_text(encoding='utf8')
header = (src / 'render_addons.h').read_text(encoding='utf8')
assert 'render_addons::tick([]{return S && S->afwOn!=0;});' in game
assert 'contact_native::poll();\n        render_addons::pollStatus();' in game
body = header[header.index('static std::atomic<char*> pendingStatus'):].rstrip()
assert body.endswith('}\n}')
(out / 'tick.inc').write_text(body[:-1], encoding='utf8')

fixture = r'''
#define NOMINMAX
#include <windows.h>
#include <cwchar>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cassert>
#include <cstring>
#include <vector>
#include <string>
#include <atomic>
#include <thread>
#include "cheeky_afw_api.h"
#include "cheeky_center.h"
#include "afw_crop_grid.h"
namespace render_addons {
static const wchar_t*g_dir=L"fixture";
static void logf(const char*,...) {}
static struct {bool foveated=true;int border=-1;}cfg;
static std::atomic<bool> ready{true};
static std::atomic<uint64_t> nNativeBegun{0},nNativeRefused{0},nNativeNoView{0},afwPerViewAt{0};
static uint64_t attemptAt=0,nowMs=1001;
static bool sent=false,acknowledged=false,hasSnapshot=true,active=true,allocationWorks=true,ioWorks=true;
static std::atomic<int> live{0};static unsigned commands=0,reads=0,queries=0;
static std::string payload;
static std::vector<std::string> outputs;
#ifdef STATUS_DLL
static HANDLE started,go,done;
#else
static std::atomic<int>blocked{0};
#endif
static bool command(const char*) {++commands;return true;}
static bool snapshot(char*out,uint32_t bytes){
 ++reads;
 if(!hasSnapshot)return false;
 assert(payload.size()<bytes);memcpy(out,payload.c_str(),payload.size()+1);return true;
}
static bool isActive(){++queries;return active;}
static FILE* openTest(const wchar_t* p,const wchar_t* m){
 assert(!wcscmp(p,L"fixture\\cheeky-status.json"));assert(!wcscmp(m,L"wb"));return ioWorks?reinterpret_cast<FILE*>(1):nullptr;
}
static size_t writeTest(const char* p,size_t sz,size_t n,FILE*){
 assert(sz==1);assert(n==strlen(p));
#ifdef STATUS_DLL
 SetEvent(started);
 assert(WaitForSingleObject(go,5000)==WAIT_OBJECT_0);
 assert(!strcmp(p,"fixture_payload"));
 SetEvent(done);
#else
 if(blocked.load()==1){blocked=2;while(blocked.load()==2)std::this_thread::yield();}
#endif
 outputs.emplace_back(p,n);return n;
}
static void release(void*p){if(p){--live;std::free(p);}}
static void* create(size_t n){if(!allocationWorks)return nullptr;auto*p=std::malloc(n);if(p)++live;return p;}
#define GetTickCount64() nowMs
#define _wfopen(p,m) openTest(p,m)
#define fwrite(p,sz,n,f) writeTest(p,sz,n,f)
#define fclose(f) (void)(f)
#define free(p) release(p)
#define malloc(n) create(n)
#ifndef STATUS_DLL
static int pinMode=0;
static int pinCalls=0,pinDrops=0,postCalls=0;
static BOOL fakePin(DWORD flags,LPCWSTR addr,HMODULE* out){
 assert(flags==GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS&&addr&&out);++pinCalls;
 if(!pinMode)return FALSE;
 *out=reinterpret_cast<HMODULE>(1);return TRUE;
}
static BOOL fakeDrop(HMODULE module){assert(module==reinterpret_cast<HMODULE>(1));++pinDrops;return TRUE;}
static BOOL fakePost(PTP_SIMPLE_CALLBACK fn,PVOID arg,PTP_CALLBACK_ENVIRON env){
 assert(fn&&arg&&!env);++postCalls;return FALSE;
}
#define GetModuleHandleExW fakePin
#define FreeLibrary fakeDrop
#define TrySubmitThreadpoolCallback fakePost
#endif
#include "tick.inc"
#undef GetModuleHandleExW
#undef FreeLibrary
#undef TrySubmitThreadpoolCallback
#undef GetTickCount64
#undef _wfopen
#undef fwrite
#undef fclose
#undef free
#undef malloc
}
#ifdef STATUS_DLL
extern "C" __declspec(dllexport) void arm(HANDLE a,HANDLE b,HANDLE c) {
 using namespace render_addons;started=a;go=b;done=c;
 publishStatus("fixture_payload",true);pollStatus();
}

#else
int main(){
 using namespace render_addons;
 std::string valid=R"({"applied_request":190022201,"host_afw_extension_version":3,"AfwAutomaticCoverage":false,"AfwManualCoverage":false,"NrEnabled":false,"FixMotionBlur":false,"last":true})";
 payload=valid;
 tick(isActive);assert(commands==1&&sent&&reads==0&&queries==0&&outputs.empty());
 nowMs+=999;tick(isActive);assert(reads==0);
 ++nowMs;tick(isActive);assert(reads==1&&queries==0&&acknowledged&&outputs.size()==1&&outputs[0]==valid);
 nowMs+=9999;tick(isActive);assert(reads==1&&commands==1);
 ++nowMs;payload=valid+" ";tick(isActive);assert(reads==2&&queries==1&&afwPerViewAt==nowMs&&outputs.size()==1&&live==1);
 writeStatus();assert(outputs.back()==valid+" "&&live==0&&outputs.size()==2);
 writeStatus();assert(outputs.size()==2);
 nowMs+=10000;payload="{}";tick(isActive);assert(afwPerViewAt==0&&live==1);
 nowMs+=10000;payload=valid+"  ";tick(isActive);assert(afwPerViewAt==nowMs&&live==1);
 writeStatus();assert(outputs.back()==valid+"  "&&live==0&&outputs.size()==3);
 nowMs+=10000;hasSnapshot=false;tick(isActive);assert(afwPerViewAt==0&&outputs.size()==3&&live==0);hasSnapshot=true;
 nowMs+=10000;payload="old";tick(isActive);assert(live==1);
 nowMs+=10000;payload="new";active=false;tick(isActive);assert(live==0&&outputs.size()==4&&outputs.back()=="new");
 writeStatus();assert(outputs.size()==4);
 nowMs+=10000;payload="null";active=true;tick();assert(outputs.size()==5&&outputs.back()=="null");
 nowMs+=10000;payload="nomemory";allocationWorks=false;tick(isActive);assert(live==0&&outputs.back()=="nomemory");allocationWorks=true;
 nowMs+=10000;payload="cannot write";ioWorks=false;tick(isActive);writeStatus();assert(outputs.size()==6&&live==0);ioWorks=true;
 nowMs+=10000;payload="first";tick(isActive);blocked=1;
 std::thread worker([]{writeStatus();});
 while(blocked.load()!=2)std::this_thread::yield();
 for(unsigned i=0;i<10;++i){nowMs+=10000;payload="new"+std::to_string(i);tick(isActive);assert(live==2);}
 blocked=0;worker.join();assert(outputs.back()=="first");writeStatus();assert(outputs.back()=="new9"&&live==0);
 assert(commands==1);
 puts("PASS initial acknowledgement synchronous, 1s/10s cadence, exact-view flag update, latest-wins, exit ordering, unavailable callback, allocation and I/O failure, stalled writer");
 publishStatus("nopin",true);pollStatus();assert(outputs.back()=="nopin"&&!statusBusy&&live==0&&pinCalls==1&&pinDrops==0&&postCalls==0);
 pinMode=1;publishStatus("nopool",true);pollStatus();assert(outputs.back()=="nopool"&&!statusBusy&&live==0&&pinCalls==2&&pinDrops==1&&postCalls==1);
 pollStatus();assert(pinCalls==2);
 puts("PASS unavailable module pin and rejected thread-pool post fall back to worker with no pin leak or busy flag");
 outputs.clear();std::atomic<bool> running{true};
 std::thread stress([&]{while(running.load()){writeStatus();std::this_thread::yield();}writeStatus();});
 for(unsigned i=1;i<=100000;++i){
    nowMs+=10000;
    payload=std::to_string(i)+"-"+std::to_string(i);
    active=(i%997!=0);
    tick(isActive);
    assert(live.load()<=2);
 }
 running=false;stress.join();writeStatus();
 assert(live==0&&commands==1&&!outputs.empty()&&outputs.back()=="100000-100000");
 unsigned prev=0;
 for(auto& s:outputs){unsigned x=0,y=0;assert(2==sscanf(s.c_str(),"%u-%u",&x,&y)&&x==y&&x>prev);prev=x;}
 printf("PASS 100000 producer updates with a concurrent consumer and 100 mode exits, %zu writes strictly increasing, no stale bytes or outstanding snapshots\n",outputs.size());
}

#endif
'''

lifetime = r'''
#include <windows.h>
#include <cassert>
#include <cstdio>
int wmain(int argc,wchar_t** argv){
 assert(argc==2);
 for(unsigned i=0;i<12;++i){
    HMODULE m=LoadLibraryW(argv[1]);assert(m);
    auto run=reinterpret_cast<void(*)(HANDLE,HANDLE,HANDLE)>(GetProcAddress(m,"arm"));assert(run);
    HANDLE a=CreateEvent(nullptr,TRUE,FALSE,nullptr),b=CreateEvent(nullptr,TRUE,FALSE,nullptr),c=CreateEvent(nullptr,TRUE,FALSE,nullptr);
    run(a,b,c);
    assert(WaitForSingleObject(a,5000)==WAIT_OBJECT_0);
    FreeLibrary(m);assert(GetModuleHandleW(argv[1])==m);
    SetEvent(b);assert(WaitForSingleObject(c,5000)==WAIT_OBJECT_0);
    for(unsigned k=0;k<100&&GetModuleHandleW(argv[1]);++k)Sleep(1);
    assert(!GetModuleHandleW(argv[1]));
    CloseHandle(a);CloseHandle(b);CloseHandle(c);
 }
 puts("PASS 12 DLL unload sequences: queued writer retained its own image until callback return and released it after");
}

'''

def build(name, text, target, *extra):
    source = out / name
    source.write_text(text, encoding='utf8')
    subprocess.run([args.compiler, '-std=c++17', '-O2', '-static', '-pthread', '-I' + str(src),
                    *extra, source, '-o', out / target], check=True)

build('status.cpp', fixture, 'status.exe')
subprocess.run([out / 'status.exe'], check=True, timeout=30)
build('status.cpp', fixture, 'afw_status_lifetime.dll', '-shared', '-DSTATUS_DLL')
build('lifetime.cpp', lifetime, 'lifetime.exe', '-municode')
subprocess.run([out / 'lifetime.exe', out / 'afw_status_lifetime.dll'], check=True, timeout=30)
