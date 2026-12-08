// GoTVR launcher-owned NVIDIA Super Resolution swap. The cache is outside
// the launcher's versioned extraction folder, so launcher updates keep it.
#pragma once
#include "win.h"
#include <functional>

namespace dlss_override {
using std::wstring;
using std::string;
inline constexpr char pinned[]="3975567b8943c53acce397f2b72380092f84f162d00b0d2c7d08a1025c563983";
inline constexpr char legacy[]="8bea8eee99861d0cdc9b8b90e1fb915f5d96750c2d575ed8d2417452105581df";
inline constexpr char stock[]="d29969a073953b9ebd4634a7837dd62bbc139531f9efc4967224ee92fd1357b6";
inline bool plain(const wstring& p,bool dir=false){
    DWORD a=GetFileAttributesW(p.c_str());
    return a!=INVALID_FILE_ATTRIBUTES && !(a&FILE_ATTRIBUTE_REPARSE_POINT) && bool(a&FILE_ATTRIBUTE_DIRECTORY)==dir;
}
inline bool safeHash(const string& h){
    return h.size()==64 && h.find_first_not_of("0123456789abcdef")==string::npos &&
           h.find_first_not_of('0')!=string::npos;
}
inline bool replaced(const wstring& file,const string& data,const string& expected,
                     const string& prior,const std::function<bool()>& running){
    // Only atomically replace a file that still matches the inspected bytes.
    const auto tmp=file+L".gotvr-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
    HANDLE h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return false;
    DWORD done=0;
    bool ok=WriteFile(h,data.data(),DWORD(data.size()),&done,nullptr)&&done==data.size()&&FlushFileBuffers(h);
    CloseHandle(h);
    ok=ok && win::sha256File(tmp)==expected && plain(file) && win::sha256File(file)==prior && !running() &&
        MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    if(!ok)DeleteFileW(tmp.c_str());
    return ok;
}

struct Change {
    wstring file;
    string before,after;
    bool changed=false;
    bool undo(const std::function<bool()>& running){
        return !changed || replaced(file,before,win::sha256(before),after,running);
    }
};
// An existing user swap must never be misidentified as our own installation.
// Keep the original backup even when disabled; the DLL is restored only if its
// digest still equals the version this launcher installed.
inline bool prepare(const wstring& game,const wstring& profile,const wstring& bundle,
                    int mode,const std::function<bool()>& running,Change& change,string& error,string& notice){
    change={};error.clear();notice.clear();
    if(mode<0||mode>2){error="Unknown DLSS runtime selection.";return false;}
    const bool enable=mode!=0;
    const auto live=win::join(game,L"nvngx_dlss.dll");
    const auto state=win::join(profile,L"DLSS");
    const auto orig=win::join(state,L"original.bin");
    const auto receipt=win::join(state,L"managed.txt");
    const bool managed=win::isFile(receipt);
    if(!managed && !enable)return true;
    if(running()){error="Close the game and VR host before changing DLSS.";return false;}
    if(!plain(game,true)||!plain(profile,true)||!plain(live)||
        (win::isDir(state)&&!plain(state,true))){
        error="The game DLSS file or its backup folder is missing or linked. Verify the game files first.";return false;
    }
    const auto current=win::sha256File(live);
    if(!safeHash(current)){error="Could not read the game DLSS runtime.";return false;}
    // Old receipts contain the game's hash and the 310.9.1 hash. Preserve them
    // verbatim so a launcher update never changes which bytes belong to the player.
    string record;
    string saved=current;
    if(managed){
        if(!plain(receipt)||!win::readFile(receipt,record)){
            error="Cannot read the DLSS backup record.";return false;
        }
        saved=record.substr(0,64);
        if((saved!=stock&&saved!=pinned&&saved!=legacy)||record!=saved+"\n"+pinned+"\n"){
            error="Invalid DLSS backup record. No file was replaced.";return false;
        }
    }
    const string desired=enable?(mode==2?legacy:pinned):saved;
    if(current==desired)return true;
    // Do not overwrite a manual swap or a new Steam build. A fresh install
    // can opt between either recognized NVIDIA redistributable and the game.
    if((current!=stock&&current!=pinned&&current!=legacy)||
       (managed&&current==stock&&saved!=stock)){
        notice="Left your updated or custom DLSS file in place.";
        return true;
    }
    const auto from=enable?win::join(bundle,mode==2?L"DLSS\\legacy\\nvngx_dlss.dll":L"DLSS\\nvngx_dlss.dll"):orig;
    string data;
    if(!plain(from)||!win::readFile(from,data)||win::sha256(data)!=desired){
        error=enable?"The selected NVIDIA DLSS package failed verification. Reinstall the launcher.":"The DLSS backup failed verification. Verify the game files before removing the override.";
        return false;
    }
    if(!win::readFile(live,change.before)||win::sha256(change.before)!=current){
        error="The DLSS runtime changed. Launch again after the game update finishes.";return false;
    }
    if(enable){
        if(!win::makeDirs(state)||!plain(state,true)){
            error="Cannot create the DLSS backup folder.";return false;
        }
        if(!managed && !win::isFile(orig) && !CopyFileW(live.c_str(),orig.c_str(),TRUE)){
            error="Cannot back up the game DLSS file. Nothing was replaced.";return false;
        }
        if(!plain(orig)||win::sha256File(orig)!=saved){
            error="The saved DLSS backup does not match the original. Nothing was replaced.";return false;
        }
        // A receipt may survive a failed swap. Never restore unless the
        // replacement also matches exactly. Keep any existing backup intact.
        if(!managed){
            const string ticket=saved+"\n"+pinned+"\n";
            HANDLE f=CreateFileW(receipt.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(f==INVALID_HANDLE_VALUE){error="Could not reserve the DLSS backup record.";return false;}
            DWORD n=0;
            bool ok=WriteFile(f,ticket.data(),DWORD(ticket.size()),&n,nullptr)&&n==ticket.size()&&FlushFileBuffers(f);
            CloseHandle(f);
            if(!ok){DeleteFileW(receipt.c_str());error="Could not save the DLSS backup record.";return false;}
        }
    }
    change.file=live;change.after=desired;
    if(!replaced(live,data,desired,current,running)){
        error="Could not replace the game DLSS file safely. Close the game and check the game folder's write permissions.";return false;
    }
    change.changed=true;
    notice=mode==2?"Bundled NVIDIA DLSS 3.7.0 installed.":mode==1?"Bundled NVIDIA DLSS 310.9.1 installed.":"Original DLSS restored.";
    return true;
}
} // namespace dlss_override
