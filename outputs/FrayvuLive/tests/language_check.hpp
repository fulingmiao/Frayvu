#pragma once
#include "../src/language.hpp"

namespace winknya::test {
// Exercise the UTF-8 data actually linked into the executable, including the
// column order used by saved preferences and the lifetime of returned strings.
inline bool checkLanguages(size_t minimumRows) {
    using namespace winknya::i18n;
    constexpr const wchar_t* expected[]{
        L"设置",L"設定",L"Settings",L"設定",L"설정",L"Paramètres",L"Einstellungen",
        L"Ajustes",L"Configurações",L"Настройки",L"Impostazioni",L"Pengaturan"
    };
    static_assert(std::size(expected)==count);
    const auto& rows=detail::catalog().rows;
    if(rows.size()<minimumRows)return false;
    for(const auto& [key,cols]:rows){
        if(key.empty() || key!=cols[0])return false;
        for(auto col:cols)if(!col || !*col)return false;
    }
    const int initial=current();
    bool ok=match(L"zh-HK")==2 && match(L"zh-Hant-TW")==2 && match(L"zh_Hans_SG")==1 &&
            match(L"PT-pt")==9 && match(L"id-ID")==12 && !match(L"xx") &&
            !valid(-1) && !valid(count+1) && !label(0).empty();
    use(3);
    const auto* cached=tr(L"设置");
    for(int id=1;id<=count;++id){
        use(id);
        ok&=current()==id && match(language().tag)==id && !label(id).empty() &&
            std::wstring_view(tr(L"设置"))==expected[id-1] &&
            std::wstring_view(tr(L"X/未登记的文件名"))==L"X/未登记的文件名";
    }
    use(0);
    ok&=current()==winknya::i18n::system() && std::wstring_view(cached)==L"Settings";
    use(initial);
    return ok;
}
}
