// The game graphics settings (registry) read/save rules, under Wine: locked names, ranges, no new values, revision check.
#include "../src/gamegfx.h"
#include "../src/inifiles.h"
#include <cstdio>
static int fails = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)
static json::Value J(const std::string &s) { json::Value v; json::parse(s, v); return v; }
int wmain() {
    // Never exercise save/delete against the player's actual graphics key.
    const std::wstring testRoot = L"Software\\GoTVRTests\\Graphics-" + std::to_wstring(GetCurrentProcessId());
    const auto testKey = win::join(testRoot, L"Graphics");
    gamegfx::kKey = testKey.c_str();
    HKEY h = nullptr;
    const LSTATUS opened = RegCreateKeyExW(HKEY_CURRENT_USER, gamegfx::kKey, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &h, nullptr);
    if (opened != ERROR_SUCCESS) {
        printf("Cannot create isolated graphics fixture (Windows error %ld)\n", (long)opened);
        return 1;
    }
    DWORD tq = 3, mb = 750, lf = 1; RegSetValueExA(h, "TextureQuality", 0, REG_DWORD, (BYTE *)&tq, 4);
    RegSetValueExA(h, "MotionBlurScale", 0, REG_DWORD, (BYTE *)&mb, 4); RegSetValueExA(h, "LensFlares", 0, REG_DWORD, (BYTE *)&lf, 4); RegCloseKey(h);
    json::Value r = J(gamegfx::read());
    CHECK(r.boolean("exists")); CHECK(r.get("entries") && r.get("entries")->a.size() == 3);
    std::string rev = r.str("revision"), e, code;
    auto chg = [](const char *k, const char *v) { return J(std::string("[{\"section\":\"Graphics\",\"key\":\"") + k + "\",\"value\":\"" + v + "\"}]"); };
    CHECK(gamegfx::save(chg("LensFlares", "0"), rev, e, code).empty() && code == "invalid");                 // locked: never written
    e.clear(); code.clear(); CHECK(gamegfx::save(chg("TextureQuality", "9"), rev, e, code).empty() && code == "invalid");   // out of range
    e.clear(); code.clear(); CHECK(gamegfx::save(chg("AmbientOcclusionQuality", "0"), rev, e, code).empty() && code == "invalid");   // locked: never written
    e.clear(); code.clear(); CHECK(gamegfx::save(chg("ScreenSpaceReflections", "0"), rev, e, code).empty() && code == "invalid");
    e.clear(); code.clear(); CHECK(gamegfx::save(chg("ShadowQuality", "2"), rev, e, code).empty() && code == "invalid");    // not saved yet: not created
    e.clear(); code.clear(); CHECK(gamegfx::save(chg("TextureQuality", "1"), "stale", e, code).empty() && code == "changed");
    e.clear(); code.clear(); std::string ok = gamegfx::save(chg("TextureQuality", "1"), rev, e, code);
    CHECK(e.empty() && !ok.empty());
    std::map<std::string, DWORD> m; gamegfx::readAll(m);
    CHECK(m["TextureQuality"] == 1 && m["MotionBlurScale"] == 750 && m["LensFlares"] == 1 && !m.count("ShadowQuality"));
    CHECK(gamegfx::find("ParticleLighting")&&gamegfx::find("ParticleLighting")->editable);
    CHECK(gamegfx::find("WaterCaustics")&&gamegfx::find("WaterCaustics")->editable);
    CHECK(gamegfx::find("DOFQuality")&&gamegfx::find("DOFQuality")->editable);
    // Exercise the native setting and the actual feature-creation gate in this test's private fixture.
    CHECK(gamegfx::find("UpscaleSharpness") && !startup_graphics::nativeDlssSharpening(gamegfx::kKey));
    CHECK(RegOpenKeyExW(HKEY_CURRENT_USER, gamegfx::kKey, 0, KEY_SET_VALUE, &h)==ERROR_SUCCESS);
    DWORD nativeSharp=500;
    CHECK(RegSetValueExA(h,"UpscaleSharpness",0,REG_DWORD,(BYTE*)&nativeSharp,4)==ERROR_SUCCESS);
    RegCloseKey(h);
    CHECK(!startup_graphics::nativeDlssSharpening(gamegfx::kKey));
    for (const char* value : {"1000","373","0","500","1001"}) {
        auto settings=J(gamegfx::read());e.clear();code.clear();
        auto result=gamegfx::save(chg("UpscaleSharpness",value),settings.str("revision"),e,code);
        CHECK((std::string(value)=="1001")?code=="invalid":(!result.empty() && e.empty()));
        CHECK(startup_graphics::nativeDlssSharpening(gamegfx::kKey)==(std::string(value)!="500"&&std::string(value)!="1001"));
    }
    const auto state = svc::stateDir();
    CHECK(win::makeDirs(state));
    const auto ini = win::join(state, L"startup-fixture.ini");
    const auto backups = win::join(state, L"startup-backups");
    auto profile = [&](const char *body) { CHECK(win::writeFileAtomic(ini, std::string("[gotvr]\n") + body)); };
    auto graphics = [] { std::map<std::string, DWORD> result; gamegfx::readAll(result); return result; };

    CHECK(RegOpenKeyExW(HKEY_CURRENT_USER, gamegfx::kKey, 0, KEY_SET_VALUE, &h) == ERROR_SUCCESS);
    DWORD method = 0, quality = 0, aa = 3;
    profile("xr=4\nvr_aa=DLSS\ndlss_quality=quality\n");
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(!graphics().count("UpscaleMethod"));
    CHECK(RegSetValueExA(h, "UpscaleMethod", 0, REG_DWORD, (BYTE *)&method, 4) == ERROR_SUCCESS);
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(graphics().at("UpscaleMethod") == 0 && !graphics().count("UpscaleQuality"));
    CHECK(RegSetValueExA(h, "UpscaleQuality", 0, REG_DWORD, (BYTE *)&quality, 4) == ERROR_SUCCESS);
    CHECK(RegSetValueExA(h, "AA", 0, REG_DWORD, (BYTE *)&aa, 4) == ERROR_SUCCESS);
    RegCloseKey(h);

    profile("xr=4\nplay_mode=flat\nvr_aa=dlss\ndlss_quality=quality\n");
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(graphics().at("UpscaleMethod") == 0);
    profile("xr=4\nvr_aa=DLSS\ndlss_quality=quality\n");
    {
        gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e));
        auto pending = graphics();
        CHECK(pending.at("UpscaleMethod") == 1 && pending.at("UpscaleQuality") == 3 && pending.at("AA") == 3);
    }
    CHECK(graphics().at("UpscaleMethod") == 0 && graphics().at("UpscaleQuality") == 0);
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(graphics().at("UpscaleMethod") == 1 && graphics().at("UpscaleQuality") == 3);
    profile("xr=4\nvr_aa=DLSS\ndlss_quality=balanced\n");
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(graphics().at("UpscaleQuality") == 2);
    profile("xr=4\nvr_aa=DLSS\ndlss_quality=dlaa\n");
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    auto final = graphics();
    CHECK(final.at("UpscaleMethod") == 0 && final.at("AA") == 4 && final.at("UpscaleQuality") == 2);
    profile("xr=4\nvr_aa=DLSS\ndlss_quality=game\n");
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(graphics().at("UpscaleMethod")==1&&graphics().at("AA")==3&&graphics().at("UpscaleQuality")==2);
    final=graphics();

    profile("xr=4\nvr_aa=DLSS\ndlss_quality=quality\n");
    {
        gamegfx::LaunchGraphics launch;
        CHECK(launch.prepare(ini, backups, e));
        const auto pending = graphics();
        CHECK(pending.at("AA") == 3 && pending.at("UpscaleMethod") == 1 && pending.at("UpscaleQuality") == 3);
    }
    CHECK(graphics() == final);
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(graphics().at("AA") == 3 && graphics().at("UpscaleMethod") == 1 && graphics().at("UpscaleQuality") == 3);
    profile("xr=4\nvr_aa=DLSS\ndlss_quality=dlaa\n");
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    final = graphics();
    profile("xr=4\nvr_aa=taa\n");
    {
        gamegfx::LaunchGraphics launch;
        CHECK(launch.prepare(ini, backups, e));
        CHECK(graphics().at("AA") == 3 && graphics().at("UpscaleMethod") == 0);
    }
    CHECK(graphics() == final);
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(graphics().at("AA") == 3 && graphics().at("UpscaleQuality") == 3);
    // vr_aa = fsr: the game's own FSR (method 2) at fsr_quality - Quality when the key is not there; native = the game's FSR AA mode (5) with no
    // method; a switch back to TAA clears that mode again
    profile("xr=4\nvr_aa=FSR\nfsr_quality=balanced\n");
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(graphics().at("UpscaleMethod") == 2 && graphics().at("UpscaleQuality") == 2 && graphics().at("AA") == 3);
    profile("xr=4\nvr_aa=fsr\n");
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(graphics().at("UpscaleMethod") == 2 && graphics().at("UpscaleQuality") == 3);
    profile("xr=4\nvr_aa=fsr\nfsr_quality=native\n");
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(graphics().at("UpscaleMethod") == 0 && graphics().at("AA") == 5 && graphics().at("UpscaleQuality") == 3);
    profile("xr=4\nvr_aa=taa\n");
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(graphics().at("UpscaleMethod") == 0 && graphics().at("AA") == 3 && graphics().at("UpscaleQuality") == 3);

    CHECK(RegOpenKeyExW(HKEY_CURRENT_USER, testKey.c_str(), 0, KEY_SET_VALUE, &h) == ERROR_SUCCESS);
    DWORD smaa = 1;
    CHECK(RegSetValueExA(h, "AA", 0, REG_DWORD, (BYTE *)&smaa, 4) == ERROR_SUCCESS);
    CHECK(RegSetValueExA(h, "UpscaleMethod", 0, REG_DWORD, (BYTE *)&smaa, 4) == ERROR_SUCCESS);
    RegCloseKey(h);
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(graphics().at("AA") == 1 && graphics().at("UpscaleMethod") == 0);
    CHECK(RegOpenKeyExW(HKEY_CURRENT_USER, testRoot.c_str(), 0, KEY_READ | KEY_SET_VALUE, &h) == ERROR_SUCCESS);
    CHECK(RegSetValueExA(h, "UpscaleMethod", 0, REG_DWORD, (BYTE *)&method, 4) == ERROR_SUCCESS);
    CHECK(RegSetValueExA(h, "UpscaleQuality", 0, REG_DWORD, (BYTE *)&quality, 4) == ERROR_SUCCESS);
    profile("xr=4\nvr_aa=DLSS\ndlss_quality=quality\n");
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    DWORD rootMethod = 99, rootSize = sizeof rootMethod;
    CHECK(RegQueryValueExA(h, "UpscaleMethod", nullptr, nullptr, (BYTE *)&rootMethod, &rootSize) == ERROR_SUCCESS);
    CHECK(rootMethod == 0 && graphics().at("UpscaleMethod") == 1 && graphics().at("UpscaleQuality") == 3);

    HKEY modern = nullptr;
    CHECK(RegOpenKeyExW(HKEY_CURRENT_USER, testKey.c_str(), 0, KEY_SET_VALUE, &modern) == ERROR_SUCCESS);
    CHECK(RegDeleteValueA(modern, "UpscaleMethod") == ERROR_SUCCESS);
    CHECK(RegSetValueExA(h, "AA", 0, REG_DWORD, (BYTE *)&aa, 4) == ERROR_SUCCESS);
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(!graphics().count("UpscaleMethod"));
    CHECK(RegQueryValueExA(h, "UpscaleMethod", nullptr, nullptr, (BYTE *)&rootMethod, &rootSize) == ERROR_SUCCESS);
    CHECK(rootMethod == 0);

    const BYTE badMethod[] = "invalid";
    CHECK(RegSetValueExA(modern, "UpscaleMethod", 0, REG_SZ, badMethod, sizeof badMethod) == ERROR_SUCCESS);
    RegCloseKey(modern);
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(!graphics().count("UpscaleMethod"));
    CHECK(RegQueryValueExA(h, "UpscaleMethod", nullptr, nullptr, (BYTE *)&rootMethod, &rootSize) == ERROR_SUCCESS);
    CHECK(rootMethod == 0);

    CHECK(RegDeleteKeyW(HKEY_CURRENT_USER, testKey.c_str()) == ERROR_SUCCESS);
    { gamegfx::LaunchGraphics launch; CHECK(launch.prepare(ini, backups, e)); launch.commit(); }
    CHECK(RegQueryValueExA(h, "UpscaleMethod", nullptr, nullptr, (BYTE *)&rootMethod, &rootSize) == ERROR_SUCCESS);
    CHECK(rootMethod == 1 && graphics().at("UpscaleMethod")==1);
    CHECK(J(gamegfx::read()).str("path")=="HKCU\\"+win::utf8(testRoot));
    CHECK(RegSetValueExA(h,"TextureQuality",0,REG_DWORD,(BYTE*)&tq,4)==ERROR_SUCCESS);
    CHECK(RegSetValueExA(h,"ParticleLighting",0,REG_DWORD,(BYTE*)&lf,4)==ERROR_SUCCESS);
    CHECK(RegSetValueExA(h,"WaterCaustics",0,REG_DWORD,(BYTE*)&lf,4)==ERROR_SUCCESS);
    e.clear();code.clear();rev=J(gamegfx::read()).str("revision");
    CHECK(!gamegfx::save(chg("TextureQuality","2"),rev,e,code).empty());
    CHECK(graphics().at("TextureQuality")==2);
    e.clear();code.clear();rev=J(gamegfx::read()).str("revision");
    CHECK(!gamegfx::save(chg("ParticleLighting","0"),rev,e,code).empty());
    CHECK(graphics().at("ParticleLighting")==0);
    // DLL startup and Save use the same profile and case-insensitive INI values.
    const auto beforeText=graphics();
    {gamegfx::LaunchGraphics launch;CHECK(launch.prepareText("[GoTVR]\nxr=4\nvr_aa=dlss\ndlss_quality=balanced\n",backups,e));
        CHECK(graphics().at("UpscaleMethod")==1&&graphics().at("UpscaleQuality")==2);}
    CHECK(graphics()==beforeText); // Failed INI save must undo registry preparation.
    {gamegfx::LaunchGraphics launch;CHECK(launch.prepareText("[gotvr]\nxr=4\nvr_aa=DLSS\ndlss_quality=dlaa\n",backups,e));launch.commit();}
    CHECK(graphics().at("AA")==4&&graphics().at("UpscaleMethod")==0);
    const auto fixture=win::join(state,L"graphics-save-game");CHECK(win::makeDirs(win::join(fixture,L"GoTVR")));
    const auto file=win::join(fixture,L"GoTVR\\gotvr.ini");
    const std::string original="[gotvr]\nxr=4\nvr_aa=dlss\ndlss_quality=dlaa\nunknown_calibration=unchanged\n";
    CHECK(win::writeFileAtomic(file,original));
    const auto change=J("[{\"section\":\"gotvr\",\"key\":\"dlss_quality\",\"value\":\"quality\"}]");
    const auto beforeFailure=graphics();
    {gamegfx::LaunchGraphics launch;e.clear();code.clear();
        auto result=inifiles::save(fixture,"gotvr",change,win::sha256(original),e,code,[&](const std::string& proposed,std::string& error,std::string& errorCode){
            CHECK(launch.prepareText(proposed,backups,error));error="fixture abort before INI commit";errorCode="fixture";return false;
        });CHECK(result.empty());}
    std::string afterFailure;CHECK(win::readFile(file,afterFailure)&&afterFailure==original);CHECK(graphics()==beforeFailure);
    {gamegfx::LaunchGraphics launch;e.clear();code.clear();
        auto result=inifiles::save(fixture,"gotvr",change,win::sha256(original),e,code,[&](const std::string& proposed,std::string& error,std::string&){return launch.prepareText(proposed,backups,error);});
        CHECK(!result.empty()&&e.empty());if(!result.empty())launch.commit();}
    CHECK(graphics().at("AA")==3&&graphics().at("UpscaleMethod")==1&&graphics().at("UpscaleQuality")==3);
    CHECK(win::readFile(file,afterFailure)&&afterFailure.find("unknown_calibration=unchanged")!=std::string::npos);
    // 29 Nov: the game's saved choice is DLAA while gotvr.ini already says quality (the owner's launcher "kept going back to DLAA"). Saving
    // Quality changes nothing in the INI and must still set the game's saved choice.
    {const DWORD dlaa=4,none=0;CHECK(RegSetValueExA(h,"AA",0,REG_DWORD,(const BYTE*)&dlaa,4)==ERROR_SUCCESS);CHECK(RegSetValueExA(h,"UpscaleMethod",0,REG_DWORD,(const BYTE*)&none,4)==ERROR_SUCCESS);
        std::string same;CHECK(win::readFile(file,same)&&same.find("dlss_quality=quality")!=std::string::npos);
        gamegfx::LaunchGraphics launch;e.clear();code.clear();
        auto result=inifiles::save(fixture,"gotvr",change,win::sha256(same),e,code,[&](const std::string& proposed,std::string& error,std::string&){return launch.prepareText(proposed,backups,error);});
        CHECK(!result.empty()&&e.empty());if(!result.empty())launch.commit();
        std::string after;CHECK(win::readFile(file,after)&&after==same);}
    CHECK(graphics().at("AA")==3&&graphics().at("UpscaleMethod")==1&&graphics().at("UpscaleQuality")==3);
    // VR disables monitor VSync even with game-controlled AA, or missing upscaler
    // fields. Flat play and failed startup transactions retain the saved value.
    DWORD sync=4;
    CHECK(RegSetValueExA(h,"VSync",0,REG_DWORD,(BYTE*)&sync,4)==ERROR_SUCCESS);
    {gamegfx::LaunchGraphics launch;CHECK(launch.prepareText("[gotvr]\nxr=4\nplay_mode=flat\n",backups,e));launch.commit();}
    CHECK(graphics().at("VSync")==4);
    {gamegfx::LaunchGraphics launch;CHECK(launch.prepareText("[gotvr]\nxr=0\n",backups,e));launch.commit();}
    CHECK(graphics().at("VSync")==4);
    {gamegfx::LaunchGraphics launch;CHECK(launch.prepareText("[gotvr]\nxr=4\nvr_aa=dlss\ndlss_quality=game\n",backups,e));
        CHECK(graphics().at("VSync")==0);}
    CHECK(graphics().at("VSync")==4);
    CHECK(RegDeleteValueA(h,"UpscaleMethod")==ERROR_SUCCESS);
    {gamegfx::LaunchGraphics launch;CHECK(launch.prepareText("[gotvr]\nxr=4\nvr_aa=dlss\ndlss_quality=quality\n",backups,e));launch.commit();}
    CHECK(graphics().at("VSync")==0&&!graphics().count("UpscaleMethod"));
    // A newly created profile must not accept a revision from another path.
    const auto rootSnapshot=graphics();const auto rootRevision=J(gamegfx::read()).str("revision");
    CHECK(RegCreateKeyExW(HKEY_CURRENT_USER,testKey.c_str(),0,nullptr,0,KEY_ALL_ACCESS,nullptr,&modern,nullptr)==ERROR_SUCCESS);
    for(const auto& item:rootSnapshot)CHECK(RegSetValueExA(modern,item.first.c_str(),0,REG_DWORD,(const BYTE*)&item.second,4)==ERROR_SUCCESS);
    RegCloseKey(modern);e.clear();code.clear();
    CHECK(gamegfx::save(chg("TextureQuality","1"),rootRevision,e,code).empty()&&code=="changed");
    CHECK(RegDeleteKeyW(HKEY_CURRENT_USER,testKey.c_str())==ERROR_SUCCESS);
    // Reproduce the tester's TAA -> DLSS Performance -> TAA sequence through
    // actual INI transactions, then launch preparation. Neither path may silently
    // keep TAA when DLSS was selected; opening/reading must have no side effects.
    const DWORD taa=3,zero=0,one=1,three=3;
    CHECK(RegSetValueExA(h,"AA",0,REG_DWORD,(const BYTE*)&taa,4)==ERROR_SUCCESS);
    CHECK(RegSetValueExA(h,"UpscaleMethod",0,REG_DWORD,(const BYTE*)&zero,4)==ERROR_SUCCESS);
    CHECK(RegSetValueExA(h,"UpscaleQuality",0,REG_DWORD,(const BYTE*)&three,4)==ERROR_SUCCESS);
    CHECK(win::writeFileAtomic(file,"[gotvr]\nxr=4\nvr_aa=taa\ndlss_quality=quality\ncalibration=keep\n"));
    for(bool dlss:{true,false}) {
        std::string old;CHECK(win::readFile(file,old));
        auto edits=J(dlss?"[{\"section\":\"gotvr\",\"key\":\"vr_aa\",\"value\":\"DLSS\"},{\"section\":\"gotvr\",\"key\":\"dlss_quality\",\"value\":\"performance\"}]":
                         "[{\"section\":\"gotvr\",\"key\":\"vr_aa\",\"value\":\"TAA\"}]");
        gamegfx::LaunchGraphics save;e.clear();code.clear();
        auto result=inifiles::save(fixture,"gotvr",edits,win::sha256(old),e,code,
            [&](const std::string& proposed,std::string& error,std::string&){return save.prepareText(proposed,backups,error);});
        if(result.empty()||!e.empty())printf("AA sequence save failed: %s (%s)\n",e.c_str(),code.c_str());
        CHECK(!result.empty()&&e.empty());if(!result.empty())save.commit();
        gamegfx::LaunchGraphics launch;CHECK(launch.prepare(file,backups,e));launch.commit();
        auto selected=graphics();CHECK(selected.at("AA")==3&&selected.at("UpscaleMethod")==DWORD(dlss?1:0)&&selected.at("UpscaleQuality")==1);
        std::string saved;CHECK(win::readFile(file,saved)&&saved.find("calibration=keep")!=std::string::npos);
        auto snapshot=graphics();(void)gamegfx::read();CHECK(graphics()==snapshot);
    }
    // Exercise the same Save path as the WebView handler. Re-selecting an
    // existing quality must repair the native tuple without reformatting the INI.
    const auto originalProfile=graphics();
    const auto saveChoice=[&](const std::string& old,const json::Value& patch,const std::string& revision,bool race=false){
        gamegfx::LaunchGraphics tx;e.clear();code.clear();
        const auto result=inifiles::save(fixture,"gotvr",patch,win::sha256(old),e,code,
            [&](const std::string& proposed,std::string& error,std::string& status){
                if(!tx.prepareSave(proposed,patch,revision,backups,error,status))return false;
                if(race)CHECK(win::writeFileAtomic(file,old+"new_calibration=keep\n"));
                return true;
            });
        if(!result.empty())tx.commit();
        return !result.empty();
    };
    const std::string vrQuality="[gotvr]\nxr=4\nvr_aa=DLSS\ndlss_quality=quality\ncalibration=keep\n";
    CHECK(win::writeFileAtomic(file,vrQuality));
    const DWORD nativeAA=4;
    CHECK(RegSetValueExA(h,"AA",0,REG_DWORD,(BYTE*)&nativeAA,4)==ERROR_SUCCESS);
    CHECK(saveChoice(vrQuality,change,J(gamegfx::read()).str("revision")));
    CHECK(graphics().at("AA")==3&&graphics().at("UpscaleMethod")==1&&graphics().at("UpscaleQuality")==3);
    CHECK(win::readFile(file,afterFailure)&&afterFailure==vrQuality);
    const auto balanced=J(R"([{"section":"gotvr","key":"dlss_quality","value":"balanced"}])");
    const auto inactive=J(R"([{"section":"gotvr","key":"fsr_quality","value":"performance"}])");
    const auto snapshot=graphics();
    CHECK(!saveChoice(vrQuality,balanced,"wrong")&&code=="changed"&&graphics()==snapshot);
    CHECK(!saveChoice(vrQuality,balanced,J(gamegfx::read()).str("revision"),true)&&code=="changed");
    CHECK(graphics()==snapshot&&win::readFile(file,afterFailure)&&afterFailure==vrQuality+"new_calibration=keep\n");
    CHECK(win::writeFileAtomic(file,vrQuality));
    CHECK(RegSetValueExA(h,"AA",0,REG_DWORD,(BYTE*)&nativeAA,4)==ERROR_SUCCESS);
    CHECK(RegSetValueExA(h,"UpscaleMethod",0,REG_DWORD,(BYTE*)&zero,4)==ERROR_SUCCESS);
    const auto desktop=graphics();
    CHECK(saveChoice(vrQuality,inactive,J(gamegfx::read()).str("revision"))&&graphics()==desktop);
    CHECK(win::writeFileAtomic(file,vrQuality));
    for(const char* field:{"UpscaleQuality","AA","UpscaleMethod"}){
        CHECK(RegDeleteValueA(h,field)==ERROR_SUCCESS);
        auto partial=graphics();
        CHECK(!saveChoice(vrQuality,balanced,J(gamegfx::read()).str("revision"))&&code=="graphics");
        CHECK(e.find(field)!=std::string::npos&&graphics()==partial&&win::readFile(file,afterFailure)&&afterFailure==vrQuality);
        const auto previous=desktop.at(field);
        CHECK(RegSetValueExA(h,field,0,REG_DWORD,(const BYTE*)&previous,4)==ERROR_SUCCESS);
    }
    CHECK(saveChoice(vrQuality,balanced,J(gamegfx::read()).str("revision")));
    CHECK(graphics().at("AA")==3&&graphics().at("UpscaleMethod")==1&&graphics().at("UpscaleQuality")==2);
    for(const auto& item:originalProfile)CHECK(RegSetValueExA(h,item.first.c_str(),0,REG_DWORD,(const BYTE*)&item.second,4)==ERROR_SUCCESS);
    // In-game Defaults can restore incompatible screen effects and fullscreen.
    // Fix them at VR launch, preserve quality/desktop dimensions, and roll back a
    // failed launch. Saving an unrelated AA selection does not apply these changes.
    for(const char* name:{"Fullscreen","ExclusiveFullscreen","ScreenSpaceReflections","AmbientOcclusionQuality"})
        CHECK(RegSetValueExA(h,name,0,REG_DWORD,(const BYTE*)&one,4)==ERROR_SUCCESS);
    // All advertised Off fields really prepare Off, while Medium DOF remains
    // the player's choice, including on a failed launch and across presets.
    for(const auto& field:vr_graphics_policy::off) {
        if(!strcmp(field.name,"VSync"))continue; // tested independently above
        CHECK(RegSetValueExA(h,field.name,0,REG_DWORD,(const BYTE*)&field.registryMax,4)==ERROR_SUCCESS);
    }
    CHECK(RegSetValueExA(h,"DLSSG",0,REG_DWORD,(const BYTE*)&one,4)==ERROR_SUCCESS);
    CHECK(RegSetValueExA(h,"DOFQuality",0,REG_DWORD,(const BYTE*)&three,4)==ERROR_SUCCESS);
    CHECK(RegSetValueExA(h,"ScreenSpaceShadows",0,REG_DWORD,(const BYTE*)&zero,4)==ERROR_SUCCESS);
    DWORD width=1920;
    CHECK(RegSetValueExA(h,"WindowWidth",0,REG_DWORD,(const BYTE*)&width,4)==ERROR_SUCCESS);
    const auto incompatible=graphics();
    profile("xr=4\nvr_aa=taa\nrender_size=4096\n");
    {gamegfx::LaunchGraphics save;CHECK(save.prepareText("[gotvr]\nxr=4\nvr_aa=taa\nrender_size=4096\n",backups,e));save.commit();}
    CHECK(graphics()==incompatible);
    {gamegfx::LaunchGraphics launch;CHECK(launch.prepare(ini,backups,e));auto pending=graphics();
        CHECK(pending.at("Fullscreen")==0&&pending.at("ExclusiveFullscreen")==0);
        for(const auto& field:vr_graphics_policy::off)CHECK(pending.at(field.name)==vr_graphics_policy::wanted(field,4));   // 7 Dec: no vr_ambient_occlusion key = XeGTAO
        CHECK(pending.at("DLSSG")==0&&pending.at("DOFQuality")==3);
        CHECK(pending.at("AmbientOcclusionQuality")==4&&pending.at("ScreenSpaceReflections")==0&&pending.at("ScreenSpaceShadows")==1);}   // 7 Dec: a missing vr_ambient_occlusion is XeGTAO
    CHECK(graphics()==incompatible);
    for(const auto* value:{"0","1","2","3","4","5","4x","-1"}) {
        profile((std::string("xr=4\nvr_aa=taa\nvr_ambient_occlusion=")+value+"\n").c_str());
        {gamegfx::LaunchGraphics launch;CHECK(launch.prepare(ini,backups,e));const auto pending=graphics();
         CHECK(pending.at("AmbientOcclusionQuality")==(!strcmp(value,"4")?4u:0u));
         CHECK(pending.at("ScreenSpaceReflections")==0 && pending.at("ScreenSpaceShadows")==1);}
        CHECK(graphics()==incompatible);
    }
    profile("xr=4\nplay_mode=flat\nvr_aa=taa\nrender_size=4096\nvr_ambient_occlusion=4\n");
    {gamegfx::LaunchGraphics launch;CHECK(launch.prepare(ini,backups,e));launch.commit();}
    CHECK(graphics()==incompatible);
    profile("xr=4\nvr_aa=taa\nrender_size=0\n");
    {gamegfx::LaunchGraphics launch;CHECK(launch.prepare(ini,backups,e));launch.commit();}
    CHECK(graphics().at("Fullscreen")==1&&graphics().at("ExclusiveFullscreen")==1);
    CHECK(RegSetValueExA(h,"ScreenSpaceShadows",0,REG_DWORD,(const BYTE*)&three,4)==ERROR_SUCCESS);
    profile("xr=4\nvr_aa=taa\nrender_size=4096\n");
    {gamegfx::LaunchGraphics launch;CHECK(launch.prepare(ini,backups,e));launch.commit();}
    CHECK(graphics().at("Fullscreen")==0&&graphics().at("ExclusiveFullscreen")==0&&graphics().at("ScreenSpaceShadows")==3);
    DWORD actualWidth=0,bytes=4;
    CHECK(RegQueryValueExA(h,"WindowWidth",nullptr,nullptr,(BYTE*)&actualWidth,&bytes)==ERROR_SUCCESS&&actualWidth==width);
    const auto compatible=graphics();
    {gamegfx::LaunchGraphics launch;CHECK(launch.prepare(ini,backups,e));launch.commit();}
    CHECK(graphics()==compatible); // Owner's already-working values are a no-op.
    // Simulate another run enabling every locked setting, including VSync.
    // Preparation must do the work again, never treat a prior launch as enough.
    for(const auto& field:vr_graphics_policy::off)
        CHECK(RegSetValueExA(h,field.name,0,REG_DWORD,(const BYTE*)&field.registryMax,4)==ERROR_SUCCESS);
    CHECK(RegSetValueExA(h,"DLSSG",0,REG_DWORD,(const BYTE*)&one,4)==ERROR_SUCCESS);
    {gamegfx::LaunchGraphics launch;CHECK(launch.prepare(ini,backups,e));launch.commit();}
    for(const auto& field:vr_graphics_policy::off)
        CHECK(graphics().at(field.name)==(!strcmp(field.name,"AmbientOcclusionQuality")?4u:0u));
    // An explicit Off must remain off across consecutive launches, even after XeGTAO.
    profile("xr=4\nvr_aa=taa\nrender_size=4096\nvr_ambient_occlusion=0\n");
    for(int i=0;i<2;++i){
        gamegfx::LaunchGraphics launch;CHECK(launch.prepare(ini,backups,e));launch.commit();
        for(const auto& field:vr_graphics_policy::off)CHECK(graphics().at(field.name)==0);
    }
    profile("xr=4\nvr_aa=taa\nrender_size=4096\n");
    {gamegfx::LaunchGraphics launch;CHECK(launch.prepare(ini,backups,e));launch.commit();}
    CHECK(graphics()==compatible);
    CHECK(graphics().at("DLSSG")==0&&graphics().at("DOFQuality")==3);
    e.clear();code.clear();
    const auto dofRevision=J(gamegfx::read()).str("revision");
    CHECK(!gamegfx::save(chg("DOFQuality","4"),dofRevision,e,code).empty()&&e.empty());
    {gamegfx::LaunchGraphics launch;CHECK(launch.prepare(ini,backups,e));launch.commit();}
    CHECK(graphics().at("DOFQuality")==4); // Explicit player edit survives a VR launch.
    // Tester sequence: only shadow quality changed in the mod launcher,
    // Ultra -> Low -> Ultra. No other native setting or INI value may drift.
    DWORD ultra=4;CHECK(RegSetValueExA(h,"ShadowQuality",0,REG_DWORD,(const BYTE*)&ultra,4)==ERROR_SUCCESS);
    std::string originalIni;CHECK(win::readFile(ini,originalIni));
    for(const char* quality:{"0","4"}) {
        auto expected=graphics();expected["ShadowQuality"]=DWORD(std::stoi(quality));
        e.clear();code.clear();const auto revision=J(gamegfx::read()).str("revision");
        CHECK(!gamegfx::save(chg("ShadowQuality",quality),revision,e,code).empty()&&e.empty());
        CHECK(graphics()==expected);
        {gamegfx::LaunchGraphics launch;CHECK(launch.prepare(ini,backups,e));launch.commit();}
        CHECK(graphics()==expected);
        std::string after;CHECK(win::readFile(ini,after)&&after==originalIni);
    }
    RegCloseKey(h);
    printf(fails ? "graphics tests FAILED\n" : "graphics tests passed\n");
    RegDeleteKeyW(HKEY_CURRENT_USER, testRoot.c_str());
    return fails;
}
