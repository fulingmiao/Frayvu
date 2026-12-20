#pragma once
#include "common.hpp"
namespace live {
constexpr int goals[]{60,72,75,90,100,120,144,165,180,200,240,360,480};
constexpr int analysisLevels[]{0,50,75,100};
constexpr int delays[]{1,3,5,8};
constexpr UINT modsAllowed=MOD_CONTROL|MOD_SHIFT|MOD_ALT;
bool validKey(UINT mods,UINT key);
wstring hotkey(const Options& opts);
Options canonical(Options opts);
wstring profileId(WindowRef ref);
Options loadOptions();
bool saveOptions(Options opts);
bool restoreProfile(const wstring& id,Options& opts);
bool storeProfile(const wstring& id,const Options& opts);
bool forgetProfile(const wstring& id);
}
