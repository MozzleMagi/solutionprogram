#pragma once
#include <windows.h>
#include <commctrl.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <algorithm>

namespace ui {
struct Palette {
    COLORREF brand=RGB(86,45,138), brandText=RGB(255,255,255),
        accent=RGB(104,55,164), accentText=RGB(83,41,137), paper=RGB(255,255,255),
        sidebar=RGB(246,245,249), panel=RGB(249,248,252), border=RGB(226,223,232),
        text=RGB(35,32,43), muted=RGB(94,90,106), selected=RGB(237,229,249),
        hover=RGB(242,239,247), disabled=RGB(143,139,151);
    bool highContrast=false;
    void refresh(){
        *this=Palette{};
        HIGHCONTRASTW h{};h.cbSize=sizeof(h);
        if(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(h),&h,0)&&(h.dwFlags&HCF_HIGHCONTRASTON)){
            highContrast=true;paper=sidebar=panel=hover=GetSysColor(COLOR_WINDOW);
            text=muted=GetSysColor(COLOR_WINDOWTEXT);disabled=GetSysColor(COLOR_GRAYTEXT);
            brand=accent=selected=GetSysColor(COLOR_HIGHLIGHT);brandText=accentText=GetSysColor(COLOR_HIGHLIGHTTEXT);
            border=GetSysColor(COLOR_WINDOWTEXT);
        }
    }
};
inline Palette palette;
inline int px(HWND h,int n){return MulDiv(n,int(GetDpiForWindow(h)),96);}
inline void fill(HDC dc,RECT r,COLORREF c){
    SetDCBrushColor(dc,c);FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
inline void outline(HDC dc,RECT r,COLORREF c){
    SetDCBrushColor(dc,c);FrameRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
inline void label(HDC dc,RECT r,const std::wstring& s,COLORREF c,HFONT font,UINT align=DT_LEFT){
    if(s.empty()||r.right<=r.left||r.bottom<=r.top)return;
    // Explicit grayscale antialiasing works on both screen DCs and buffered
    // native controls, even when system font smoothing is disabled.
    if(font&&!palette.highContrast){
        using namespace Gdiplus;
        Graphics g(dc);
        Font face(dc,font);
        if(g.GetLastStatus()==Ok&&face.GetLastStatus()==Ok){
            g.SetPageUnit(UnitPixel);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            StringFormat fmt(StringFormat::GenericTypographic());
            fmt.SetFormatFlags(StringFormatFlagsNoWrap|StringFormatFlagsLineLimit);
            fmt.SetTrimming(StringTrimmingEllipsisCharacter);
            fmt.SetAlignment(align==DT_CENTER?StringAlignmentCenter:align==DT_RIGHT?StringAlignmentFar:StringAlignmentNear);
            fmt.SetLineAlignment(StringAlignmentCenter);
            SolidBrush brush(Color(GetRValue(c),GetGValue(c),GetBValue(c)));
            RectF box(float(r.left),float(r.top),float(r.right-r.left),float(r.bottom-r.top));
            g.SetClip(box,CombineModeIntersect);
            if(g.DrawString(s.c_str(),int(s.size()),&face,box,&fmt,&brush)==Ok)return;
        }
    }
    int save=SaveDC(dc);if(font)SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,c);
    DrawTextW(dc,s.c_str(),int(s.size()),&r,align|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);RestoreDC(dc,save);
}
inline std::wstring caption(HWND h){
    int n=GetWindowTextLengthW(h);std::wstring s(size_t(n)+1,L'\0');
    GetWindowTextW(h,s.data(),n+1);s.resize(size_t(n));return s;
}
inline HFONT font(HWND h){return reinterpret_cast<HFONT>(SendMessageW(h,WM_GETFONT,0,0));}
inline LRESULT CALLBACK staticProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
    if(m==WM_PAINT||m==WM_PRINTCLIENT){
        PAINTSTRUCT p{};HDC dc=m==WM_PAINT?BeginPaint(h,&p):reinterpret_cast<HDC>(w);
        RECT r{};GetClientRect(h,&r);
        SendMessageW(GetParent(h),WM_CTLCOLORSTATIC,reinterpret_cast<WPARAM>(dc),reinterpret_cast<LPARAM>(h));
        auto bg=GetBkColor(dc),fg=GetTextColor(dc);fill(dc,r,bg);
        auto style=GetWindowLongPtrW(h,GWL_STYLE)&SS_TYPEMASK;
        label(dc,r,caption(h),fg,font(h),style==SS_RIGHT?DT_RIGHT:style==SS_CENTER?DT_CENTER:DT_LEFT);
        if(m==WM_PAINT)EndPaint(h,&p);
        return 0;
    }
    if(m==WM_NCDESTROY)RemoveWindowSubclass(h,staticProc,id);
    auto result=DefSubclassProc(h,m,w,l);
    if(m==WM_SETTEXT||m==WM_SETFONT)InvalidateRect(h,nullptr,FALSE);
    return result;
}
inline RECT inset(RECT r,int x,int y){InflateRect(&r,-x,-y);return r;}
inline void rounded(HDC dc,RECT r,COLORREF background,COLORREF stroke,int radius){
    int save=SaveDC(dc);SelectObject(dc,GetStockObject(DC_BRUSH));SelectObject(dc,GetStockObject(DC_PEN));
    SetDCBrushColor(dc,background);SetDCPenColor(dc,stroke);RoundRect(dc,r.left,r.top,r.right,r.bottom,radius,radius);RestoreDC(dc,save);
}
inline void button(const DRAWITEMSTRUCT& d,bool primary,bool onBrand=false){
    auto h=d.hwndItem;auto dc=d.hDC;auto r=d.rcItem;
    bool disabled=(d.itemState&ODS_DISABLED)!=0,pressed=(d.itemState&ODS_SELECTED)!=0;
    POINT p{};GetCursorPos(&p);ScreenToClient(h,&p);bool hot=PtInRect(&r,p)!=FALSE;
    fill(dc,r,onBrand?palette.brand:palette.paper);
    auto background=disabled?palette.panel:onBrand?(pressed||hot?palette.selected:palette.paper):primary?palette.accent:pressed?palette.selected:hot?palette.hover:palette.paper;
    auto stroke=disabled?palette.border:onBrand?background:primary?palette.accent:hot?palette.accent:palette.border;
    if(primary&&pressed&&!disabled&&!onBrand)background=palette.brand;
    rounded(dc,r,background,stroke,px(h,7));
    auto foreground=disabled?palette.disabled:onBrand?palette.text:primary?palette.brandText:palette.text;
    label(dc,inset(r,px(h,7),0),caption(h),foreground,font(h),DT_CENTER);
    if(d.itemState&ODS_FOCUS){auto focus=inset(r,px(h,3),px(h,3));DrawFocusRect(dc,&focus);}
}
inline LRESULT CALLBACK buttonProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
    if(m==WM_MOUSEMOVE){
        if(!GetPropW(h,L"SolutionHover")){
            SetPropW(h,L"SolutionHover",reinterpret_cast<HANDLE>(1));
            TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);InvalidateRect(h,nullptr,FALSE);
        }
    }else if(m==WM_MOUSELEAVE){RemovePropW(h,L"SolutionHover");InvalidateRect(h,nullptr,FALSE);}
    else if(m==WM_NCDESTROY){RemovePropW(h,L"SolutionHover");RemoveWindowSubclass(h,buttonProc,id);}
    return DefSubclassProc(h,m,w,l);
}
inline void navigation(const DRAWITEMSTRUCT& d){
    auto h=d.hwndItem;auto dc=d.hDC;auto r=d.rcItem;
    fill(dc,r,palette.sidebar);if(d.itemID==UINT(-1))return;
    int n=int(SendMessageW(h,LB_GETTEXTLEN,d.itemID,0));if(n<0)return;
    std::wstring s(size_t(n)+1,L'\0');SendMessageW(h,LB_GETTEXT,d.itemID,reinterpret_cast<LPARAM>(s.data()));s.resize(size_t(n));
    bool active=(d.itemState&ODS_SELECTED)!=0,disabled=(d.itemState&ODS_DISABLED)!=0;
    RECT inner=inset(r,px(h,5),px(h,2));
    if(active){
        rounded(dc,inner,palette.selected,palette.selected,px(h,7));
        RECT mark=inner;mark.right=mark.left+px(h,3);fill(dc,mark,palette.accent);
    }
    RECT textRect=inner;textRect.left+=px(h,12);textRect.right-=px(h,8);
    label(dc,textRect,s,disabled?palette.disabled:active?palette.accentText:palette.text,font(h));
    if(d.itemState&ODS_FOCUS){auto focus=inset(inner,px(h,3),px(h,2));DrawFocusRect(dc,&focus);}
}
inline void paintTabs(HWND h,HDC dc){
    RECT client{};GetClientRect(h,&client);fill(dc,client,palette.paper);
    int count=TabCtrl_GetItemCount(h),selected=TabCtrl_GetCurSel(h),focus=TabCtrl_GetCurFocus(h);
    for(int i=0;i<count;i++){
        RECT r{};if(!TabCtrl_GetItemRect(h,i,&r))continue;
        wchar_t name[512]{};TCITEMW t{};t.mask=TCIF_TEXT;t.pszText=name;t.cchTextMax=512;
        if(!TabCtrl_GetItem(h,i,&t))continue;
        bool active=i==selected;
        RECT baseline=r;baseline.top=baseline.bottom-px(h,1);fill(dc,baseline,palette.border);
        if(active){
            RECT face=r;face.bottom-=px(h,2);fill(dc,face,palette.selected);
            RECT mark=r;mark.top=mark.bottom-px(h,3);fill(dc,mark,palette.accent);
        }
        label(dc,inset(r,px(h,7),px(h,2)),name,active?palette.accentText:palette.muted,font(h),DT_CENTER);
        if(GetFocus()==h&&i==focus){auto f=inset(r,px(h,3),px(h,3));DrawFocusRect(dc,&f);}
    }
}
inline LRESULT CALLBACK tabProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
    if(m==WM_PAINT){PAINTSTRUCT p{};auto dc=BeginPaint(h,&p);paintTabs(h,dc);EndPaint(h,&p);return 0;}
    if(m==WM_ERASEBKGND)return 1;
    if(m==WM_PRINTCLIENT){paintTabs(h,reinterpret_cast<HDC>(w));return 0;}
    if(m==WM_NCDESTROY){RemoveWindowSubclass(h,tabProc,id);return DefSubclassProc(h,m,w,l);}
    auto result=DefSubclassProc(h,m,w,l);
    if(m==WM_LBUTTONDOWN||m==WM_LBUTTONUP||m==WM_KEYDOWN||m==WM_SETFOCUS||m==WM_KILLFOCUS||m==TCM_SETCURSEL||m==TCM_INSERTITEMW||m==TCM_DELETEALLITEMS||m==WM_SIZE)InvalidateRect(h,nullptr,FALSE);
    return result;
}
// Header painting stays inside the original header control so column resizing
// and sorting remain native.
inline LRESULT CALLBACK gridProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
    if(m==WM_NOTIFY){
        auto n=reinterpret_cast<NMHDR*>(l);
        if(n&&n->hwndFrom==ListView_GetHeader(h)&&n->code==NM_CUSTOMDRAW){
            auto& d=*reinterpret_cast<NMCUSTOMDRAW*>(l);
            if(d.dwDrawStage==CDDS_PREPAINT){RECT r{};GetClientRect(n->hwndFrom,&r);fill(d.hdc,r,palette.panel);return CDRF_NOTIFYITEMDRAW;}
            if(d.dwDrawStage==CDDS_ITEMPREPAINT){
                int col=int(d.dwItemSpec);RECT r{};Header_GetItemRect(n->hwndFrom,col,&r);
                wchar_t name[256]{};HDITEMW item{};item.mask=HDI_TEXT|HDI_FORMAT;item.pszText=name;item.cchTextMax=256;
                Header_GetItem(n->hwndFrom,col,&item);
                fill(d.hdc,r,palette.panel);RECT line=r;line.top=line.bottom-1;fill(d.hdc,line,palette.border);
                auto t=r;t.left+=px(h,11);t.right-=px(h,8);
                if(item.fmt&(HDF_SORTUP|HDF_SORTDOWN)){
                    auto arrow=t;arrow.left=arrow.right-px(h,14);t.right=arrow.left;
                    label(d.hdc,arrow,(item.fmt&HDF_SORTUP)?L"▲":L"▼",palette.accentText,font(n->hwndFrom),DT_CENTER);
                }
                label(d.hdc,t,name,palette.text,font(n->hwndFrom));return CDRF_SKIPDEFAULT;
            }
        }
    }
    if(m==WM_NCDESTROY)RemoveWindowSubclass(h,gridProc,id);
    return DefSubclassProc(h,m,w,l);
}
inline void row(HWND grid,NMLVCUSTOMDRAW& d,const std::vector<std::wstring>& values){
    int index=int(d.nmcd.dwItemSpec);
    RECT r{};if(!ListView_GetItemRect(grid,index,&r,LVIR_BOUNDS))return;
    RECT client{};GetClientRect(grid,&client);r.left=0;r.right=client.right;
    UINT state=ListView_GetItemState(grid,index,LVIS_SELECTED|LVIS_FOCUSED);
    bool active=(state&LVIS_SELECTED)!=0;
    auto dc=d.nmcd.hdc;
    fill(dc,r,active?palette.selected:palette.paper);
    RECT sep=r;sep.top=sep.bottom-1;fill(dc,sep,palette.border);
    if(active){auto mark=r;mark.right=mark.left+px(grid,3);fill(dc,mark,palette.accent);}
    HWND header=ListView_GetHeader(grid);
    for(size_t col=0;col<values.size();col++){
        RECT cell{};if(!Header_GetItemRect(header,int(col),&cell))continue;
        MapWindowPoints(header,grid,reinterpret_cast<POINT*>(&cell),2);cell.top=r.top;cell.bottom=r.bottom;
        int save=SaveDC(dc);IntersectClipRect(dc,cell.left,cell.top,cell.right,cell.bottom);
        auto t=cell;t.left+=px(grid,11);t.right-=px(grid,8);
        label(dc,t,values[col],active?palette.accentText:col==0?palette.text:palette.muted,font(grid));RestoreDC(dc,save);
    }
    if((state&LVIS_FOCUSED)&&GetFocus()==grid){auto focus=inset(r,px(grid,3),1);DrawFocusRect(dc,&focus);}
}
}
