#include "win_editor_canvas.h"
#include "win_editor_chrome.h"
#include "win_editor_commands.h"
#include "win_plot_manager.h"
#include "win_editor_files.h"
#include "win_editor_plot.h"
#include "win_editor_pointer.h"
#include "win_editor_reaction.h"
#include "win_editor_shortcuts.h"
#include "win_editor_state.h"
#include "win_editor_structure.h"
#include "win_editor_tabs.h"
#include "win_editor_text.h"
#include "win_editor_window.h"
#include "win_editor_tool_options.h"
#include "office.h"
#include "win_dialogs.h"
#include "win_theme.h"
#include "win_ui.h"
#include <commctrl.h>
#include <memory>
#include <shellapi.h>
#include <type_traits>
#include <windowsx.h>

namespace yd::editor {

LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){try{switch(msg){
case WM_ACTIVATE:
    if(LOWORD(wp)==WA_INACTIVE)UnregisterHotKey(hwnd,110);
    else RegisterHotKey(hwnd,110,MOD_CONTROL|MOD_SHIFT|MOD_NOREPEAT,'K');
    break;
case WM_HOTKEY:
    if(wp==110&&GetForegroundWindow()==hwnd&&IsWindowEnabled(hwnd)){
        openCleanupShortcut();
        return 0;
    }
    break;
 case WM_CREATE:
    win=hwnd;appearance::load();appearance::titlebar(hwnd);createTooltip();menuBar(hwnd);createDocumentTabs();title();
    if(!isolatedStructureEditing)DragAcceptFiles(hwnd,TRUE);
    return 0;
 case WM_DROPFILES:{
    std::unique_ptr<std::remove_pointer_t<HDROP>,decltype(&DragFinish)> drop(reinterpret_cast<HDROP>(wp),DragFinish);
    if(isolatedStructureEditing||!IsWindowEnabled(hwnd))return 0;
    const auto count=DragQueryFileW(drop.get(),0xffffffff,nullptr,0);
    std::vector<std::wstring> paths;
    paths.reserve(count);
    for(UINT i=0;i<count;++i){
        const auto length=DragQueryFileW(drop.get(),i,nullptr,0);
        std::wstring path(size_t(length)+1,L'\0');
        if(DragQueryFileW(drop.get(),i,path.data(),length+1)){
            path.resize(length);
            paths.push_back(std::move(path));
        }
    }
    drop.reset();
    openDocuments(paths);
    redraw();
    return 0;
 }
 case WM_GETMINMAXINFO:{auto* p=(MINMAXINFO*)lp;p->ptMinTrackSize={740,480};return 0;}case WM_SIZE:hideTooltip();if(!finishInline(true))return 0;ww=LOWORD(lp);wh=HIWORD(lp);right=ww>=1100?wideSidebar:180;if(documentTabs)MoveWindow(documentTabs,left,89,std::max(1,ww-left-right),30,TRUE);repaintOnly();return 0;case WM_ERASEBKGND:return 1;case WM_SETCURSOR:if(LOWORD(lp)==HTCLIENT&&panning){SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;}if(LOWORD(lp)==HTCLIENT&&canvas(mouse)&&tool==Text){SetCursor(LoadCursorW(nullptr,IDC_IBEAM));return TRUE;}break;case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);paint(dc,true);EndPaint(hwnd,&ps);return 0;}
 case WM_INITMENUPOPUP:
    CheckMenuItem(reinterpret_cast<HMENU>(wp),showMolecularAnnotationsCommand,
        MF_BYCOMMAND|(doc.showMolecularAnnotations?MF_CHECKED:MF_UNCHECKED));
    break;
 case WM_MEASUREITEM:{auto* item=reinterpret_cast<MEASUREITEMSTRUCT*>(lp);if(measureDrawingToolOption(*item))return TRUE;if(item->CtlType==ODT_MENU){auto label=reinterpret_cast<const wchar_t*>(item->itemData);item->itemWidth=UINT(wcslen(label)*8+16);item->itemHeight=24;return TRUE;}break;}
 case WM_DRAWITEM:{auto* item=reinterpret_cast<DRAWITEMSTRUCT*>(lp);if(drawDrawingToolOption(*item))return TRUE;if(item->CtlType==ODT_MENU){const auto& p=appearance::palette();Graphics g(item->hDC);RectF box(float(item->rcItem.left),float(item->rcItem.top),float(item->rcItem.right-item->rcItem.left),float(item->rcItem.bottom-item->rcItem.top));fill(g,box,(item->itemState&ODS_SELECTED)?p.hover:p.chrome);SetBkMode(item->hDC,TRANSPARENT);SetTextColor(item->hDC,RGB(p.text.GetR(),p.text.GetG(),p.text.GetB()));auto font=SelectObject(item->hDC,GetStockObject(DEFAULT_GUI_FONT));RECT rect=item->rcItem;rect.left+=8;DrawTextW(item->hDC,reinterpret_cast<const wchar_t*>(item->itemData),-1,&rect,DT_SINGLELINE|DT_VCENTER);SelectObject(item->hDC,font);return TRUE;}break;}
 case WM_CTLCOLOREDIT:if((HWND)lp==inlineEdit){SetTextColor((HDC)wp,inlineColor);SetBkColor((HDC)wp,RGB(255,255,255));return (LRESULT)GetStockObject(WHITE_BRUSH);}break;case WM_TIMER:if(wp==915){showHeldToolOptions();return 0;}if(wp==914){snapshotRecovery();return 0;}if(wp==913||wp==912){if(!IsIconic(hwnd)){auto box=canvasBox();RECT r{LONG(box.X),LONG(box.Y),LONG(box.GetRight()),LONG(box.GetBottom())};repaintOnly(&r);}return 0;}if(wp==911){showTooltip();return 0;}break;case WM_ACTIVATEAPP:if(!wp)hideTooltip();break;case WM_LBUTTONDOWN:mouseDown({double(GET_X_LPARAM(lp)),double(GET_Y_LPARAM(lp))});return 0;case WM_LBUTTONUP:mouseUp({double(GET_X_LPARAM(lp)),double(GET_Y_LPARAM(lp))});return 0;
 case WM_LBUTTONDBLCLK:if(stageCopyOwner)return 0;{if(snapPlot||tool==Rotate){mouseDown({double(GET_X_LPARAM(lp)),double(GET_Y_LPARAM(lp))});return 0;}Vec at{double(GET_X_LPARAM(lp)),double(GET_Y_LPARAM(lp))};if(!canvas(at))return 0;Vec p=world(at);
 if(tool==Select)if(auto axis=plotAxisTitleAt(sceneForPaint(true),p,4/zoom)){if(!finishInline(true))return 0;cancel();selection={axis->owner};sidebarPage=1;openPlotAxesManager(axis->owner,axis->xAxis?0:1);return 0;}
 if(tool==Select&&!isolatedStructureEditing&&editPlotAt(at))return 0;
 if(auto energy=textAt(p);energy&&(energy->role==3||energy->role==9||((tool==Select||tool==Text)&&!doc.atom(energy->owner)))&&!doc.isLocked(energy->owner)){cancel();tool=Text;beginInline(energy,p);return 0;}
 if(!isolatedStructureEditing&&tool==Select&&pickSlot(p)){cancel();editTargetStructure();return 0;}if(auto target=textAt(p);target&&!doc.atom(target->owner)){if(tool==Text){cancel();beginInline(target,p);}else if(tool==Select)mouseDown({double(GET_X_LPARAM(lp)),double(GET_Y_LPARAM(lp))});return 0;}int aid=atomHit(p);if(aid){selection=doc.component(aid);tool=Select;}else{int id=objectAt(p);if(id){selection={id};edit();}}redraw();return 0;}
 case WM_MBUTTONDOWN:if(canvas({double(GET_X_LPARAM(lp)),double(GET_Y_LPARAM(lp))})){cancel();panning=true;down={double(GET_X_LPARAM(lp)),double(GET_Y_LPARAM(lp))};panOrigin=origin;SetCapture(hwnd);}return 0;case WM_MBUTTONUP:if(panning&&!rightPanning){panning=false;ReleaseCapture();repaintOnly();}return 0;
 case WM_RBUTTONDOWN:{Vec at{double(GET_X_LPARAM(lp)),double(GET_Y_LPARAM(lp))};if((wp&MK_CONTROL)&&canvas(at)){
    hideTooltip();if(!finishInline(true))return 0;cancel();SetFocus(hwnd);down=mouse=at;panOrigin=origin;panning=rightPanning=true;SetCapture(hwnd);SetCursor(LoadCursorW(nullptr,IDC_HAND));
 }return 0;}
 case WM_RBUTTONUP:if(rightPanning){mouse={double(GET_X_LPARAM(lp)),double(GET_Y_LPARAM(lp))};origin=panOrigin+mouse-down;panning=rightPanning=false;ReleaseCapture();SetCursor(LoadCursorW(nullptr,IDC_ARROW));repaintOnly();}else{Vec at{double(GET_X_LPARAM(lp)),double(GET_Y_LPARAM(lp))};if(!toolOptions(at)&&!pinTool(at)&&canvas(at)&&(atomHit(world(at))||doc.bondAt(world(at),5/zoom)||!plotContextMenu(at)))mechanismContextMenu(at);}return 0;
 case WM_MOUSELEAVE:if(!drawing)resetBondAngle();hideTooltip();hoverAtom=hoverBond=0;mouse={-1,-1};repaintOnly();return 0;case WM_MOUSEMOVE:{TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,hwnd,0};TrackMouseEvent(&tracking);mouse={double(GET_X_LPARAM(lp)),double(GET_Y_LPARAM(lp))};const int priorHover=hoverAtom;hoverAtom=canvas(mouse)?bondGuideHit(mouse,tool==Benzene?benzenePickRadius:atomPickRadius):0;if(!drawing&&priorHover!=hoverAtom)resetBondAngle();hoverBond=canvas(mouse)&&!hoverAtom?doc.bondAt(world(mouse),5/zoom):0;updateDrag();if(panning)origin=panOrigin+mouse-down;updateTooltip();if(!inlineEdit){if(dragging)redraw();else repaintOnly();}return 0;}
 case WM_CANCELMODE:cancel();return 0;
 case WM_CAPTURECHANGED:cancelToolHold();if((HWND)lp!=hwnd&&(mechanismConnectionDrag||drawing||dragging||boxing||panning))cancel();return 0;
 case WM_MOUSEWHEEL:{POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(hwnd,&p);Vec at{double(p.x),double(p.y)};if(!(wp&MK_CONTROL)&&scrollBondAngle(at,GET_WHEEL_DELTA_WPARAM(wp)))return 0;if(scrollTools(at,-GET_WHEEL_DELTA_WPARAM(wp)*2/3))return 0;if(canvas(at)){Vec anchor=world(at);zoom=std::clamp(zoom*std::pow(1.15,double(GET_WHEEL_DELTA_WPARAM(wp))/WHEEL_DELTA),.12,12.);origin=at-anchor*zoom;repaintOnly();}return 0;}
 case WM_NOTIFY:if(documentTabs&&((NMHDR*)lp)->hwndFrom==documentTabs&&((NMHDR*)lp)->code==TCN_SELCHANGE){switchDocumentTab(size_t(TabCtrl_GetCurSel(documentTabs)));SetFocus(win);return 0;}break;case WM_APP+3:closeDocumentTab(size_t(wp));return 0;case WM_SYSKEYDOWN:if((GetKeyState(VK_CONTROL)&0x8000)||wp==VK_LEFT||wp==VK_RIGHT||wp==VK_UP||wp==VK_DOWN||wp=='K'){key(wp);return 0;}break;case WM_KEYDOWN:if(wp!=VK_DELETE||!(lp&(1L<<30)))key(wp);return 0;case WM_CHAR:if(!(GetKeyState(VK_CONTROL)&0x8000)&&!dragging&&!drawing&&!boxing&&!panning&&wp<128)hotkey(char(wp));return 0;case WM_COMMAND:if(isEditorCommand(LOWORD(wp))){command(LOWORD(wp));return 0;}if(LOWORD(wp)==900){if(HIWORD(wp)==EN_CHANGE)previewInline();else if(HIWORD(wp)==EN_KILLFOCUS&&!inlineClosing)PostMessageW(hwnd,WM_APP+1,0,0);return 0;}break;case WM_APP+1:if(inlineEdit&&GetFocus()!=inlineEdit)finishInline(true);return 0;case WM_CLOSE:if(!finishInline(true))return 0;if(isolatedStructureEditing){closeStructureEditor(hwnd);return 0;}if(closeAllDocuments()){finishRecovery();if(office::editing()){office::close();dirty=false;}else DestroyWindow(hwnd);}return 0;case WM_DESTROY:closePlotManager();KillTimer(hwnd,913);KillTimer(hwnd,912);canvasSceneCache.reset();paintBuffer.reset();if(menuBackground){DeleteObject(menuBackground);menuBackground=nullptr;}if(tabFont){DeleteObject(tabFont);tabFont=nullptr;}PostQuitMessage(0);return 0;
 }}catch(const std::exception& e){appearance::messageBox(hwnd,ui::wide(e.what()).c_str(),L"YoungDraw",MB_OK|MB_ICONWARNING);redraw();}return DefWindowProcW(hwnd,msg,wp,lp);}

} // namespace yd::editor
