#include "handout.hpp"
#include <comdef.h>
#include <fstream>
#pragma comment(lib,"comsuppw.lib")

namespace qf {
namespace {
using V=_variant_t;
struct Automation {
    com_ptr<IDispatch> object;
    explicit Automation(const wchar_t* name) {
        CLSID id{};
        check_hresult(CLSIDFromProgID(name,&id));
        check_hresult(CoCreateInstance(id,nullptr,CLSCTX_LOCAL_SERVER,IID_PPV_ARGS(object.put())));
    }
    explicit Automation(const V& v) {
        if(v.vt!=VT_DISPATCH || !v.pdispVal)fail(tr(L"本机 Office 未能打开课件"));
        object.copy_from(v.pdispVal);
    }
    V call(const wchar_t* key,WORD flags=DISPATCH_PROPERTYGET,vector<V> params={}) const {
        auto name=const_cast<wchar_t*>(key);
        DISPID id{};
        check_hresult(object->GetIDsOfNames(IID_NULL,&name,1,LOCALE_USER_DEFAULT,&id));
        std::reverse(params.begin(),params.end());
        DISPID put=DISPID_PROPERTYPUT;
        bool set=flags==DISPATCH_PROPERTYPUT;
        DISPPARAMS args{params.empty()?nullptr:params.data(),set?&put:nullptr,UINT(params.size()),set?1u:0u};
        V out;
        EXCEPINFO error{};
        Finally clear([&]{SysFreeString(error.bstrSource);SysFreeString(error.bstrDescription);SysFreeString(error.bstrHelpFile);});
        check_hresult(object->Invoke(id,IID_NULL,LOCALE_USER_DEFAULT,flags,&args,&out,&error,nullptr));
        return out;
    }
    void set(const wchar_t* name,V value) const {call(name,DISPATCH_PROPERTYPUT,{value});}
    long number(const wchar_t* name) const {return static_cast<long>(call(name));}
    void close(bool word) const noexcept {
        try {call(L"Close",DISPATCH_METHOD,word?vector<V>{V(0L)}:vector<V>{});}catch(...){}
    }
};
struct Scratch {
    fs::path dir,file;
    Scratch() {
        GUID id{};check_hresult(CoCreateGuid(&id));
        wchar_t name[48]{};
        StringFromGUID2(id,name,int(std::size(name)));
        dir=fs::temp_directory_path()/(L"WinkNya-"+wstring(name));
        file=dir/L"pages.pdf";
        if(!CreateDirectoryW(dir.c_str(),nullptr))fail(tr(L"无法创建临时目录"));
    }
    ~Scratch() {
        DeleteFileW(file.c_str());
        RemoveDirectoryW(dir.c_str());
    }
};
bool localOfficeFile(const fs::path& f) {
    // Never ask Office to bypass Protected View. Remote or downloaded files
    // can still be read by the passive OOXML viewer.
    if(GetDriveTypeW(f.root_path().c_str())!=DRIVE_FIXED)return false;
    const auto zone=f.wstring()+L":Zone.Identifier";
    HANDLE stream=CreateFileW(zone.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(stream==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND;
    CloseHandle(stream);
    return false;
}
void exportPDF(const fs::path& file,const fs::path& temp,bool word,std::stop_token stop) {
    Automation app(word?L"Word.Application":L"PowerPoint.Application");
    Automation list(app.call(word?L"Documents":L"Presentations"));
    // PowerPoint may be a singleton. Do not change an interactive instance,
    // close someone else's document, quit a shared application, or touch MRU.
    if(list.number(L"Count")!=0 || app.number(L"Visible")!=0)fail(tr(L"本机 Office 正在使用"));
    Finally exit([&]{
        try {
            if(!list.number(L"Count") && !app.number(L"Visible"))
                app.call(L"Quit",DISPATCH_METHOD,word?vector<V>{V(0L)}:vector<V>{});
        }catch(...){}
    });
    if(stop.stop_requested())return;
    auto open=[&]{
        auto previous=app.call(L"AutomationSecurity");
        Finally restore([&]{try{app.set(L"AutomationSecurity",previous);}catch(...){}});
        app.set(L"AutomationSecurity",V(3L)); // msoAutomationSecurityForceDisable
        if(app.number(L"AutomationSecurity")!=3)fail(tr(L"无法关闭宏，已取消导入"));
        if(!word)return list.call(L"Open",DISPATCH_METHOD,{V(file.c_str()),V(-1L),V(-1L),V(0L)});
        V missing(DISP_E_PARAMNOTFOUND,VT_ERROR);
        // ConfirmConversions off, read-only, no recent entry, no password UI,
        // no document window and no encoding prompt.
        return list.call(L"Open",DISPATCH_METHOD,{V(file.c_str()),V(false),V(true),V(false),V(L""),
            missing,missing,missing,missing,missing,missing,V(false),V(false),missing,V(true)});
    };
    Automation document(open());
    Finally close([&]{document.close(word);});
    if(stop.stop_requested())return;
    if(word)document.call(L"ExportAsFixedFormat",DISPATCH_METHOD,{V(temp.c_str()),V(17L),V(false)});
    else document.call(L"SaveCopyAs",DISPATCH_METHOD,{V(temp.c_str()),V(32L)});
}
}
std::shared_ptr<BoardBook> officeHandout(const fs::path& f,Dims,std::stop_token stop) {
    const auto ext=f.extension();
    bool word=!_wcsicmp(ext.c_str(),L".doc") || !_wcsicmp(ext.c_str(),L".docx");
    const bool modern=!_wcsicmp(ext.c_str(),L".pptx") || !_wcsicmp(ext.c_str(),L".docx");
    if(localOfficeFile(f))try {
        Scratch output;
        exportPDF(f,output.file,word,stop);
        if(stop.stop_requested())return {};
        return pdfHandout(output.file,true);
    } catch(...) {
        if(stop.stop_requested())return {};
    }
    if(modern) {
        try {return simpleOffice(f,stop);}
        catch(...) {fail(tr(L"无法读取文档，请检查格式和密码，或导出为 PDF 后重试。"));}
    }
    fail(word?tr(L"旧版 DOC 需要本机 Word。请关闭正在使用的 Word 或另存为 DOCX、PDF。"):
              tr(L"旧版 PPT 需要本机 PowerPoint。请关闭正在使用的 PowerPoint 或另存为 PPTX、PDF。"));
}
} // namespace qf
