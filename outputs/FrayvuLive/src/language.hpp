#pragma once
#include <windows.h>
#include <array>
#include <atomic>
#include <string>
#include <string_view>
#include <unordered_map>

// Shared by both executables. Index zero follows Windows. The other indices are
// persisted in preferences and match the column order in each UTF-8 resource.
namespace winknya::i18n {
struct Language { const wchar_t* tag; const wchar_t* name; const wchar_t* face; };
inline constexpr Language languages[]{
    {L"",      L"",                  L""},
    {L"zh-CN", L"简体中文",           L"Microsoft YaHei UI"},
    {L"zh-TW", L"繁體中文",           L"Microsoft JhengHei UI"},
    {L"en-US", L"English",           L"Segoe UI"},
    {L"ja-JP", L"日本語",             L"Yu Gothic UI"},
    {L"ko-KR", L"한국어",             L"Malgun Gothic"},
    {L"fr-FR", L"Français",          L"Segoe UI"},
    {L"de-DE", L"Deutsch",           L"Segoe UI"},
    {L"es-ES", L"Español",           L"Segoe UI"},
    {L"pt-BR", L"Português (Brasil)",L"Segoe UI"},
    {L"ru-RU", L"Русский",           L"Segoe UI"},
    {L"it-IT", L"Italiano",          L"Segoe UI"},
    {L"id-ID", L"Bahasa Indonesia",  L"Segoe UI"}
};
inline constexpr int count=int(std::size(languages))-1;
inline constexpr int valid(int value){return value>=0 && value<=count?value:0;}
inline int match(std::wstring_view tag){
    // Windows can return either a script subtag or just a territory.
    auto next=[&]{
        auto n=tag.find_first_of(L"-_");
        auto part=tag.substr(0,n);
        tag.remove_prefix(n==tag.npos?tag.size():n+1);
        return part;
    };
    auto same=[](std::wstring_view a,std::wstring_view b){
        return a.size()==b.size() && CompareStringOrdinal(a.data(),int(a.size()),b.data(),int(b.size()),TRUE)==CSTR_EQUAL;
    };
    auto base=next();
    if(same(base,L"zh")){
        while(!tag.empty()){
            auto part=next();
            if(same(part,L"Hans"))return 1;
            if(same(part,L"Hant")||same(part,L"TW")||same(part,L"HK")||same(part,L"MO"))return 2;
        }
        return 1;
    }
    for(int i=3;i<=count;++i)
        if(same(base,std::wstring_view(languages[i].tag,2)))return i;
    return 0;
}
inline int system(){
    wchar_t tag[LOCALE_NAME_MAX_LENGTH]{};
    if(LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(),SORT_DEFAULT),tag,int(std::size(tag)),0))
        if(int id=match(tag))return id;
    return 3;
}
inline std::atomic<int> selected{1};
inline void use(int preference){
    const int id=valid(preference);
    selected.store(id?id:system(),std::memory_order_relaxed);
}
inline int current(){return selected.load(std::memory_order_relaxed);}
inline const Language& language(){return languages[current()];}
inline const wchar_t* shortName(){
    const auto id=current();
    return id==9?L"Português":id==12?L"Indonesia":languages[id].name;
}

// Use only explicitly marked strings. Never translate arbitrary rendered text,
// file paths, user content, device names, window titles or project data.
namespace detail {
using Row=std::array<const wchar_t*,count>;
struct Catalog {
    std::wstring chars;
    std::unordered_map<std::wstring_view,Row> rows;
    Catalog(){
        auto module=GetModuleHandleW(nullptr);
        auto resource=FindResourceW(module,MAKEINTRESOURCEW(103),RT_RCDATA);
        if(!resource)return;
        auto raw=static_cast<const char*>(LockResource(LoadResource(module,resource)));
        int bytes=int(SizeofResource(module,resource));
        if(!raw || !bytes)return;
        int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,raw,bytes,nullptr,0);
        chars.resize(n);
        if(!n || !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,raw,bytes,chars.data(),n))return;
        // Split in place once. Keys and translation pointers stay valid across
        // language changes, even for workers finishing in the background.
        wchar_t* out=chars.data();
        wchar_t* start=out;
        Row row{};
        int col=0;
        for(int i=0;i<=n;++i){
            wchar_t ch=chars[i];
            if(ch==L'\r')continue;
            if(ch==L'\t'||ch==L'\n'||!ch){
                if(col<count)row[col]=start;
                if(i<n)*out++=0;
                else *out=0;
                ++col;
                start=out;
                if(ch!=L'\t'){
                    if(col==count && *row[0])rows.emplace(row[0],row);
                    col=0;
                }
            }else if(ch==L'\\' && (chars[i+1]==L'n' || chars[i+1]==L's')){
                // Catalog escapes keep line breaks and trailing spaces explicit.
                *out++=chars[++i]==L'n'?L'\n':L' ';
            }else *out++=ch;
        }
    }
};
inline const Catalog& catalog(){
    static const Catalog strings;
    return strings;
}
}
inline const wchar_t* tr(const wchar_t* key){
    int id=current();
    if(id==1 || !key || !*key)return key;
    const auto& rows=detail::catalog().rows;
    auto it=rows.find(key);
    if(it==rows.end())return key;
    auto translated=it->second[id-1];
    return *translated?translated:key;
}
inline std::wstring label(int index){
    if(!index)return std::wstring(tr(L"跟随系统"))+L"  ·  "+languages[system()].name;
    auto entry=languages[valid(index)];
    std::wstring name=entry.name;
    // Keep an ASCII cue on PCs without optional East Asian fonts.
    if(index==1 || index==2 || index==4 || index==5)name+=std::wstring(L"   ")+entry.tag;
    return name;
}
} // namespace winknya::i18n
