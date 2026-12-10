#include "win_button_help.h"
#include "win_mechanism_editor.h"
#include "win_editor_state.h"
#include "win_editor_files.h"
#include "win_editor_structure.h"
#include "mechanism_data.h"
#include "cdxml.h"
#include "win_theme.h"
#include <commctrl.h>
#include <windowsx.h>
#include <iostream>
#include <fstream>
#include <stdexcept>
using namespace yd;using namespace yd::editor;
namespace {
int phase=0,tick=0,drawCalls=0;std::string failure;
void check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
void command(HWND window,int id){SendMessageW(window,WM_COMMAND,MAKEWPARAM(id,BN_CLICKED),0);}
int stageCount(HWND list){int count=0;for(int i=0;i<int(SendMessageW(list,LB_GETCOUNT,0,0));++i)if(int(SendMessageW(list,LB_GETITEMDATA,i,0))>0)++count;return count;}
void select(HWND editor,int row){auto list=GetDlgItem(editor,20);for(int i=0;i<int(SendMessageW(list,LB_GETCOUNT,0,0));++i)if(int(SendMessageW(list,LB_GETITEMDATA,i,0))==row+1){row=i;break;}SendDlgItemMessageW(editor,20,LB_SETCURSEL,row,0);SendMessageW(editor,WM_COMMAND,MAKEWPARAM(20,LBN_SELCHANGE),0);}
RECT childRect(HWND editor,int id){RECT r{};GetWindowRect(GetDlgItem(editor,id),&r);MapWindowPoints(nullptr,editor,(POINT*)&r,2);return r;}
void saveEditor(HWND editor,const wchar_t* path){
    RECT bounds{};GetWindowRect(editor,&bounds);Gdiplus::Bitmap bitmap(bounds.right-bounds.left,bounds.bottom-bounds.top,PixelFormat32bppARGB);
    {Gdiplus::Graphics graphics(&bitmap);auto dc=graphics.GetHDC();SendMessageW(editor,WM_PRINT,(WPARAM)dc,PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);graphics.ReleaseHDC(dc);}
    CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};check(bitmap.Save(path,&png)==Gdiplus::Ok,"save isolated editor capture");
}
// Render our test window directly: no desktop capture or user-app interaction.
struct Picture {
    Gdiplus::Bitmap bitmap;
    Picture(HWND editor):bitmap(width(editor),height(editor),PixelFormat32bppARGB){Gdiplus::Graphics graphics(&bitmap);auto dc=graphics.GetHDC();SendMessageW(editor,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);graphics.ReleaseHDC(dc);}
    static int width(HWND h){RECT r{};GetClientRect(h,&r);return r.right;}
    static int height(HWND h){RECT r{};GetClientRect(h,&r);return r.bottom;}
    bool teal(int x,int y){Gdiplus::Color c;bitmap.GetPixel(x,y,&c);return c.GetR()<45&&c.GetG()>110&&c.GetG()<165&&c.GetB()>95&&c.GetB()<155;}
    RECT selectedBox(HWND editor){auto banner=childRect(editor,22);for(int y=banner.bottom+12;y<int(bitmap.GetHeight())-100;++y)for(int x=banner.left+12;x<banner.right-12;++x){if(!teal(x,y)||!teal(x+20,y)||!teal(x,y+20)||!teal(x,y+40))continue;int right=x;while(right<int(bitmap.GetWidth())-1&&teal(right,y))++right;int bottom=y;while(bottom<int(bitmap.GetHeight())-1&&teal(x,bottom))++bottom;if(right-x>50&&bottom-y>40)return {x,y,right,bottom};}throw std::runtime_error("selected picture frame is fully visible");}
    POINT selectedFrame(HWND editor){auto box=selectedBox(editor);return {(box.left+box.right)/2,(box.top+box.bottom)/2};}
    std::vector<POINT> pluses(HWND editor){std::vector<POINT> result;auto banner=childRect(editor,22);for(int y=banner.bottom+18;y<int(bitmap.GetHeight())-72;++y)for(int x=banner.left+12;x<banner.right-12;++x){if(!teal(x,y)||!teal(x-3,y)||!teal(x+3,y)||!teal(x,y-3)||!teal(x,y+3)||teal(x+3,y+3)||!teal(x-9,y)||!teal(x+9,y))continue;if(std::none_of(result.begin(),result.end(),[&](POINT p){return std::abs(p.x-x)<10&&std::abs(p.y-y)<10;}))result.push_back({x,y});}return result;}
};
void CALLBACK fillMetadata(HWND editor,UINT,UINT_PTR timer,DWORD){
    HWND form=nullptr;while((form=FindWindowExW(nullptr,form,L"YoungDrawForm",nullptr)))if(GetWindow(form,GW_OWNER)==editor)break;
    if(!form)return;KillTimer(editor,timer);
    const wchar_t* values[]={L"Branch point",L"-7.5",L"New intermediate",L"-12.8",L"TS-branch",L"18.4"};
    for(int i=0;i<6;i++)SetDlgItemTextW(form,100+i,values[i]);PostMessageW(form,WM_COMMAND,IDOK,0);
}
void CALLBACK chooseEnergy(HWND editor,UINT,UINT_PTR timer,DWORD){
    HWND form=nullptr;while((form=FindWindowExW(nullptr,form,L"YoungDrawForm",L"에너지 표기·단위")))if(GetWindow(form,GW_OWNER)==editor)break;if(!form)return;KillTimer(editor,timer);std::cerr<<"Energy dialog found\n";
    SendDlgItemMessageW(form,20002,BM_CLICK,0,0);std::cerr<<"Energy preset clicked\n";SetDlgItemTextW(form,101,L"eV");PostMessageW(form,WM_COMMAND,IDOK,0);std::cerr<<"Energy apply posted\n";
}
void CALLBACK fillCaption(HWND editor,UINT,UINT_PTR timer,DWORD){
    HWND form=nullptr;while((form=FindWindowExW(nullptr,form,L"YoungDrawForm",nullptr)))if(GetWindow(form,GW_OWNER)==editor)break;
    if(!form)return;KillTimer(editor,timer);SetDlgItemTextW(form,100,L"Edited caption");PostMessageW(form,WM_COMMAND,IDOK,0);
}
void addBranch(HWND editor){SetTimer(editor,2,20,fillMetadata);command(editor,33);}
void CALLBACK drive(HWND owner,UINT,UINT_PTR timer,DWORD){
    HWND editor=nullptr;while((editor=FindWindowExW(nullptr,editor,L"YoungDrawMechanismEditor",nullptr))){DWORD pid=0;GetWindowThreadProcessId(editor,&pid);if(pid==GetCurrentProcessId()&&GetWindow(editor,GW_OWNER)==owner)break;}
    if(!editor)return;
    // Stop this timer before entering a nested metadata dialog.
    KillTimer(owner,timer);
    try{
        std::cerr<<"Mechanism UI phase "<<phase<<" tick "<<tick<<"\n";
        auto list=GetDlgItem(editor,20);
        for(int id:{30,31,32,33,34,35,40,41,42,43,44,45,60,61,62,63,64,65,66,69,90,91,70,71,72,IDOK,IDCANCEL})check(ui::hasButtonHelp(GetDlgItem(editor,id)),"all mechanism buttons have descriptive tooltip registration");
        check(childRect(editor,60).left>childRect(editor,22).right,"mechanism tools occupy their own right sidebar");
        command(editor,71);check(IsWindowVisible(GetDlgItem(editor,34))&&!IsWindowVisible(GetDlgItem(editor,60)),"layout tab groups its controls");command(editor,72);check(IsWindowVisible(GetDlgItem(editor,40)),"view tab groups preview controls");command(editor,70);
        if(phase==13){
            select(editor,2);SetTimer(editor,2,20,fillMetadata);command(editor,69);
            select(editor,3);Picture frame(editor);auto box=frame.selectedBox(editor);
            POINT left{box.left-20,(box.top+box.bottom)/2};auto pluses=frame.pluses(editor);
            check(std::any_of(pluses.begin(),pluses.end(),[&](POINT p){return std::abs(p.x-left.x)<3&&std::abs(p.y-left.y)<3;}),"downward stage exposes an actual left-side plus");
            SetTimer(editor,2,20,fillMetadata);SendMessageW(editor,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(left.x,left.y));
            check(stageCount(list)==5,"left plus creates the next stage without dragging");
            select(editor,4);SetTimer(editor,2,20,fillMetadata);command(editor,69);
            select(editor,5);SetTimer(editor,2,20,fillMetadata);command(editor,91);
            command(editor,42);check(stageCount(list)==6,"right addition can be undone");command(editor,43);saveEditor(editor,L"mechanism-zigzag.png");
            PostMessageW(editor,WM_COMMAND,IDOK,0);return;
        }
        if(phase==15){
            select(editor,0);Picture frame(editor);auto box=frame.selectedBox(editor);auto source=mechanismDemo();auto& r=source.reactions.front();makeMechanismGraph(r);r.links[0].structureSpace=true;optimizeMechanism(source,{r.id},false);
            double scale=double(box.right-box.left)/r.slotWidth;auto origin=Vec{double(box.left+box.right)/2,double(box.top+box.bottom)/2}-reactionSlot(r,0)*scale;
            auto point=mechanismStructureCenter(r,0,source.style,r.slotWidth,r.slotHeight)*scale+origin;
            SendMessageW(editor,WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(int(point.x),int(point.y)));
            PostMessageW(editor,WM_COMMAND,IDOK,0);return;
        }
        if(phase==14){
            SendMessageW(list,LB_SETCURSEL,1,0);SendMessageW(editor,WM_COMMAND,MAKEWPARAM(20,LBN_SELCHANGE),0);
            check(IsWindowVisible(GetDlgItem(editor,92)),"TS space is an optional control on a selected connection");
            SendDlgItemMessageW(editor,92,BM_SETCHECK,BST_CHECKED,0);command(editor,92);
            check(SendDlgItemMessageW(editor,92,BM_GETCHECK,0,0)==BST_CHECKED,"TS space is enabled");saveEditor(editor,L"mechanism-ts-space.png");
            PostMessageW(editor,WM_COMMAND,IDOK,0);return;
        }
        if(phase==10){
            select(editor,2);check(IsWindowVisible(GetDlgItem(editor,69))&&IsWindowEnabled(GetDlgItem(editor,69)),"downward continuation is directly available");
            SetTimer(editor,2,20,fillMetadata);command(editor,69);check(stageCount(list)==4,"downward continuation creates exactly one stage");
            command(editor,42);check(stageCount(list)==3,"downward continuation undoes in one action");command(editor,43);
            SendDlgItemMessageW(editor,68,CB_SETCURSEL,1,0);SendMessageW(editor,WM_COMMAND,MAKEWPARAM(68,CBN_SELCHANGE),0);
            RECT outer{};GetWindowRect(editor,&outer);Gdiplus::Bitmap full(outer.right-outer.left,outer.bottom-outer.top,PixelFormat32bppARGB);{Gdiplus::Graphics graphics(&full);auto dc=graphics.GetHDC();SendMessageW(editor,WM_PRINT,(WPARAM)dc,PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);graphics.ReleaseHDC(dc);}
            CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};full.Save(L"mechanism-workflow.png",&png);
            PostMessageW(editor,WM_COMMAND,IDOK,0);return;
        }
        if(phase==11||phase==12){
            select(editor,0);Picture frame(editor);auto box=frame.selectedBox(editor);auto source=mechanismDemo();auto& r=source.reactions.front();
            double scale=double(box.right-box.left)/r.slotWidth;auto origin=Vec{double(box.left+box.right)/2,double(box.top+box.bottom)/2}-reactionSlot(r,0)*scale;
            auto scene=makeScene(source,measure);bool clicked=false;
            for(const auto& item:scene.items)if(item.owner==r.id&&item.type==Primitive::Text&&item.textIndex==0&&item.textRole==(phase==11?1:2)&&!item.text.empty()){
                auto at=(item.points.front()+Vec{measure(item.text,item.fontSize,item.font,item.face)*.5,item.fontSize*.5})*scale+origin;
                SetTimer(editor,900,20,fillCaption);SendMessageW(editor,WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(int(at.x),int(at.y)));KillTimer(editor,900);clicked=true;break;
            }
            check(clicked,"rendered name and Step captions are directly addressable");PostMessageW(editor,WM_COMMAND,IDOK,0);return;
        }
        if(phase==8){
            check(IsWindowVisible(GetDlgItem(editor,67))&&childRect(editor,67).right<childRect(editor,22).left,"energy notation is an icon on the left sidebar");
            std::cerr<<"Opening energy settings\n";SetTimer(editor,905,10,chooseEnergy);command(editor,67);KillTimer(editor,905);std::cerr<<"Energy settings returned\n";
            select(editor,0);Picture beforePan(editor);const auto beforeBox=beforePan.selectedBox(editor);const int x=(beforeBox.left+beforeBox.right)/2,y=(beforeBox.top+beforeBox.bottom)/2;
            SendMessageW(editor,WM_RBUTTONDOWN,MK_RBUTTON,MAKELPARAM(x,y));SendMessageW(editor,WM_MOUSEMOVE,MK_RBUTTON,MAKELPARAM(x+24,y+18));SendMessageW(editor,WM_RBUTTONUP,0,MAKELPARAM(x+24,y+18));
            Picture afterPan(editor);const auto afterBox=afterPan.selectedBox(editor);check(std::abs(afterBox.left-beforeBox.left-24)<=1&&std::abs(afterBox.top-beforeBox.top-18)<=1,"right drag pans the mechanism view without moving its structure");
            PostMessageW(editor,WM_COMMAND,IDOK,0);return;
        }
        if(phase==9){
            const int connection=int(SendMessageW(list,LB_GETCOUNT,0,0))-2; // The final branch connection precedes its target structure.
            SendMessageW(list,LB_SETCURSEL,connection,0);SendMessageW(editor,WM_COMMAND,MAKEWPARAM(20,LBN_SELCHANGE),0);
            check(IsWindowEnabled(GetDlgItem(editor,60))&&IsWindowVisible(GetDlgItem(editor,87)),"selected TS supports optional structure entry and a branch name");
            SetDlgItemTextW(editor,87,L"Test branch");SendDlgItemMessageW(editor,15,CB_SETCURSEL,2,0);SendMessageW(editor,WM_COMMAND,MAKEWPARAM(15,CBN_SELCHANGE),0);
            command(editor,60);PostMessageW(editor,WM_COMMAND,IDOK,0);return;
        }
        if(phase==2){
            check(!IsWindowEnabled(GetDlgItem(editor,33)),"cycle branch action starts disabled");
            Picture picture(editor);auto pluses=picture.pluses(editor);
            check(pluses.size()==3,"cycle exposes only its three supported stage plus buttons, no TS plus");
            SetTimer(editor,2,20,fillMetadata);SendMessageW(editor,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(pluses[0].x,pluses[0].y));
            check(stageCount(list)==4,"clicking actual cycle plus adds a stage without invalid errors");
            check(IsWindowEnabled(GetDlgItem(editor,33)),"selected cycle stage enables external branching");
            PostMessageW(editor,WM_COMMAND,IDOK,0);return;
        }
        if(phase==5||phase==6){
            select(editor,0);Picture frame(editor);auto box=frame.selectedBox(editor);auto source=mechanismDemo();if(phase==5)source.reactions[0].cyclic=true;
            auto& r=source.reactions[0];double scale=double(box.right-box.left)/r.slotWidth;auto origin=Vec{double(box.left+box.right)/2,double(box.top+box.bottom)/2}-reactionSlot(r,0)*scale;
            auto scene=makeScene(source,measure);bool clicked=false;
            for(const auto& item:scene.items)if(item.owner==r.id&&item.reactionArrow==0&&(item.type==Primitive::Line||item.type==Primitive::Bezier)){
                Vec at=item.type==Primitive::Bezier?item.points[0]*.125+item.points[1]*.375+item.points[2]*.375+item.points[3]*.125:(item.points.front()+item.points.back())*.5;auto point=at*scale+origin;
                SendMessageW(editor,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(int(point.x),int(point.y)));SendMessageW(editor,WM_LBUTTONUP,0,MAKELPARAM(int(point.x),int(point.y)));clicked=true;break;
            }
            check(clicked&&IsWindowEnabled(GetDlgItem(editor,15)),"clicking an actual connection enables its individual arrow style");
            check(!IsWindowEnabled(GetDlgItem(editor,33)),"selecting a TS connection never enables branching");
            SendDlgItemMessageW(editor,15,CB_SETCURSEL,1,0);SendMessageW(editor,WM_COMMAND,MAKEWPARAM(15,CBN_SELCHANGE),0);
            if(phase==5){select(editor,0);check(IsWindowEnabled(GetDlgItem(editor,33)),"cycle stage supports external branches");addBranch(editor);
                check(stageCount(list)==4,"cycle branch adds a single external intermediate");
                SendDlgItemMessageW(editor,64,BM_SETCHECK,BST_UNCHECKED,0);command(editor,64);
                RECT outer{};GetWindowRect(editor,&outer);Gdiplus::Bitmap full(outer.right-outer.left,outer.bottom-outer.top,PixelFormat32bppARGB);{Gdiplus::Graphics graphics(&full);auto dc=graphics.GetHDC();SendMessageW(editor,WM_PRINT,(WPARAM)dc,PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);graphics.ReleaseHDC(dc);}
                CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};full.Save(L"mechanism-editor-ring-branch.png",&png);
                // Owner-drawn buttons must paint every corner in dark themes.
                auto button=GetDlgItem(editor,60);Gdiplus::Bitmap tile(76,54,PixelFormat32bppARGB);{Gdiplus::Graphics graphics(&tile);auto dc=graphics.GetHDC();DRAWITEMSTRUCT item{};item.CtlType=ODT_BUTTON;item.CtlID=60;item.hwndItem=button;item.hDC=dc;item.rcItem={0,0,76,54};SendMessageW(editor,WM_DRAWITEM,60,(LPARAM)&item);graphics.ReleaseHDC(dc);}Gdiplus::Color corner;tile.GetPixel(0,0,&corner);check(corner.GetValue()==appearance::palette().panel.GetValue(),"dark toolbar tiles have no white corner artifacts");
            }
            PostMessageW(editor,WM_COMMAND,IDOK,0);return;
        }
        if(phase==7){
            SendDlgItemMessageW(editor,11,CB_SETCURSEL,6,0);SendMessageW(editor,WM_COMMAND,MAKEWPARAM(11,CBN_SELCHANGE),0);
            check(SendDlgItemMessageW(editor,64,BM_GETCHECK,0,0)==BST_UNCHECKED,"open circular layout explicitly disables its final arrow");
            Picture picture(editor);auto pluses=picture.pluses(editor);check(pluses.size()==3,"open circular layout keeps stage additions available");
            auto last=*std::min_element(pluses.begin(),pluses.end(),[](POINT a,POINT b){return a.x<b.x;});
            SetTimer(editor,2,20,fillMetadata);SendMessageW(editor,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(last.x,last.y));
            check(SendDlgItemMessageW(editor,64,BM_GETCHECK,0,0)==BST_UNCHECKED,"adding after the last circular stage keeps the path open");
            PostMessageW(editor,WM_COMMAND,IDOK,0);return;
        }
        if(phase==3){
            select(editor,0);check(IsWindowEnabled(GetDlgItem(editor,60)),"selected picture frame enables drawing");
            command(editor,60);command(editor,61);command(editor,62);
            check(drawCalls==1,"drawing action invokes independent structure editor once");
            Picture selected(editor);auto center=selected.selectedFrame(editor);SendMessageW(editor,WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(center.x,center.y));
            check(drawCalls==2,"double-clicking a picture frame opens its structure editor");
            select(editor,1);command(editor,60); // Cancel structure editor: preserve this frame.
            check(drawCalls==3,"existing frame can be reopened for editing");
            RECT frame{};GetWindowRect(editor,&frame);Gdiplus::Bitmap full(frame.right-frame.left,frame.bottom-frame.top,PixelFormat32bppARGB);{Gdiplus::Graphics graphics(&full);auto dc=graphics.GetHDC();SendMessageW(editor,WM_PRINT,(WPARAM)dc,PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);graphics.ReleaseHDC(dc);}
            CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};full.Save(L"mechanism-editor-controls.png",&png);
            PostMessageW(editor,WM_COMMAND,IDOK,0);return;
        }
        if(phase==4){
            SetWindowPos(editor,nullptr,0,0,760,620,SWP_NOMOVE|SWP_NOZORDER);
            RECT client{};GetClientRect(editor,&client);
            for(int page:{70,71,72}){command(editor,page);for(int id:{11,13,15,17,19,20,22,30,31,32,33,34,35,40,41,42,43,44,45,60,61,62,63,64,65,66,69,90,91,70,71,72,IDOK,IDCANCEL}){if(!IsWindowVisible(GetDlgItem(editor,id)))continue;auto r=childRect(editor,id);check(r.left>=0&&r.top>=0&&r.right<=client.right&&r.bottom<=client.bottom,"all visible controls on every page remain inside small monitor window");}}
            check(childRect(editor,22).bottom+65<childRect(editor,IDOK).top,"small editor retains usable picture canvas");
            PostMessageW(editor,WM_COMMAND,IDCANCEL,0);return;
        }
        if(tick==0){
            check(stageCount(list)==3,"draft initially lists all three stages");
            check(!IsWindowEnabled(GetDlgItem(editor,60))&&!IsWindowEnabled(GetDlgItem(editor,33)),"drawing and branching require a selected frame");
            Picture picture(editor);check(picture.pluses(editor).size()==5,"linear mechanism exposes left and right stage additions but no TS plus");
            select(editor,0);addBranch(editor);
            check(stageCount(list)==4,"first intermediate can branch in the editor");
            if(phase==1){PostMessageW(editor,WM_COMMAND,IDCANCEL,0);return;}
            SendDlgItemMessageW(editor,17,TBM_SETPOS,TRUE,220);SendMessageW(editor,WM_HSCROLL,TB_LINEUP,(LPARAM)GetDlgItem(editor,17));SendMessageW(editor,WM_HSCROLL,TB_ENDTRACK,(LPARAM)GetDlgItem(editor,17));
            SetDlgItemTextW(editor,13,L"eV");SendMessageW(editor,WM_COMMAND,MAKEWPARAM(13,CBN_EDITCHANGE),0);
            command(editor,42);command(editor,43);command(editor,40);command(editor,40);
            select(editor,3);PostMessageW(editor,WM_KEYDOWN,VK_DELETE,0);tick=1;SetTimer(owner,1,20,drive);return;
        }
        check(stageCount(list)==3,"Delete removes just the selected stage");command(editor,42);
        check(stageCount(list)==4,"local undo restores a removed stage");
        PostMessageW(editor,WM_COMMAND,IDOK,0);
    }catch(const std::exception& e){failure=e.what();PostMessageW(editor,WM_CLOSE,0,0);}
}
std::optional<Document> run(HWND owner,const Document& source,const MechanismEditorCallbacks& callbacks={}){tick=0;SetTimer(owner,1,20,drive);std::cerr<<"Entering mechanism run "<<phase<<"\n";auto result=mechanismEditor(owner,source,source.reactions[0].id,&source,callbacks);std::cerr<<"Finished mechanism run "<<phase<<"\n";check(failure.empty(),failure.c_str());return result;}
}
namespace {
// Exercise the real process, startup ownership and all three closing paths.
// Files stay directly in CTest's existing working directory.
void structureFocusChecks(HWND root,const fs::path& executable){
    const auto input=fs::absolute(L"structure-focus-input.ydraw");
    const auto output=fs::absolute(L"structure-focus-result.ydraw");
    check(!fs::exists(input)&&!fs::exists(output),"focus test fixtures must not replace existing files");
    struct Files {fs::path input,output;~Files(){std::error_code ec;fs::remove(input,ec);fs::remove(output,ec);}} files{input,output};
    Document fragment;fragment.addAtom({0,0},8);
    {std::ofstream file(input,std::ios::binary);file<<toNative(fragment);check(bool(file),"write focus fixture");}
    HWND manager=CreateWindowExW(0,L"STATIC",L"Mechanism structure owner",WS_OVERLAPPEDWINDOW,
        50,50,850,650,root,nullptr,GetModuleHandleW(nullptr),nullptr);
    check(manager!=nullptr,"create nested mechanism owner");
    for(bool nested:{false,true})for(int show:{SW_SHOWNORMAL,SW_SHOWMAXIMIZED})for(int action:{186,187,0}){
        HWND owner=nested?manager:root;
        ShowWindow(root,show);ShowWindow(manager,nested?show:SW_HIDE);SetForegroundWindow(owner);
        const bool foregroundAvailable=GetForegroundWindow()!=nullptr;
        if(nested)EnableWindow(root,FALSE);
        RECT before{};GetWindowRect(owner,&before);const bool maximized=IsZoomed(owner)!=FALSE;
        EnableWindow(owner,FALSE);
        std::wstring command=L"\""+executable.wstring()+L"\" --edit-structure \""+input.wstring()+
            L"\" \""+output.wstring()+L"\" --owner "+std::to_wstring(reinterpret_cast<UINT_PTR>(owner));
        STARTUPINFOW startup{sizeof(startup)};PROCESS_INFORMATION process{};
        check(CreateProcessW(executable.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process)!=FALSE,"start real structure editor");
        CloseHandle(process.hThread);
        HWND editor=nullptr;bool closed=false,owned=false,modal=false;const auto deadline=GetTickCount64()+12000;
        while(WaitForSingleObject(process.hProcess,0)==WAIT_TIMEOUT&&GetTickCount64()<deadline){
            if(!closed){
                HWND candidate=nullptr;
                while((candidate=FindWindowExW(nullptr,candidate,L"YoungDrawWindow",nullptr))){
                    DWORD pid=0;GetWindowThreadProcessId(candidate,&pid);
                    if(pid==process.dwProcessId&&IsWindowVisible(candidate)){editor=candidate;break;}
                }
                if(editor){
                    owned=GetWindow(editor,GW_OWNER)==owner;modal=!IsWindowEnabled(owner);
                    SetForegroundWindow(editor);
                    if(action)PostMessageW(editor,WM_COMMAND,action,0);else PostMessageW(editor,WM_CLOSE,0,0);
                    closed=true;
                }
            }
            MSG message{};while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){
                TranslateMessage(&message);DispatchMessageW(&message);
            }
            MsgWaitForMultipleObjects(1,&process.hProcess,FALSE,20,QS_ALLINPUT);
        }
        // On failure, close only this test's child, never a user application.
        if(WaitForSingleObject(process.hProcess,0)==WAIT_TIMEOUT){
            if(editor)PostMessageW(editor,WM_COMMAND,187,0);
            CloseHandle(process.hProcess);throw std::runtime_error("structure editor focus test timed out");
        }
        DWORD code=1;GetExitCodeProcess(process.hProcess,&code);CloseHandle(process.hProcess);
        check(closed&&owned&&modal,"real structure editor keeps its disabled owner throughout the modal edit");
        check(code==0,"real structure editor exits successfully");
        check(IsWindowEnabled(owner)&&IsWindowVisible(owner)&&!IsIconic(owner),"apply cancel and close keep the owner visible and enabled");
        restoreStructureEditorFocus(owner,owner);
        // A non-input desktop can have no global foreground window. Its own
        // thread's active owner still verifies activation without switching desktops.
        check(GetActiveWindow()==owner,"closing structure editor retains its active owner");
        if(foregroundAvailable)check(GetForegroundWindow()==owner,"closing structure editor returns the foreground directly to its owner");
        RECT after{};GetWindowRect(owner,&after);
        check(EqualRect(&before,&after)&&(IsZoomed(owner)!=FALSE)==maximized,"closing preserves owner bounds and maximized state");
        if(nested)check(!IsWindowEnabled(root)&&!IsIconic(root),"nested close preserves the disabled main window");
        check(fs::exists(output)==(action==186),"only Apply writes the structure result");
        if(action==186){check(toNative(fromNative(readFile(output.wstring())))==toNative(fragment),"Apply preserves structure data");fs::remove(output);}
        EnableWindow(root,TRUE);
    }
    DestroyWindow(manager);ShowWindow(root,SW_HIDE);
    std::cout<<"PASS: 12 real structure editor Apply/Cancel/Close cycles preserve activation, normal/maximized bounds, nested modality and structure data\n";
}
}
int main(int argc,char** argv){
    ULONG_PTR token=0;GdiplusStartupInput start;GdiplusStartup(&token,&start,nullptr);OleInitialize(nullptr);
    INITCOMMONCONTROLSEX common{sizeof(common),ICC_BAR_CLASSES};InitCommonControlsEx(&common);
    HWND owner=CreateWindowExW(0,L"STATIC",L"Mechanism editor regression",WS_OVERLAPPEDWINDOW,0,0,900,750,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    int result=0;
    try{
        wchar_t module[32768]{};GetModuleFileNameW(nullptr,module,32768);
        const auto executable=argc==3?fs::path(argv[2]):fs::path(module).parent_path()/L"YoungDraw.exe";
        if(argc>1&&std::string(argv[1])=="--structure-focus-only"){
            structureFocusChecks(owner,executable);
            DestroyWindow(owner);appearance::shutdown();GdiplusShutdown(token);OleUninitialize();return 0;
        }
        auto source=mechanismDemo();auto before=toNative(source);auto applied=run(owner,source);
        check(applied.has_value(),"draft can be applied");auto& r=applied->reactions[0];
        check(r.slots.size()==4&&r.links.size()==3&&r.links.back().from==0,"branch targets first stage and keeps original connections");
        check(r.slots[0].energy=="-7.5"&&r.slots.back().label=="New intermediate"&&r.slots.back().energy=="-12.8"&&r.above.back()=="TS-branch"&&r.below.back()=="18.4","branch point, new intermediate and TS names and energies survive apply");
        auto scene=makeScene(*applied);for(const auto& label:{"Branch point","-7.5","New intermediate","-12.8","TS-branch","18.4"})check(std::any_of(scene.items.begin(),scene.items.end(),[&](const auto& item){return item.text==label;}),"branch point and TS names/energies are visibly rendered");
        check(r.arrowLength==220&&r.unit=="eV","slider and unit settings survive apply");check(toNative(source)==before,"editor never mutates its source document");
        phase=13;auto zigzag=run(owner,source);check(zigzag&&zigzag->reactions.front().slots.size()==7,"zigzag additions apply");
        for(const auto& saved:{*zigzag,fromNative(toNative(*zigzag)),fromCdxml(toCdxml(*zigzag))}){const auto& r=saved.reactions.front();
            auto down=reactionSlot(r,3),left=reactionSlot(r,4),secondDown=reactionSlot(r,5),right=reactionSlot(r,6);
            check(left.x<down.x&&std::abs(left.y-down.y)<.01&&std::abs(secondDown.x-left.x)<.01&&secondDown.y>left.y&&right.x>secondDown.x&&std::abs(right.y-secondDown.y)<.01,"down-left-down-right remains aligned through save and reopen");
            auto path=mechanismLinkPath(r,3,saved.style);check(path.front().x>path.back().x&&std::abs(path.front().y-path.back().y)<.01,"left connector points horizontally left");
        }
        phase=14;auto space=run(owner,source);check(space&&space->reactions.front().links.front().structureSpace&&space->reactions.front().links.front().members.empty(),"optional TS area starts empty");
        for(const auto& saved:{fromNative(toNative(*space)),fromCdxml(toCdxml(*space))})check(saved.reactions.front().links.front().structureSpace,"empty TS space persists in both formats");
        check(toSvg(makeScene(*space)).find("더블클릭")==std::string::npos,"empty TS placeholder is editor-only");
        phase=10;auto downward=run(owner,source);check(downward.has_value(),"downward edit applies");
        const auto& down=downward->reactions.front();auto a=reactionSlot(down,2),b=reactionSlot(down,3);check(std::abs(a.x-b.x)<.01&&b.y>a.y,"downward continuation stays in the source column");
        auto path=mechanismLinkPath(down,down.links.size()-1,downward->style);check(path.size()==2&&std::abs(path.front().x-path.back().x)<.01,"downward arrow is a straight vertical segment");
        check(down.energySymbol=="ΔE","visible energy kind selector updates the header");
        for(const auto& saved:{fromNative(toNative(*downward)),fromCdxml(toCdxml(*downward))}){const auto& r=saved.reactions.front();check(r.energySymbol=="ΔE"&&std::abs(reactionSlot(r,2).x-reactionSlot(r,3).x)<.01,"energy kind and downward layout round-trip");}
        phase=11;auto named=run(owner,source);check(named&&named->reactions.front().slots.front().label=="Edited caption","double click edits the stage name");
        phase=12;auto stepped=run(owner,source);check(stepped&&stepped->reactions.front().above.front()=="Edited caption","double click edits Step text independently of structure");
        phase=8;auto energy=run(owner,source);check(energy&&energy->reactions.front().energySymbol=="ΔG"&&energy->reactions.front().unit=="eV"&&energy->reactions.front().slots.front().energy==source.reactions.front().slots.front().energy,"delta notation and panning preserve mechanism energy data");
        for(const auto& saved:{fromNative(toNative(*energy)),fromCdxml(toCdxml(*energy))})check(saved.reactions.front().energySymbol=="ΔG","mechanism delta notation persists");
        auto branchSource=source;addMechanismBranch(branchSource.reactions.front(),0);MechanismEditorCallbacks tsCallbacks;tsCallbacks.editStructure=[](const Document& current,HWND)->std::optional<Document>{check(current.atoms.empty(),"a new TS structure starts empty");Document fragment;fragment.addAtom({0,0},8);return fragment;};
        phase=15;auto filledSpace=run(owner,*space,tsCallbacks);check(filledSpace&&!filledSpace->reactions.front().links.front().members.empty(),"double click on the optional empty TS area inserts an editable structure");
        for(const auto& saved:{fromNative(toNative(*filledSpace)),fromCdxml(toCdxml(*filledSpace))})check(!saved.reactions.front().links.front().members.empty(),"TS area contents persist through save and reopen");
        phase=9;auto ts=run(owner,branchSource,tsCallbacks);check(ts&&ts->reactions.front().links.back().name=="Test branch"&&mechanismArrowType(ts->reactions.front(),ts->reactions.front().links.size()-1)==2&&!ts->reactions.front().links.back().members.empty(),"TS structure, branch name and reverse direction apply together");
        for(const auto& saved:{fromNative(toNative(*ts)),fromCdxml(toCdxml(*ts))})check(!saved.reactions.front().links.back().members.empty(),"optional TS structures survive both formats");
        phase=1;auto cancelled=run(owner,source);check(!cancelled&&toNative(source)==before,"Cancel discards all draft mutations");
        auto cycle=source;cycle.reactions[0].cyclic=true;phase=2;auto cycled=run(owner,cycle);
        check(cycled&&cycled->reactions[0].cyclic&&!cycled->reactions[0].explicitConnections()&&cycled->reactions[0].slots.size()==4,"cycle plus preserves cyclic representation and closing arrow");
        auto roundtrip=fromCdxml(toCdxml(*cycled));check(roundtrip.reactions[0].cyclic&&roundtrip.reactions[0].slots.size()==4,"cycle addition round-trips through CDXML");
        phase=7;auto opened=run(owner,cycle);check(opened&&opened->reactions[0].cyclic&&!opened->reactions[0].explicitConnections()&&opened->reactions[0].slots.size()==4&&opened->reactions[0].hiddenArrows==std::vector<int>({3}),"open circular layout remains open after its final stage is extended");
        phase=3;Document fragment;fragment.addAtom({0,0},8);MechanismEditorCallbacks callbacks;
        callbacks.editStructure=[&](const Document& original,HWND editor)->std::optional<Document>{check(GetWindow(editor,GW_OWNER)==owner,"structure editor is owned by draft editor");++drawCalls;if(drawCalls==1)return fragment;check(!original.atoms.empty(),"existing frame contents supplied for structure editing");return {};};
        callbacks.clipboard=[&]()->std::optional<Document>{fragment.atoms[0].element=7;return fragment;};
        callbacks.chooseStructure=[&](HWND)->std::optional<Document>{fragment.atoms[0].element=16;return fragment;};
        auto pictured=run(owner,source,callbacks);check(pictured.has_value(),"draw/paste/file draft applies");
        auto inserted=structureInSlot(*pictured,pictured->reactions[0].id,0);check(inserted.atoms.size()==1&&inserted.atoms[0].element==16,"drawing, clipboard and file imports replace just the selected frame");
        auto untouched=structureInSlot(*pictured,pictured->reactions[0].id,1),expected=structureInSlot(source,source.reactions[0].id,1);
        check(untouched.atoms.size()==expected.atoms.size()&&untouched.bonds.size()==expected.bonds.size(),"cancelling structure editing preserves sibling chemistry");
        check(toNative(source)==before,"all structure operations remain isolated from source");
        phase=4;run(owner,source);
        phase=6;auto mixed=run(owner,source);check(mixed&&mechanismArrowType(mixed->reactions[0],0)==1&&mechanismArrowType(mixed->reactions[0],1)==0,"individual equilibrium editing leaves other connections forward");
        // Registry redirection is process-local: dark rendering never changes user preferences.
        HKEY isolated=nullptr;auto registry=L"Software\\YoungDraw\\MechanismEditorTest-"+std::to_wstring(GetCurrentProcessId());
        check(RegCreateKeyExW(HKEY_CURRENT_USER,registry.c_str(),0,nullptr,REG_OPTION_VOLATILE,KEY_ALL_ACCESS,nullptr,&isolated,nullptr)==ERROR_SUCCESS,"create isolated appearance settings");
        check(RegOverridePredefKey(HKEY_CURRENT_USER,isolated)==ERROR_SUCCESS,"redirect test appearance settings");HKEY look=nullptr;check(RegCreateKeyExW(HKEY_CURRENT_USER,L"Software\\YoungDraw\\Appearance",0,nullptr,REG_OPTION_VOLATILE,KEY_SET_VALUE,nullptr,&look,nullptr)==ERROR_SUCCESS,"create dark appearance key");DWORD theme=5;check(RegSetValueExW(look,L"Theme",0,REG_DWORD,(BYTE*)&theme,sizeof(theme))==ERROR_SUCCESS,"set dark theme");RegCloseKey(look);appearance::load();check(appearance::settings().theme==5,"dark appearance is active during toolbar regression");
        phase=5;auto branched=run(owner,cycle);
        RegOverridePredefKey(HKEY_CURRENT_USER,nullptr);RegCloseKey(isolated);RegDeleteTreeW(HKEY_CURRENT_USER,registry.c_str());
        check(branched&&branched->reactions[0].cycleStages==std::vector<int>({0,1,2})&&branched->reactions[0].links.size()==4,"external branch preserves the three-node circular backbone");
        auto& ring=branched->reactions[0];check(contains(ring.hiddenArrows,2)&&mechanismArrowType(ring,0)==1&&mechanismArrowType(ring,1)==0,"open circular path and individual equilibrium settings coexist with branching");
        std::cout<<"PASS: grouped toolbar, individual equilibrium, open circular path, external cycle branches, cycle plus clicks, supported controls, branch metadata, isolated drawing/paste/file, small display, undo and cancellation\n";
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';result=1;}
    KillTimer(owner,1);DestroyWindow(owner);GdiplusShutdown(token);OleUninitialize();return result;
}
