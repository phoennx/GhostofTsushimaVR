// Run only against a fresh scratch directory. No game, runtime, or launcher UI.
#include "../src/inifiles.h"
#include <cassert>
#include <cstdio>
int wmain(int argc,wchar_t** argv) {
    assert(argc==2 && !win::isDir(argv[1]));
    const std::wstring game=argv[1], path=inifiles::path(game,*inifiles::find("cheeky")),dir=win::parent(path);
    assert(win::makeDirs(dir));
    std::string error,code,bytes;
    auto read=[&] {
        json::Value parsed;
        assert(json::parse(inifiles::read(game,"cheeky",error),parsed) && error.empty());
        return parsed;
    };
    auto save=[&](std::string revision,std::string key,std::string value) {
        json::Value changes;
        assert(json::parse("[{\"section\":\"CheekyFoveatedDLSS\",\"key\":\""+key+"\",\"value\":\""+value+"\"}]",changes));
        code.clear();error.clear();
        auto result=inifiles::save(game,"cheeky",changes,revision,error,code);
        assert((result.empty()==!code.empty()) && error.empty()==code.empty());
        return code;
    };
    const auto host=win::join(dir,L"CheekyFoveatedDLSSHost.dll"),runtime=win::join(dir,L"CheekyFoveatedDLSSRuntime.dll");
    assert(!read().boolean("exists") && !win::isFile(path));
    assert(save("","CenterPreset","11")=="missing");
    assert(win::writeFileAtomic(host,"fixture") && save("","CenterPreset","11")=="missing");
    assert(win::writeFileAtomic(runtime,"fixture"));
    error.clear();
    assert(!read().boolean("exists") && !win::isFile(path));
    assert(save("","Width","0.5")=="missing" && !win::isFile(path));
    assert(save("stale","CenterPreset","11")=="missing");
    for(auto bad:{"14","K","4","9","-1","01"})assert(save("","CenterPreset",bad)=="invalid" && !win::isFile(path));
    assert(win::writeFileAtomic(path+L".launcher-new.tmp","abandoned"));
    assert(save("","CenterPreset","11").empty() && win::readFile(path,bytes));
    assert(bytes=="[CheekyFoveatedDLSS]\r\nSchemaVersion=1\r\nCenterPreset=11\r\n");
    assert(save("","CenterPreset","13")=="changed");
    assert(!win::writeFileAtomic(path,"race",nullptr,true) && win::sha256File(path)==win::sha256(bytes));
    for(std::string text:{"[CheekyFoveatedDLSS]\ncenterpreset=13\n","[cheekyfoveateddlss]\nCenterPreset=13\n"}) {
        assert(win::writeFileAtomic(path,text));
        assert(save(win::sha256(text),"CenterPreset","10")=="invalid");
        assert(win::sha256File(path)==win::sha256(text));
    }
    const std::string prefix="; preserve comment\n[CheekyFoveatedDLSS]\nSchemaVersion=1\nPeripheralDlaaPreset=5\nCenterPreset=";
    const std::string tail="\nRrCenterPreset=4\nWidth=0.63\nOther=custom\n";
    assert(win::writeFileAtomic(path,prefix+"8"+tail));
    for(auto v:{"5","10","11","12","13","0"}) {
        error.clear();auto f=read();assert(f.boolean("exists"));
        assert(save(f.str("revision"),"CenterPreset",v).empty());
        assert(win::readFile(path,bytes) && bytes==prefix+v+tail);
        assert(read().str("revision")==win::sha256(bytes));
    }
    assert(save(win::sha256(bytes),"CenterPreset","0").empty() && win::sha256File(path)==win::sha256(bytes));
    puts("PASS first-save consent, stale revisions, atomic creation, reload, six choices and preservation.");
}
