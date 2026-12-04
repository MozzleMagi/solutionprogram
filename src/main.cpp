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
    Font font(L"Segoe UI",size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
    SolidBrush brush(color);StringFormat format;
    format.SetTrimming(StringTrimmingEllipsisCharacter);
    if(!wrap)format.SetFormatFlags(StringFormatFlagsNoWrap);
    auto w=wide(s);g.DrawString(w.c_str(),int(w.size()),&font,rect,&format,&brush);
}
static void render(Graphics& g,const Diagram& d){
    g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    SolidBrush frameBrush(Color(252,252,254)),white(Color(255,255,255)),purple(accent),soft(Color(235,229,249));
    Pen border(line,1.f),edgePen(Color(120,131,150),1.5f);
    for(auto& f:d.frames){
        auto r=f.rect;g.FillRectangle(&frameBrush,r.x,r.y,r.w,r.h);g.DrawRectangle(&border,r.x,r.y,r.w,r.h);
        g.FillRectangle(&soft,r.x,r.y,r.w,30.f);text(g,f.title,RectF(r.x+9,r.y+5,r.w-18,24),13,accent,true);
    }
    for(auto& e:d.edges){
        bool horizontal=std::abs(e.x2-e.x1)>30&&std::abs(e.y2-e.y1)<30;
        PointF p[4];
        if(horizontal){float m=(e.x1+e.x2)/2;p[0]={e.x1,e.y1};p[1]={m,e.y1};p[2]={m,e.y2};p[3]={e.x2,e.y2};}
        else{float m=(e.y1+e.y2)/2;p[0]={e.x1,e.y1};p[1]={e.x1,m};p[2]={e.x2,m};p[3]={e.x2,e.y2};}
        g.DrawLines(&edgePen,p,4);
        float dx=p[3].X-p[2].X,dy=p[3].Y-p[2].Y;float l=std::sqrt(dx*dx+dy*dy);
        if(l>0.1f){dx/=l;dy/=l;PointF a[3]={{p[3].X,p[3].Y},{p[3].X-dx*8-dy*4,p[3].Y-dy*8+dx*4},{p[3].X-dx*8+dy*4,p[3].Y-dy*8-dx*4}};SolidBrush arrow(Color(120,131,150));g.FillPolygon(&arrow,a,3);}
        if(!e.label.empty())text(g,e.label,RectF((e.x1+e.x2)/2+5,(e.y1+e.y2)/2-17,210,20),10,muted);
    }
    for(auto& c:d.cards){
        auto r=c.rect;SolidBrush shadow(Color(226,228,235));g.FillRectangle(&shadow,r.x+2,r.y+3,r.w,r.h);
        g.FillRectangle(&white,r.x,r.y,r.w,r.h);g.DrawRectangle(&border,r.x,r.y,r.w,r.h);
        Color strip=c.expandable?Color(98,65,170):Color(45,114,199);
        if(c.type=="Request"||c.type=="Recurrence")strip=Color(32,133,119);
        SolidBrush bar(strip);g.FillRectangle(&bar,r.x,r.y,5.f,r.h);
        g.FillRectangle(&soft,r.x+12,r.y+12,25.f,25.f);
        text(g,c.expandable?"{}":"•",RectF(r.x+16,r.y+14,24,25),15,accent,true);
        text(g,c.name,RectF(r.x+46,r.y+10,r.w-56-(c.expandable?22:0),43),14,ink,true,true);
        text(g,c.type,RectF(r.x+46,r.y+54,r.w-55,19),12,muted);
        if(c.expandable)text(g,c.collapsed?"+":"−",RectF(r.x+r.w-25,r.y+7,22,27),20,accent,true);
    }
}
static string xmlEscape(const string& s){string out;for(char c:s){switch(c){case '&':out+="&amp;";break;case '<':out+="&lt;";break;case '>':out+="&gt;";break;case '"':out+="&quot;";break;default:if((unsigned char)c>=32||c=='\n'||c=='\t')out+=c;}}return out;}
static void saveSvg(const std::filesystem::path& path,const Diagram& d){
    std::ofstream o(path,std::ios::binary);if(!o)throw std::runtime_error("Cannot write SVG.");
    o<<"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\""<<d.width<<"\" height=\""<<d.height<<"\" viewBox=\"0 0 "<<d.width<<" "<<d.height<<"\"><rect width=\"100%\" height=\"100%\" fill=\"#f7f8fb\"/><defs><marker id=\"arrow\" markerWidth=\"8\" markerHeight=\"8\" refX=\"7\" refY=\"4\" orient=\"auto\"><path d=\"M0 0L8 4L0 8Z\" fill=\"#788396\"/></marker></defs><g font-family=\"Segoe UI, sans-serif\">";
    auto rect=[&](::Rect r,const char* fill){o<<"<rect x=\""<<r.x<<"\" y=\""<<r.y<<"\" width=\""<<r.w<<"\" height=\""<<r.h<<"\" fill=\""<<fill<<"\" stroke=\"#d3d8e2\"/>";};
    auto label=[&](float x,float y,const string& s,int size,const char* color){o<<"<text x=\""<<x<<"\" y=\""<<y<<"\" font-size=\""<<size<<"\" fill=\""<<color<<"\">"<<xmlEscape(s)<<"</text>";};
    for(auto& f:d.frames){rect(f.rect,"#fcfcfe");label(f.rect.x+10,f.rect.y+21,f.title,13,"#6241aa");}
    for(auto& e:d.edges){float m=(e.y1+e.y2)/2;o<<"<path d=\"M"<<e.x1<<" "<<e.y1<<" V"<<m<<" H"<<e.x2<<" V"<<e.y2<<"\" fill=\"none\" stroke=\"#788396\" stroke-width=\"1.5\" marker-end=\"url(#arrow)\"/>";if(!e.label.empty())label((e.x1+e.x2)/2+5,m-4,e.label,10,"#646d7d");}
    for(auto& c:d.cards){auto r=c.rect;rect(r,"white");o<<"<rect x=\""<<r.x<<"\" y=\""<<r.y<<"\" width=\"5\" height=\""<<r.h<<"\" fill=\"#6241aa\"/>";
        // SVG titles expose the exact action name even if the visible label is shortened.
        o<<"<svg x=\""<<r.x+12<<"\" y=\""<<r.y+10<<"\" width=\""<<r.w-24<<"\" height=\"44\" overflow=\"hidden\"><title>"<<xmlEscape(c.name)<<"</title>";
        label(0,17,c.name,14,"#232834");o<<"</svg>";label(r.x+12,r.y+65,c.type,12,"#646d7d");}
    o<<"</g></svg>";if(!o)throw std::runtime_error("SVG write failed.");
}
struct LoadResult{std::unique_ptr<Solution> solution;string error;};
struct App{
    HWND window=nullptr,nav=nullptr,grid=nullptr,detail=nullptr,canvas=nullptr,status=nullptr,heading=nullptr;
    HWND open=nullptr,back=nullptr,show=nullptr,expand=nullptr,collapse=nullptr,exportBtn=nullptr,fit=nullptr;
    HWND filters[3]{},tabs=nullptr,navLabel=nullptr,detailLabel=nullptr,openComponent=nullptr;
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
    ~App(){if(worker.joinable())worker.join();if(font)DeleteObject(font);if(titleFont)DeleteObject(titleFont);if(mono)DeleteObject(mono);}
    int scale(int v)const{return MulDiv(v,int(dpi),96);}
    HWND control(const wchar_t* cls,const wchar_t* title,DWORD style,int id=0,DWORD ex=0){
        auto h=CreateWindowExW(ex,cls,title,WS_CHILD|WS_VISIBLE|style,0,0,0,0,window,HMENU(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);SendMessageW(h,WM_SETFONT,WPARAM(font),TRUE);return h;
    }
    void create(){
        dpi=GetDpiForWindow(window);
        font=CreateFontW(-scale(15),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        titleFont=CreateFontW(-scale(21),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        mono=CreateFontW(-scale(13),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Consolas");
        open=control(L"BUTTON",L"Open solution",BS_PUSHBUTTON,Open);
        back=control(L"BUTTON",L"Back",BS_PUSHBUTTON|WS_TABSTOP,Back);
        openComponent=control(L"BUTTON",L"Open component",BS_PUSHBUTTON|WS_TABSTOP,OpenComponent);
        show=control(L"BUTTON",L"Open diagram",BS_PUSHBUTTON,ShowDiagram);
        expand=control(L"BUTTON",L"Expand all",BS_PUSHBUTTON,Expand);
        collapse=control(L"BUTTON",L"Collapse all",BS_PUSHBUTTON,Collapse);
        fit=control(L"BUTTON",L"Fit",BS_PUSHBUTTON,Fit);
        exportBtn=control(L"BUTTON",L"Export full diagram",BS_PUSHBUTTON,Export);
        heading=control(L"STATIC",L"Solution Program",SS_LEFT);SendMessageW(heading,WM_SETFONT,WPARAM(titleFont),TRUE);
        navLabel=control(L"STATIC",L"Solution components",SS_LEFT);
        detailLabel=control(L"STATIC",L"Exported metadata",SS_LEFT);
        tabs=control(WC_TABCONTROLW,L"",WS_TABSTOP|TCS_MULTILINE,Subtabs);
        nav=control(L"LISTBOX",L"",LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_VSCROLL|WS_TABSTOP,Nav);
        grid=control(WC_LISTVIEWW,L"",LVS_REPORT|LVS_OWNERDATA|LVS_SINGLESEL|LVS_SHOWSELALWAYS|WS_TABSTOP,Grid,WS_EX_CLIENTEDGE);
        ListView_SetExtendedListViewStyle(grid,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
        const wchar_t* columns[]={L"Display name",L"Logical name / path",L"Component type"};
        for(int i=0;i<3;i++){LVCOLUMNW c{};c.mask=LVCF_TEXT|LVCF_WIDTH|LVCF_SUBITEM;c.pszText=const_cast<wchar_t*>(columns[i]);c.cx=scale(160);c.iSubItem=i;ListView_InsertColumn(grid,i,&c);}
        const wchar_t* cues[]={L"Filter display name",L"Filter logical name",L"Filter type"};
        for(int i=0;i<3;i++){filters[i]=control(L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,FilterName+i,WS_EX_CLIENTEDGE);SendMessageW(filters[i],EM_SETCUEBANNER,TRUE,LPARAM(cues[i]));}
        detail=control(L"EDIT",L"",ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|ES_AUTOHSCROLL|WS_HSCROLL|WS_VSCROLL,Detail,WS_EX_CLIENTEDGE);SendMessageW(detail,WM_SETFONT,WPARAM(mono),TRUE);SendMessageW(detail,EM_SETLIMITTEXT,16*1024*1024,0);
        canvas=control(L"SolutionCanvas",L"",WS_CLIPSIBLINGS|WS_TABSTOP,Canvas);
        status=control(L"STATIC",L"Open an exported solution ZIP. All processing stays on this PC.",SS_LEFTNOWORDWRAP);
        DragAcceptFiles(window,TRUE);
        populateNav();populateTabs();layout();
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
        RECT r{};GetClientRect(window,&r);int w=r.right,h=r.bottom,m=scale(12),bar=scale(32),left=scale(195),right=std::clamp(w/3,scale(220),scale(450));
        int top=scale(90),bottom=h-scale(30),mid=left+2*m,midW=std::max(scale(100),w-mid-right-2*m);
        auto move=[&](HWND hwnd,int x,int y,int a,int b){MoveWindow(hwnd,x,y,std::max(0,a),std::max(0,b),TRUE);};
        move(heading,m,m,w-2*m,scale(27));int x=m,y=scale(43);
        for(auto [b,width]:std::vector<std::pair<HWND,int>>{{open,120},{back,64},{openComponent,128},{show,137},{expand,92},{collapse,100},{fit,54},{exportBtn,145}}){
            bool visible=b==open||b==back||(graphMode?(b==fit||b==exportBtn||(!relationshipMode&&(b==expand||b==collapse))):(b==openComponent||b==show));
            ShowWindow(b,visible?SW_SHOW:SW_HIDE);if(visible){move(b,x,y,scale(width),bar);x+=scale(width)+scale(6);}
        }
        move(navLabel,m,top,left,scale(23));move(nav,m,top+scale(25),left,bottom-top-scale(25));
        bool scoped=parent>=0&&!graphMode;
        ShowWindow(tabs,scoped?SW_SHOW:SW_HIDE);
        if(scoped){
            move(tabs,mid,top,w-mid-m,scale(55));
            int tabHeight=std::max(scale(31),TabCtrl_GetRowCount(tabs)*scale(27)+scale(5));
            move(tabs,mid,top,w-mid-m,tabHeight);top+=tabHeight+scale(8);
        }
        move(detailLabel,w-right-m,top,right,scale(23));
        move(detail,w-right-m,top+scale(25),right,bottom-top-scale(25));
        move(status,m,bottom+scale(5),w-2*m,scale(21));
        int colWidths[]={midW*38/100,midW*39/100,midW-midW*38/100-midW*39/100};
        int fx=mid;for(int i=0;i<3;i++){ShowWindow(filters[i],graphMode?SW_HIDE:SW_SHOW);move(filters[i],fx,top,colWidths[i]-scale(3),scale(28));ListView_SetColumnWidth(grid,i,std::max(scale(30),colWidths[i]-scale(1)));fx+=colWidths[i];}
        ShowWindow(grid,graphMode?SW_HIDE:SW_SHOW);ShowWindow(canvas,graphMode?SW_SHOW:SW_HIDE);
        move(grid,mid,top+scale(35),midW,bottom-top-scale(35));move(canvas,mid,top,midW,bottom-top);
        EnableWindow(back,graphMode||!history.empty());
        EnableWindow(openComponent,!graphMode&&canOpen(selected));
        bool table=solution&&parent>=0&&solution->items[size_t(parent)].category=="Tables";
        bool graph=solution&&selected>=0&&(solution->items[size_t(selected)].category=="Tables"||solution->items[size_t(selected)].category=="Cloud flows");
        SetWindowTextW(show,table?L"Relationships diagram":L"Open diagram");
        EnableWindow(show,!graphMode&&(table||graph));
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
        ListView_SetItemCountEx(grid,int(rows.size()),LVSICF_NOSCROLL);ListView_SetItemState(grid,-1,0,LVIS_SELECTED|LVIS_FOCUSED);InvalidateRect(grid,nullptr,TRUE);
        if(solution){
            string title=solution->name+"  /  "+category;
            for(auto& l:history)if(l.owner>=0)title+="  /  "+solution->items[size_t(l.owner)].name;
            if(parent>=0)title+="  /  "+solution->items[size_t(parent)].name;
            setText(heading,title);
            string count=std::to_string(rows.size())+" items";
            if(parent>=0&&rows.empty())count+="  |  No matching exported "+lower(subcategory);
            setText(status,count+"  |  "+solution->version+"  |  "+(solution->managed=="1"?"Managed":solution->managed=="0"?"Unmanaged":"Management status not exported"));
            if(parent>=0){
                if(subcategory=="Overview")setText(detail,solution->details(parent));
                else if(rows.empty())setText(detail,"No matching components in this view.\n\nClear the filters or choose another tab. Only metadata included in the solution is available.");
                else setText(detail,"Select a "+lower(subcategory)+" item to inspect its exported metadata.");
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
            folded.clear();graphItem=id;graphMode=true;rebuild();setText(heading,solution->name+"  /  "+item.name);layout();fitGraph();
            setText(detail,solution->details(id)); 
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
    void notify(NMHDR* n){
        if(n->idFrom==Subtabs&&n->code==TCN_SELCHANGE){int i=TabCtrl_GetCurSel(tabs);if(i>=0&&size_t(i)<subtabs.size()){subcategory=subtabs[size_t(i)];clearFilters();fill();}return;}
        if(n->idFrom!=Grid)return;
        if(n->code==LVN_GETDISPINFOW){
            auto* info=reinterpret_cast<NMLVDISPINFOW*>(n);auto& a=info->item;
            if((a.mask&LVIF_TEXT)&&a.pszText&&a.cchTextMax>0&&a.iItem>=0&&size_t(a.iItem)<rows.size()&&solution){
                auto& item=solution->items[size_t(rows[size_t(a.iItem)])];auto w=wide(a.iSubItem==0?item.name:a.iSubItem==1?item.logical:item.category);lstrcpynW(a.pszText,w.c_str(),a.cchTextMax);
            }
        }else if(n->code==LVN_ITEMCHANGED){
            auto* i=reinterpret_cast<NMLISTVIEW*>(n);if((i->uChanged&LVIF_STATE)&&(i->uNewState&LVIS_SELECTED)&&!(i->uOldState&LVIS_SELECTED))selectRow(i->iItem);
        }else if(n->code==LVN_COLUMNCLICK){auto* i=reinterpret_cast<NMLISTVIEW*>(n);if(sortColumn==i->iSubItem)ascending=!ascending;else{sortColumn=i->iSubItem;ascending=true;}fill();}
        else if(n->code==NM_DBLCLK||n->code==NM_RETURN)openSelected();
    }
};
static App* app=nullptr;
static LRESULT CALLBACK canvasProc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(!app)return DefWindowProcW(h,m,w,l);auto& a=*app;
    switch(m){
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps{};auto dc=BeginPaint(h,&ps);RECT r{};GetClientRect(h,&r);
        if(r.right>0&&r.bottom>0){Bitmap buffer(r.right,r.bottom,PixelFormat32bppPARGB);Graphics g(&buffer);g.Clear(bg);g.TranslateTransform(a.panX,a.panY);g.ScaleTransform(a.zoom,a.zoom);render(g,a.diagram);Graphics screen(dc);screen.DrawImage(&buffer,0,0);}
        EndPaint(h,&ps);return 0;}
    case WM_LBUTTONDOWN:{
        SetFocus(h);float x=(GET_X_LPARAM(l)-a.panX)/a.zoom,y=(GET_Y_LPARAM(l)-a.panY)/a.zoom;
        for(auto& c:a.diagram.cards){auto r=c.rect;if(x>=r.x&&x<=r.x+r.w&&y>=r.y&&y<=r.y+r.h){
            setText(a.detail,c.metadata);
            if(c.expandable&&x>=r.x+r.w-35){auto id=c.id;if(a.folded.contains(id))a.folded.erase(id);else a.folded.insert(id);a.rebuild();}return 0;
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
        case WM_GETMINMAXINFO:{auto* p=reinterpret_cast<MINMAXINFO*>(l);p->ptMinTrackSize={900,570};return 0;}
        case WM_COMMAND:app->command(LOWORD(w),HIWORD(w));return 0;
        case WM_NOTIFY:app->notify(reinterpret_cast<NMHDR*>(l));return 0;
        case Loaded:app->loaded(reinterpret_cast<LoadResult*>(l));return 0;
        case WM_DROPFILES:{auto d=reinterpret_cast<HDROP>(w);UINT n=DragQueryFileW(d,0,nullptr,0);wstring s(size_t(n)+1,L'\0');DragQueryFileW(d,0,s.data(),n+1);s.resize(n);DragFinish(d);if(n)app->start(s);return 0;}
        case WM_DPICHANGED:{app->dpi=HIWORD(w);auto* r=reinterpret_cast<RECT*>(l);SetWindowPos(h,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);app->layout();return 0;}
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
        WNDCLASSW wc{};wc.hInstance=instance;wc.lpfnWndProc=mainProc;wc.lpszClassName=L"SolutionProgram";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(nullptr,IDI_APPLICATION);wc.hbrBackground=HBRUSH(COLOR_WINDOW+1);RegisterClassW(&wc);
        auto h=CreateWindowExW(0,wc.lpszClassName,L"Solution Program | Local Power Platform explorer",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,1400,880,nullptr,nullptr,instance,nullptr);
        if(!h)exitCode=1;
        else{
            ShowWindow(h,show);UpdateWindow(h);
            int argc=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);if(argv&&argc>1)a.start(argv[1]);if(argv)LocalFree(argv);
            MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}exitCode=int(msg.wParam);
        }
        app=nullptr;
    }
    GdiplusShutdown(token);return exitCode;
}
