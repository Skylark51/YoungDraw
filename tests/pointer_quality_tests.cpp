#include "win_editor_state.h"
#include "win_editor_tabs.h"
#include "win_editor_pointer.h"
#include "win_editor_window.h"
#include "win_editor_files.h"
#include "win_editor_images.h"
#include "win_theme.h"
#include "cdxml.h"
#include "plot_data.h"
#include "mechanism_data.h"
#include "win_editor_plot.h"
#include "win_editor_text.h"
#include "win_dialogs.h"
#include "win_editor_shortcuts.h"
#include "win_editor_structure.h"
#include "win_editor_commands.h"
#include "win_editor_canvas.h"
#include "win_editor_render.h"
#include "win_storage.h"
#include "win_editor_tool_options.h"
#include "win_editor_chrome.h"
#include <iostream>
#include <stdexcept>
#include <commctrl.h>
using namespace yd;
using namespace yd::editor;
static void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static HMENU trackedToolMenu=nullptr;
static bool toolMenuReadable=false,toolMenuCaptured=false;
static int expectedToolMenuRows=0;
static int toolMenuTimerTicks=0;
static std::wstring toolMenuCaptureSuffix;
static LRESULT CALLBACK observeToolMenu(HWND hwnd,UINT message,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR){
    if(message==WM_INITMENUPOPUP)trackedToolMenu=reinterpret_cast<HMENU>(wp);
    return DefSubclassProc(hwnd,message,wp,lp);
}
static void CALLBACK captureToolMenu(HWND owner,UINT,UINT_PTR timer,DWORD){
    if(++toolMenuTimerTicks>20){KillTimer(owner,timer);EndMenu();return;}
    if(!trackedToolMenu)return;
    HWND popup=nullptr;
    EnumThreadWindows(GetCurrentThreadId(),[](HWND window,LPARAM data)->BOOL{
        wchar_t type[32]{};GetClassNameW(window,type,32);
        if(wcscmp(type,L"#32768")==0&&IsWindowVisible(window)){*reinterpret_cast<HWND*>(data)=window;return FALSE;}
        return TRUE;
    },reinterpret_cast<LPARAM>(&popup));
    if(!popup)return;
    KillTimer(owner,timer);
    const float scale=std::max(1.f,float(GetDpiForWindow(owner))/96.f);
    toolMenuReadable=GetMenuItemCount(trackedToolMenu)==expectedToolMenuRows;
    for(int index=0;index<expectedToolMenuRows;++index){
        RECT row{};MENUITEMINFOW entry{};entry.cbSize=sizeof(entry);entry.fMask=MIIM_FTYPE|MIIM_DATA|MIIM_BITMAP;
        toolMenuReadable=toolMenuReadable&&GetMenuItemRect(nullptr,trackedToolMenu,UINT(index),&row)&&
            row.right-row.left>=int(360*scale)&&row.bottom-row.top>=int(48*scale)&&
            GetMenuItemInfoW(trackedToolMenu,UINT(index),TRUE,&entry)&&(entry.fType&MFT_OWNERDRAW)&&entry.dwItemData&&!entry.hbmpItem;
    }
    RECT bounds{};GetWindowRect(popup,&bounds);
    Bitmap screenshot(bounds.right-bounds.left,bounds.bottom-bounds.top,PixelFormat32bppARGB);
    Graphics graphics(&screenshot);HDC dc=graphics.GetHDC();
    const bool printed=PrintWindow(popup,dc,0)!=FALSE;graphics.ReleaseHDC(dc);
    const CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    const auto path=L"ux-popup-"+std::to_wstring(GetCurrentProcessId())+toolMenuCaptureSuffix;
    toolMenuCaptured=printed&&screenshot.Save(path.c_str(),&png,nullptr)==Ok;
    EndMenu();
}
static void toolMenuReadabilityRegression(HWND hwnd){
    check(SetWindowSubclass(hwnd,observeToolMenu,992,0)!=FALSE,"observe the real tool popup");
    // These windows are shown only on scripts/test-isolated.ps1's separate desktop.
    ShowWindow(hwnd,SW_SHOWNOACTIVATE);UpdateWindow(hwnd);
    for(int toolId:{210,217}){
        trackedToolMenu=nullptr;toolMenuReadable=toolMenuCaptured=false;toolMenuTimerTicks=0;
        expectedToolMenuRows=toolId==210?4:2;
        toolMenuCaptureSuffix=toolId==210?L"-arrows.png":L"-resonance.png";
        SetTimer(hwnd,992,120,captureToolMenu);
        check(showDrawingToolOptions(toolId,{190,180}),"open the actual drawing option menu");
        KillTimer(hwnd,992);
        check(toolMenuReadable,"all real popup rows reserve full label width and readable icon height");
        check(toolMenuCaptured,"capture the actual opened tool popup");
    }
    RemoveWindowSubclass(hwnd,observeToolMenu,992);ShowWindow(hwnd,SW_HIDE);
}
static bool equilibriumPropertiesPreserved=false;
static void CALLBACK acceptEquilibriumProperties(HWND owner,UINT,UINT_PTR timer,DWORD){
    HWND dialog=nullptr;
    while((dialog=FindWindowExW(nullptr,dialog,L"YoungDrawForm",L"그리기 속성")))if(GetWindow(dialog,GW_OWNER)==owner)break;
    if(!dialog)return;
    KillTimer(owner,timer);
    equilibriumPropertiesPreserved=SendDlgItemMessageW(dialog,105,CB_GETCURSEL,0,0)==6;
    PostMessageW(dialog,WM_COMMAND,IDOK,0);
}
static void sevenUxRegression(HWND hwnd){
    doc={};selection.clear();history.clear();zoom=2;origin={400,300};
    const int a=doc.addAtom({0,0}),b=doc.addAtom({60,0}),bond=doc.addBond(a,b);
    const auto original=toNative(doc);
    for(int mode=Single;mode<=Rotate;++mode){tool=Tool(mode);key(VK_ESCAPE);check(tool==Select,"Esc returns each drawing tool to selection");}
    tool=Single;mouseDown(screen({160,50}));check(drawing,"bond gesture begins");key(VK_ESCAPE);
    check(tool==Select&&!drawing&&toNative(doc)==original,"Esc cancels unfinished drawing without changing the document");
    tool=Single;
    for(auto expected:{BondKind::Double,BondKind::Triple,BondKind::Single}){
        mouseDown(screen({30,0}));mouseUp(screen({30,0}));
        check(doc.bond(bond)->kind==expected,"repeated bond clicks cycle single, double, triple");
    }
    check(history.undo(doc)&&doc.bond(bond)->kind==BondKind::Triple,"bond cycle supports undo");
    history.clear();hoverAtom=a;hoverBond=0;
    hotkey('1');check(tool==Single,"1 selects single bond over an atom");
    hotkey('2');check(tool==Double,"2 selects double bond over an atom");
    hotkey('3');check(tool==Triple&&doc.atoms.size()==2,"3 selects triple bond without adding a ring");
    hoverAtom=0;hoverBond=bond;hotkey('2');
    check(tool==Double&&doc.bond(bond)->kind==BondKind::Double,"numeric shortcut updates both hovered bond and active tool");
    hoverAtom=hoverBond=0;selection={bond};command(partialTripleBondOptionCommand);
    check(doc.bond(bond)->kind==BondKind::PartialTriple,"partial triple option applies to the selected bond");
    auto strokes=makeScene(doc);int solid=0,dashed=0;
    for(const auto& item:strokes.items)if(item.owner==bond){if(item.dash)++dashed;else ++solid;}
    check(solid==2&&dashed==1,"partial triple has two solid strokes and one dashed stroke");
    check(fromNative(toNative(doc)).bond(bond)->kind==BondKind::PartialTriple,"partial triple survives native saving");
    check(toCdxml(doc).find("Order=\"2.5\"")!=std::string::npos,"partial triple exports its fractional order");
    for(int option=irreversibleArrowCommand;option<=lowerFavoredArrowCommand;++option){
        command(option);down=screen({0,100});startAtom=startBond=0;
        auto arrow=draftArrow(screen({120,100}));arrow.id=doc.nextId++;
        check(arrow.head==(option==irreversibleArrowCommand?1:option-equilibriumArrowCommand+4),"arrow option chooses the requested kind");
        auto pieces=arrowPrimitives(arrow);
        if(option>irreversibleArrowCommand){
            check(pieces.size()==4,"equilibrium is two separate half arrows");
            const auto top=pieces[0].points,lower=pieces[2].points;
            const double upperLength=(top[1]-top[0]).length(),lowerLength=(lower[1]-lower[0]).length();
            check(top[0].y<lower[0].y&&top[1].x>top[0].x&&lower[1].x<lower[0].x,"equilibrium points right above and left below");
            check(option==equilibriumArrowCommand?std::abs(upperLength-lowerLength)<.001:option==upperFavoredArrowCommand?upperLength>lowerLength:upperLength<lowerLength,"equilibrium favors the chosen direction");
            arrow.points.back().x+=120;auto resized=arrowPrimitives(arrow);
            check((resized[0].points[1]-resized[0].points[0]).length()>upperLength,"resizing preserves the equilibrium style");
        }
        doc.objects.push_back(arrow);
        check(fromCdxml(toCdxml(doc)).objects.back().head==arrow.head,"arrow kind survives CDXML roundtrip");
    }
    SetTimer(hwnd,991,10,acceptEquilibriumProperties);editObject(doc.objects.back().id);KillTimer(hwnd,991);
    check(equilibriumPropertiesPreserved&&doc.objects.back().head==6,"opening and accepting properties preserves equilibrium style");
    auto graph=newEnergyPlot(0,true);graph.id=doc.nextId++;graph.p={100,180};doc.plots.push_back(graph);
    Object image;image.id=doc.nextId++;image.kind=ObjectKind::Image;image.points={{0,160},{40,190}};doc.objects.push_back(image);
    history.clear();command(selectGraphLayerCommand);check(selection==std::vector<int>{graph.id},"layer row selects graph objects");
    command(graphVisibilityCommand);check(!doc.graphsVisible&&doc.isLocked(graph.id)&&selection.empty(),"hidden graph layer is not editable or selected");
    auto hidden=makeScene(doc);check(std::none_of(hidden.items.begin(),hidden.items.end(),[&](const Primitive& p){return p.owner==graph.id;}),"hidden graphs have no rendered strokes");
    check(!fromNative(toNative(doc)).graphsVisible,"layer visibility survives saving");
    check(history.undo(doc)&&doc.graphsVisible,"layer visibility supports undo");
    command(177);check(doc.imagesLocked,"layer lock remains available");command(181);
    check(!doc.imagesLocked&&!doc.graphsLocked,"unlock all preserves existing behavior");
    auto capture=[&](const wchar_t* suffix){
        HDC dc=GetDC(hwnd);paint(dc);ReleaseDC(hwnd,dc);
        const CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
        const auto file=L"ux-seven-"+std::to_wstring(GetCurrentProcessId())+suffix;
        check(paintBuffer->Save(file.c_str(),&png,nullptr)==Ok,"save isolated UX screenshot");
    };
    selection={a,b};tool=Single;showLayers=false;capture(L"-toolbar.png");
    auto present=[](int id){return std::any_of(hits.begin(),hits.end(),[&](const Hit& hit){return hit.id==id;});};
    check(present(201)&&!present(202)&&!present(203),"bond controls are consolidated");
    check(present(170)&&!present(171)&&!present(172)&&!present(173)&&!present(174),"template category shortcuts are removed");
    check(std::count_if(hits.begin(),hits.end(),[](const Hit& hit){return hit.id==155;})==1,"atom color appears only in the top toolbar");
    showLayers=true;capture(L"-layers.png");
    check(present(imageVisibilityCommand)&&present(graphVisibilityCommand)&&present(selectImageLayerCommand)&&present(selectGraphLayerCommand),"layer panel exposes visibility and row selection");
    showLayers=false;reactionArrowHead=1;partialTripleBond=false;
    cancel();doc={};selection.clear();history.clear();hoverAtom=hoverBond=0;tool=Select;dirty=false;
}
static bool pickerCancel=false,pickerDriven=false,stylePreviewSeen=false;
static int pickerMode=3;
static void CALLBACK driveGraphPicker(HWND owner,UINT,UINT_PTR timer,DWORD){
    HWND picker=nullptr;while((picker=FindWindowExW(nullptr,picker,L"YoungDrawGraphPicker",nullptr)))if(GetWindow(picker,GW_OWNER)==owner)break;
    if(!picker)return;KillTimer(owner,timer);pickerDriven=true;
    SendMessageW(picker,WM_COMMAND,100+pickerMode,0);SendMessageW(picker,WM_COMMAND,200,0);
    if(!doc.plots.empty())stylePreviewSeen=doc.plots[0].mode==pickerMode;
    SendMessageW(picker,WM_COMMAND,pickerCancel?IDCANCEL:IDOK,0);
}
static void CALLBACK driveRotation(HWND owner,UINT,UINT_PTR timer,DWORD){
    HWND dialog=nullptr;while((dialog=FindWindowExW(nullptr,dialog,L"YoungDrawForm",L"선택 구조 회전")))if(GetWindow(dialog,GW_OWNER)==owner)break;
    if(!dialog)return;KillTimer(owner,timer);SetDlgItemTextW(dialog,100,L"37.5");PostMessageW(dialog,WM_COMMAND,IDOK,0);
}
static void CALLBACK driveArrowColor(HWND owner,UINT,UINT_PTR timer,DWORD){
    HWND dialog=nullptr;
    while((dialog=FindWindowExW(nullptr,dialog,L"YoungDrawColorPicker",nullptr)))if(GetWindow(dialog,GW_OWNER)==owner)break;
    if(!dialog)return;
    KillTimer(owner,timer);
    SetDlgItemTextW(dialog,300,L"#123456");
    PostMessageW(dialog,WM_COMMAND,IDOK,0);
}
static void singleAtomRegression(HWND hwnd){
    BYTE neutral[256]{};SetKeyboardState(neutral);
    doc={};selection.clear();history.clear();dirty=false;zoom=2;origin={400,300};
    tool=Select;element=6;hoverAtom=hoverBond=0;
    auto paintHits=[&](){HDC dc=GetDC(hwnd);paint(dc);ReleaseDC(hwnd,dc);};
    auto click=[&](Vec p){mouseDown(p);mouseUp(p);};
    auto clickButton=[&](int id){
        paintHits();const auto h=std::find_if(hits.begin(),hits.end(),[&](const Hit& h){return h.id==id;});
        check(h!=hits.end(),"atom and element buttons remain reachable in the left sidebar");
        click({h->box.X+h->box.Width/2,h->box.Y+h->box.Height/2});
    };
    clickButton(atomToolCommand);
    check(tool==AtomTool&&!dirty,"atom sidebar icon activates without changing the document");
    check(isEditorCommand(atomToolCommand)&&GetMenuState(GetSubMenu(GetMenu(hwnd),2),atomToolCommand,MF_BYCOMMAND)!=UINT(-1),"atom tool has native Insert menu routing");
    const auto commands=availableEditorCommands(hwnd);
    check(std::any_of(commands.begin(),commands.end(),[](const auto& c){return c.id==atomToolCommand;}),"atom tool is searchable");
    click(screen({0,0}));
    check(doc.atoms.size()==1&&doc.bonds.empty()&&!drawing&&dirty,"one click creates exactly one atom without a bond gesture");
    const int carbon=doc.atoms[0].id;
    check(doc.atom(carbon)->element==6&&doc.atom(carbon)->p.length()<1e-9,"single carbon is placed at the clicked world position");
    auto snapshot=scene();
    check(std::any_of(snapshot.items.begin(),snapshot.items.end(),[&](const auto& p){return p.owner==carbon&&p.type==Primitive::Text&&p.text=="C";}),"isolated carbon has a visible C glyph");
    clickButton(308);
    check(element==8&&doc.atom(carbon)->element==6,"choosing the next element preserves the previously placed atom");
    click(screen({60,0}));const int oxygen=doc.atoms.back().id;
    check(doc.atoms.size()==2&&doc.bonds.empty()&&doc.atom(oxygen)->element==8&&doc.hydrogens(oxygen)==0,"oxygen placement creates one bare atom without automatic hydrogens");
    const auto placed=toNative(doc);
    click(screen({60,0}));check(toNative(doc)==placed,"repeated clicks on the same atom do not duplicate or toggle it");
    check(history.undo(doc)&&doc.atoms.size()==1&&doc.atom(carbon),"each atom placement is one undo step");
    check(history.redo(doc)&&toNative(doc)==placed,"redo restores element and position");
    check(toNative(fromNative(placed))==placed,"native save data retains isolated atoms");
    auto imported=fromCdxml(toCdxml(doc));
    check(imported.atoms.size()==2&&imported.bonds.empty()&&imported.atoms[0].element==6&&imported.atoms[1].element==8&&imported.hydrogens(imported.atoms[1].id)==0,"CDXML save data retains single atoms and hydrogen suppression");
    clickButton(307);click(screen({0,0}));
    check(doc.atoms.size()==2&&doc.atom(carbon)->element==7&&doc.bonds.empty(),"clicking an existing atom changes its element without adding a bond");
    check(history.undo(doc)&&toNative(doc)==placed,"atom replacement undoes in one step");
    command(201);
    // Use the existing drag gesture to attach a bond after atom placement.
    mouseDown(screen({0,0}));mouseUp(screen({0,50}));
    check(!doc.bonds.empty(),"existing bond drawing remains available after placing atoms");
    command(atomToolCommand);key(VK_ESCAPE);check(tool==Select,"Esc exits atom placement");
    for(double scale:{.5,1.,2.}){
        doc={};history.clear();selection.clear();zoom=scale;origin={400,300};element=6;command(atomToolCommand);
        click(screen({30,40}));check(doc.atoms.size()==1&&(doc.atoms[0].p-Vec{30,40}).length()<1e-8,"atom placement respects zoom and viewport origin");
    }
    paintHits();
}
static void editorToolRegression(HWND hwnd){
    auto pointMessage=[&](UINT message,Vec p){
        SendMessageW(hwnd,message,0,MAKELPARAM(int(p.x),int(p.y)));
    };
    doc={};selection.clear();history.clear();zoom=2;origin={400,300};
    int keep=doc.addAtom({0,0}),remove=doc.addAtom({40,0});
    doc.addBond(keep,remove);
    changed();
    const auto original=toNative(doc);
    for(int toolCommand:{200,201,208,209,210,211,212,213,rotateToolCommand}){
        tool=Select;
        command(toolCommand);
        if(tool!=Select&&tool!=Rotate)selection={keep};
        pointMessage(WM_MOUSEMOVE,screen({40,0}));
        SendMessageW(hwnd,WM_KEYDOWN,VK_DELETE,0);
        check(!doc.atom(remove)&&doc.atom(keep),"Delete removes the pointed atom in every idle drawing mode");
        check(history.undo(doc)&&toNative(doc)==original&&!history.undo(doc),"Delete is a single undo step");
        changed();
    }
    selection.clear();
    pointMessage(WM_MOUSEMOVE,screen({20,0}));
    SendMessageW(hwnd,WM_KEYDOWN,VK_DELETE,0);
    check(doc.bonds.empty()&&doc.atoms.size()==2&&history.undo(doc),"Delete also targets a bond");
    changed();
    pointMessage(WM_MOUSEMOVE,screen({40,0}));
    SendMessageW(hwnd,WM_MOUSELEAVE,0,0);
    SendMessageW(hwnd,WM_KEYDOWN,VK_DELETE,0);
    check(doc.atom(remove)&&!history.undo(doc),"no hover deletion after the pointer leaves");

    tool=Select;
    SendMessageW(hwnd,WM_COMMAND,rotateToolCommand,0);
    check(tool==Rotate,"rotation button activates the rotation tool");
    const Vec start=screen({40,0}),finish=screen({20,20});
    const Vec viewport=origin;
    pointMessage(WM_LBUTTONDOWN,start);
    pointMessage(WM_MOUSEMOVE,finish);
    check((doc.atom(remove)->p-Vec{20,20}).length()<1e-8,"rotation follows pointer angle during drag");
    SendMessageW(hwnd,WM_KEYDOWN,VK_ESCAPE,0);
    pointMessage(WM_LBUTTONUP,finish);
    check(toNative(doc)==original&&selection.empty()&&!dragging&&!history.undo(doc)&&tool==Select,"Escape rolls back rotation and activates selection");
    command(rotateToolCommand);
    pointMessage(WM_LBUTTONDOWN,start);
    pointMessage(WM_LBUTTONUP,finish);
    check((doc.atom(keep)->p-Vec{20,-20}).length()<1e-8&&zoom==2&&(origin-viewport).length()==0,"rotation moves the connected molecule about its center and keeps the viewport");
    check(history.undo(doc)&&toNative(doc)==original&&!history.undo(doc),"mouse-up commits one undoable rotation");
    SendMessageW(hwnd,WM_COMMAND,rotateToolCommand,0);
    check(tool==Select,"rotation button toggles off");

    doc={};selection.clear();history.clear();changed();
    SetTimer(hwnd,988,10,driveArrowColor);
    SendMessageW(hwnd,WM_COMMAND,arrowColorCommand,0);
    KillTimer(hwnd,988);
    check(arrowColor=="#123456"&&!history.undo(doc),"palette sets the color of new arrows without a document edit");
    command(212);
    const Vec from=screen({-50,40}),to=screen({30,65});
    pointMessage(WM_LBUTTONDOWN,from);
    pointMessage(WM_LBUTTONUP,to);
    check(doc.objects.size()==1&&doc.objects[0].head==2&&doc.objects[0].color=="#123456","new fishhook uses the palette color");
    doc.objects[0].color="#ff0000";
    Object arrow;arrow.id=doc.nextId++;arrow.head=1;arrow.color="#ff0000";arrow.points={{0,90},{40,90}};
    doc.objects.push_back(arrow);selection.push_back(arrow.id);
    history.clear();
    SetTimer(hwnd,988,10,driveArrowColor);
    SendMessageW(hwnd,WM_COMMAND,arrowColorCommand,0);
    KillTimer(hwnd,988);
    check(doc.objects[0].color=="#123456"&&doc.objects[1].color=="#123456","palette recolors both selected arrowhead types");
    const auto loaded=fromNative(toNative(doc));
    check(loaded.objects[0].head==2&&loaded.objects[0].color=="#123456"&&loaded.objects[1].color=="#123456","arrow colors and fishhook survive native serialization");
    check(history.undo(doc)&&doc.objects[0].color=="#ff0000"&&doc.objects[1].color=="#ff0000"&&!history.undo(doc),"batch arrow recolor is one undo step");
    arrowColor="#ff0000";
    selection.clear();tool=Select;
}
static void partialRotationRegression(HWND hwnd){
    auto point=[&](UINT message,Vec p){SendMessageW(hwnd,message,0,MAKELPARAM(int(p.x),int(p.y)));};
    BYTE keys[256]{};SetKeyboardState(keys);
    for(bool grouped:{false,true})for(int pick:{0,1,2}){
        doc={};selection.clear();history.clear();tool=Select;zoom=2;origin={400,300};
        int a=doc.addAtom({0,0}),b=doc.addAtom({40,0}),c=doc.addAtom({80,0}),d=doc.addAtom({120,30});
        int ab=doc.addBond(a,b);doc.addBond(b,c);doc.addBond(c,d,BondKind::Wedge);
        if(grouped)doc.groups.push_back({doc.nextId++,{a,b,c,d,ab}});
        const auto original=toNative(doc);const auto viewport=origin;
        selection=pick==1?std::vector<int>{ab}:std::vector<int>{a,b};
        const auto originalSelection=selection;
        changed();dirty=false;SendMessageW(hwnd,WM_COMMAND,rotateToolCommand,0);
        const Vec start=screen(pick==2?Vec{30,0}:Vec{40,0});
        const Vec finish=screen(pick==2?Vec{20,10}:Vec{20,20});
        point(WM_LBUTTONDOWN,start);point(WM_MOUSEMOVE,finish);
        check((doc.atom(a)->p-Vec{20,-20}).length()<1e-8&&(doc.atom(b)->p-Vec{20,20}).length()<1e-8,"direct rotation uses the selected fragment center");
        check((doc.atom(c)->p-Vec{80,0}).length()==0&&(doc.atom(d)->p-Vec{120,30}).length()==0,"direct rotation leaves connected unselected atoms fixed, including group members");
        check(!contains(selection,c)&&!contains(selection,d),"direct rotation does not expand the explicit selection to the molecule or group");
        SendMessageW(hwnd,WM_KEYDOWN,VK_ESCAPE,0);point(WM_LBUTTONUP,finish);
        check(toNative(doc)==original&&selection==originalSelection&&!history.undo(doc)&&!dirty&&tool==Select,"Escape restores the selected fragment and activates selection");
        command(rotateToolCommand);
        point(WM_LBUTTONDOWN,start);point(WM_LBUTTONUP,finish);
        auto expected=fromNative(original);expected.atom(a)->p={20,-20};expected.atom(b)->p={20,20};
        check(toNative(doc)==toNative(expected),"partial rotation changes only selected atom coordinates; bonds, groups and other chemical data remain intact");
        check((origin-viewport).length()==0&&zoom==2,"partial rotation preserves the viewport");
        check(history.undo(doc)&&toNative(doc)==original&&!history.undo(doc),"partial rotation commits exactly one undo step");
        check(history.redo(doc)&&toNative(doc)==toNative(expected),"partial rotation supports redo");
        doc=fromNative(original);history.clear();selection=originalSelection;changed();dirty=false;
        point(WM_LBUTTONDOWN,start);point(WM_LBUTTONUP,start);
        check(toNative(doc)==original&&!dirty&&!history.undo(doc),"partial rotation without movement is not an edit");
        selection=originalSelection;
        point(WM_LBUTTONDOWN,start);point(WM_MOUSEMOVE,finish);SendMessageW(hwnd,WM_CAPTURECHANGED,0,0);point(WM_LBUTTONUP,finish);
        check(toNative(doc)==original&&selection==originalSelection&&!history.undo(doc),"capture loss cancels partial rotation");
    }
    selection.clear();history.clear();tool=Select;hoverAtom=hoverBond=0;
}
static void editingRegression(HWND hwnd){
    BYTE keys[256]{};SetKeyboardState(keys);showLayers=false;targetContainer=0;origin={400,300};zoom=2;
    Bitmap image(1440,940);Graphics graphics(&image);auto repaint=[&](){HDC dc=graphics.GetHDC();paint(dc);graphics.ReleaseHDC(dc);};
    doc={};int corner=doc.addAtom({0,0});
    for(double scale:{.5,1.,2.,4.}){zoom=scale;check(atomHit(world(screen({0,0})+Vec{13,13}))==corner,"square atom target includes corners outside the old circular area");check(!atomHit(world(screen({0,0})+Vec{15,0})),"square atom hit stops at its visible boundary independent of zoom");}
    zoom=1;int nearby=doc.addAtom({20,0});check(atomHit({11,0})==nearby&&atomHit({9,0})==corner,"overlapping square targets choose the nearest atom");
    zoom=2;selection.clear();tool=Select;mouseDown(screen({0,0})+Vec{13,13});check(contains(selection,corner),"actual mouse selection accepts the expanded square corner");cancel();
    for(int pass=0;pass<50;++pass){
        doc={};int a=doc.addAtom({0,0}),b=doc.addAtom({30,0});doc.addBond(a,b);tool=Erase;selection.clear();history.clear();
        const auto original=toNative(doc);mouseDown(screen({0,0}));
        check(toNative(doc)==original,"eraser waits for release so dragging can define a region");mouseUp(screen({0,0}));
        check(!doc.atom(a)&&!hoverAtom&&!hoverBond,"eraser clears deleted hover references before repaint");repaint();hotkey('1');
        check(history.undo(doc)&&toNative(doc)==original,"erase remains one undoable edit");changed();hoverAtom=a;doc.erase({a});repaint();changed();check(!hoverAtom,"renderer tolerates stale hover from direct document replacement too");
    }
    for(double scale:{.5,1.,2.,4.})for(bool reverse:{false,true}){
        zoom=scale;doc={};history.clear();dirty=false;selection.clear();tool=Erase;
        int a=doc.addAtom({0,0}),b=doc.addAtom({30,0}),outside=doc.addAtom({100,0});doc.addBond(a,b);
        doc.groups.push_back({doc.nextId++,{a,outside}});
        Object line;line.id=doc.nextId++;line.kind=ObjectKind::Line;line.points={{0,25},{30,25}};doc.objects.push_back(line);
        Object image;image.id=doc.nextId++;image.kind=ObjectKind::Image;image.points={{0,35},{20,50}};doc.objects.push_back(image);doc.imagesLocked=true;
        const auto original=toNative(doc);changed();dirty=false;
        Vec first=screen({-20,-20}),last=screen({50,70});if(reverse)std::swap(first,last);
        mouseDown(first);check(boxing&&toNative(doc)==original,"region erase starts without changing the document");
        mouse=last;repaint();check(toNative(doc)==original,"region preview does not delete contents");
        mouseUp(last);
        check(!doc.atom(a)&&!doc.atom(b)&&doc.atom(outside)&&doc.bonds.empty(),"region erases enclosed atoms and bonds without expanding a group beyond the rectangle");
        check(doc.objects.size()==1&&doc.objects[0].id==image.id,"region erases enclosed objects and preserves locked images");
        check(dirty&&!boxing&&selection.empty(),"region erase commits and clears interaction state");
        check(history.undo(doc)&&toNative(doc)==original&&!history.undo(doc),"entire region erasure has exactly one undo checkpoint");
        check(history.redo(doc)&&!doc.atom(a)&&doc.atom(outside),"region erasure supports redo");
        history.undo(doc);history.clear();dirty=false;changed();dirty=false;
        mouseDown(first);mouse=last;key(VK_ESCAPE);mouseUp(last);
        check(toNative(doc)==original&&!dirty&&!history.undo(doc),"Escape cancels region erasure without dirtying or undo history");
        mouseDown(first);SendMessageW(hwnd,WM_CAPTURECHANGED,0,0);mouseUp(last);
        check(toNative(doc)==original&&!boxing&&!history.undo(doc),"capture loss cancels region erasure");
        mouseDown(screen({150,80}));mouseUp(screen({200,110}));
        check(toNative(doc)==original&&!dirty&&!history.undo(doc),"empty region leaves the document and history unchanged");
    }
    zoom=2;doc={};history.clear();selection.clear();tool=Erase;
    int eraseStart=doc.addAtom({0,0}),eraseEnd=doc.addAtom({30,30});changed();
    mouseDown(screen({0,0}));mouseUp(screen({50,50}));
    check(!doc.atom(eraseStart)&&!doc.atom(eraseEnd),"region erasure can start directly on an atom");
    doc={};history.clear();Object partial;partial.id=doc.nextId++;partial.kind=ObjectKind::Line;partial.points={{0,0},{100,0}};doc.objects.push_back(partial);changed();dirty=false;
    mouseDown(screen({20,-20}));mouseUp(screen({70,20}));
    check(doc.objects.size()==1&&!dirty&&!history.undo(doc),"partially enclosed objects stay outside the deletion batch");
    mouseDown(screen({50,0}));mouseUp(screen({50,0})+Vec{2,1});
    check(doc.objects.empty()&&history.undo(doc)&&doc.objects.size()==1&&!history.undo(doc),"click erasure tolerates small pointer jitter and remains one undoable edit");
    doc={};int root=doc.addAtom({0,0}),end=doc.addAtom({30,0});doc.addBond(root,end);selection={end};hoverAtom=end;tool=Select;
    auto viewport=origin;double scale=zoom;command(163);check((origin-viewport).length()==0&&zoom==scale,"toolbar rotation preserves viewport");
    selection={end};SetTimer(hwnd,989,10,driveRotation);command(164);KillTimer(hwnd,989);check((origin-viewport).length()==0&&zoom==scale,"angle preview and apply preserve viewport");
    keys[VK_MENU]=0x80;SetKeyboardState(keys);key(VK_UP);keys[VK_MENU]=0;SetKeyboardState(keys);check((origin-viewport).length()==0&&zoom==scale,"keyboard rotation preserves viewport");
    doc={};root=doc.addAtom({0,0});end=doc.addAtom({30,0},8);doc.addBond(root,end);hoverAtom=end;selection={end};
    check(doc.hydrogens(end)==1,"terminal oxygen defaults to OH");history.clear();resetElementCycle();hotkey('o');
    check(doc.atom(end)->element==8&&doc.hydrogens(end)==1,"first O selects oxygen with automatic hydrogens");
    hotkey('O');check(doc.atom(end)->element==8&&doc.hydrogens(end)==0,"repeated O keeps oxygen and hides its implicit H");
    check(history.undo(doc)&&doc.atom(end)->element==8&&doc.hydrogens(end)==1,"oxygen shortcut supports undo");
    command(308);check(doc.hydrogens(end)==0&&doc.atom(end)->explicitH==0,"oxygen palette toggles OH to bare O");
    auto bare=toNative(doc);check(fromNative(bare).hydrogens(end)==0&&fromCdxml(toCdxml(doc)).hydrogens(end)==0,"bare oxygen survives saving");
    check(history.undo(doc)&&doc.hydrogens(end)==1,"bare oxygen toggle supports undo");command(308);check(doc.hydrogens(end)==0,"oxygen palette toggles OH to O too");command(308);check(doc.hydrogens(end)==1,"repeating oxygen restores automatic H");
    for(char letter:{'x','X'}){
        doc={};root=doc.addAtom({0,0});end=doc.addAtom({30,0});doc.addBond(root,end);
        doc.atom(end)->label="R";doc.atom(end)->labelRuns={{"R","#123456","Arial",14,1}};
        selection={root};tool=Benzene;hoverAtom=hoverBond=0;history.clear();changed();const auto before=toNative(doc);
        const auto at=screen(doc.atom(end)->p);SendMessageW(hwnd,WM_MOUSEMOVE,0,MAKELPARAM(int(at.x),int(at.y)));
        check(hoverAtom==end,"pointer identifies the atom before the X shortcut");SendMessageW(hwnd,WM_CHAR,letter,0);
        check(doc.atom(end)->element==54&&doc.atom(end)->label.empty()&&doc.atom(end)->labelRuns.empty()&&
              doc.atoms.size()==2&&doc.bonds.size()==1&&tool==Benzene&&selection==std::vector<int>{end},
              "X selects xenon on the hovered atom while preserving bonds and drawing tool");
        check(fromNative(toNative(doc)).atom(end)->element==54&&fromCdxml(toCdxml(doc)).atom(end)->element==54,"xenon survives both native and ChemDraw saving");
        check(history.undo(doc)&&toNative(doc)==before&&!history.undo(doc),"element replacement is exactly one undo step");
        hoverAtom=hoverBond=0;const auto unchanged=toNative(doc);SendMessageW(hwnd,WM_CHAR,'x',0);
        check(tool==Single&&toNative(doc)==unchanged&&!history.undo(doc),"x away from an atom still selects single bonds without editing the selection");
    }
    doc={};hoverAtom=hoverBond=0;tool=Select;hotkey('a');check(tool==Benzene,"a in blank space selects benzene tool");
    root=doc.addAtom({0,0});mouseDown(screen({0,0})+Vec{14,0});check(doc.atoms.size()==7&&doc.bonds.size()==7,"benzene tool attaches a substituent within expanded atom hit area");
    check(doc.component(root).size()==7,"expanded hit creates one connected phenyl substituent");
    for(double scale:{.5,1.,2.}){zoom=scale;doc={};root=doc.addAtom({0,0});end=doc.addAtom({30,0});doc.addBond(root,end);tool=Benzene;mouseDown(screen({15,0}));check(doc.atoms.size()==6&&doc.bonds.size()==6,"bond center keeps fused benzene accessible when enlarged atom targets overlap");}zoom=2;
    doc={};hoverAtom=hoverBond=0;tool=Benzene;mouseDown(screen({100,100}));check(doc.atoms.size()==6&&doc.bonds.size()==6,"blank canvas still draws standalone benzene");
    selection.clear();hoverAtom=hoverBond=0;tool=Select;
}
static bool ringMenuComplete=false,orbitalFormCaptured=false;
static void CALLBACK inspectRingMenu(HWND owner,UINT,UINT_PTR timer,DWORD){
    if(!trackedToolMenu)return;
    KillTimer(owner,timer);
    wchar_t label[128]{};GetMenuStringW(trackedToolMenu,6,label,128,MF_BYPOSITION);
    ringMenuComplete=GetMenuItemCount(trackedToolMenu)==7&&std::wstring(label).find(L"의자형")!=std::wstring::npos;
    EndMenu();
}
static void CALLBACK inspectOrbitalForm(HWND owner,UINT,UINT_PTR timer,DWORD){
    HWND form=nullptr;
    while((form=FindWindowExW(nullptr,form,L"YoungDrawForm",L"오비탈 설정")))if(GetWindow(form,GW_OWNER)==owner)break;
    if(!form)return;
    KillTimer(owner,timer);UpdateWindow(form);
    RECT box{};GetClientRect(form,&box);Bitmap image(box.right,box.bottom,PixelFormat32bppARGB);Graphics graphics(&image);
    HDC dc=graphics.GetHDC();orbitalFormCaptured=PrintWindow(form,dc,PW_CLIENTONLY)!=0;graphics.ReleaseHDC(dc);
    storage::writeAtomic(L"ux-orbital-settings.png",encodePng(image));
    SendDlgItemMessageW(form,100,CB_SETCURSEL,2,0);SendDlgItemMessageW(form,101,CB_SETCURSEL,2,0);
    PostMessageW(form,WM_COMMAND,IDOK,0);
}
static void typingToolsRegression(){
    doc={};selection.clear();history.clear();hoverAtom=hoverBond=0;tool=Select;resetElementCycle();
    const auto empty=toNative(doc);command(204);check(tool==Wedge,"combined stereo button selects wedge");hotkey('j');check(tool==Hash&&stereoBondIcon()==205,"J toggles to hash and updates icon");hotkey('j');check(tool==Wedge&&stereoBondIcon()==204,"J toggles back to wedge");check(toNative(doc)==empty&&!history.undo(doc),"tool switching does not edit the document");
    const int a=doc.addAtom({0,0}),b=doc.addAtom({30,0});const int bond=doc.addBond(a,b);history.clear();const auto before=toNative(doc);
    auto carbonVisible=[&](const Document& drawing){
        const auto picture=makeScene(drawing);
        return std::any_of(picture.items.begin(),picture.items.end(),[&](const Primitive& item){return item.type==Primitive::Text&&item.owner==a&&item.text=="C";});
    };
    hoverAtom=a;SendMessageW(win,WM_CHAR,'c',1);
    check(doc.atom(a)->element==6&&carbonVisible(doc),"first C displays carbon on an unlabeled skeletal atom");
    for(const auto& saved:{fromNative(toNative(doc)),fromCdxml(toCdxml(doc))})check(carbonVisible(saved),"typed carbon remains visible after save and reopen");
    check(history.undo(doc)&&toNative(doc)==before&&!history.undo(doc),"first C is one undoable label change");
    check(history.redo(doc)&&carbonVisible(doc),"redo restores the typed carbon label");
    SendMessageW(win,WM_CHAR,'C',1);
    check(doc.atom(a)->element==17&&doc.atom(a)->label.empty(),"second C advances from visible carbon to chlorine");
    check(history.undo(doc)&&carbonVisible(doc),"undo chlorine restores the visible carbon");
    resetElementCycle();hotkey('c');check(carbonVisible(doc),"a fresh C sequence starts with visible carbon");
    hotkey('c');check(doc.atom(a)->element==17,"visible carbon keeps repeat cycling available");
    hotkey('n');resetElementCycle();
    hoverAtom=a;hotkey('b');check(doc.atom(a)->element==5,"first B chooses boron");hotkey('b');check(doc.atom(a)->element==35,"second B chooses bromine");
    check(history.undo(doc)&&doc.atom(a)->element==5,"element cycling undoes one key at a time");hotkey('C');check(doc.atom(a)->element==6&&carbonVisible(doc),"changing the letter starts with visible carbon");hotkey('c');check(doc.atom(a)->element==17,"case insensitive repeat selects chlorine");
    hoverAtom=b;hotkey('b');check(doc.atom(b)->element==5,"another atom starts a new sequence");
    resetElementCycle();hoverAtom=a;hotkey('o');hotkey('o');check(doc.atom(a)->element==8&&doc.hydrogens(a)==0,"O repeats to bare oxygen");hotkey('o');check(doc.atom(a)->element==8&&doc.hydrogens(a)==1,"O restores automatic hydrogen");hotkey('o');check(doc.atom(a)->element==8,"repeated O keeps oxygen");
    check(doc.atoms.size()==2&&doc.bonds.size()==1&&doc.bond(bond)->a==a&&doc.bond(bond)->b==b,"typing elements preserves bonds and positions");
    for(const auto& saved:{fromNative(toNative(doc)),fromCdxml(toCdxml(doc))})check(saved.atom(a)->element==8&&saved.atom(b)->element==5,"typed elements survive native and CDXML round trips");
    doc=fromNative(before);history.clear();selection.clear();hoverAtom=hoverBond=0;tool=Select;resetElementCycle();
}
static void uxControlsRegression(HWND hwnd){
    typingToolsRegression();
    doc={};selection.clear();history.clear();tool=Select;changed();
    HDC dc=GetDC(hwnd);paint(dc);ReleaseDC(hwnd,dc);
    storage::writeAtomic(L"ux-editor-controls.png",encodePng(*paintBuffer));
    auto hasHit=[](int id){return std::any_of(hits.begin(),hits.end(),[=](const Hit& h){return h.id==id;});};
    check(hasHit(204)&&!hasHit(205),"stereo drawing has one combined toolbar button");
    check(!hasHit(164)&&hasHit(rotateToolCommand)&&hasHit(162)&&hasHit(163),"toolbar keeps direct and 90-degree rotation without angle button");
    const int nativeHeight=wh;wh=600;scrollTools({30,300},10000);
    dc=GetDC(hwnd);paint(dc);ReleaseDC(hwnd,dc);
    check(hasHit(323)&&hasHit(328),"V and Ni fill the two remaining element slots");
    wh=nativeHeight;scrollTools({30,300},-10000);dc=GetDC(hwnd);paint(dc);ReleaseDC(hwnd,dc);
    command(323);check(element==23,"V button selects vanadium");
    command(328);check(element==28,"Ni button selects nickel");
    check(beginToolHold(207,{40,280}),"ring button supports long press");
    finishToolHold({40,280});check(tool==Ring6,"short ring press preserves six-ring drawing");
    check(beginToolHold(207,{40,280}),"start another ring gesture");
    cancelToolHold();ReleaseCapture();check(!finishToolHold({40,280}),"cancelled ring hold cannot insert a template");
    ShowWindow(hwnd,SW_SHOWNOACTIVATE);UpdateWindow(hwnd);
    trackedToolMenu=nullptr;SetWindowSubclass(hwnd,observeToolMenu,992,0);SetTimer(hwnd,994,80,inspectRingMenu);
    check(beginToolHold(207,{40,280}),"start ring long press menu");showHeldToolOptions();
    KillTimer(hwnd,994);RemoveWindowSubclass(hwnd,observeToolMenu,992);
    check(ringMenuComplete,"long press opens all seven ring and chair templates");
    const auto before=toNative(doc);SetTimer(hwnd,995,80,inspectOrbitalForm);command(219);KillTimer(hwnd,995);
    check(orbitalFormCaptured&&orbitalKind==OrbitalKind::D&&orbitalPhase==2&&toNative(doc)==before,"pictorial settings apply without inserting or altering the drawing");
    ShowWindow(hwnd,SW_HIDE);
    for(bool phase:{false,true}){
        const auto field=ui::orbitalChoice(phase,0);
        Bitmap image(430,int(field.choices.size())*52,PixelFormat32bppARGB);Graphics graphics(&image);graphics.Clear(Color::White);
        HDC target=graphics.GetHDC();
        for(size_t i=0;i<field.choices.size();++i){
            DRAWITEMSTRUCT item{};item.CtlType=ODT_COMBOBOX;item.itemID=UINT(i);item.hDC=target;
            item.rcItem={0,LONG(i*52),430,LONG(i*52+46)};
            check(ui::drawOrbitalChoice(item,field),"every orbital option paints its actual geometry");
        }
        graphics.ReleaseHDC(target);
        storage::writeAtomic(phase?L"ux-orbital-phases.png":L"ux-orbital-shapes.png",encodePng(image));
    }
    Document sample;sample.style.lineWidth=2;
    for(int row=0;row<3;++row)for(int style=0;style<3;++style){
        Object line;line.id=sample.nextId++;line.points={{double(style*160),double(row*34)},{double(style*160+130),double(row*34)}};
        line.width=row==0?1:row==1?2:4;line.dash=style;sample.objects.push_back(line);
    }
    writePreview(L"ux-stroke-widths.png",sample);
    auto svg=toSvg(makeScene(sample));
    check(svg.find("stroke-dasharray=\"2 8\"")!=std::string::npos,"thick dots retain gaps in exported SVG");
    // Compare visible thickness against a solid stroke rather than model values.
    Bitmap bitmap(170,56,PixelFormat32bppARGB);Graphics g(&bitmap);g.Clear(Color::White);g.SetSmoothingMode(SmoothingModeAntiAlias);
    Scene scene;Primitive line;line.points={{10,14},{150,14}};line.width=4;line.dash=2;scene.items.push_back(line);
    line.points={{10,40},{150,40}};line.dash=0;scene.items.push_back(line);render(g,scene);
    int dottedRows=0,solidRows=0;bool gap=false;
    for(int y=5;y<23;++y){bool dark=false;for(int x=15;x<145;++x){Color pixel;bitmap.GetPixel(x,y,&pixel);dark|=pixel.GetR()<100;}dottedRows+=dark;}
    for(int y=31;y<49;++y){Color pixel;bitmap.GetPixel(70,y,&pixel);solidRows+=pixel.GetR()<100;}
    for(int x=15;x<145;++x){Color pixel;bitmap.GetPixel(x,14,&pixel);gap|=pixel.GetR()>240;}
    check(gap&&std::abs(dottedRows-solidRows)<=1,"dotted line has visible gaps and the same thickness as a solid line");
}
static void ringPlacementRegression(){
    std::set<std::string> icons;
    for(auto kind:{RingTemplate::Triangle,RingTemplate::Square,RingTemplate::Pentagon,RingTemplate::Hexagon,
                   RingTemplate::Heptagon,RingTemplate::Benzene,RingTemplate::Chair}){
        doc={};selection.clear();history.clear();dirty=false;origin={400,300};zoom=2;
        const auto original=toNative(doc);
        selectRingTemplate(kind);
        check(tool==Ring6&&toNative(doc)==original&&!dirty&&!history.undo(doc),"choosing a ring only arms placement without editing or undo history");
        Bitmap pictogram(48,48,PixelFormat32bppARGB);Graphics graphics(&pictogram);graphics.Clear(Color(255,255,255,255));
        icon(graphics,207,{0,0,48,48},Color(255,0,0,0));icons.insert(encodePng(pictogram));
        const Vec at{40,30};mouseDown(screen(at));mouseUp(screen(at));
        const size_t count=kind==RingTemplate::Chair||kind==RingTemplate::Benzene?6:size_t(int(kind));
        check(doc.atoms.size()==count&&doc.bonds.size()==count&&tool==Ring6,"canvas click places the chosen ring and retains the tool");
        const auto bounds=makeScene(doc).bounds;Vec geometricCenter;
        for(const auto& atom:doc.atoms)geometricCenter=geometricCenter+atom.p;
        geometricCenter=geometricCenter*(1./doc.atoms.size());
        const Vec placedCenter=kind==RingTemplate::Chair?Vec{bounds.x+bounds.w/2,bounds.y+bounds.h/2}:geometricCenter;
        check((placedCenter-at).length()<.01,"ring is centered on the clicked document position");
        if(kind==RingTemplate::Chair)check(std::all_of(doc.atoms.begin(),doc.atoms.end(),[](const Atom& a){return a.protect;}),"chair placement retains its protected conformation");
        if(kind==RingTemplate::Benzene)check(std::count_if(doc.bonds.begin(),doc.bonds.end(),[](const Bond& b){return b.kind==BondKind::Double;})==3,"benzene choice retains aromatic double bonds");
        const auto first=toNative(doc);
        mouseDown(screen({120,60}));mouseUp(screen({120,60}));
        check(doc.atoms.size()==count*2,"the selected ring supports repeated click placement");
        check(history.undo(doc)&&toNative(doc)==first&&history.undo(doc)&&toNative(doc)==original,"each ring click is one independent undo step");
        key(VK_ESCAPE);check(tool==Select&&selectedRingTemplate==kind,"Escape exits placement while remembering the selected icon");
        command(207);check(tool==Ring6&&selectedRingTemplate==kind,"short click reuses the chosen ring");
    }
    check(icons.size()==7,"each of the seven choices has a distinct toolbar pictogram");
    doc={};history.clear();selection.clear();int a=doc.addAtom({0,0}),b=doc.addAtom({30,0});doc.addBond(a,b);
    selectRingTemplate(RingTemplate::Triangle);mouseDown(screen({15,0}));mouseUp(screen({15,0}));
    check(doc.atoms.size()==3&&doc.bonds.size()==3,"triangle selection keeps existing fused bond placement");
    selectedRingTemplate=RingTemplate::Hexagon;tool=Select;doc={};selection.clear();history.clear();changed();
}
static void terminalDrawingRegression(){
    Document examples;
    const int previousElement=element;
    for(int mode:{0,1,2}){
        doc={};selection.clear();history.clear();zoom=3;origin={550,350};
        int center=doc.addAtom({0,0},mode==1?5:6);
        auto drag=[&](Tool t,int z,Vec to){
            hoverAtom=center;hoverBond=0;tool=t;element=z;
            mouseDown(screen({0,0}));mouse=screen(to);mouseUp(mouse);
        };
        if(mode==0){
            drag(Double,8,{30,-16});drag(Double,8,{-30,16});
            check(doc.atoms.size()==3&&std::abs(doc.atoms[1].p.y)<.001&&std::abs(doc.atoms[2].p.y)<.001,"direct CO2 is horizontal");
        }else if(mode==1){
            drag(Single,9,{30,0});drag(Single,9,{-20,30});drag(Single,9,{-20,-30});
            auto image=makeScene(doc,measure);
            std::vector<double> spans;
            for(auto& item:image.items)if(item.type==Primitive::Line&&doc.bond(item.owner))
                spans.push_back((item.points[0]-item.points[1]).length());
            check(spans.size()==3&&std::abs(spans[1]-spans[0])<.001&&std::abs(spans[2]-spans[0])<.001,"direct BF3 has equal visible strokes");
        }else{
            drag(Single,6,{-30,0});drag(Double,8,{20,-30});
            auto image=makeScene(doc,measure);
            check(std::count_if(image.items.begin(),image.items.end(),[](auto& item){return item.text=="H";})==1,"direct aldehyde displays H");
        }
        examples.append(doc,{mode*110.,0});
        check(history.undo(doc),"undo terminal drawing");
    }
    writePreview(L"DirectDrawing.png",examples);
    element=previousElement;
}
static void chemicalInputRegression(HWND hwnd){
    BYTE savedKeys[256]{},keys[256]{};GetKeyboardState(savedKeys);SetKeyboardState(keys);
    cancel();doc={};selection.clear();history.clear();hits.clear();zoom=2;origin={500,380};element=6;
    int root=doc.addAtom({0,0});hoverAtom=root;hoverBond=0;tool=Single;dirty=false;
    const auto carbon=toNative(doc);
    for(char letter:{'t','T'}){
        SendMessageW(hwnd,WM_CHAR,letter,0);
        check(tool==Text&&toNative(doc)==carbon&&!history.undo(doc),"t and T select text without turning the pointed carbon into titanium");
    }
    mouseDown(screen({100,80}));check(inlineEdit!=nullptr,"t then click opens actual text entry");finishInline(false);
    doc={};root=doc.addAtom({0,0});const int left=doc.addAtom({-30,0});doc.addBond(left,root);
    hoverAtom=root;hoverBond=0;tool=Select;history.clear();resetElementCycle();
    SendMessageW(hwnd,WM_CHAR,'o',0);check(doc.atom(root)->element==8&&doc.hydrogens(root)==1,"first O creates terminal OH");
    const auto hydroxyl=toNative(doc);SendMessageW(hwnd,WM_CHAR,'O',0);
    check(doc.atom(root)->element==8&&doc.hydrogens(root)==0,"second O retains oxygen and suppresses H");
    check(fromNative(toNative(doc)).hydrogens(root)==0&&fromCdxml(toCdxml(doc)).hydrogens(root)==0,"shortcut O persists in native and CDXML files");
    check(history.undo(doc)&&toNative(doc)==hydroxyl,"second O undoes to OH");
    history.clear();SendMessageW(hwnd,WM_CHAR,'O',0);SendMessageW(hwnd,WM_CHAR,'o',0);
    check(doc.atom(root)->element==8&&doc.hydrogens(root)==1,"continued O typing toggles oxygen notation");

    for(bool replace:{false,true}){
        doc={};root=doc.addAtom({0,0});const int parent=doc.addAtom({-30,0});doc.addBond(parent,root);
        hoverAtom=root;hoverBond=0;history.clear();const auto original=toNative(doc);
        SendMessageW(hwnd,WM_CHAR,replace?'A':'a',0);
        check(doc.atoms.size()==(replace?7:8)&&doc.bonds.size()==(replace?7:8),"a adds a phenyl connector and Shift+A reuses the existing carbon");
        check(doc.atom(root)->p.length()<1e-8&&doc.component(root).size()==doc.atoms.size(),"both benzene shortcuts preserve the anchor and connectivity");
        check(history.undo(doc)&&toNative(doc)==original&&!history.undo(doc),"either benzene attachment is one reversible edit");
        if(replace){tool=Benzene;keys[VK_SHIFT]=0x80;SetKeyboardState(keys);mouseDown(screen({0,0}));keys[VK_SHIFT]=0;SetKeyboardState(keys);
            check(doc.atoms.size()==7&&doc.bonds.size()==7,"benzene Shift+click reuses the carbon like Shift+A");
            check(history.undo(doc)&&toNative(doc)==original,"benzene Shift+click supports undo");}
    }
    doc={};root=doc.addAtom({0,0},8);hoverAtom=root;history.clear();const auto oxygen=toNative(doc);hotkey('A');
    check(toNative(doc)==oxygen&&!history.undo(doc),"carbon replacement preserves non-carbon atoms");

    terminalDrawingRegression();
    for(auto mode:{Single,Double,Triple}){
        doc={};selection.clear();history.clear();origin={500,320};zoom=2;element=6;
        tool=mode;hoverAtom=hoverBond=0;root=doc.addAtom({0,0});
        const int next=doc.addAtom({30,0});doc.addBond(root,next);
        auto moveGuide=[&](int x,int y){SendMessageW(hwnd,WM_MOUSEMOVE,0,MAKELPARAM(500+x,320+y));};
        moveGuide(0,32);check(!hoverAtom,"no enlarged initial target");
        moveGuide(0,0);moveGuide(0,32);check(hoverAtom==root,"retain acquired guide");
        const int reach=int(std::ceil((screen(clickBondEndpoint(root,mouse))-origin).length()));
        moveGuide(0,reach);check(hoverAtom==root,"retain guide at tip");
        moveGuide(0,reach+6);check(!hoverAtom,"release outside guide");
        moveGuide(0,0);moveGuide(30,0);check(!hoverAtom&&hoverBond,"existing bond has priority");
        moveGuide(0,0);moveGuide(60,0);check(hoverAtom==next,"direct atom takes priority");
        moveGuide(0,0);moveGuide(-25,20);
        const Vec point=mouse,tip=clickBondEndpoint(root,point);
        mouseDown(point);check(drawing&&startAtom==root,"extended click starts on guide");
        mouseUp(point);check(doc.atoms.size()==3&&(doc.atoms.back().p-tip).length()<.001,"extended click commits preview");
    }
    for(char key:{'1','2','3'}){
        doc={};selection.clear();history.clear();origin={500,320};zoom=2;element=6;
        root=doc.addAtom({0,0});
        doc.addBond(root,doc.addAtom({30,0}));
        hoverAtom=root;hoverBond=0;mouse=screen({0,0});
        SendMessageW(hwnd,WM_CHAR,key,0);
        for(int i=0;i<36;++i){
            const double a=i*std::acos(-1.)/18;
            const Vec cursor{std::cos(a+.04),std::sin(a+.04)};
            const auto tip=clickBondEndpoint(root,mouse+cursor*9);
            check((tip-Vec{std::cos(a),std::sin(a)}*tip.length()).length()<.001,"ten-degree hover snap");
        }
        auto before=toNative(doc);
        auto wheel=[&](int delta,int flags=0){
            POINT pt{LONG(mouse.x),LONG(mouse.y)};ClientToScreen(hwnd,&pt);
            SendMessageW(hwnd,WM_MOUSEWHEEL,MAKEWPARAM(flags,delta),MAKELPARAM(pt.x,pt.y));
        };
        if(key!='1'){mouseDown(mouse);mouse=screen({-22,10});}
        wheel(60);check(bondAngleLabel().empty(),"partial wheel accumulates");
        wheel(60);
        check(!bondAngleLabel().empty()&&zoom==2&&toNative(doc)==before,"wheel previews without zoom or edits");
        auto preview=[&](){return drawing?endpoint(mouse):clickBondEndpoint(root,mouse);};
        auto first=preview();
        wheel(120);check((preview()-first).length()>1,"wheel advances");
        wheel(-120);check((preview()-first).length()<.001,"reverse wheel restores angle");
        for(int i=0;i<40&&bondAngleLabel()!=L"109.5°";++i)wheel(120);
        check(bondAngleLabel()==L"109.5°","tetrahedral preset");
        auto chosen=preview();
        if(!drawing)mouseDown(mouse);
        mouseUp(mouse);
        check(doc.bonds.size()==2&&doc.bonds.back().kind==(key=='1'?BondKind::Single:key=='2'?BondKind::Double:BondKind::Triple)&&
              (doc.atoms.back().p-chosen).length()<.001,"wheel selection commits exact bond");
        check(history.undo(doc)&&toNative(doc)==before&&bondAngleLabel().empty(),"wheel undo and reset");
        mouse=screen({0,0});wheel(120,MK_CONTROL);check(zoom>2,"Ctrl wheel zooms on atom");
    }
    origin={500,320};
    for(double scale:{.5,1.,2.,4.})for(double side:{-1.,1.}){
        zoom=scale;doc={};root=doc.addAtom({0,0});const int neighbor=doc.addAtom({-30,0});doc.addBond(neighbor,root);
        tool=Single;history.clear();selection.clear();hoverAtom=root;hoverBond=0;changed();
        const auto before=toNative(doc);const auto point=screen({0,0})+Vec{6,side*7};
        const auto preview=clickBondEndpoint(root,point);
        check(preview.x>0&&preview.y*side>0,"cursor chooses upper-right or lower-right at every zoom");
        mouseDown(point);check(drawing,"directional click starts a bond gesture");
        check((endpoint(point)-preview).length()<1e-8,"gesture preview matches the pre-click direction");mouseUp(point);
        check(doc.atoms.size()==3&&(doc.atoms.back().p-preview).length()<1e-8,"directional click commits exactly the shown endpoint");
        check(history.undo(doc)&&toNative(doc)==before&&!history.undo(doc),"directional click is one undoable bond");
        mouseDown(screen({0,0}));mouse=screen({20,side*25});const auto dragged=endpoint(mouse);mouseUp(mouse);
        check((doc.atoms.back().p-dragged).length()<1e-8&&doc.atoms.back().p.y*side>0,"drag preview and committed bond share the chosen direction");
    }
    zoom=2;doc={};tool=Benzene;hoverAtom=hoverBond=0;history.clear();selection.clear();changed();
    const Vec at{80,30};mouseDown(screen(at));Document old;old.ring(at,6,true);
    for(size_t i=0;i<6;++i){const auto v=old.atoms[i].p-at;check((doc.atoms[i].p-at-Vec{-v.y,v.x}).length()<1e-8,"new benzene defaults to the ninety-degree orientation");}
    const auto rotated=toNative(doc);check((fromNative(rotated).atoms[0].p-doc.atoms[0].p).length()<.001,"ring orientation survives save and reopen");
    check(history.undo(doc)&&doc.atoms.empty(),"new default ring placement undoes in one step");
    keys[VK_SHIFT]=0x80;SetKeyboardState(keys);mouseDown(screen(at));keys[VK_SHIFT]=0;SetKeyboardState(keys);
    for(size_t i=0;i<6;++i)check((doc.atoms[i].p-old.atoms[i].p).length()<1e-8,"Shift+click keeps the alternate benzene orientation accessible");
    tool=Single;doc={};root=doc.addAtom({0,0});doc.addBond(doc.addAtom({-30,0}),root);hoverAtom=root;hoverBond=0;mouse=screen({0,0})+Vec{6,7};changed();
    Bitmap capture(ww,wh,PixelFormat32bppARGB);Graphics graphics(&capture);HDC dc=graphics.GetHDC();paint(dc);graphics.ReleaseHDC(dc);
    const CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    check(capture.Save(L"chemical-input-preview.png",&png,nullptr)==Ok,"capture actual directional bond overlay");
    SetKeyboardState(savedKeys);doc={};selection.clear();history.clear();hoverAtom=hoverBond=0;tool=Select;changed();
}
static void mechanismLayerRegression(HWND hwnd){
    doc=mechanismDemo();history.clear();selection.clear();tool=Select;zoom=2;origin={250,250};guides=true;
    const int owner=doc.reactions.front().id;
    const int member=doc.reactions.front().slots.front().members.front();
    check(doc.atom(member)!=nullptr,"mechanism fixture starts with an atom");
    const auto position=doc.atom(member)->p;
    const auto slot=reactionSlot(doc.reactions.front(),0);
    const int tsAtom=doc.addAtom(slot+Vec{120,-140},8);
    makeMechanismGraph(doc.reactions.front());
    doc.reactions.front().links.front().members={tsAtom};
    const int freeAtom=doc.addAtom({-100,-100},7);
    selection={owner,member,freeAtom};targetContainer=owner;
    SendMessageW(hwnd,WM_COMMAND,lockMechanismLayerCommand,0);
    check(doc.mechanismsLocked&&doc.isLocked(owner)&&doc.isLocked(member),"layer lock protects mechanism and contained atoms");
    check(doc.isLocked(tsAtom),"layer lock protects transition-state structures in connections");
    for(const auto& edge:doc.bonds)check(doc.isLocked(edge.id),"mechanism bonds are protected");
    check(selection==std::vector<int>{freeAtom}&&!targetContainer,"locking prunes mechanism selection and insertion target");
    check(!doc.isLocked(freeAtom)&&atomHit(position)==0&&!pickSlot(slot)&&objectAt(slot)!=owner,"locked mechanisms do not intercept pointer or insertion targets");
    BYTE oldKeys[256]{},keys[256]{};GetKeyboardState(oldKeys);keys[VK_CONTROL]=0x80;SetKeyboardState(keys);key('A');SetKeyboardState(oldKeys);
    check(selection==std::vector<int>{freeAtom},"Ctrl+A excludes every locked mechanism member");
    const auto locked=toNative(doc);check(fromNative(locked).mechanismsLocked&&fromCdxml(toCdxml(doc)).mechanismsLocked,"native and CDXML retain mechanism locks");
    optimizeMechanism(doc,{},false);check(toNative(doc)==locked,"automatic horizontal layout preserves locked mechanisms");
    optimizeMechanism(doc,{},true);check(toNative(doc)==locked,"automatic cyclic layout preserves locked mechanisms");
    command(selectMechanismLayerCommand);check(selection.empty(),"locked mechanism row selects no items");
    selection={owner,member};key(VK_DELETE);check(toNative(doc)==locked,"delete preserves locked mechanism chemistry");
    selection.clear();hits.clear();mouseDown(screen(position));mouseUp(screen(position+Vec{20,15}));
    check(toNative(doc)==locked,"dragging locked structure preserves the entire document");
    selection.clear();history.clear();
    SendMessageW(hwnd,WM_COMMAND,lockMechanismLayerCommand,0);check(!doc.mechanismsLocked,"mechanism lock toggles off");
    command(104);check(doc.mechanismsLocked,"undo restores mechanism lock");command(105);check(!doc.mechanismsLocked,"redo restores unlocked mechanism");
    command(selectMechanismLayerCommand);check(selection==std::vector<int>{owner},"unlocked mechanism row selects its mechanisms");
    command(179);check(doc.mechanismsLocked,"image-only editing protects mechanisms");
    command(181);check(!doc.mechanismsLocked&&!doc.imagesLocked&&!doc.graphsLocked,"unlock all includes mechanisms");
    command(180);check(doc.mechanismsLocked,"graph-only editing protects mechanisms");command(181);
    const int previousRight=right;
    showLayers=true;right=180;HDC dc=GetDC(hwnd);paint(dc);ReleaseDC(hwnd,dc);
    auto control=[&](int id){return std::any_of(hits.begin(),hits.end(),[&](const Hit& h){return h.id==id;});};
    check(control(lockMechanismLayerCommand)&&control(selectMechanismLayerCommand),"layer panel exposes mechanism row and lock");
    check(!helpText(lockMechanismLayerCommand).empty(),"mechanism lock has usage help");
    right=previousRight;
    showLayers=false;doc={};history.clear();selection.clear();targetContainer=0;
}
int main(int argc,char** argv){
    OleInitialize(nullptr);GdiplusStartupInput startup;ULONG_PTR token;GdiplusStartup(&token,&startup,nullptr);
    try{
        WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"YoungDrawPointerQuality";
        check(RegisterClassW(&wc)!=0,"register hidden test window");
        auto hwnd=CreateWindowExW(0,wc.lpszClassName,L"Quality",WS_OVERLAPPEDWINDOW,0,0,1440,940,nullptr,nullptr,wc.hInstance,nullptr);
        check(hwnd!=nullptr,"create hidden editor");
        if(argc==2&&std::string(argv[1])=="--small-viewport")
            SetWindowPos(hwnd,nullptr,0,0,1024,768,SWP_NOZORDER|SWP_NOACTIVATE);
        if(argc==2&&std::string(argv[1])=="--mechanism-lock-only"){
            mechanismLayerRegression(hwnd);DestroyWindow(hwnd);imageCache.clear();appearance::shutdown();GdiplusShutdown(token);OleUninitialize();
            std::cout<<"PASS: mechanism layer lock, pointer protection, serialization, undo/redo and unlock-all\n";return 0;
        }
        if(argc==2&&std::string(argv[1])=="--ux-controls-only"){
            uxControlsRegression(hwnd);ringPlacementRegression();DestroyWindow(hwnd);imageCache.clear();appearance::shutdown();GdiplusShutdown(token);OleUninitialize();
            std::cout<<"PASS: UX controls, orbital pictograms and stroke appearance\n";return 0;
        }
        if(argc==2&&std::string(argv[1])=="--partial-rotation-only"){
            partialRotationRegression(hwnd);
            DestroyWindow(hwnd);imageCache.clear();appearance::shutdown();GdiplusShutdown(token);OleUninitialize();
            std::cout<<"PASS: selected-fragment direct rotation\n";return 0;
        }
        if(argc==4&&std::string(argv[1])=="--fit-profile-preview"){
            doc=fromNative(readFile(ui::wide(argv[2])));for(const auto& graph:doc.plots){size_t index=0;for(size_t i=0;i+1<graph.states.size();++i)if(graph.states[i].breakAfter){index=i;break;}compressPlotEnergyInterval(graph.id,index);break;}
            const auto prefix=ui::wide(argv[3]);writePreview(prefix+L".png",doc);writeFile(prefix+L".ydraw",toNative(doc));writeFile(prefix+L".cdxml",toCdxml(doc));writeFile(prefix+L".svg",toSvg(scene()));
            DestroyWindow(hwnd);imageCache.clear();appearance::shutdown();GdiplusShutdown(token);OleUninitialize();return 0;
        }

        if(argc==2&&std::string(argv[1])=="--single-atom-only"){
            singleAtomRegression(hwnd);
            doc={};history.clear();selection.clear();zoom=2;origin={380,300};command(atomToolCommand);
            for(int i=0;i<4;++i){element=std::vector<int>{6,7,8,26}[i];mouseDown(screen({i*60.,0}));mouseUp(screen({i*60.,0}));}
            ShowWindow(hwnd,SW_SHOWNOACTIVATE);UpdateWindow(hwnd);
            {Bitmap capture(ww,wh,PixelFormat32bppARGB);
            {Graphics graphics(&capture);HDC dc=graphics.GetHDC();check(PrintWindow(hwnd,dc,PW_CLIENTONLY)!=FALSE,"capture the atom tool on the isolated desktop");graphics.ReleaseHDC(dc);}
            const CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
            check(capture.Save(L"single-atom-sidebar.png",&png,nullptr)==Ok,"save atom sidebar visual evidence");}
            DestroyWindow(hwnd);imageCache.clear();appearance::shutdown();GdiplusShutdown(token);OleUninitialize();
            std::cout<<"PASS: single atom sidebar, placement, replacement, undo, serialization and zoom\n";return 0;
        }
        BYTE initialKeys[256]{};check(SetKeyboardState(initialKeys)!=FALSE,"initialize the isolated pointer test keyboard state");
        singleAtomRegression(hwnd);
        chemicalInputRegression(hwnd);
        toolMenuReadabilityRegression(hwnd);
        sevenUxRegression(hwnd);
        doc={};int a=doc.addAtom({50,50}),b=doc.addAtom({80,50});doc.addBond(a,b);history.clear();dirty=false;selection={a};zoom=2;origin={300,200};tool=Select;
        auto before=toNative(doc);Vec start=screen(doc.atom(a)->p);
        mouseDown(start);mouseUp(start+Vec{24,18});
        check(doc.atom(a)->p.x==62&&doc.atom(a)->p.y==59&&doc.atom(b)->p.x==80,"mouse-up applies final coordinates without a preceding move event");
        check(history.undo(doc)&&toNative(doc)==before,"one drag creates exactly one reversible edit");
        check(!history.undo(doc),"drag does not create extra undo entries");
        dirty=false;selection={a};mouseDown(start);mouse=start+Vec{15,20};updateDrag();
        newDocumentTab();
        check(!dragging&&documents[0].document.atom(a)->p.x==50&&!documents[0].dirty,"new tab cancels uncommitted old-tab drag");
        check(switchDocumentTab(0),"switch back to original tab");
        selection={a};start=screen(doc.atom(a)->p);mouseDown(start);copyDrag=true;mouse=start+Vec{20,20};updateDrag();
        check(doc.atoms.size()==3,"Ctrl drag previews a copy");
        SendMessageW(hwnd,WM_CANCELMODE,0,0);
        check(doc.atoms.size()==2&&selection==std::vector<int>{a}&&!dragging,"cancel restores copy-drag selection and document");
        selection={a};mouseDown(start);mouse=start+Vec{20,20};updateDrag();SendMessageW(hwnd,WM_CAPTURECHANGED,0,0);
        check(toNative(doc)==before&&!dragging,"capture loss rolls back uncommitted edits");
        const auto path=std::filesystem::temp_directory_path()/(L"YoungDraw-quality-"+std::to_wstring(GetCurrentProcessId())+L".ydraw");
        filePath=path.wstring();dirty=true;check(save()&&!dirty&&fromNative(readFile(filePath)).atoms.size()==2,"legacy native document saves in place without Save As");std::filesystem::remove(path);
        zoom=2;Vec at{500,400},anchor=world(at);POINT screenPoint{500,400};ClientToScreen(hwnd,&screenPoint);
        SendMessageW(hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,240),MAKELPARAM(screenPoint.x,screenPoint.y));
        check(std::abs(zoom-2*1.15*1.15)<1e-8&&(world(at)-anchor).length()<1e-8,"multi-notch wheel keeps cursor anchor and applies full delta");
        double beforeZoom=zoom;SendMessageW(hwnd,WM_MOUSEWHEEL,0,MAKELPARAM(screenPoint.x,screenPoint.y));
        check(zoom==beforeZoom,"zero wheel delta does not zoom out");
        auto pickerBefore=toNative(doc);SetTimer(hwnd,990,10,driveGraphPicker);auto choice=ui::graphChoice(hwnd);
        check(pickerDriven&&choice&&choice->mode==3&&!choice->freeEnergy,"icon selection dialog returns selected shape and energy quantity");
        pickerDriven=false;pickerCancel=true;SetTimer(hwnd,990,10,driveGraphPicker);check(!ui::graphChoice(hwnd)&&pickerDriven&&toNative(doc)==pickerBefore,"canceling graph selection does not modify the document");
        {
            doc={};history.clear();zoom=2;origin={300,200};tool=Select;selection.clear();
            Object arrow;arrow.id=doc.nextId++;arrow.head=1;arrow.points={{50,50},{110,50}};
            doc.objects.push_back(arrow);
            const auto original=toNative(doc);
            const auto shaft=screen({80,50});
            mouseDown(shaft);mouseUp(shaft);
            check(selection==std::vector<int>{arrow.id},"click selects the straight arrow on the canvas");
            BYTE keys[256]{},shifted[256]{};GetKeyboardState(keys);
            memcpy(shifted,keys,sizeof(keys));shifted[VK_SHIFT]=0x80;
            SetKeyboardState(shifted);
            SendMessageW(hwnd,WM_CHAR,'+',0);
            check(doc.objects[0].width>arrow.width,"Shift+plus increases straight arrow stroke width");
            SendMessageW(hwnd,WM_CHAR,'_',0);
            SetKeyboardState(keys);
            check(std::abs(doc.objects[0].width-arrow.width)<1e-9,"Shift+minus decreases straight arrow stroke width");
            check(history.undo(doc)&&doc.objects[0].width>arrow.width&&history.undo(doc)&&toNative(doc)==original,
                  "both arrow width edits can be undone");
            const auto tip=screen(arrow.points.back());
            mouseDown(tip);mouseUp(tip+Vec{40,0});
            check((doc.objects[0].points.front()-arrow.points.front()).length()<1e-9&&
                  (doc.objects[0].points.back()-arrow.points.back()-Vec{20,0}).length()<1e-9,
                  "dragging the straight arrow tip lengthens the arrow with the tail fixed");
            check(history.undo(doc)&&toNative(doc)==original&&!history.undo(doc),"arrow length drag is a single reversible edit");
            mouseDown(tip);mouse=tip+Vec{-40,0};updateDrag();cancel();
            check(toNative(doc)==original&&!history.undo(doc),"cancelling an arrow handle drag restores its length");
        }
        doc={};auto graph=newEnergyPlot(0,false);graph.id=doc.nextId++;graph.p={100,100};doc.plots={graph};history.clear();zoom=1;origin={200,150};tool=Select;selection={graph.id};
        auto cleanGraph=toNative(doc);pendingEnergyGap=PendingEnergyGap{graph.id,0,1,0,""};cancel();
        check(!pendingEnergyGap&&toNative(doc)==cleanGraph,"canceling gap placement leaves the graph unchanged");
        pendingEnergyGap=PendingEnergyGap{graph.id,0,1,0,"",{"Times New Roman","#C02080",24,3}};check(placeEnergyGap({700,500}),"click places pending gap");
        check(!pendingEnergyGap&&doc.plots[0].states[1].gapFrom==0&&scene().gapCaptions.size()==1,"gap exists only after placement click");
        check(doc.plots[0].states[1].gapStyle.fontSize==24&&doc.plots[0].states[1].gapStyle.color=="#C02080","click places the chosen gap style");
        auto placedOffset=doc.plots[0].states[1].gapOffset;auto caption=scene().gapCaptions.front();
        Vec captionCenter=screen({caption.bounds.x+caption.bounds.w/2,caption.bounds.y+caption.bounds.h/2});
        mouseDown(captionCenter);mouseUp(captionCenter+Vec{30,20});
        check((doc.plots[0].states[1].gapOffset-placedOffset-Vec{30,20}).length()<1e-5,"drag moves gap arrow horizontally and caption vertically");
        check(history.undo(doc)&&(doc.plots[0].states[1].gapOffset-placedOffset).length()<1e-5,"gap drag is one reversible edit");
        check(history.undo(doc)&&toNative(doc)==cleanGraph,"gap creation is one reversible edit");
        {const auto id=doc.plots[0].id;doc.plots[0].states[1].transitionState=false;history.clear();
            int oxygen=doc.addAtom({220,35},8);doc.plots[0].states[1].above={oxygen};
            auto target=plotStateAt(screen(doc.atom(oxygen)->p));check(target&&target->first==id&&target->second==1,"graph structure hit identifies its attached state");
            const auto original=toNative(doc);setPlotTransitionState(id,1,true);int brackets=0;bool dagger=false;
            for(const auto& item:scene().items)if(item.owner==id){brackets+=item.type==Primitive::Line&&item.points.size()==4;dagger|=item.type==Primitive::Text&&item.text=="‡";}
            check(brackets==2&&dagger,"designating a graph structure as TS immediately draws both brackets and dagger");
            check(history.undo(doc)&&toNative(doc)==original&&!history.undo(doc),"canvas TS designation is exactly one reversible edit");
            setInlineValue({id,6,0},"TS2");check(doc.plots[0].states[0].transitionState,"canvas name editing automatically marks TS names");
            setInlineValue({id,6,0},"R");check(!doc.plots[0].states[0].transitionState,"canvas renaming removes inferred TS designation");
            doc.plots[0].states[1].above.clear();doc.erase({oxygen});history.clear();dirty=false;
        }
        // A style edit may only change mode, including during preview and cancellation.
        auto& styled=doc.plots[0];styled.states[1].gapFrom=0;styled.states[1].transitionState=true;styled.states[0].breakAfter=true;
        auto second=styled.series[0];second.name="Alternative";second.color="#b44758";second.values={0,18,-8};styled.series.push_back(second);
        styled.crossings.push_back({"Crossing",0,0,1,.5,12});styled.legendOffset={21,35};styled.showYAxis=false;
        int structure=doc.addAtom({200,20},8);styled.states[1].above={structure};selection={styled.id};dirty=false;history.clear();
        const auto originalStyle=toNative(doc);
        pickerCancel=true;pickerMode=4;stylePreviewSeen=false;SetTimer(hwnd,990,10,driveGraphPicker);changePlotStyle(styled.id);
        check(stylePreviewSeen&&toNative(doc)==originalStyle&&!dirty&&!history.undo(doc),"style preview cancels without changing data, annotations, dirty state or undo history");
        const int plotId=doc.plots[0].id;
        for(int mode:{1,2,3,4,0}){
            auto expected=fromNative(originalStyle);expected.plots[0].mode=mode;pickerCancel=false;pickerMode=mode;stylePreviewSeen=false;
            SetTimer(hwnd,990,10,driveGraphPicker);changePlotStyle(plotId);
            check(stylePreviewSeen&&toNative(doc)==toNative(expected),"all style choices preserve energies, quantity, paths, colors, structures and annotations");
            if(mode!=0){check(history.undo(doc)&&toNative(doc)==originalStyle&&!history.undo(doc),"style change is exactly one undoable edit");}
            else check(!history.undo(doc),"applying the original style adds no undo entry");
            dirty=false;
        }
        {
            // Hosted Windows runners cap the native window to their small desktop.
            // These synthetic mouse coordinates target a fixed logical editor viewport.
            const int nativeWidth=ww,nativeHeight=wh;ww=std::max(1440,ww);wh=std::max(940,wh);
            doc={};auto graph=newEnergyPlot(0,false);graph.id=doc.nextId++;graph.p={100,100};doc.plots={graph};
            int atom=doc.addAtom({180,0},8);doc.plots[0].states[1].above={atom};int unrelated=doc.addAtom({1000,20},7);
            selection={graph.id};tool=Select;zoom=1;origin={200,150};history.clear();dirty=false;hoverAtom=unrelated;
            hotkey('+');check(std::abs(doc.plots[0].inkScale-1.15)<1e-9&&doc.atom(unrelated)->charge==0,"plus adjusts a selected graph before atom charge shortcuts");
            hotkey('-');check(std::abs(doc.plots[0].inkScale-1)<1e-9,"minus reverses graph weight without requiring Shift");
            check(history.undo(doc)&&std::abs(doc.plots[0].inkScale-1.15)<1e-9&&history.undo(doc)&&doc.plots[0].inkScale==1,"each graph weight step is independently undoable");
            // Rebuild toolbar/panel hit regions for this logical viewport. On a
            // small runner, stale layer buttons can overlap the synthetic axis handle.
            {HDC dc=GetDC(hwnd);paint(dc);ReleaseDC(hwnd,dc);}
            hoverAtom=0;history.clear();const auto beforeResize=toNative(doc);auto axes=scene().plotAxes.at(graph.id);
            Vec handle=screen(axes.xEnd);mouseDown(handle);mouseUp(handle+Vec{80,0});auto grown=scene().plotAxes.at(graph.id);
            check(std::abs((grown.xEnd-grown.origin).length()-(axes.xEnd-axes.origin).length()-80)<1e-5,"horizontal axis handle resizes only the horizontal axis");
            check((grown.origin-axes.origin).length()<1e-5&&std::abs((grown.yEnd-grown.origin).length()-(axes.yEnd-axes.origin).length())<1e-5,"axis drag preserves origin and the other axis");
            check(history.undo(doc)&&toNative(doc)==beforeResize,"axis drag including structure movement undoes as one edit");
            axes=scene().plotAxes.at(graph.id);handle=screen(axes.yEnd);mouseDown(handle);mouse=handle+Vec{0,-65};updateDrag();cancel();
            check(toNative(doc)==beforeResize&&!history.undo(doc),"canceling an axis drag restores the graph and inserted structures");
            mouseDown(handle);mouseUp(handle+Vec{0,-65});grown=scene().plotAxes.at(graph.id);
            check(std::abs((grown.yEnd-grown.origin).length()-(axes.yEnd-axes.origin).length()-65)<1e-5,"vertical axis handle independently changes vertical axis length");
            ww=nativeWidth;wh=nativeHeight;
            {HDC dc=GetDC(hwnd);paint(dc);ReleaseDC(hwnd,dc);}
        }
        {
            auto darkness=[&](double scale){
                doc.plots[0].inkScale=scale;const auto s=scene();auto text=std::find_if(s.items.begin(),s.items.end(),[](const auto& item){return item.type==Primitive::Text&&item.textRole==6;});check(text!=s.items.end(),"graph has a text primitive for weight rendering");
                auto glyph=*text;glyph.fontSize=32;glyph.textStrokeWidth=32*.05*(scale-1);glyph.text="Axis";glyph.points={{10,10}};glyph.color="#000000";Scene isolated;isolated.items={glyph};
                Bitmap bitmap(140,70,PixelFormat32bppARGB);{Graphics graphics(&bitmap);graphics.Clear(Color::White);render(graphics,isolated);}
                long ink=0;for(int y=0;y<70;++y)for(int x=0;x<140;++x){Color pixel;bitmap.GetPixel(x,y,&pixel);ink+=255-pixel.GetR();}return ink;
            };
            const auto thin=darkness(.5),normal=darkness(1),thick=darkness(2);
            check(thin>0&&thin<normal&&normal<thick,"actual glyph ink decreases and increases independently of font size");
            doc.plots[0].inkScale=.5;writePreview(L"graph-weight-thin.png",doc);doc.plots[0].inkScale=1;writePreview(L"graph-weight-normal.png",doc);doc.plots[0].inkScale=2;writePreview(L"graph-weight-thick.png",doc);
        }
        {
            const int nativeWidth=ww,nativeHeight=wh;ww=std::max(1440,ww);wh=std::max(940,wh);
            doc={};auto graph=newEnergyPlot(0,true);graph.id=doc.nextId++;graph.p={50,30};graph.states[0].breakAfter=true;graph.states[0].breakScale=.5;graph.yMin=-20;graph.yMax=30;
            graph.stages=mechanismStageData({{"Reaction","0","100","14","1.4","0"}});doc.plots={graph};selection={graph.id};history.clear();zoom=1;origin={150,150};tool=Select;
            auto peak=[&](){const auto snapshot=scene();for(auto point:snapshot.plotSnapPoints.at(graph.id))if(point.state==1&&point.path==0&&point.edge==0)return screen(point.p);throw std::runtime_error("missing scaled peak");};
            BYTE neutralKeys[256]{};SetKeyboardState(neutralKeys);
            auto original=toNative(doc);auto start=peak();mouseDown(start);check(dragging,"scaled energy peak can be selected for dragging");mouse=start+Vec{0,-15};SetKeyboardState(neutralKeys);updateDrag();
            check(std::abs(peak().y-start.y+15)<1.5&&doc.plots[0].series[0].values[1]>20,"scaled peak follows the pointer while its interval endpoint changes");
            mouseUp(start+Vec{0,-15});check(history.undo(doc)&&toNative(doc)==original,"scaled energy drag is one reversible edit");
            start=peak();mouseDown(start);mouse=start+Vec{0,15};updateDrag();cancel();check(toNative(doc)==original&&!history.undo(doc),"cancel restores scaled peak data and display settings");
            writePreview(L"energy-break-scale-and-arrows.png",doc);
            ww=nativeWidth;wh=nativeHeight;
        }
        {
            doc={};auto graph=newEnergyPlot(0,true);graph.id=doc.nextId++;graph.width=1534.8;graph.height=398.28567;graph.yMin=-90;graph.yMax=50;graph.valueFontSize=23;graph.stages={{"Homolytic Cleavage Rearrangement",0,38,20},{"C-O bond Formation",40,77,20},{"Product Formation",78,100,20}};graph.states={{"A2",7.7},{"A2-TS",19.8},{"B2",-56.9},{"C2",-60.1},{"D2",-53.3},{"E2",-87.4}};graph.states[1].transitionState=true;
            graph.series[0].values={7.7,19.8,-56.9,-60.1,-53.3,-87.4};doc.plots={graph};
            Vec initialPoint;const auto initialScene=scene();for(auto point:initialScene.plotSnapPoints.at(graph.id))if(point.state==0&&point.edge==0)initialPoint=point.p;
            const int overlappingStructure=doc.addAtom(initialPoint,8);doc.plots[0].states[0].below={overlappingStructure};history.clear();const auto original=toNative(doc);
            writePreview(L"energy-wave-before.png",doc);compressPlotEnergyInterval(graph.id,1);
            check(doc.plots[0].states[1].breakStyle==1&&doc.plots[0].states[1].breakOmit==50&&doc.plots[0].states[1].breakUpperScale==3,"canvas command inserts a wave and compresses the empty energy band");
            const auto finalScene=scene();for(auto point:finalScene.plotSnapPoints.at(graph.id))if(point.state==0&&point.edge==0)check(doc.atom(overlappingStructure)->p.y>point.p.y+18,"attached structures are cleared away from the energy curve after fitting");
            check(!doc.plots[0].yMin&&!doc.plots[0].yMax,"compression clears stale manual bounds that flatten the actual peak");
            const auto fittedAxes=scene().plotAxes.at(graph.id);check((fittedAxes.yEnd-fittedAxes.origin).length()>=(fittedAxes.xEnd-fittedAxes.origin).length()*.45-1e-4,"wide energy figures gain enough vertical space for a visible peak");
            check(fittedAxes.valueFont>15,"explicit energy numbers remain readable after compression");
            writePreview(L"energy-wave-after.png",doc);check(history.undo(doc)&&toNative(doc)==original&&!history.undo(doc),"wave compression is one reversible edit");
        }
        editingRegression(hwnd);
        editorToolRegression(hwnd);
        partialRotationRegression(hwnd);
        DestroyWindow(hwnd);imageCache.clear();appearance::shutdown();GdiplusShutdown(token);OleUninitialize();
        std::cout<<"PASS: hidden editor pointer, tab, save and zoom checks\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
