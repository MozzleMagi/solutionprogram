#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <objidl.h>
#include <propidl.h>
#include <gdiplus.h>
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <thread>
#include <sstream>
#include <set>
#include "model.h"
#include "diagram.h"
#include "ui_style.h"

using namespace Gdiplus;
using std::string;
using std::wstring;
constexpr UINT Loaded=WM_APP+1;
enum { Open=101,Back,ShowDiagram,Expand,Collapse,Export,Fit,Nav,Grid,FilterName,FilterLogical,FilterType,Canvas,Detail,Subtabs,OpenComponent };
const Color bg(247,248,251),ink(35,40,52),muted(100,109,125),accent(98,65,170),line(211,216,226);
static wstring wide(const string& s){
    if(s.empty())return {};
    int n=MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),nullptr,0);
    wstring w(size_t(n),L'\0');if(n)MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),w.data(),n);return w;
}
static string narrow(const wstring& w){
    if(w.empty())return {};
    int n=WideCharToMultiByte(CP_UTF8,0,w.data(),int(w.size()),nullptr,0,nullptr,nullptr);
    string s(size_t(n),'\0');if(n)WideCharToMultiByte(CP_UTF8,0,w.data(),int(w.size()),s.data(),n,nullptr,nullptr);return s;
}
static wstring windowText(HWND h){int n=GetWindowTextLengthW(h);wstring s(size_t(n)+1,L'\0');GetWindowTextW(h,s.data(),n+1);s.resize(size_t(n));return s;}
static void setText(HWND h,const string& s){
    auto w=wide(s);wstring out;out.reserve(w.size());
    for(size_t i=0;i<w.size();i++){if(w[i]==L'\n'&&(i==0||w[i-1]!=L'\r'))out+=L'\r';out+=w[i];}SetWindowTextW(h,out.c_str());
}
static string fold(const string& s){auto w=wide(s);if(!w.empty())CharLowerBuffW(w.data(),DWORD(w.size()));return narrow(w);}
static void text(Graphics& g,const string& s,RectF rect,float size,Color color,bool bold=false,bool wrap=false){
    Font face(L"Segoe UI",size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
    SolidBrush brush(color);StringFormat format(StringFormat::GenericTypographic());
    format.SetTrimming(StringTrimmingEllipsisCharacter);
    format.SetFormatFlags(StringFormatFlagsLineLimit|(wrap?0:StringFormatFlagsNoWrap));
    auto w=wide(s);g.DrawString(w.c_str(),int(w.size()),&face,rect,&format,&brush);
}
static void roundedRect(Graphics& g,::Rect r,float radius,Color fill,Color stroke,float width=1){
    radius=std::min(radius,std::min(r.w,r.h)/2);float q=2*radius;
    GraphicsPath p;p.AddArc(r.x,r.y,q,q,180,90);p.AddArc(r.x+r.w-q,r.y,q,q,270,90);
    p.AddArc(r.x+r.w-q,r.y+r.h-q,q,q,0,90);p.AddArc(r.x,r.y+r.h-q,q,q,90,90);p.CloseFigure();
    SolidBrush brush(fill);g.FillPath(&brush,&p);if(width>0){Pen pen(stroke,width);g.DrawPath(&pen,&p);}
}
static string actionType(const Card& c){
    if(c.type=="OpenApiConnection"||c.type=="OpenApiConnectionWebhook"){
        auto m=lower(c.metadata);
        if(m.find("shared_commondataservice")!=string::npos)return "Dataverse";
        if(m.find("shared_sharepoint")!=string::npos)return "SharePoint";
        if(m.find("shared_office365")!=string::npos)return "Office 365";
        return "Connector";
    }
    if(c.type=="Foreach")return "Apply to each";
    if(c.type=="If")return "Condition";
    if(c.type=="ParseJson")return "Parse JSON";
    if(c.type=="Workflow")return "Child flow";
    return c.type;
}
static Color actionColor(const Card& c){
    auto t=actionType(c);
    if(t=="Dataverse"||t=="SharePoint"||c.type=="Request"||c.type=="Recurrence")return Color(22,122,108);
    if(c.type=="Terminate")return Color(167,58,69);
    if(c.expandable)return Color(101,66,158);
    if(t=="Connector"||t=="Office 365"||c.type=="Http")return Color(43,104,178);
    return Color(105,76,160);
}
static ::Rect headerContent(const Card& c){
    auto r=c.rect;if(c.container&&r.w>310){r.x+=(r.w-310)/2;r.w=310;}return r;
}
static string edgeLabel(const string& value){
    if(value.empty())return {};
    auto j=Json::parse(value,nullptr,false);
    if(!j.is_array())return value;
    if(j.size()==1&&j[0]=="Succeeded")return {};
    string out;
    for(auto& x:j){if(!x.is_string())continue;auto t=x.get<string>();if(t=="TimedOut")t="Timed out";if(!out.empty())out+=" · ";out+=t;}
    return out;
}
static void render(Graphics& g,const Diagram& d){
    g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    const Color white(255,255,255),frameFill(252,251,254),frameBorder(209,202,225),edgeColor(131,141,156);
    Pen edgePen(edgeColor,1.6f);edgePen.SetLineJoin(LineJoinRound);
    for(auto& f:d.frames){
        auto r=f.rect;
        if(f.title.empty()){
            roundedRect(g,r,9,frameFill,frameBorder,1.4f);
        }else{
            roundedRect(g,r,7,white,line,1);
            Color tint=f.title=="True"?Color(226,244,234):f.title=="False"?Color(252,233,235):Color(239,233,250);
            Color fg=f.title=="True"?Color(32,112,69):f.title=="False"?Color(154,57,67):accent;
            roundedRect(g,{r.x+1,r.y+1,r.w-2,31},6,tint,tint,0);
            text(g,f.title,RectF(r.x+11,r.y+8,r.w-22,23),13,fg,true);
        }
    }
    for(auto& e:d.edges){
        bool horizontal=std::abs(e.x2-e.x1)>30&&std::abs(e.y2-e.y1)<30;
        PointF p[4];
        if(horizontal){float m=(e.x1+e.x2)/2;p[0]={e.x1,e.y1};p[1]={m,e.y1};p[2]={m,e.y2};p[3]={e.x2,e.y2};}
        else{float m=(e.y1+e.y2)/2;p[0]={e.x1,e.y1};p[1]={e.x1,m};p[2]={e.x2,m};p[3]={e.x2,e.y2};}
        g.DrawLines(&edgePen,p,4);
        float dx=p[3].X-p[2].X,dy=p[3].Y-p[2].Y;float l=std::sqrt(dx*dx+dy*dy);
        if(l>0.1f){dx/=l;dy/=l;PointF a[3]={{p[3].X,p[3].Y},{p[3].X-dx*7-dy*3.5f,p[3].Y-dy*7+dx*3.5f},{p[3].X-dx*7+dy*3.5f,p[3].Y-dy*7-dx*3.5f}};SolidBrush arrow(edgeColor);g.FillPolygon(&arrow,a,3);}
        auto label=edgeLabel(e.label);
        if(!label.empty())text(g,label,RectF((e.x1+e.x2)/2+7,(e.y1+e.y2)/2-16,230,24),11,muted);
    }
    for(auto& c:d.cards){
        auto r=c.rect,content=headerContent(c);
        auto color=actionColor(c);
        bool container=c.container;
        if(container){
            roundedRect(g,{r.x+1,r.y+1,r.w-2,r.h-2},8,Color(240,235,249),Color(240,235,249),0);
            SolidBrush tint(Color(240,235,249));g.FillRectangle(&tint,r.x+1.f,r.y+r.h-9.f,r.w-2.f,8.f);
            Pen divider(frameBorder,1);g.DrawLine(&divider,r.x+1,r.y+r.h,r.x+r.w-1,r.y+r.h);
        }else{
            roundedRect(g,{r.x+1,r.y+3,r.w,r.h},8,Color(18,40,32,70),Color(0,0,0,0),0);
            roundedRect(g,r,8,white,line,1);
        }
        roundedRect(g,{content.x+13,content.y+16,35,35},7,color,color,0);
        string symbol=c.expandable?(c.type=="If"?"?":c.type=="Foreach"||c.type=="Until"?"↻":"{}"):c.type=="Terminate"?"■":c.type=="Request"||c.type=="Recurrence"?"↗":"≡";
        Font icon(L"Segoe UI Symbol",16,FontStyleRegular,UnitPixel);SolidBrush iconBrush(white);
        StringFormat center;center.SetAlignment(StringAlignmentCenter);center.SetLineAlignment(StringAlignmentCenter);
        auto glyph=wide(symbol);g.DrawString(glyph.c_str(),int(glyph.size()),&icon,RectF(content.x+13,content.y+16,35,35),&center,&iconBrush);
        const float available=content.w-64-(c.expandable?23:0);
        text(g,c.name,RectF(content.x+59,content.y+10,available,43),15,ink,true,true);
        text(g,actionType(c),RectF(content.x+59,content.y+56,available,19),12,muted);
        if(c.expandable){
            float cx=content.x+content.w-18,cy=content.y+23;
            Pen mark(color,1.8f);mark.SetStartCap(LineCapRound);mark.SetEndCap(LineCapRound);
            if(c.collapsed){g.DrawLine(&mark,cx-4,cy,cx+4,cy);g.DrawLine(&mark,cx,cy-4,cx,cy+4);}
            else {g.DrawLine(&mark,cx-4,cy-2,cx,cy+2);g.DrawLine(&mark,cx,cy+2,cx+4,cy-2);}
        }
    }
}
static string xmlEscape(const string& s){string out;for(char c:s){switch(c){case '&':out+="&amp;";break;case '<':out+="&lt;";break;case '>':out+="&gt;";break;case '"':out+="&quot;";break;default:if((unsigned char)c>=32||c=='\n'||c=='\t')out+=c;}}return out;}
static void saveSvg(const std::filesystem::path& path,const Diagram& d){
    std::ofstream o(path,std::ios::binary);if(!o)throw std::runtime_error("Cannot write SVG.");
    o<<"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\""<<d.width<<"\" height=\""<<d.height<<"\" viewBox=\"0 0 "<<d.width<<" "<<d.height<<"\"><rect width=\"100%\" height=\"100%\" fill=\"#f7f8fb\"/><defs><marker id=\"arrow\" markerWidth=\"8\" markerHeight=\"8\" refX=\"7\" refY=\"4\" orient=\"auto\"><path d=\"M0 0L8 4L0 8Z\" fill=\"#838d9c\"/></marker></defs><g font-family=\"Segoe UI, sans-serif\">";
    auto rect=[&](::Rect r,const char* fill,const char* stroke,float radius=8){o<<"<rect x=\""<<r.x<<"\" y=\""<<r.y<<"\" width=\""<<r.w<<"\" height=\""<<r.h<<"\" rx=\""<<radius<<"\" fill=\""<<fill<<"\" stroke=\""<<stroke<<"\"/>";};
    auto label=[&](float x,float y,const string& s,int size,const char* color,bool bold=false){o<<"<text x=\""<<x<<"\" y=\""<<y<<"\" font-size=\""<<size<<"\" font-weight=\""<<(bold?600:400)<<"\" fill=\""<<color<<"\">"<<xmlEscape(s)<<"</text>";};
    for(auto& f:d.frames){
        auto r=f.rect;
        rect(r,f.title.empty()?"#fcfbfe":"#ffffff",f.title.empty()?"#d1cae1":"#d3d8e2");
        if(!f.title.empty()){
            rect({r.x+1,r.y+1,r.w-2,31},f.title=="True"?"#e2f4ea":f.title=="False"?"#fce9eb":"#efe9fa","none",6);
            label(r.x+11,r.y+21,f.title,13,f.title=="True"?"#207045":f.title=="False"?"#9a3943":"#6241aa",true);
        }
    }
    for(auto& e:d.edges){
        bool horizontal=std::abs(e.x2-e.x1)>30&&std::abs(e.y2-e.y1)<30;
        o<<"<path d=\"M"<<e.x1<<" "<<e.y1;
        if(horizontal){float x=(e.x1+e.x2)/2;o<<" H"<<x<<" V"<<e.y2<<" H"<<e.x2;}
        else{float y=(e.y1+e.y2)/2;o<<" V"<<y<<" H"<<e.x2<<" V"<<e.y2;}
        o<<"\" fill=\"none\" stroke=\"#838d9c\" stroke-width=\"1.6\" stroke-linejoin=\"round\" marker-end=\"url(#arrow)\"/>";
        auto name=edgeLabel(e.label);if(!name.empty())label((e.x1+e.x2)/2+7,(e.y1+e.y2)/2-4,name,11,"#646d7d");
    }
    for(auto& c:d.cards){
        auto r=c.rect,head=headerContent(c);
        rect(r,c.container?"#f0ebf9":"#ffffff",c.container?"#d1cae1":"#d3d8e2");
        if(c.container)rect({r.x+1,r.y+r.h-10,r.w-2,9},"#f0ebf9","none",0);
        auto color=actionColor(c);
        char hex[8]{};snprintf(hex,sizeof(hex),"#%02x%02x%02x",unsigned(color.GetR()),unsigned(color.GetG()),unsigned(color.GetB()));
        rect({head.x+13,head.y+16,35,35},hex,"none",7);
        string symbol=c.expandable?(c.type=="If"?"?":c.type=="Foreach"||c.type=="Until"?"↻":"{}"):c.type=="Terminate"?"■":c.type=="Request"||c.type=="Recurrence"?"↗":"≡";
        o<<"<text x=\""<<head.x+30.5f<<"\" y=\""<<head.y+39<<"\" text-anchor=\"middle\" font-size=\"16\" fill=\"white\">"<<xmlEscape(symbol)<<"</text>";
        float available=head.w-64-(c.expandable?23:0);
        o<<"<svg x=\""<<head.x+59<<"\" y=\""<<head.y+10<<"\" width=\""<<available<<"\" height=\"44\" overflow=\"hidden\"><title>"<<xmlEscape(c.name)<<"</title>";
        // Preserve the full action name in the title; split the visible text at
        // a word boundary rather than slicing a UTF-8 byte sequence.
        auto name=wide(c.name);size_t limit=std::max<size_t>(1,size_t(available/7.4f));
        size_t pos=0;
        for(int row=0;row<2&&pos<name.size();row++){
            size_t end=std::min(pos+limit,name.size());
            if(end<name.size()){auto gap=name.rfind(L' ',end);if(gap!=wstring::npos&&gap>pos)end=gap;}
            auto line=name.substr(pos,end-pos);pos=end;while(pos<name.size()&&name[pos]==L' ')pos++;
            if(row==1&&pos<name.size())line+=L"…";
            label(0,float(15+row*19),narrow(line),15,"#232834",true);
        }
        o<<"</svg>";
        label(head.x+59,head.y+69,actionType(c),12,"#646d7d");
    }
    o<<"</g></svg>";if(!o)throw std::runtime_error("SVG write failed.");
}
struct LoadResult{std::unique_ptr<Solution> solution;string error;};
struct App{
    HWND window=nullptr,nav=nullptr,grid=nullptr,detail=nullptr,canvas=nullptr,status=nullptr,heading=nullptr;
    HWND open=nullptr,back=nullptr,show=nullptr,expand=nullptr,collapse=nullptr,exportBtn=nullptr,fit=nullptr;
    HWND filters[3]{},tabs=nullptr,navLabel=nullptr,detailLabel=nullptr,openComponent=nullptr,brand=nullptr,localLabel=nullptr,breadcrumb=nullptr;
    HFONT sectionFont=nullptr,brandFont=nullptr;
    HIMAGELIST rowHeight=nullptr;
    std::vector<string> subtabs;
    string subcategory="Overview";
    struct Location { int owner,selection; string tab; std::vector<wstring> filters; int sort; bool ascending; };
    std::vector<Location> history;
    bool changingFilters=false;
    HFONT font=nullptr,titleFont=nullptr,mono=nullptr;
    std::unique_ptr<Solution> solution;
    std::thread worker;
    bool loading=false,graphMode=false,relationshipMode=false;
    int parent=-1,selected=-1,graphItem=-1,sortColumn=0;bool ascending=true;
    string category="Overview";
    std::vector<string> categories;
    std::vector<int> rows;
    Diagram diagram;Json activeFlow;std::set<string> folded;
    float zoom=1,panX=0,panY=0;bool dragging=false;POINT last{};
    UINT dpi=96;
    ~App(){if(worker.joinable())worker.join();if(rowHeight)ImageList_Destroy(rowHeight);for(auto f:{font,titleFont,mono,sectionFont,brandFont})if(f)DeleteObject(f);}
    int scale(int v)const{return MulDiv(v,int(dpi),96);}
    HWND control(const wchar_t* cls,const wchar_t* title,DWORD style,int id=0,DWORD ex=0){
        bool button=lstrcmpiW(cls,L"BUTTON")==0;
        if(button)style=(style&~BS_TYPEMASK)|BS_OWNERDRAW|WS_TABSTOP;
        auto h=CreateWindowExW(ex,cls,title,WS_CHILD|WS_VISIBLE|style,0,0,0,0,window,HMENU(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
        SendMessageW(h,WM_SETFONT,WPARAM(font),TRUE);
        if(button)SetWindowSubclass(h,ui::buttonProc,1,0);
        else if(lstrcmpiW(cls,L"STATIC")==0)SetWindowSubclass(h,ui::staticProc,1,0);
        return h;
    }
    HFONT makeFont(int size,int weight,const wchar_t* family=L"Segoe UI Variable Text"){
        return CreateFontW(-scale(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,family);
    }
    void applyFonts(){
        auto oldFont=font,oldTitle=titleFont,oldMono=mono,oldSection=sectionFont,oldBrand=brandFont;
        font=makeFont(15,FW_NORMAL);titleFont=makeFont(24,FW_SEMIBOLD,L"Segoe UI Variable Display");mono=makeFont(14,FW_NORMAL,L"Consolas");
        sectionFont=makeFont(15,FW_SEMIBOLD);brandFont=makeFont(20,FW_SEMIBOLD,L"Segoe UI Variable Display");
        for(auto h:{open,back,show,expand,collapse,fit,exportBtn,openComponent,nav,grid,tabs,status,localLabel,breadcrumb,filters[0],filters[1],filters[2]})if(h)SendMessageW(h,WM_SETFONT,WPARAM(font),TRUE);
        for(auto h:{navLabel,detailLabel})if(h)SendMessageW(h,WM_SETFONT,WPARAM(sectionFont),TRUE);
        if(heading)SendMessageW(heading,WM_SETFONT,WPARAM(titleFont),TRUE);
        if(brand)SendMessageW(brand,WM_SETFONT,WPARAM(brandFont),TRUE);
        if(detail)SendMessageW(detail,WM_SETFONT,WPARAM(mono),TRUE);
        if(nav)SendMessageW(nav,LB_SETITEMHEIGHT,0,scale(29));
        if(tabs)TabCtrl_SetPadding(tabs,scale(13),scale(8));
        if(grid){
            SendMessageW(ListView_GetHeader(grid),WM_SETFONT,WPARAM(sectionFont),TRUE);
            auto next=ImageList_Create(1,scale(31),ILC_COLOR32,1,1);
            if(next){auto bitmap=CreateBitmap(1,scale(31),1,32,nullptr);if(bitmap){ImageList_Add(next,bitmap,nullptr);DeleteObject(bitmap);}ListView_SetImageList(grid,next,LVSIL_SMALL);if(rowHeight)ImageList_Destroy(rowHeight);rowHeight=next;}
        }
        for(auto h:filters)if(h)SendMessageW(h,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(scale(9),scale(7)));
        if(detail)SendMessageW(detail,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(scale(12),scale(10)));
        for(auto f:{oldFont,oldTitle,oldMono,oldSection,oldBrand})if(f)DeleteObject(f);
    }
    void refreshColors(){
        ui::palette.refresh();
        if(grid){ListView_SetBkColor(grid,ui::palette.paper);ListView_SetTextBkColor(grid,ui::palette.paper);ListView_SetTextColor(grid,ui::palette.text);}
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    void create(){
        dpi=GetDpiForWindow(window);
        ui::palette.refresh();
        applyFonts();
        open=control(L"BUTTON",L"Open solution",BS_PUSHBUTTON,Open);
        back=control(L"BUTTON",L"Back",BS_PUSHBUTTON|WS_TABSTOP,Back);
        openComponent=control(L"BUTTON",L"Open component",BS_PUSHBUTTON|WS_TABSTOP,OpenComponent);
        show=control(L"BUTTON",L"Open diagram",BS_PUSHBUTTON,ShowDiagram);
        expand=control(L"BUTTON",L"Expand all",BS_PUSHBUTTON,Expand);
        collapse=control(L"BUTTON",L"Collapse all",BS_PUSHBUTTON,Collapse);
        fit=control(L"BUTTON",L"Fit",BS_PUSHBUTTON,Fit);
        exportBtn=control(L"BUTTON",L"Export full diagram",BS_PUSHBUTTON,Export);
        brand=control(L"STATIC",L"Solution Program",SS_LEFT|SS_CENTERIMAGE|SS_NOPREFIX);
        localLabel=control(L"STATIC",L"Local  |  Read-only",SS_RIGHT|SS_CENTERIMAGE|SS_NOPREFIX);
        breadcrumb=control(L"STATIC",L"No solution loaded",SS_LEFT|SS_CENTERIMAGE|SS_ENDELLIPSIS|SS_NOPREFIX);
        heading=control(L"STATIC",L"Overview",SS_LEFT|SS_CENTERIMAGE|SS_ENDELLIPSIS|SS_NOPREFIX);
        navLabel=control(L"STATIC",L"SOLUTION COMPONENTS",SS_LEFT|SS_CENTERIMAGE|SS_NOPREFIX);
        detailLabel=control(L"STATIC",L"Exported metadata",SS_LEFT|SS_CENTERIMAGE|SS_ENDELLIPSIS|SS_NOPREFIX);
        tabs=control(WC_TABCONTROLW,L"",WS_TABSTOP|TCS_MULTILINE,Subtabs);
        SetWindowSubclass(tabs,ui::tabProc,1,0);
        nav=control(L"LISTBOX",L"",LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|WS_VSCROLL|WS_TABSTOP,Nav);
        grid=control(WC_LISTVIEWW,L"",LVS_REPORT|LVS_OWNERDATA|LVS_SINGLESEL|LVS_SHOWSELALWAYS|LVS_SHAREIMAGELISTS|WS_TABSTOP,Grid);
        SetWindowSubclass(grid,ui::gridProc,1,0);
        ListView_SetExtendedListViewStyle(grid,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
        const wchar_t* columns[]={L"Display name",L"Logical name / path",L"Component type"};
        for(int i=0;i<3;i++){LVCOLUMNW c{};c.mask=LVCF_TEXT|LVCF_WIDTH|LVCF_SUBITEM;c.pszText=const_cast<wchar_t*>(columns[i]);c.cx=scale(160);c.iSubItem=i;ListView_InsertColumn(grid,i,&c);}
        const wchar_t* cues[]={L"Filter display name",L"Filter logical name",L"Filter type"};
        for(int i=0;i<3;i++){filters[i]=control(L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,FilterName+i);SendMessageW(filters[i],EM_SETCUEBANNER,TRUE,LPARAM(cues[i]));}
        detail=control(L"EDIT",L"",ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|ES_AUTOHSCROLL|WS_HSCROLL|WS_VSCROLL|WS_TABSTOP,Detail);SendMessageW(detail,WM_SETFONT,WPARAM(mono),TRUE);SendMessageW(detail,EM_SETLIMITTEXT,16*1024*1024,0);
        canvas=control(L"SolutionCanvas",L"",WS_CLIPSIBLINGS|WS_TABSTOP,Canvas);
        status=control(L"STATIC",L"Open an exported solution ZIP. All processing stays on this PC.",SS_LEFT|SS_CENTERIMAGE|SS_ENDELLIPSIS|SS_NOPREFIX);
        DragAcceptFiles(window,TRUE);
        applyFonts();refreshColors();populateNav();populateTabs();layout();
    }
    static bool nestedOnly(const string& c){
        static const std::set<string> names={"Columns","Relationships","Views","Forms","Charts","Keys","Plug-in types","Steps","Images","Values","Request parameters","Response properties","Options","App components","Business rules","Privileges","Field permissions"};
        return names.contains(c);
    }
    bool canOpen(int id)const{
        if(!solution||id<0||id==parent)return false;
        const auto& c=solution->items[size_t(id)].category;
        return c=="Cloud flows"||c=="Tables"||c=="Plug-ins"||c=="Plug-in types"||c=="Steps"||c=="Environment variables"||c=="Custom APIs"||c=="Choices"||c=="Model-driven apps"||c=="Security roles"||c=="Security profiles"||solution->hasChildren(id);
    }
    void layout(){
        RECT r{};GetClientRect(window,&r);
        int w=r.right,h=r.bottom,m=scale(20),bar=scale(34),left=scale(238);
        int header=scale(48),bottom=h-scale(32),mid=left+m,top=header+scale(12);
        int right=std::clamp((w-left)/3,scale(215),scale(420)),rightX=w-right-m,midW=std::max(scale(80),rightX-mid-m);
        auto move=[&](HWND hwnd,int x,int y,int a,int b){
            RECT old{};GetWindowRect(hwnd,&old);MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&old),2);
            a=std::max(0,a);b=std::max(0,b);
            if(old.left!=x||old.top!=y||old.right-old.left!=a||old.bottom-old.top!=b)MoveWindow(hwnd,x,y,a,b,TRUE);
        };
        move(brand,m,0,left+scale(60),header);
        move(localLabel,w-scale(310),0,scale(153),header);
        move(open,w-scale(145),scale(7),scale(125),bar);
        move(navLabel,scale(17),header+scale(13),left-scale(30),scale(26));
        move(nav,scale(7),header+scale(46),left-scale(14),bottom-header-scale(46));
        move(breadcrumb,mid,top,w-mid-m,scale(20));
        move(heading,mid,top+scale(22),w-mid-m,scale(34));
        int x=mid,y=top+scale(67);
        for(auto [button,width]:std::vector<std::pair<HWND,int>>{{back,68},{openComponent,145},{show,175},{expand,108},{collapse,110},{fit,60},{exportBtn,158}}){
            bool visible=button==back||(graphMode?(button==fit||button==exportBtn||(!relationshipMode&&(button==expand||button==collapse))):(button==openComponent||button==show));
            ShowWindow(button,visible?SW_SHOW:SW_HIDE);
            if(visible){
                int bw=scale(width);if(x>mid&&x+bw>w-m){x=mid;y+=bar+scale(6);}
                move(button,x,y,bw,bar);x+=bw+scale(8);
            }
        }
        top=y+bar+scale(13);
        bool scoped=parent>=0&&!graphMode;
        ShowWindow(tabs,scoped?SW_SHOW:SW_HIDE);
        if(scoped){
            move(tabs,mid,top,w-mid-m,scale(70));
            int tabHeight=scale(38)*std::max(1,TabCtrl_GetRowCount(tabs))+scale(5);
            // The native tab control calculates item rectangles; use their actual extent.
            for(int i=0;i<TabCtrl_GetItemCount(tabs);i++){RECT tr{};if(TabCtrl_GetItemRect(tabs,i,&tr))tabHeight=std::max(tabHeight,int(tr.bottom)+scale(5));}
            move(tabs,mid,top,w-mid-m,tabHeight);top+=tabHeight+scale(12);
        }
        move(detailLabel,rightX,top,right,scale(32));
        move(detail,rightX,top+scale(38),right,bottom-top-scale(48));
        move(status,m,bottom,w-2*m,scale(32));
        ShowWindow(grid,graphMode?SW_HIDE:SW_SHOW);ShowWindow(canvas,graphMode?SW_SHOW:SW_HIDE);
        move(grid,mid,top+scale(40),midW,bottom-top-scale(50));
        move(canvas,mid,top,midW,bottom-top-scale(10));
        RECT gc{};GetClientRect(grid,&gc);
        int usable=std::max(0,int(gc.right));
        // Reserve vertical scrollbar width before it appears to avoid horizontal scrolling.
        if(!(GetWindowLongPtrW(grid,GWL_STYLE)&WS_VSCROLL))usable=std::max(0,usable-GetSystemMetricsForDpi(SM_CXVSCROLL,dpi));
        int colWidths[]={usable*41/100,usable*38/100,usable-usable*41/100-usable*38/100};
        int fx=mid;
        for(int i=0;i<3;i++){
            ShowWindow(filters[i],graphMode?SW_HIDE:SW_SHOW);
            move(filters[i],fx+scale(1),top+scale(2),std::max(0,colWidths[i]-scale(8)),scale(24));
            int cw=std::max(scale(20),colWidths[i]);
            if(ListView_GetColumnWidth(grid,i)!=cw)ListView_SetColumnWidth(grid,i,cw);
            fx+=colWidths[i];
        }
        EnableWindow(back,graphMode||!history.empty());
        EnableWindow(openComponent,!graphMode&&canOpen(selected));
        bool table=solution&&parent>=0&&solution->items[size_t(parent)].category=="Tables";
        bool graph=solution&&selected>=0&&(solution->items[size_t(selected)].category=="Tables"||solution->items[size_t(selected)].category=="Cloud flows");
        SetWindowTextW(show,table?L"Relationships diagram":L"Open diagram");
        EnableWindow(show,!graphMode&&(table||graph));
        InvalidateRect(window,nullptr,TRUE);
    }
    void paintBackground(HDC dc){
        RECT r{};GetClientRect(window,&r);auto& p=ui::palette;
        ui::fill(dc,r,p.paper);
        RECT header{0,0,r.right,scale(48)};ui::fill(dc,header,p.brand);
        RECT sidebar{0,header.bottom,scale(238),r.bottom-scale(32)};ui::fill(dc,sidebar,p.sidebar);
        RECT separator{sidebar.right-1,sidebar.top,sidebar.right,sidebar.bottom};ui::fill(dc,separator,p.border);
        RECT footer{0,r.bottom-scale(32),r.right,r.bottom};ui::fill(dc,footer,p.panel);
        RECT footerLine=footer;footerLine.bottom=footerLine.top+1;ui::fill(dc,footerLine,p.border);
        if(!graphMode)for(auto h:filters)if(h&&IsWindowVisible(h)){
            RECT f{};GetWindowRect(h,&f);MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&f),2);InflateRect(&f,scale(1),scale(3));ui::rounded(dc,f,p.paper,p.border,scale(6));
        }
        if(detailLabel&&detail){
            RECT a{},b{};GetWindowRect(detailLabel,&a);GetWindowRect(detail,&b);
            MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&a),2);MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&b),2);
            RECT panel{a.left-scale(10),a.top-scale(4),b.right+scale(7),b.bottom+scale(6)};ui::fill(dc,panel,p.panel);
            RECT edge=panel;edge.right=edge.left+1;ui::fill(dc,edge,p.border);
        }
    }
    LRESULT controlColor(HDC dc,HWND h){
        auto& p=ui::palette;COLORREF bg=p.paper,fg=p.text;
        if(h==brand||h==localLabel){bg=p.brand;fg=p.brandText;}
        else if(h==breadcrumb){fg=p.muted;}
        else if(h==nav||h==navLabel){bg=p.sidebar;fg=h==navLabel?p.muted:p.text;}
        else if(h==detail||h==detailLabel||h==status){bg=p.panel;fg=h==status?p.muted:p.text;}
        SetTextColor(dc,fg);SetBkColor(dc,bg);SetBkMode(dc,OPAQUE);SetDCBrushColor(dc,bg);
        return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
    }
    LRESULT drawControl(const DRAWITEMSTRUCT& d){
        if(d.CtlID==Nav){ui::navigation(d);return TRUE;}
        if(d.CtlType==ODT_BUTTON){ui::button(d,d.CtlID==Export,d.CtlID==Open);return TRUE;}
        return FALSE;
    }
    void updateSortHeader(){
        HWND h=ListView_GetHeader(grid);
        for(int i=0;i<3;i++){HDITEMW item{};item.mask=HDI_FORMAT;if(Header_GetItem(h,i,&item)){
            item.fmt&=~(HDF_SORTUP|HDF_SORTDOWN);
            if(i==sortColumn)item.fmt|=ascending?HDF_SORTUP:HDF_SORTDOWN;
            Header_SetItem(h,i,&item);
        }}
        InvalidateRect(h,nullptr,FALSE);
    }
    void populateNav(){
        categories.clear();SendMessageW(nav,LB_RESETCONTENT,0,0);
        const char* order[]={"Overview","All components","Tables","Cloud flows","Processes","Choices","Model-driven apps","Canvas apps","Dashboards","Site maps","Connection references","Environment variables","Security roles","Security profiles","Plug-ins","Custom APIs","Web resources","Controls","Reports","Other components","Root components","Missing dependencies","Unassigned components","Files"};
        std::unordered_map<string,int> counts;
        if(solution)for(size_t i=0;i<solution->items.size();i++)if(solution->inScope(int(i),-1)){
            const auto& c=solution->items[i].category;
            counts[nestedOnly(c)?"Unassigned components":c]++;
            if(c!="Files"&&c!="Overview"&&!nestedOnly(c))counts["All components"]++;
        }
        for(auto c:order){
            if(string(c)=="Unassigned components"&&!counts.contains(c))continue;
            categories.emplace_back(c);string label=c;
            if(solution&&string(c)!="Overview")label+="  ("+std::to_string(counts[c])+")";
            auto w=wide(label);SendMessageW(nav,LB_ADDSTRING,0,LPARAM(w.c_str()));
        }
        auto it=std::find(categories.begin(),categories.end(),category);
        SendMessageW(nav,LB_SETCURSEL,it==categories.end()?0:std::distance(categories.begin(),it),0);
    }
    void populateTabs(){
        subtabs.clear();TabCtrl_DeleteAllItems(tabs);
        if(!solution||parent<0)return;
        subtabs.push_back("Overview");
        const auto& c=solution->items[size_t(parent)].category;
        if(c=="Tables")subtabs.insert(subtabs.end(),{"Columns","Relationships","Views","Forms","Charts","Keys","Business rules"});
        else if(c=="Plug-ins")subtabs.insert(subtabs.end(),{"Plug-in types","Steps"});
        else if(c=="Plug-in types")subtabs.push_back("Steps");
        else if(c=="Steps")subtabs.push_back("Images");
        else if(c=="Environment variables")subtabs.push_back("Values");
        else if(c=="Custom APIs")subtabs.insert(subtabs.end(),{"Request parameters","Response properties"});
        else if(c=="Choices")subtabs.push_back("Options");
        else if(c=="Model-driven apps")subtabs.push_back("App components");
        else if(c=="Security roles")subtabs.push_back("Privileges");
        else if(c=="Security profiles")subtabs.push_back("Field permissions");
        for(auto& k:solution->childCategories(parent))if(std::find(subtabs.begin(),subtabs.end(),k)==subtabs.end())subtabs.push_back(k);
        std::unordered_map<string,int> counts;
        for(size_t i=0;i<solution->items.size();i++)if(solution->inScope(int(i),parent))counts[solution->items[i].category]++;
        for(size_t i=0;i<subtabs.size();i++){
            auto& k=subtabs[i];auto w=wide(k=="Overview"?k:k+" ("+std::to_string(counts[k])+")");
            TCITEMW t{};t.mask=TCIF_TEXT;t.pszText=w.data();TabCtrl_InsertItem(tabs,int(i),&t);
        }
        auto it=std::find(subtabs.begin(),subtabs.end(),subcategory);
        if(it==subtabs.end()){subcategory="Overview";it=subtabs.begin();}
        TabCtrl_SetCurSel(tabs,int(std::distance(subtabs.begin(),it)));
    }
    void clearFilters(){changingFilters=true;for(auto f:filters)SetWindowTextW(f,L"");changingFilters=false;}
    Location location()const{
        Location l{parent,selected,subcategory,{},sortColumn,ascending};
        for(auto f:filters)l.filters.push_back(windowText(f));return l;
    }
    void restore(Location l){
        parent=l.owner;subcategory=l.tab;sortColumn=l.sort;ascending=l.ascending;populateTabs();
        changingFilters=true;for(int i=0;i<3;i++)SetWindowTextW(filters[i],l.filters[size_t(i)].c_str());changingFilters=false;
        fill();
        auto it=std::find(rows.begin(),rows.end(),l.selection);
        if(it!=rows.end()){int row=int(std::distance(rows.begin(),it));ListView_SetItemState(grid,row,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);ListView_EnsureVisible(grid,row,FALSE);selectRow(row);}
    }
    void fill(){
        rows.clear();selected=-1;
        if(solution&&!graphMode){
            string f[3];for(int i=0;i<3;i++)f[i]=fold(narrow(windowText(filters[i])));
            for(size_t id=0;id<solution->items.size();id++){
                auto& i=solution->items[id];
                bool match=false;
                if(parent>=0)match=subcategory=="Overview"?int(id)==parent:solution->inScope(int(id),parent)&&i.category==subcategory;
                else if(solution->inScope(int(id),-1)){
                    if(category=="All components")match=i.category!="Files"&&i.category!="Overview"&&!nestedOnly(i.category);
                    else if(category=="Unassigned components")match=nestedOnly(i.category);
                    else match=i.category==category;
                }
                if(match&&(f[0].empty()||fold(i.name).find(f[0])!=string::npos)&&(f[1].empty()||fold(i.logical).find(f[1])!=string::npos)&&(f[2].empty()||fold(i.category).find(f[2])!=string::npos))rows.push_back(int(id));
            }
            auto key=[&](int id)->const string&{auto& i=solution->items[size_t(id)];return sortColumn==0?i.name:sortColumn==1?i.logical:i.category;};
            std::stable_sort(rows.begin(),rows.end(),[&](int a,int b){return ascending?key(a)<key(b):key(a)>key(b);});
        }
        updateSortHeader();ListView_SetItemCountEx(grid,int(rows.size()),LVSICF_NOSCROLL);ListView_SetItemState(grid,-1,0,LVIS_SELECTED|LVIS_FOCUSED);InvalidateRect(grid,nullptr,TRUE);
        SetWindowTextW(detailLabel,L"Exported metadata");
        if(solution){
            string title=solution->name+"  /  "+category;
            for(auto& l:history)if(l.owner>=0)title+="  /  "+solution->items[size_t(l.owner)].name;
            if(parent>=0)title+="  /  "+solution->items[size_t(parent)].name;
            setText(breadcrumb,title);
            setText(heading,parent>=0?solution->items[size_t(parent)].name:category);
            string count=std::to_string(rows.size())+" items";
            if(parent>=0&&rows.empty())count+="  |  No matching exported "+lower(subcategory);
            setText(status,count+"  |  "+solution->version+"  |  "+(solution->managed=="1"?"Managed":solution->managed=="0"?"Unmanaged":"Management status not exported"));
            if(parent>=0){
                if(subcategory=="Overview")setText(detail,solution->details(parent));
                else if(rows.empty())setText(detail,"No matching components in this view.\n\nClear the filters or choose another tab. Only metadata included in the solution is available.");
                else setText(detail,"Select an item to inspect its exported metadata.");
            }else if(category=="Overview"){
                string d="Solution: "+solution->name+"\nVersion: "+solution->version+"\nArchive entries: "+std::to_string(solution->archive->entries.size())+"\n\n";
                for(auto& x:solution->warnings)d+="Warning: "+x+"\n";
                d+="\nOpen a table or another container to browse its own components. Missing dependencies are not downloaded.";setText(detail,d);
            }else if(category=="Unassigned components")setText(detail,"These components were exported, but their owner could not be resolved to an included component. Select one to inspect its metadata.");
            else setText(detail,"Select a component to inspect its metadata. Double-click or press Open component to browse its children.");
        }
        layout();
    }
    void start(const std::filesystem::path& path){
        if(loading)return;loading=true;EnableWindow(open,FALSE);EnableWindow(nav,FALSE);setText(status,"Reading solution locally...");
        worker=std::thread([this,path]{
            auto r=std::make_unique<LoadResult>();
            try{r->solution=std::make_unique<Solution>(path);}catch(const std::exception& e){r->error=e.what();}
            if(PostMessageW(window,Loaded,0,LPARAM(r.get())))r.release();
        });
    }
    void loaded(LoadResult* raw){
        std::unique_ptr<LoadResult> r(raw);if(worker.joinable())worker.join();loading=false;EnableWindow(open,TRUE);EnableWindow(nav,TRUE);
        if(!r->solution){MessageBoxW(window,wide(r->error).c_str(),L"Cannot open solution",MB_OK|MB_ICONERROR);setText(status,r->error);return;}
        graphMode=false;solution=std::move(r->solution);parent=-1;category="Overview";selected=-1;history.clear();subcategory="Overview";populateNav();populateTabs();clearFilters();fill();
    }
    void openDialog(){
        wchar_t path[32768]{};OPENFILENAMEW d{};d.lStructSize=sizeof(d);d.hwndOwner=window;d.lpstrFile=path;d.nMaxFile=DWORD(std::size(path));d.lpstrFilter=L"Power Platform solution (*.zip)\0*.zip\0All files\0*.*\0";d.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
        if(GetOpenFileNameW(&d))start(path);
    }
    void selectRow(int row){
        if(!solution||row<0||size_t(row)>=rows.size())return;selected=rows[size_t(row)];
        setText(detailLabel,solution->items[size_t(selected)].name+"  /  Metadata");
        try{setText(detail,solution->details(selected));}catch(const std::exception& e){setText(detail,e.what());}
        layout();
    }
    void openSelected(){
        if(selected<0||!solution)return;auto& item=solution->items[size_t(selected)];
        if(item.category=="Cloud flows"){openGraph();return;}
        if(!canOpen(selected))return;
        history.push_back(location());parent=selected;subcategory=item.category=="Tables"?"Columns":"Overview";sortColumn=0;ascending=true;clearFilters();populateTabs();fill();
    }
    void openGraph(){
        if(!solution)return;
        int id=parent>=0&&solution->items[size_t(parent)].category=="Tables"?parent:selected;if(id<0)return;auto& item=solution->items[size_t(id)];
        try{
            relationshipMode=item.category=="Tables";if(!relationshipMode)activeFlow=solution->flow(id);else activeFlow=Json();
            folded.clear();graphItem=id;graphMode=true;rebuild();setText(breadcrumb,solution->name+"  /  "+item.category+"  /  "+item.name);setText(heading,item.name);layout();fitGraph();
            setText(detailLabel,item.name+"  /  Metadata");setText(detail,solution->details(id)); 
        }catch(const std::exception& e){graphMode=false;layout();MessageBoxW(window,wide(e.what()).c_str(),L"Diagram unavailable",MB_OK|MB_ICONINFORMATION);}
    }
    void rebuild(){
        diagram=relationshipMode?renderRelationships(*solution,graphItem):renderFlow(activeFlow,folded);
        string s=std::to_string(diagram.cards.size())+" nodes | Mouse wheel: scroll | Ctrl+wheel: zoom | Drag canvas | Click +/− to toggle";
        for(auto& w:diagram.warnings)s+=" | "+w;setText(status,s);InvalidateRect(canvas,nullptr,FALSE);
    }
    void fitGraph(){
        RECT r{};GetClientRect(canvas,&r);zoom=std::clamp(std::min(float(r.right)/std::max(1.f,diagram.width),float(r.bottom)/std::max(1.f,diagram.height)),0.02f,1.5f);
        panX=(float(r.right)-diagram.width*zoom)/2;panY=(float(r.bottom)-diagram.height*zoom)/2;InvalidateRect(canvas,nullptr,FALSE);
    }
    void exportGraph(){
        if(!graphMode)return;wchar_t path[32768]=L"diagram.png";OPENFILENAMEW f{};f.lStructSize=sizeof(f);f.hwndOwner=window;f.lpstrFile=path;f.nMaxFile=DWORD(std::size(path));f.lpstrFilter=L"High-resolution PNG (*.png)\0*.png\0Vector SVG (*.svg)\0*.svg\0";f.nFilterIndex=1;f.Flags=OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR;f.lpstrDefExt=L"png";
        if(!GetSaveFileNameW(&f))return;
        try{
            auto d=relationshipMode?renderRelationships(*solution,graphItem):renderFlow(activeFlow);
            std::filesystem::path target(path);
            if(f.nFilterIndex==2){target.replace_extension(L".svg");saveSvg(target,d);}
            else{
                target.replace_extension(L".png");double width=std::ceil(d.width*2),height=std::ceil(d.height*2);
                if(width<1||height<1||width>32767||height>32767||width*height>100000000)throw std::runtime_error("Diagram exceeds safe PNG bitmap limits. Export SVG for unlimited zoom instead.");
                Bitmap bitmap(int(width),int(height),PixelFormat32bppPARGB);if(bitmap.GetLastStatus()!=Ok)throw std::runtime_error("Cannot allocate image.");
                {Graphics g(&bitmap);g.Clear(bg);g.ScaleTransform(2,2);render(g,d);}
                CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
                if(bitmap.Save(target.c_str(),&png,nullptr)!=Ok)throw std::runtime_error("Could not save PNG.");
            }
            setText(status,"Full expanded diagram exported: "+narrow(target.wstring()));
        }catch(const std::exception& e){MessageBoxW(window,wide(e.what()).c_str(),L"Export failed",MB_OK|MB_ICONERROR);}
    }
    void command(int id,int code){
        if(id==Open)openDialog();
        else if(id==Back){if(graphMode){graphMode=false;auto l=location();restore(std::move(l));}else if(!history.empty()){auto l=std::move(history.back());history.pop_back();restore(std::move(l));}}
        else if(id==OpenComponent)openSelected();
        else if(id==ShowDiagram)openGraph();
        else if(id==Expand&&graphMode){folded.clear();rebuild();}
        else if(id==Collapse&&graphMode&&!relationshipMode){auto all=renderFlow(activeFlow);for(auto& c:all.cards)if(c.expandable)folded.insert(c.id);rebuild();}
        else if(id==Fit&&graphMode)fitGraph();
        else if(id==Export)exportGraph();
        else if(id==Nav&&code==LBN_SELCHANGE){int i=int(SendMessageW(nav,LB_GETCURSEL,0,0));if(i>=0&&size_t(i)<categories.size()){graphMode=false;parent=-1;history.clear();subcategory="Overview";category=categories[size_t(i)];populateTabs();clearFilters();fill();}}
        else if(id>=FilterName&&id<=FilterType&&code==EN_CHANGE&&!graphMode&&!changingFilters)fill();
    }
    LRESULT notify(NMHDR* n){
        if(n->idFrom==Grid&&n->code==NM_CUSTOMDRAW){
            auto& d=*reinterpret_cast<NMLVCUSTOMDRAW*>(n);
            if(d.nmcd.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;
            if(d.nmcd.dwDrawStage==CDDS_ITEMPREPAINT&&solution&&d.nmcd.dwItemSpec<rows.size()){
                auto& item=solution->items[size_t(rows[size_t(d.nmcd.dwItemSpec)])];
                ui::row(grid,d,{wide(item.name),wide(item.logical),wide(item.category)});return CDRF_SKIPDEFAULT;
            }
            return CDRF_DODEFAULT;
        }
        if(n->idFrom==Subtabs&&n->code==TCN_SELCHANGE){int i=TabCtrl_GetCurSel(tabs);if(i>=0&&size_t(i)<subtabs.size()){subcategory=subtabs[size_t(i)];clearFilters();fill();}return 0;}
        if(n->idFrom!=Grid)return 0;
        if(n->code==LVN_GETDISPINFOW){
            auto* info=reinterpret_cast<NMLVDISPINFOW*>(n);auto& a=info->item;
            if((a.mask&LVIF_TEXT)&&a.pszText&&a.cchTextMax>0&&a.iItem>=0&&size_t(a.iItem)<rows.size()&&solution){
                auto& item=solution->items[size_t(rows[size_t(a.iItem)])];auto w=wide(a.iSubItem==0?item.name:a.iSubItem==1?item.logical:item.category);lstrcpynW(a.pszText,w.c_str(),a.cchTextMax);
            }
        }else if(n->code==LVN_ITEMCHANGED){
            auto* i=reinterpret_cast<NMLISTVIEW*>(n);if((i->uChanged&LVIF_STATE)&&(i->uNewState&LVIS_SELECTED)&&!(i->uOldState&LVIS_SELECTED))selectRow(i->iItem);
        }else if(n->code==LVN_COLUMNCLICK){auto* i=reinterpret_cast<NMLISTVIEW*>(n);if(sortColumn==i->iSubItem)ascending=!ascending;else{sortColumn=i->iSubItem;ascending=true;}fill();}
        else if(n->code==NM_DBLCLK||n->code==NM_RETURN)openSelected();
        return 0;
    }
};
static App* app=nullptr;
static LRESULT CALLBACK canvasProc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(!app)return DefWindowProcW(h,m,w,l);auto& a=*app;
    switch(m){
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps{};auto dc=BeginPaint(h,&ps);RECT r{};GetClientRect(h,&r);
        if(r.right>0&&r.bottom>0){Bitmap buffer(r.right,r.bottom,PixelFormat32bppPARGB);Graphics g(&buffer);g.SetPageUnit(UnitPixel);g.Clear(bg);g.TranslateTransform(a.panX,a.panY);g.ScaleTransform(a.zoom,a.zoom);render(g,a.diagram);Graphics screen(dc);screen.SetPageUnit(UnitPixel);screen.SetInterpolationMode(InterpolationModeNearestNeighbor);screen.SetPixelOffsetMode(PixelOffsetModeHalf);screen.DrawImage(&buffer,Gdiplus::Rect(0,0,r.right,r.bottom),0,0,r.right,r.bottom,UnitPixel);}
        EndPaint(h,&ps);return 0;}
    case WM_LBUTTONDOWN:{
        SetFocus(h);float x=(GET_X_LPARAM(l)-a.panX)/a.zoom,y=(GET_Y_LPARAM(l)-a.panY)/a.zoom;
        for(auto& c:a.diagram.cards){auto r=c.rect;if(x>=r.x&&x<=r.x+r.w&&y>=r.y&&y<=r.y+r.h){
            setText(a.detailLabel,c.name+"  /  Metadata");setText(a.detail,c.metadata);
            auto content=headerContent(c);
            if(c.expandable&&x>=content.x+content.w-37&&x<=content.x+content.w){auto id=c.id;if(a.folded.contains(id))a.folded.erase(id);else a.folded.insert(id);a.rebuild();}return 0;
        }}
        a.dragging=true;a.last={GET_X_LPARAM(l),GET_Y_LPARAM(l)};SetCapture(h);return 0;}
    case WM_MOUSEMOVE:if(a.dragging){POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};a.panX+=float(p.x-a.last.x);a.panY+=float(p.y-a.last.y);a.last=p;InvalidateRect(h,nullptr,FALSE);}return 0;
    case WM_LBUTTONUP:case WM_CAPTURECHANGED:if(a.dragging){a.dragging=false;if(GetCapture()==h)ReleaseCapture();}return 0;
    case WM_MOUSEWHEEL:{
        float delta=float(GET_WHEEL_DELTA_WPARAM(w))/WHEEL_DELTA;
        if(GET_KEYSTATE_WPARAM(w)&MK_CONTROL){POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(h,&p);float old=a.zoom;a.zoom=std::clamp(old*std::pow(1.18f,delta),0.02f,4.f);float ratio=a.zoom/old;a.panX=p.x-(p.x-a.panX)*ratio;a.panY=p.y-(p.y-a.panY)*ratio;}
        else if(GET_KEYSTATE_WPARAM(w)&MK_SHIFT)a.panX+=delta*80;else a.panY+=delta*80;
        InvalidateRect(h,nullptr,FALSE);return 0;}
    }
    return DefWindowProcW(h,m,w,l);
}
static LRESULT CALLBACK mainProc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(!app)return DefWindowProcW(h,m,w,l);
    try{
        switch(m){
        case WM_CREATE:app->window=h;app->create();return 0;
        case WM_SIZE:if(app->nav)app->layout();return 0;
        case WM_GETMINMAXINFO:{auto* p=reinterpret_cast<MINMAXINFO*>(l);p->ptMinTrackSize={app->scale(900),app->scale(570)};return 0;}
        case WM_COMMAND:app->command(LOWORD(w),HIWORD(w));return 0;
        case WM_NOTIFY:return app->notify(reinterpret_cast<NMHDR*>(l));
        case WM_ERASEBKGND:app->paintBackground(reinterpret_cast<HDC>(w));return 1;
        case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:return app->controlColor(reinterpret_cast<HDC>(w),reinterpret_cast<HWND>(l));
        case WM_DRAWITEM:return app->drawControl(*reinterpret_cast<DRAWITEMSTRUCT*>(l));
        case WM_MEASUREITEM:{auto* item=reinterpret_cast<MEASUREITEMSTRUCT*>(l);if(item->CtlID==Nav){item->itemHeight=app->scale(29);return TRUE;}break;}
        case WM_SETTINGCHANGE:case WM_SYSCOLORCHANGE:app->refreshColors();break;
        case Loaded:app->loaded(reinterpret_cast<LoadResult*>(l));return 0;
        case WM_DROPFILES:{auto d=reinterpret_cast<HDROP>(w);UINT n=DragQueryFileW(d,0,nullptr,0);wstring s(size_t(n)+1,L'\0');DragQueryFileW(d,0,s.data(),n+1);s.resize(n);DragFinish(d);if(n)app->start(s);return 0;}
        case WM_DPICHANGED:{app->dpi=HIWORD(w);app->applyFonts();auto* r=reinterpret_cast<RECT*>(l);SetWindowPos(h,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);app->layout();return 0;}
        case WM_CLOSE:if(app->loading){setText(app->status,"Reading archive; close after the local read completes.");return 0;}DestroyWindow(h);return 0;
        case WM_DESTROY:PostQuitMessage(0);return 0;
        }
    }catch(const std::exception& e){MessageBoxW(h,wide(e.what()).c_str(),L"Solution Program",MB_OK|MB_ICONERROR);return 0;}
    return DefWindowProcW(h,m,w,l);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show){
    INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_LISTVIEW_CLASSES|ICC_STANDARD_CLASSES|ICC_TAB_CLASSES};InitCommonControlsEx(&cc);
    GdiplusStartupInput input;ULONG_PTR token=0;if(GdiplusStartup(&token,&input,nullptr)!=Ok)return 1;
    int exitCode=0;
    {
        App a;app=&a;
        WNDCLASSW c{};c.hInstance=instance;c.lpfnWndProc=canvasProc;c.lpszClassName=L"SolutionCanvas";c.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassW(&c);
        WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.hInstance=instance;wc.lpfnWndProc=mainProc;wc.lpszClassName=L"SolutionProgram";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        wc.hIcon=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(101),IMAGE_ICON,GetSystemMetrics(SM_CXICON),GetSystemMetrics(SM_CYICON),LR_SHARED));
        wc.hIconSm=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(101),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED));
        if(!wc.hIcon)wc.hIcon=LoadIconW(nullptr,IDI_APPLICATION);
        if(!wc.hIconSm)wc.hIconSm=wc.hIcon;
        wc.hbrBackground=HBRUSH(COLOR_WINDOW+1);RegisterClassExW(&wc);
        auto h=CreateWindowExW(0,wc.lpszClassName,L"Solution Program | Local Power Platform explorer",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,1400,880,nullptr,nullptr,instance,nullptr);
        if(!h)exitCode=1;
        else{
            ShowWindow(h,show);UpdateWindow(h);
            int argc=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);if(argv&&argc>1)a.start(argv[1]);if(argv)LocalFree(argv);
            MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){if(msg.message==WM_KEYDOWN&&msg.wParam==VK_TAB&&IsDialogMessageW(h,&msg))continue;TranslateMessage(&msg);DispatchMessageW(&msg);}exitCode=int(msg.wParam);
        }
        app=nullptr;
    }
    GdiplusShutdown(token);return exitCode;
}
