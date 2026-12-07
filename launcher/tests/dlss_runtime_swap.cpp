#include "dlss_override.h"
#include <filesystem>
#include <iostream>
#include <fstream>
#include <cassert>
using namespace dlss_override;
namespace fs=std::filesystem;
int main(int argc,char** argv){
 assert(argc==2);
 auto root=fs::absolute("../test-dlss-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
 auto profile=root/"GoTVR", live=root/"nvngx_dlss.dll", original=profile/"DLSS"/"original.bin";
 auto stockPath=fs::absolute(argv[1]);
 auto bundle=fs::current_path();
 assert(fs::create_directory(root));fs::create_directory(profile);
 Change c;string e,n;
 auto closed=[](){return false;};
 auto go=[&](int on){bool result=prepare(root,profile,bundle,on,closed,c,e,n);if(!result)std::cout<<e<<std::endl;return result;};
 auto hash=[&](){return win::sha256File(live);};
 fs::copy_file(bundle/"DLSS"/"nvngx_dlss.dll",live);
 assert(go(false)&&!c.changed&&go(true)&&!c.changed&&!fs::exists(original));
 std::ofstream(live)<<"manual";assert(go(true)&&!n.empty()&&!c.changed&&!fs::exists(original));
 fs::copy_file(stockPath,live,fs::copy_options::overwrite_existing);
 assert(!prepare(root,profile,root,true,closed,c,e,n)&&hash()==stock);
 int checks=0;assert(!prepare(root,profile,bundle,true,[&](){return ++checks>1;},c,e,n)&&checks==2&&hash()==stock);
 assert(go(true)&&c.changed&&hash()==pinned&&win::sha256File(original)==stock);
 assert(c.undo(closed)&&hash()==stock);
 assert(go(true)&&hash()==pinned&&go(true)&&!c.changed);
 assert(go(false)&&hash()==stock&&go(false)&&!c.changed);
 assert(go(2)&&hash()==legacy&&win::sha256File(original)==stock);
 assert(go(2)&&!c.changed&&hash()==legacy);
 assert(go(1)&&hash()==pinned&&c.undo(closed)&&hash()==legacy);
 assert(go(0)&&hash()==stock);
 assert(go(1)&&go(2)&&go(0)&&hash()==stock);
 assert(!prepare(root,profile,root,2,closed,c,e,n)&&hash()==stock);
 for(auto first:{1,2}){
   fs::remove(original);fs::remove(original.parent_path()/"managed.txt");
   fs::copy_file(first==1?bundle/"DLSS"/"nvngx_dlss.dll":bundle/"DLSS"/"legacy"/"nvngx_dlss.dll",live,fs::copy_options::overwrite_existing);
   const auto saved=hash();
   assert(go(0)&&!c.changed&&go(first)&&!c.changed);
   assert(go(3-first)&&hash()!=saved&&win::sha256File(original)==saved);
   assert(go(0)&&hash()==saved);
 }
 fs::remove(original);fs::remove(original.parent_path()/"managed.txt");
 fs::copy_file(stockPath,live,fs::copy_options::overwrite_existing);
 assert(go(true)&&hash()==pinned);std::ofstream(original)<<"bad";
 assert(!go(false)&&!c.changed&&hash()==pinned);
 std::cout<<"PASS exact pinned/stock, manual, custom, missing bundle, game startup race, launch rollback, repeat, damaged backup"<<std::endl;
 fs::remove(live);fs::remove(original);fs::remove(original.parent_path()/"managed.txt");fs::remove(original.parent_path());fs::remove(profile);fs::remove(root);
}