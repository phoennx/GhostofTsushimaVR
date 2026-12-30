#pragma once
// The launcher saves these names under [gotvr] in the active profile.
namespace afw_preset {
enum class Choice : unsigned { Quality, Balanced, Performance, Count };
inline Choice readChoice(const wchar_t* ini) {
    wchar_t value[32]{};
    GetPrivateProfileStringW(L"gotvr", L"afw_preset", L"quality", value, 32, ini);
    if (!_wcsicmp(value,L"balanced")) return Choice::Balanced;
    if (!_wcsicmp(value,L"performance")) return Choice::Performance;
    return Choice::Quality;
}
}
