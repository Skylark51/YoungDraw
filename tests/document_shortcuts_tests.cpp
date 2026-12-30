#include "win_editor_state.h"
#include "win_editor_tabs.h"
#include "win_editor_text.h"
#include "win_editor_commands.h"
#include "win_editor_window.h"
#include "win_editor_images.h"
#include "win_editor_pointer.h"
#include "win_editor_chrome.h"
#include "win_theme.h"
#include "cdxml.h"
#include <iostream>
#include <richedit.h>

using namespace yd;
using namespace yd::editor;
static void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
static void shortcut(HWND hwnd,WPARAM key,bool shift=false,bool alt=false){
    BYTE previous[256]{},keys[256]{};GetKeyboardState(previous);
    keys[VK_CONTROL]=0x80;keys[VK_SHIFT]=shift?0x80:0;keys[VK_MENU]=alt?0x80:0;
    SetKeyboardState(keys);SendMessageW(hwnd,alt?WM_SYSKEYDOWN:WM_KEYDOWN,key,0);SetKeyboardState(previous);
}
static bool cleanupSeen=false;
static void CALLBACK cancelCleanup(HWND owner,UINT,UINT_PTR timer,DWORD){
    auto form=FindWindowExW(nullptr,nullptr,L"YoungDrawForm",L"구조 정리 · 미리보기");
    if(!form||GetWindow(form,GW_OWNER)!=owner)return;
    KillTimer(owner,timer);
    cleanupSeen=SendDlgItemMessageW(form,100,CB_GETCURSEL,0,0)==2;
    PostMessageW(form,WM_COMMAND,IDCANCEL,0);
}
static int closeAnswer=IDNO;
static bool textFormSeen=false,textFormCancel=false;
static bool allTextFormSeen=false,allTextFormCancel=false;
static void CALLBACK editAllTextForm(HWND owner,UINT,UINT_PTR timer,DWORD){
    auto dialog=GetLastActivePopup(owner);wchar_t title[80]{};GetWindowTextW(dialog,title,80);
    if(std::wstring(title)!=L"전체 수정")return;
    KillTimer(owner,timer);allTextFormSeen=GetDlgItem(dialog,103)==nullptr;
    SetDlgItemTextW(dialog,100,L"Times New Roman");
    SendDlgItemMessageW(dialog,101,CB_SETCURSEL,0,0);
    SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(101,CBN_SELCHANGE),(LPARAM)GetDlgItem(dialog,101));
    SetDlgItemTextW(dialog,102,L"24");
    PostMessageW(dialog,WM_COMMAND,allTextFormCancel?IDCANCEL:IDOK,0);
}
static void CALLBACK editTextForm(HWND owner,UINT,UINT_PTR timer,DWORD){
    auto dialog=GetLastActivePopup(owner);wchar_t title[80]{};GetWindowTextW(dialog,title,80);
    if(std::wstring(title)!=L"선택한 텍스트 서식")return;
    KillTimer(owner,timer);textFormSeen=GetDlgItem(dialog,103)==nullptr;
    SetDlgItemTextW(dialog,100,L"Times New Roman");
    SetDlgItemTextW(dialog,102,L"24");
    PostMessageW(dialog,WM_COMMAND,textFormCancel?IDCANCEL:IDOK,0);
}
static void CALLBACK answerClose(HWND owner,UINT,UINT_PTR timer,DWORD){
    auto popup=GetLastActivePopup(owner);
    if(popup==owner)return;
    KillTimer(owner,timer);PostMessageW(popup,WM_COMMAND,closeAnswer,0);
}
int main(){
    OleInitialize(nullptr);Gdiplus::GdiplusStartupInput input;ULONG_PTR token=0;
    Gdiplus::GdiplusStartup(&token,&input,nullptr);int result=0;HWND hwnd=nullptr;
    try{
        WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"YoungDrawShortcutRegression";
        check(RegisterClassW(&wc)!=0,"register shortcut regression window");
        hwnd=CreateWindowExW(0,wc.lpszClassName,L"Shortcuts",WS_OVERLAPPEDWINDOW,0,0,1440,940,nullptr,nullptr,wc.hInstance,nullptr);
        check(hwnd&&documentTabs,"create document tabs");
        {
            const auto oldZoom=zoom;
            const bool oldGuides=guides,oldDirty=dirty;
            zoom=2;guides=true;
            doc={};history.clear();
            selection={doc.addAtom({0,0},8)};
            const auto original=toNative(doc);
            const auto source=selection;
            auto press=[&](WPARAM key){SendMessageW(hwnd,WM_KEYDOWN,key,0);};
            shortcut(hwnd,'D',true);
            check(duplicateKey(VK_SHIFT)&&toNative(doc)==original,"Ctrl+Shift+D previews without editing");
            press(VK_ESCAPE);
            check(!duplicateKey(VK_SHIFT)&&selection==source&&toNative(doc)==original&&!history.undo(doc),
                  "Escape cancels duplicate without an undo entry");
            shortcut(hwnd,'D',true);
            press(VK_DOWN);
            check(toNative(doc)==original,"nudge moves preview only");
            press(VK_RETURN);
            check(doc.atoms.size()==2&&std::abs(doc.atoms.back().p.y-0.5)<1e-8,
                  "Enter commits one screen pixel of vertical adjustment");
            const Vec step=doc.atoms.back().p;
            const auto once=toNative(doc);
            shortcut(hwnd,'D',true);
            press(VK_RETURN);
            check(doc.atoms.size()==3&&(doc.atoms.back().p-step*2).length()<1e-8,
                  "repeat uses the adjusted displacement");
            check(history.undo(doc)&&toNative(doc)==once,"undo removes repeated copy");
            check(history.undo(doc)&&toNative(doc)==original,"undo removes first copy");
            doc={};selection.clear();history.clear();
            Object arrow{};arrow.kind=ObjectKind::Line;arrow.head=1;arrow.id=1;
            arrow.points={{0,0},{100,5.2}};
            const double length=arrow.points[1].length();
            matchArrow(arrow,1);
            check((arrow.points[1]-Vec{length,0}).length()<1e-8,"just inside three degrees snaps horizontally");
            arrow.points={{5.2,-100},{0,0}};
            matchArrow(arrow,0);
            check((arrow.points[0]-Vec{0,-length}).length()<1e-8,"reverse handle snaps vertically");
            arrow.points={{0,0},{100,5.3}};
            matchArrow(arrow,1);
            check(std::abs(arrow.points[1].y-5.3)<1e-8,"just outside three degrees stays free");
            arrow.points={{0,0},{100,0}};
            auto reference=[&](int id,double y,double span){
                Object line=arrow;line.id=id;
                line.points={{50-span/2,y},{50+span/2,y}};
                doc.objects.push_back(line);
            };
            reference(2,80,100);
            reference(3,10,102.5);
            reference(4,1,103);
            matchArrow(arrow,1);
            check(std::abs(arrow.points[1].x-102.5)<1e-8,
                  "nearest midpoint wins at five screen pixels and excludes six");
            doc={};cancel();zoom=oldZoom;guides=oldGuides;dirty=oldDirty;
        }
        for(int mode=0;mode<4;++mode){
            doc={};selection.clear();history.clear();
            if(mode)doc.addBond(doc.addAtom({0,0}),doc.addAtom({40,13},8));
            if(mode==2)boxing=true;
            if(mode==3){
                selection=doc.allIds();
                shortcut(hwnd,'D',true);
                check(duplicateKey(VK_SHIFT),"duplicate preview active before cleanup");
            }
            auto initial=toNative(doc);
            cleanupSeen=false;
            SetTimer(hwnd,987,10,cancelCleanup);
            shortcut(hwnd,'K',true);
            KillTimer(hwnd,987);
            check(cleanupSeen&&!duplicateKey(VK_SHIFT)&&toNative(doc)==initial,"Ctrl+Shift+K defaults to 2D bond and ring cleanup and Cancel restores document");
        }
        {
            doc={};history.clear();tool=Text;
            int a=doc.addAtom({20,20},8),b=doc.addAtom({50,20});doc.addBond(a,b);
            Object text;text.id=doc.nextId++;text.kind=ObjectKind::Text;text.points={{200,150}};text.text="wide text line\na b\nlast";
            doc.objects.push_back(text);auto other=text;other.id=doc.nextId++;other.points={{400,300}};doc.objects.push_back(other);
            const auto original=toNative(doc);const auto style=doc.style;
            beginInline(InlineTarget{text.id,0,-1,text.points[0],text.fontSize},text.points[0]);
            SetWindowTextW(inlineEdit,L"First");SendMessageW(inlineEdit,EM_SETSEL,5,5);
            BYTE previous[256]{},keys[256]{};GetKeyboardState(previous);keys[VK_MENU]=0x80;SetKeyboardState(keys);
            SendMessageW(inlineEdit,WM_SYSKEYDOWN,VK_RETURN,0);SetKeyboardState(previous);
            SendMessageW(inlineEdit,EM_REPLACESEL,TRUE,(LPARAM)L"Second");
            wchar_t multiline[40]{};GetWindowTextW(inlineEdit,multiline,40);
            check(std::wstring(multiline)==L"First\r\nSecond","rich inline editor retains Alt+Enter multiline input");
            SetWindowTextW(inlineEdit,L"wide text line\na b\nlast");
            textFormSeen=false;SetTimer(hwnd,991,10,editTextForm);
            hits.insert(hits.begin(),{150,RectF(4,700,100,30)});mouseDown({10,710});
            KillTimer(hwnd,991);
            check(textFormSeen&&inlineEdit,"sidebar opens scoped font dialog and keeps active text editor");
            check(textObject(text.id)->font=="Times New Roman"&&textObject(text.id)->fontSize==24,"font dialog updates clicked text");
            check(doc.style.labelFont==style.labelFont&&doc.style.fontSize==style.fontSize&&doc.style.lineWidth==style.lineWidth&&
                  textObject(other.id)->font==other.font&&textObject(other.id)->fontSize==other.fontSize&&doc.bonds[0].lineWidth==std::nullopt,
                  "font dialog preserves other text, atom labels, bonds and document defaults");
            for(auto key:std::vector<WPARAM>{'L','E','R','J'}){
                shortcut(inlineEdit,key);int align=key=='L'?0:key=='E'?1:key=='R'?2:3;
                check(inlineEdit&&textObject(text.id)->textAlignment==align&&textObject(other.id)->textAlignment==-1,"alignment shortcuts affect active text only");
                PARAFORMAT2 paragraph{};paragraph.cbSize=sizeof(paragraph);SendMessageW(inlineEdit,EM_GETPARAFORMAT,0,(LPARAM)&paragraph);
                check(paragraph.wAlignment==(align==0?PFA_LEFT:align==1?PFA_CENTER:align==2?PFA_RIGHT:PFA_JUSTIFY),"inline editor displays requested alignment");
            }
            check(finishInline(true),"commit formatted text");
            auto formatted=toNative(doc);
            check(fromNative(formatted).objects[0].textAlignment==3&&fromCdxml(toCdxml(doc)).objects[0].textAlignment==3,"alignment survives native and CDXML round trips");
            check(history.undo(doc)&&toNative(doc)==original,"font and alignment changes undo with inline edit");
            check(history.redo(doc)&&toNative(doc)==formatted,"redo restores font and alignment");
            beginInline(InlineTarget{text.id,0,-1,text.points[0],24},text.points[0]);
            textFormCancel=true;SetTimer(hwnd,991,10,editTextForm);command(150);KillTimer(hwnd,991);textFormCancel=false;
            check(inlineEdit&&textObject(text.id)->fontSize==24,"cancelled font dialog retains editor");
            shortcut(inlineEdit,'L');finishInline(false);check(toNative(doc)==formatted,"Escape restores text format and alignment");
            selection={text.id};shortcut(hwnd,'R');check(textObject(text.id)->textAlignment==2,"selected text accepts Ctrl+R");
            check(history.undo(doc)&&toNative(doc)==formatted,"selected text alignment has undo");
            auto graph=coordinateDemo().plots.front();graph.id=doc.nextId++;graph.fontFamily="Courier New";graph.fontFace=1;
            for(auto& state:graph.states){state.above.clear();state.below.clear();}doc.plots.push_back(graph);
            auto mechanism=mechanismDemo();doc.append(mechanism,{700,0});
            doc.atom(a)->labelFont="Courier New";doc.atom(a)->labelSize=18;doc.atom(a)->labelFace=1;
            const auto beforeAll=toNative(doc);const auto selected=selection;
            tool=Text;beginInline(InlineTarget{text.id,0,-1,text.points[0],24},text.points[0]);
            SetTimer(hwnd,992,10,editAllTextForm);SendMessageW(hwnd,WM_COMMAND,editAllTextCommand,0);KillTimer(hwnd,992);
            check(!inlineEdit,"whole-document command commits active text before applying global format");
            check(allTextFormSeen,"whole-document command opens separate three-field font dialog");
            for(const auto& object:doc.objects)if(object.kind==ObjectKind::Text)check(object.font=="Times New Roman"&&object.fontSize==24&&!(object.face&1),"whole-document font applies beyond selected text");
            check(doc.atom(a)->labelFont=="Times New Roman"&&doc.atom(a)->labelSize==24&&!(doc.atom(a)->labelFace.value()&1),"whole-document font updates explicit atom label overrides");
            for(const auto& reaction:doc.reactions)check(reaction.fontFamily=="Times New Roman"&&reaction.captionFontSize==24,"whole-document font updates mechanism captions");
            check(doc.plots[0].fontFamily=="Times New Roman"&&doc.plots[0].legendFontFamily=="Times New Roman"&&doc.plots[0].axisFontSize==24&&doc.plots[0].fontFace==0,"whole-document font updates graph text and legend");
            check(doc.style.lineWidth==style.lineWidth&&doc.bonds[0].lineWidth==std::nullopt&&selection==selected,"whole-document text format preserves bond ink and selection");
            const auto afterAll=toNative(doc);
            check(fromNative(afterAll).style.fontSize==24&&fromCdxml(toCdxml(doc)).plots[0].fontFamily=="Times New Roman","whole-document text format survives save");
            check(history.undo(doc)&&toNative(doc)==beforeAll,"whole-document text format has one undo checkpoint");
            check(history.redo(doc)&&toNative(doc)==afterAll,"whole-document text format supports redo");
            history.undo(doc);allTextFormCancel=true;SetTimer(hwnd,992,10,editAllTextForm);command(editAllTextCommand);KillTimer(hwnd,992);allTextFormCancel=false;
            check(toNative(doc)==beforeAll,"cancel restores whole-document font preview");
            doc={};history.clear();selection.clear();dirty=false;tool=Select;
        }
        const auto initial=toNative(doc);
        shortcut(hwnd,'T',true);
        check(documents.size()==1&&toNative(doc)==initial,"empty reopen history leaves document intact");
        int atom=doc.addAtom({30,40},8);history.checkpoint(doc);doc.atom(atom)->charge=1;
        dirty=true;selection={atom};zoom=2.25;origin={240,180};tool=Double;
        const auto unsaved=toNative(doc);
        shortcut(hwnd,'T');
        check(documents.size()==2&&doc.atoms.empty()&&!dirty,"Ctrl+T opens a clean new tab");
        check(documents[0].dirty&&toNative(documents[0].document)==unsaved,"Ctrl+T preserves unsaved document");
        doc.addAtom({0,0},7);filePath=L"shortcut-saved.cdxml";dirty=false;
        const auto saved=toNative(doc);
        shortcut(hwnd,'W');
        check(documents.size()==1&&toNative(doc)==unsaved,"Ctrl+W closes current tab");
        closeAnswer=IDCANCEL;SetTimer(hwnd,990,10,answerClose);shortcut(hwnd,'W');KillTimer(hwnd,990);
        check(documents.size()==1&&dirty&&toNative(doc)==unsaved,"cancelled close preserves document");
        shortcut(hwnd,'T',true);
        check(documents.size()==2&&toNative(doc)==saved&&filePath==L"shortcut-saved.cdxml"&&!dirty,
              "Ctrl+Shift+T restores last closed tab, not a cancelled close");
        shortcut(hwnd,'T',true);
        check(documents.size()==2,"reopening consumes history without duplicating tabs");
        // Close a saved tab, then the unsaved final tab: restore them in reverse order.
        shortcut(hwnd,'W');closeAnswer=IDNO;SetTimer(hwnd,990,10,answerClose);shortcut(hwnd,'W');KillTimer(hwnd,990);
        check(documents.size()==1&&doc.atoms.empty()&&!dirty,"closing final tab leaves clean document");
        shortcut(hwnd,'T',true);
        check(documents.size()==2&&toNative(doc)==unsaved&&dirty&&filePath.empty(),"reopen restores discarded unsaved contents");
        check(selection==std::vector<int>{atom}&&zoom==2.25&&origin.x==240&&origin.y==180&&tool==Double,
              "reopen restores selection, view and drawing tool");
        check(history.undo(doc)&&doc.atom(atom)->charge==0,"reopen restores undo history");
        check(history.redo(doc)&&toNative(doc)==unsaved,"reopen restores redo history");
        shortcut(hwnd,'T',true);
        check(documents.size()==3&&toNative(doc)==saved,"repeated reopen follows reverse close order");
        shortcut(hwnd,'T',false,true);shortcut(hwnd,'T',true,true);
        check(documents.size()==3&&toNative(doc)==saved,"Ctrl+Alt+T combinations do not open tabs");
        isolatedStructureEditing=true;shortcut(hwnd,'T');shortcut(hwnd,'T',true);isolatedStructureEditing=false;
        check(documents.size()==3&&toNative(doc)==saved,"independent structure editor cannot switch documents");
        // Text editing must commit before either document shortcut changes tabs.
        tool=Text;beginInline({}, {400,300});check(inlineEdit!=nullptr,"start inline text");
        SetWindowTextW(inlineEdit,L"Committed text");shortcut(inlineEdit,'T');
        check(!inlineEdit&&documents.size()==4&&documents[2].document.objects.back().text=="Committed text",
              "Ctrl+T commits inline text and opens new tab");
        shortcut(hwnd,'W');
        tool=Text;beginInline({}, {500,350});check(inlineEdit!=nullptr,"start second inline text");
        SetWindowTextW(inlineEdit,L"Before reopening");shortcut(inlineEdit,'T',true);
        check(!inlineEdit&&documents.size()==4&&documents[2].document.objects.back().text=="Before reopening",
              "Ctrl+Shift+T commits inline text and restores closed tab");
        check(GetMenuState(GetMenu(hwnd),reopenClosedDocumentCommand,MF_BYCOMMAND)!=UINT(-1),"file menu exposes reopen command");
        shortcut(hwnd,'W');SendMessageW(hwnd,WM_COMMAND,reopenClosedDocumentCommand,0);
        check(documents.size()==4&&doc.atoms.empty(),"reopen menu uses the same command as the shortcut");
        for(int i=0;i<21;++i){
            newDocumentTab();int marker=doc.addAtom({0,0});doc.atom(marker)->charge=i;dirty=false;
            shortcut(hwnd,'W');
        }
        for(int i=20;i>=1;--i){
            shortcut(hwnd,'T',true);
            check(doc.atoms.size()==1&&doc.atoms[0].charge==i,"bounded history preserves reverse close order");
        }
        auto count=documents.size();shortcut(hwnd,'T',true);
        check(documents.size()==count,"only twenty most recent closed documents are retained");
        std::cout<<"Document shortcut regression tests passed\n";
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';result=1;}
    if(hwnd)DestroyWindow(hwnd);imageCache.clear();appearance::shutdown();
    Gdiplus::GdiplusShutdown(token);OleUninitialize();return result;
}
