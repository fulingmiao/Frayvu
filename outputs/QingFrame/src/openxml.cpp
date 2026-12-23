// Passive, offline fallback for common .pptx / .docx handouts. Read only
// the document's internal Open Packaging parts. No macro, link or OLE activation.
#include "handout.hpp"
#include "draw.hpp"
#include <msopc.h>
#include <shlwapi.h>
#include <xmllite.h>
#pragma comment(lib,"xmllite.lib")

namespace qf {
namespace {
struct Node {
    wstring tag,text;
    vector<std::pair<wstring,wstring>> attrs;
    vector<Node> children;
    bool is(const wchar_t* key) const {
        auto pos=tag.find_last_of(L':');
        return !tag.compare(pos==wstring::npos?0:pos+1,wstring::npos,key);
    }
    const Node& child(const wchar_t* key) const {
        static const Node empty;
        for(auto& c:children)if(c.is(key))return c;
        return empty;
    }
    const Node* find(const wchar_t* key) const {
        if(is(key))return this;
        for(auto& c:children)if(auto n=c.find(key))return n;
        return nullptr;
    }
    const Node& first(const wchar_t* key) const {
        static const Node empty;
        auto n=find(key);
        return n?*n:empty;
    }
    wstring attr(const wchar_t* key) const {
        for(auto& [name,value]:attrs)if(name==key)return value;
        for(auto& [name,value]:attrs) {
            auto pos=name.find_last_of(L':');
            if(pos!=wstring::npos && !name.compare(pos+1,wstring::npos,key))return value;
        }
        return {};
    }
    float num(const wchar_t* key,float def=0) const {
        auto val=attr(key);
        if(val.empty())return def;
        wchar_t* end{};
        double v=wcstod(val.c_str(),&end);
        return end!=val.c_str() && !*end && std::isfinite(v) && std::abs(v)<1e10?float(v):def;
    }
    void collect(wstring& result) const {
        if(is(L"t"))result+=text;
        if(is(L"tab"))result+=L"    ";
        if(is(L"br") && attr(L"type")!=L"page")result+=L"\n";
        for(auto& c:children)c.collect(result);
    }
};
constexpr auto invalid=L"无法读取此文档，请检查是否加密或另存为 PDF。";
struct Container {
    com_ptr<IOpcFactory> factory;
    com_ptr<IOpcPartSet> parts;
    com_ptr<IOpcPackage> package;
    explicit Container(const fs::path& path) {
        check_hresult(CoCreateInstance(__uuidof(OpcFactory),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.put())));
        com_ptr<IStream> stream;
        check_hresult(SHCreateStreamOnFileEx(path.c_str(),STGM_READ|STGM_SHARE_DENY_WRITE,0,FALSE,nullptr,stream.put()));
        require(factory->ReadPackageFromStream(stream.get(),OPC_READ_DEFAULT,package.put()),tr(invalid));
        check_hresult(package->GetPartSet(parts.put()));
    }
    com_ptr<IOpcPart> part(const wstring& name) const {
        com_ptr<IOpcPartUri> uri;
        check_hresult(factory->CreatePartUri(name.c_str(),uri.put()));
        com_ptr<IOpcPart> part;
        require(parts->GetPart(uri.get(),part.put()),tr(invalid));
        return part;
    }
    wstring link(const wstring& from,const wstring& id) const {
        if(id.empty())return {};
        auto p=part(from);
        com_ptr<IOpcRelationshipSet> refs;
        check_hresult(p->GetRelationshipSet(refs.put()));
        com_ptr<IOpcRelationship> ref;
        if(FAILED(refs->GetRelationship(id.c_str(),ref.put())))return {};
        OPC_URI_TARGET_MODE mode{};
        check_hresult(ref->GetTargetMode(&mode));
        if(mode!=OPC_URI_TARGET_MODE_INTERNAL)return {};
        com_ptr<IUri> target;
        check_hresult(ref->GetTargetUri(target.put()));
        com_ptr<IOpcPartUri> base,to;
        check_hresult(p->GetName(base.put()));
        check_hresult(base->CombinePartUri(target.get(),to.put()));
        BSTR path{};
        check_hresult(to->GetPath(&path));
        Finally release([&]{SysFreeString(path);});
        return path?wstring(path,SysStringLen(path)):wstring();
    }
    com_ptr<IStream> stream(const wstring& name,uint64_t limit) const {
        com_ptr<IStream> input;
        check_hresult(part(name)->GetContentStream(input.put()));
        STATSTG stat{};
        check_hresult(input->Stat(&stat,STATFLAG_NONAME));
        if(stat.cbSize.QuadPart>limit)fail(tr(L"内容过多，请将文档分成几份或导出 PDF"));
        return input;
    }
    Node xml(const wstring& partName) const {
        auto input=stream(partName,16u<<20);
        com_ptr<IXmlReader> reader;
        check_hresult(CreateXmlReader(IID_PPV_ARGS(reader.put()),nullptr));
        check_hresult(reader->SetProperty(XmlReaderProperty_DtdProcessing,DtdProcessing_Prohibit));
        check_hresult(reader->SetProperty(XmlReaderProperty_MaxElementDepth,96));
        check_hresult(reader->SetInput(input.get()));
        auto field=[&](bool value) {
            const wchar_t* p{};UINT n{};
            check_hresult(value?reader->GetValue(&p,&n):reader->GetQualifiedName(&p,&n));
            return wstring(p,n);
        };
        Node root;
        vector<Node*> stack{&root};
        int budget=320000;
        XmlNodeType type{};
        HRESULT hr{};
        while((hr=reader->Read(&type))==S_OK) {
            if(--budget<0)fail(tr(L"文档结构过于复杂，请导出 PDF"));
            if(type==XmlNodeType_Element) {
                auto& n=stack.back()->children.emplace_back();
                n.tag=field(false);
                const bool empty=reader->IsEmptyElement()!=FALSE;
                if(reader->MoveToFirstAttribute()==S_OK) {
                    do {
                        if(--budget<0)fail(tr(invalid));
                        n.attrs.emplace_back(field(false),field(true));
                    }while(reader->MoveToNextAttribute()==S_OK);
                    reader->MoveToElement();
                }
                if(!empty)stack.push_back(&n);
            } else if(type==XmlNodeType_EndElement) {
                if(stack.size()<2)fail(tr(invalid));
                stack.pop_back();
            } else if(type==XmlNodeType_Text || type==XmlNodeType_CDATA ||
                     (type==XmlNodeType_Whitespace && stack.back()->is(L"t")))stack.back()->text+=field(true);
        }
        if(FAILED(hr) || root.children.size()!=1 || stack.size()!=1)fail(tr(invalid));
        return std::move(root.children[0]);
    }
};
uint32_t rgb(const wstring& s,uint32_t def) {
    if(s.size()!=6 || s.find_first_not_of(L"0123456789abcdefABCDEF")!=wstring::npos)return def;
    return uint32_t(wcstoul(s.c_str(),nullptr,16));
}
constexpr uint32_t none=0x1000000;
struct Element {
    Box box;
    wstring text,image;
    float size=16;
    uint32_t ink=0x161b28,fill=none,stroke=none;
    bool bold{},round{};
    Align align=Align::Left;
};
struct PageLayout {
    vector<Element> items;
    uint32_t paper=0xffffff;
};
struct SimpleBook final : BoardBook {
    fs::path file;
    bool word{};
    float w{},h{};
    vector<wstring> slides;
    vector<PageLayout> sheets;
    // Do not retain a COM package or an open Office application between
    // page turns. There are no per-page bitmap caches.
    PageLayout slide(const Container&,int index) const;
    void paragraphs(const Container&,const Node&,std::stop_token);
    Image render(int index,Dims size) const override;
};
constexpr auto document=L"/word/document.xml";
constexpr auto presentation=L"/ppt/presentation.xml";
constexpr auto emu=9525.f; // EMU per logical pixel at 96 DPI
uint32_t colorOf(const Node& n,uint32_t fallback) {
    auto& fill=n.child(L"solidFill");
    auto r=fill.child(L"srgbClr").attr(L"val");
    if(!r.empty())return rgb(r,fallback);
    auto scheme=fill.child(L"schemeClr").attr(L"val");
    if(scheme==L"lt1" || scheme==L"bg1")return 0xffffff;
    if(scheme==L"dk1" || scheme==L"tx1")return 0x111111;
    if(scheme==L"accent1")return 0x3574bd;
    return fallback;
}
Align alignment(const wstring& value) {
    if(value==L"ctr" || value==L"center")return Align::Center;
    return value==L"r" || value==L"right"?Align::Right:Align::Left;
}
PageLayout SimpleBook::slide(const Container& pkg,int index) const {
    auto& path=slides.at(index);
    auto xml=pkg.xml(path);
    auto& page=xml.child(L"cSld");
    PageLayout out;
    out.paper=colorOf(page.first(L"bgPr"),0xffffff);
    float cursor=36;
    for(auto& node:page.child(L"spTree").children) {
        if(!node.is(L"sp") && !node.is(L"pic") && !node.is(L"graphicFrame"))continue;
        auto& props=node.child(L"spPr");
        auto& transform=node.first(L"xfrm");
        auto& off=transform.child(L"off");
        auto& ext=transform.child(L"ext");
        auto& ph=node.first(L"ph");
        bool title=ph.attr(L"type")==L"title" || ph.attr(L"type")==L"ctrTitle";
        Element item;
        if(!ext.tag.empty())item.box={off.num(L"x")/emu,off.num(L"y")/emu,ext.num(L"cx")/emu,ext.num(L"cy")/emu};
        else {
            item.box={w*.06f,cursor,w*.88f,title?80.f:std::max(48.f,h-cursor-15)};
            cursor+=item.box.h+8;
        }
        if(item.box.w<=0 || item.box.h<=0 || item.box.w>20000 || item.box.h>20000)continue;
        item.fill=colorOf(props,none);
        item.stroke=colorOf(props.child(L"ln"),none);
        item.round=props.child(L"prstGeom").attr(L"prst")==L"ellipse";
        if(node.is(L"pic"))item.image=pkg.link(path,node.first(L"blip").attr(L"embed"));
        auto& tx=node.child(L"txBody");
        auto& style=tx.find(L"rPr")?tx.first(L"rPr"):tx.first(L"defRPr");
        item.size=std::clamp(style.num(L"sz",title?3300.f:1800.f)/75,7.f,280.f);
        item.ink=colorOf(style,0x182438);
        item.bold=style.num(L"b",title?1.f:0.f)!=0;
        item.align=alignment(tx.first(L"pPr").attr(L"algn"));
        for(auto& p:tx.children)if(p.is(L"p")) {
            if(!item.text.empty())item.text+=L"\n";
            p.collect(item.text);
        }
        if(node.is(L"graphicFrame")) {
            for(auto& tr:node.first(L"tbl").children)if(tr.is(L"tr")){
                for(auto& cell:tr.children)if(cell.is(L"tc")){cell.collect(item.text);item.text+=L"      ";}
                item.text+=L"\n";
            }
        }
        if(item.text.empty() && item.fill==none && item.stroke==none && item.image.empty())continue;
        if(!item.text.empty() && item.fill==none && item.stroke==none && item.image.empty()) {
            auto& body=tx.child(L"bodyPr");
            float indent=body.num(L"lIns",91440)/emu;
            item.box.x+=indent;item.box.w-=indent;
            if(body.attr(L"anchor")!=L"ctr" && item.text.find(L'\n')==wstring::npos && !ext.tag.empty()){
                item.box.y+=body.num(L"tIns",45720)/emu;
                item.box.h=std::min(item.box.h,item.size*1.65f);
            }
        }
        out.items.push_back(std::move(item));
    }
    return out;
}
void SimpleBook::paragraphs(const Container& pkg,const Node& body,std::stop_token stop) {
    auto& section=body.first(L"sectPr");
    auto& page=section.child(L"pgSz");
    auto& margin=section.child(L"pgMar");
    w=std::clamp(page.num(L"w",12240)/15.f,240.f,3500.f);
    h=std::clamp(page.num(L"h",15840)/15.f,240.f,3500.f);
    auto side=[&](const wchar_t* key,float span){return std::clamp(margin.num(key,1080)/15.f,0.f,span*.38f);};
    float left=side(L"left",w),top=side(L"top",h),content=w-left-side(L"right",w),bottom=h-side(L"bottom",h);
    float y=top;
    auto advance=[&]{
        if(sheets.size()>=4096)fail(tr(invalid));
        sheets.emplace_back();y=top;
    };
    auto space=[&](float height) {if(y>top && y+height>bottom)advance();};
    advance();
    Canvas measure;
    bool breakPending=false;
    for(auto& n:body.children) {
        if(stop.stop_requested())return;
        if(!n.is(L"p") && !n.is(L"tbl"))continue;
        auto& props=n.child(L"pPr");
        if(breakPending || (!props.child(L"pageBreakBefore").tag.empty() && y>top))advance();
        breakPending=false;
        if(n.is(L"tbl")) {
            for(auto& tr:n.children)if(tr.is(L"tr")){
                auto cols=std::count_if(tr.children.begin(),tr.children.end(),[](auto& e){return e.is(L"tc");});
                if(!cols)continue;
                const float width=content/cols;
                float x=left,line=31;
                vector<Element> cells;
                for(auto& tc:tr.children)if(tc.is(L"tc")) {
                    Element e;
                    tc.collect(e.text);e.size=14.f;e.stroke=0x94a4b8;
                    e.fill=rgb(tc.first(L"shd").attr(L"fill"),0xffffff);
                    line=std::max(line,8.f+std::min(6.f,std::ceil(measure.measure(e.text,e.size)/std::max(10.f,width-8)))*21.f);
                    e.box={x,y,width,line};
                    cells.push_back(std::move(e));x+=width;
                }
                space(line);
                for(auto& e:cells){e.box.y=y;e.box.h=line;sheets.back().items.push_back(std::move(e));}
                y+=line;
            }
            y+=8;
            continue;
        }
        auto style=props.child(L"pStyle").attr(L"val");
        bool heading=style.starts_with(L"Heading") || style==L"Title";
        auto& r=n.first(L"rPr");
        Element text;
        text.size=std::clamp(r.child(L"sz").num(L"val",heading?34.f:22.f)*(2.f/3.f),8.f,150.f);
        text.bold=heading || (!r.child(L"b").tag.empty() && r.child(L"b").attr(L"val")!=L"0");
        text.ink=rgb(r.child(L"color").attr(L"val"),heading?0x204782:0x131820);
        text.align=alignment(props.first(L"jc").attr(L"val"));
        const float lineHeight=text.size*1.56f;
        auto emit=[&](wstring row) {
            space(lineHeight);
            text.text=std::move(row);
            text.box={left,y,content,lineHeight};
            sheets.back().items.push_back(text);
            y+=lineHeight;
        };
        auto paragraph=[&](const wstring& value) {
            // Fit one logical line at a time. Keep surrogate pairs together.
            for(size_t start=0;start<value.size();) {
                if(stop.stop_requested())return;
                size_t next=value.find(L'\n',start);
                size_t limit=next==wstring::npos?value.size():next;
                if(start==limit){emit(L"");++start;continue;}
                size_t lo=1,hi=std::min<size_t>(limit-start,1200);
                while(lo<hi) {
                    auto mid=(lo+hi+1)/2;
                    if(measure.measure(value.substr(start,mid),text.size,text.bold?650:400)>content-1)hi=mid-1;
                    else lo=mid;
                }
                if(start+lo<limit) {
                    auto split=value.rfind(L' ',start+lo-1);
                    if(split!=wstring::npos && split>start+lo*2/3)lo=split-start+1;
                    else if(IS_HIGH_SURROGATE(value[start+lo-1]))lo=lo>1?lo-1:2;
                }
                emit(value.substr(start,lo));start+=lo;
                if(start==limit && next!=wstring::npos)++start;
            }
        };
        bool any=false;
        wstring line;
        auto flush=[&] {
            if(line.empty())return;
            if(breakPending){advance();breakPending=false;}
            paragraph(line);line.clear();any=true;
        };
        auto visit=[&](auto& walk,const Node& run)->void {
            if(run.is(L"t"))line+=run.text;
            else if(run.is(L"tab"))line+=L"    ";
            else if(run.is(L"br") || run.is(L"lastRenderedPageBreak")) {
                if(run.attr(L"type")==L"page" || run.is(L"lastRenderedPageBreak")) {
                    flush();breakPending=true;
                } else line+=L"\n";
            } else if(run.is(L"drawing")) {
                flush();
                if(breakPending){advance();breakPending=false;}
                auto& ext=run.first(L"extent");
                Element e;
                e.image=pkg.link(document,run.first(L"blip").attr(L"embed"));
                if(e.image.empty())return;
                float iw=std::clamp(ext.num(L"cx",240*emu)/emu,2.f,10000.f);
                float ih=std::clamp(ext.num(L"cy",160*emu)/emu,2.f,10000.f);
                auto ratio=std::min({content/iw,(bottom-top)/ih,1.f});
                space(ih*ratio);
                float x=text.align==Align::Center?left+(content-iw*ratio)*.5f:left;
                e.box={x,y,iw*ratio,ih*ratio};
                sheets.back().items.push_back(std::move(e));
                y+=ih*ratio;any=true;
            } else if(!run.is(L"del"))for(auto& s:run.children)walk(walk,s);
        };
        visit(visit,n);flush();
        if(!any && !breakPending)y+=lineHeight;
        y+=std::clamp(props.child(L"spacing").num(L"after",120)/15.f,0.f,100.f);
    }
}
Image SimpleBook::render(int index,Dims size) const {
    // Reopen for this page only. No persistent Office dependency or lock.
    Container pkg(file);
    PageLayout local;
    if(!word)local=slide(pkg,index);
    auto& layout=word?sheets.at(index):local;
    if(layout.items.empty() && !word)fail(tr(L"此页包含不支持的图形，请另存为 PDF 后导入"));
    auto [rw,rh]=contained(w,h,size);
    auto dc=CreateCompatibleDC(nullptr);
    if(!dc)fail(tr(L"页面内存不足"));
    Finally release([&]{DeleteDC(dc);});
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),rw,-rh,1,32,BI_RGB};
    void* bits{};
    auto bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if(!bitmap || !bits)fail(tr(L"页面内存不足"));
    auto old=SelectObject(dc,bitmap);
    Finally restore([&]{SelectObject(dc,old);DeleteObject(bitmap);});
    float scale=std::min(rw/w,rh/h);
    Canvas c;
    c.begin(dc,rw,rh,scale*96);
    c.box({0,0,w+2,h+2},0,layout.paper);
    uint64_t picturePixels=0;
    for(auto& e:layout.items) {
        auto b=e.box;
        if(b.w<=0 || b.h<=0)continue;
        if(e.fill!=none)c.box(b,e.round?std::min(b.w,b.h)*.5f:0,e.fill);
        if(e.stroke!=none)c.stroke(b,e.round?std::min(b.w,b.h)*.5f:0,e.stroke);
        if(!e.image.empty()) {
            Dims fit{std::clamp(int(std::ceil(b.w*scale)),1,rw),std::clamp(int(std::ceil(b.h*scale)),1,rh)};
            picturePixels+=uint64_t(fit.w)*fit.h;
            if(picturePixels>96'000'000)fail(tr(L"此页图片过多，请导出 PDF"));
            auto input=pkg.stream(e.image,64u<<20);
            auto im=paperPicture(input.get(),fit);
            c.alphaImage(im,b);
        }
        if(!e.text.empty()) {
            if(e.stroke!=none && b.w>10)b={b.x+4,b.y,b.w-8,b.h};
            c.text(e.text,b,e.size,e.ink,e.bold?650:400,e.align,true);
        }
    }
    c.end();GdiFlush();
    auto p=static_cast<BYTE*>(bits);
    Image im{rw,rh,vector<BYTE>(p,p+size_t(rw)*rh*4)};
    for(size_t i=3;i<im.bgra.size();i+=4)im.bgra[i]=255;
    return im;
}
}
std::shared_ptr<BoardBook> simpleOffice(const fs::path& file,std::stop_token stop) {
    auto src=std::make_shared<SimpleBook>();
    src->file=file;src->simplified=true;
    Container pkg(file);
    src->word=!_wcsicmp(file.extension().c_str(),L".docx");
    if(src->word) {
        auto xml=pkg.xml(document);
        src->paragraphs(pkg,xml.child(L"body"),stop);
        src->count=int(src->sheets.size());
    } else {
        auto p=pkg.xml(presentation);
        auto& size=p.child(L"sldSz");
        src->w=std::clamp(size.num(L"cx",1280*emu)/emu,60.f,12000.f);
        src->h=std::clamp(size.num(L"cy",720*emu)/emu,60.f,12000.f);
        for(auto& ref:p.child(L"sldIdLst").children) {
            if(stop.stop_requested())return {};
            if(!ref.is(L"sldId"))continue;
            auto slide=pkg.link(presentation,ref.attr(L"r:id"));
            if(slide.empty() || src->slides.size()>=4096)fail(tr(invalid));
            src->slides.push_back(slide);
        }
        src->count=int(src->slides.size());
    }
    if(!src->count)fail(tr(invalid));
    return src;
}
} // namespace qf
