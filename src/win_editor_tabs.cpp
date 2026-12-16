#include "win_button_help.h"
#include "win_dialogs.h"
#include "win_editor_chrome.h"
#include "win_editor_files.h"
#include "win_editor_images.h"
#include "win_editor_plot.h"
#include "win_plot_manager.h"
#include "win_editor_pointer.h"
#include "win_editor_reaction.h"
#include "win_editor_render.h"
#include "win_editor_state.h"
#include "win_editor_tabs.h"
#include "win_editor_text.h"
#include "cdxml.h"
#include "office.h"
#include "win_projects.h"
#include "win_storage.h"
#include "win_recovery.h"
#include <memory>
#include "win_theme.h"
#include "win_ui.h"
#include <commctrl.h>
#include <windowsx.h>

namespace yd::editor {

HWND documentTabs=nullptr;HFONT tabFont=nullptr;bool officeDocument=false;
std::vector<DocumentTab> documents;size_t activeDocument=0;
namespace {
std::vector<DocumentTab> closedDocuments;
constexpr size_t closedDocumentLimit=20;
constexpr auto recentKey=L"Software\\YoungDraw\\RecentDocuments";
std::vector<std::wstring> recentDocuments(){
    std::vector<std::wstring> files;
    for(int i=0;i<5;++i){
        wchar_t path[32768]{};DWORD bytes=sizeof(path);
        const auto name=std::to_wstring(i);
        if(RegGetValueW(HKEY_CURRENT_USER,recentKey,name.c_str(),RRF_RT_REG_SZ,nullptr,path,&bytes)==ERROR_SUCCESS)
            files.emplace_back(path);
    }
    return files;
}
void rememberDocument(const std::wstring& path){
    if(path.empty()||isolatedStructureEditing)return;
    std::error_code error;
    const auto full=fs::absolute(path,error).lexically_normal().wstring();
    if(error)return;
    auto files=recentDocuments();
    files.erase(std::remove_if(files.begin(),files.end(),[&](const auto& old){return !_wcsicmp(old.c_str(),full.c_str());}),files.end());
    files.insert(files.begin(),full);
    for(size_t i=0;i<std::min(files.size(),size_t(5));++i){
        const auto name=std::to_wstring(i);
        RegSetKeyValueW(HKEY_CURRENT_USER,recentKey,name.c_str(),REG_SZ,files[i].c_str(),DWORD((files[i].size()+1)*sizeof(wchar_t)));
    }
}
}
namespace {
std::unique_ptr<recovery::Session> recoverySession;
}
void snapshotRecovery(){
    if(!recoverySession||drawing||dragging||boxing||panning||inlineEdit||mechanismConnectionDrag)return;
    try{
        std::vector<recovery::Snapshot> snapshots;
        for(size_t i=0;i<documents.size();++i){
            if(i==activeDocument){if(dirty)snapshots.push_back({filePath,doc});}
            else if(documents[i].dirty)snapshots.push_back({documents[i].path,documents[i].document});
        }
        recoverySession->save(snapshots);
    }catch(const std::exception&){status=L"자동 복구 저장 실패 · Ctrl+S로 문서를 저장하세요.";repaintOnly();}
}
void startRecovery(){
    if(isolatedStructureEditing)return;
    try{
        const auto root=projects::root().parent_path()/L"Recovery";
        recoverySession=std::make_unique<recovery::Session>(root);
        for(const auto& entry:recovery::abandoned(root)){
            WIN32_FILE_ATTRIBUTE_DATA data{};
            std::wstring when;
            if(GetFileAttributesExW(entry.file.c_str(),GetFileExInfoStandard,&data)){
                FILETIME local{};SYSTEMTIME stamp{};
                if(FileTimeToLocalFileTime(&data.ftLastWriteTime,&local)&&FileTimeToSystemTime(&local,&stamp)){
                    wchar_t timeText[64]{};
                    swprintf_s(timeText,L"\n복구본 저장 시각  %04d-%02d-%02d %02d:%02d",stamp.wYear,stamp.wMonth,stamp.wDay,stamp.wHour,stamp.wMinute);
                    when=timeText;
                }
            }
            bool deferred=false;
            size_t index=0;
            for(const auto& snapshot:entry.documents){
                ++index;
                const auto name=snapshot.path.empty()?L"제목 없음":snapshot.path;
                const auto prompt=std::to_wstring(index)+L" / "+std::to_wstring(entry.documents.size())+L"   "+name+when+
                    L"\n\n새 탭으로 복구하시겠습니까?\n아니요를 선택하면 이 묶음의 복구본을 다음 실행까지 보관합니다.";
                if(appearance::messageBox(win,prompt.c_str(),L"문서 복구",MB_YESNO|MB_ICONQUESTION)!=IDYES){deferred=true;continue;}
                newDocumentTab(snapshot.document);doc=snapshot.document;history.clear();dirty=true;
                status=L"복구한 문서 · "+(snapshot.path.empty()?L"제목 없음":fs::path(snapshot.path).filename().wstring())+L" · 다른 이름으로 저장하세요.";
                storeDocumentTab();title();
            }
            // Publish the recovered copies before retiring the previous snapshot.
            std::vector<recovery::Snapshot> snapshots;
            for(size_t i=0;i<documents.size();++i)if(i==activeDocument?dirty:documents[i].dirty)
                snapshots.push_back({i==activeDocument?filePath:documents[i].path,i==activeDocument?doc:documents[i].document});
            recoverySession->save(snapshots);
            if(!deferred)fs::remove(entry.file);
        }
        SetTimer(win,914,60000,nullptr);
    }catch(const std::exception&){status=L"자동 복구를 시작하지 못했습니다. Ctrl+S로 문서를 저장하세요.";repaintOnly();}
}
void finishRecovery(){
    KillTimer(win,914);
    if(recoverySession){recoverySession->clear();recoverySession.reset();}
}
void showRecent(){
    struct Entry {fs::path path;bool project;fs::file_time_type time;std::wstring title;};
    std::vector<Entry> entries;
    for(const auto& path:recentDocuments()){
        std::error_code error;auto time=fs::last_write_time(path,error);
        if(!error)entries.push_back({path,false,time,fs::path(path).filename().wstring()});
    }
    const auto root=projects::root();
    std::error_code error;
    for(fs::directory_iterator it(root,error),end;!error&&it!=end;it.increment(error)){
        const auto folder=it->path();
        auto time=fs::last_write_time(folder/L"project.ydproject",error);
        if(error){error.clear();continue;}
        try{
            auto project=projects::Project::load(folder);
            for(const auto& item:project.items){
                std::error_code itemError;
                const auto modified=fs::last_write_time(folder/item.file,itemError);
                if(!itemError)time=std::max(time,modified);
            }
            entries.push_back({folder,true,time,project.name});
        }catch(const std::exception&){}
    }
    std::stable_sort(entries.begin(),entries.end(),[](const Entry& a,const Entry& b){return a.time>b.time;});
    if(entries.size()>5)entries.resize(5);
    std::vector<ui::SearchItem> choices;
    for(const auto& entry:entries)choices.push_back({(entry.project?L"프로젝트 · ":L"문서 · ")+entry.title,entry.path.wstring()});
    if(auto chosen=ui::search(win,L"최근 수정한 프로젝트·문서",choices,L"열기",true)){
        const auto& entry=entries[*chosen];
        if(entry.project)manageProjects(entry.path.wstring());
        else{
            for(size_t i=0;i<documents.size();++i){
                const auto& path=i==activeDocument?filePath:documents[i].path;
                if(!path.empty()&&_wcsicmp(fs::absolute(path).lexically_normal().c_str(),entry.path.c_str())==0){
                    switchDocumentTab(i);return;
                }
            }
            newDocumentTab(fromCdxml(readFile(entry.path.wstring())),entry.path.wstring());
        }
    }
}
bool save(bool as){if(officeDocument&&office::editing()&&!as){if(FAILED(office::update()))throw std::runtime_error("Office 문서에 변경 내용을 반영하지 못했습니다.");dirty=false;title();status=L"Office 문서에 변경 내용을 반영했습니다.";redraw();return true;}auto path=filePath;
    if(path.empty()||as||(_wcsicmp(fs::path(path).extension().c_str(),L".cdxml")!=0&&_wcsicmp(fs::path(path).extension().c_str(),L".ydraw")!=0)){
        auto p=fileDialog(true);if(!p)return false;path=*p;
        if(_wcsicmp(fs::path(path).extension().c_str(),L".cdxml")!=0)
            throw std::runtime_error("CDXML 확장자로 저장하세요.");
    }
    writeFile(path,_wcsicmp(fs::path(path).extension().c_str(),L".ydraw")==0?toNative(doc):toCdxml(doc));filePath=path;rememberDocument(filePath);dirty=false;snapshotRecovery();title();status=_wcsicmp(fs::path(path).extension().c_str(),L".ydraw")==0?L"YoungDraw 문서를 저장했습니다.":L"CDXML을 저장했습니다. ChemDraw와 YoungDraw에서 열 수 있습니다.";redraw();return true;}
bool discard(){if(!dirty)return true;int answer=appearance::messageBox(win,L"변경 내용을 저장하시겠습니까?",L"YoungDraw",MB_YESNOCANCEL|MB_ICONQUESTION);return answer==IDNO||(answer==IDYES&&save());}
void storeDocumentTab(){
    if(documents.empty())documents.emplace_back();
    documents[activeDocument]={doc,history,filePath,status,selection,targetContainer,targetSlot,targetAbove,dirty,officeDocument,zoom,origin,tool};
}
void refreshDocumentTabs(){
    if(!documentTabs)return;
    TabCtrl_DeleteAllItems(documentTabs);
    for(size_t i=0;i<documents.size();i++){
        auto path=i==activeDocument?filePath:documents[i].path;
        bool modified=i==activeDocument?dirty:documents[i].dirty;
        auto projectName=projects::displayName(path);
        std::wstring label=(path.empty()?L"제목 없음 "+std::to_wstring(i+1):projectName.empty()?fs::path(path).filename().wstring():projectName)+(modified?L" *":L"")+L"   ×";
        TCITEMW item{};item.mask=TCIF_TEXT;item.pszText=label.data();TabCtrl_InsertItem(documentTabs,int(i),&item);
    }
    TabCtrl_SetCurSel(documentTabs,int(activeDocument));
}
bool switchDocumentTab(size_t index){
    cancelStageCopy();
    mechanismConnecting=mechanismConnectionDrag=false;
    if(index>=documents.size())return false;
    if(!finishInline(true)){TabCtrl_SetCurSel(documentTabs,int(activeDocument));return false;}
    if(index==activeDocument)return true;
    closePlotManager();
    cancel();
    selectedCycleOwner=0;selectedCycleArrow=-1;snapPlot=0;snapStart.reset();storeDocumentTab();activeDocument=index;const auto& next=documents[index];
    doc=next.document;history=next.history;filePath=next.path;status=next.status;selection=next.selection;
    targetContainer=next.target;targetSlot=next.slot;targetAbove=next.above;dirty=next.dirty;officeDocument=next.office;
    zoom=next.zoom;origin=next.origin;tool=next.tool;hoverAtom=hoverBond=0;curveHandle=curveOwner=-1;
    title();redraw();return true;
}
void newDocumentTab(Document document,std::wstring path,bool fromOffice){
    closePlotManager();
    cancelStageCopy();
    selectedCycleOwner=0;selectedCycleArrow=-1;
    snapPlot=0;snapStart.reset();
    if(!finishInline(true))return;
    cancel();
    storeDocumentTab();activeDocument=documents.size();documents.emplace_back();
    doc=std::move(document);history.clear();filePath=std::move(path);rememberDocument(filePath);selection.clear();targetContainer=0;targetSlot=0;targetAbove=false;
    Document beforeUpgrade=doc;normalizeChemicalLabels(doc);bool upgraded=upgradeBondGeometry(doc);upgraded=upgraded||toNative(doc)!=toNative(beforeUpgrade);if(upgraded)history.checkpoint(beforeUpgrade);dirty=upgraded;officeDocument=fromOffice;tool=Select;hoverAtom=hoverBond=0;status=upgraded?L"벤젠 75%·벤질 연결 길이 기준을 적용했습니다. 저장하면 새 기준이 유지됩니다.":L"새 문서 탭 · Ctrl+Tab: 다음 탭 · Ctrl+W: 현재 탭 닫기";
    fit();storeDocumentTab();title();
}
bool closeDocumentTab(size_t index){
    snapPlot=0;snapStart.reset();
    if(!switchDocumentTab(index)||!discard())return false;
    closePlotManager();
    bool closingOffice=officeDocument&&office::editing();if(closingOffice)office::close();
    storeDocumentTab();
    auto closed=documents[index];
    // Reopened Office documents become independent drawings, never stale OLE sessions.
    if(closed.office){closed.office=false;closed.path.clear();closed.dirty=true;}
    closedDocuments.push_back(std::move(closed));
    if(closedDocuments.size()>closedDocumentLimit)closedDocuments.erase(closedDocuments.begin());
    documents.erase(documents.begin()+index);
    if(documents.empty()){documents.emplace_back();activeDocument=0;doc={};history.clear();filePath.clear();selection.clear();targetContainer=0;targetSlot=0;targetAbove=false;dirty=officeDocument=false;tool=Select;fit();storeDocumentTab();title();}
    else {activeDocument=std::min(index,documents.size()-1);auto next=documents[activeDocument];
        // The active globals still describe the removed tab; restore without saving them.
        doc=next.document;history=next.history;filePath=next.path;status=next.status;selection=next.selection;targetContainer=next.target;targetSlot=next.slot;targetAbove=next.above;dirty=next.dirty;officeDocument=next.office;zoom=next.zoom;origin=next.origin;tool=next.tool;hoverAtom=hoverBond=0;title();redraw();}
    snapshotRecovery();
    if(closingOffice)ShowWindow(win,SW_SHOW);
    return true;
}
bool reopenClosedDocumentTab(){
    if(isolatedStructureEditing)return false;
    if(closedDocuments.empty()){
        status=L"다시 열 수 있는 최근에 닫은 탭이 없습니다.";repaintOnly();return false;
    }
    if(!finishInline(true))return false;
    storeDocumentTab();
    documents.push_back(closedDocuments.back());
    if(!switchDocumentTab(documents.size()-1)){documents.pop_back();return false;}
    closedDocuments.pop_back();
    snapshotRecovery();
    return true;
}
bool closeAllDocuments(){
    size_t initial=activeDocument;
    for(size_t i=0;i<documents.size();i++){if(!switchDocumentTab(i)||!discard())return false;storeDocumentTab();}
    switchDocumentTab(initial);return true;
}
void manageProjects(const std::wstring& initial){
    if(!finishInline(true))return;
    projects::Callbacks callbacks;
    callbacks.blank=toCdxml(Document{});
    callbacks.current=[]()->std::optional<std::pair<std::wstring,std::string>>{
        if(!finishInline(true))return {};
        auto name=projects::displayName(filePath);if(name.empty())name=filePath.empty()?L"새 구조":fs::path(filePath).stem().wstring();
        return std::make_pair(name,toCdxml(doc));
    };
    callbacks.open=[](const std::wstring& source){
        bool isImage=projects::image(source);auto path=isImage?projects::imageDrawing(source).wstring():source;
        for(size_t i=0;i<documents.size();i++){
            auto current=i==activeDocument?filePath:documents[i].path;
            if(!current.empty()&&_wcsicmp(fs::absolute(current).lexically_normal().c_str(),fs::absolute(isImage?source+L".cdxml":path).lexically_normal().c_str())==0){switchDocumentTab(i);return;}
        }
        auto imported=isImage&&!fs::exists(path)?imageDocument(readFile(source)):fromCdxml(readFile(path));
        newDocumentTab(std::move(imported),path);
        if(isImage){filePath=source+L".cdxml";status=L"이미지 원본은 보관됩니다. 수정 후 Ctrl+S를 누르면 프로젝트 안에 편집 문서를 저장합니다.";if(!fs::exists(path))dirty=true;}
        else if(!doc.importWarnings.empty())appearance::messageBox(win,L"일부 CDXML 객체는 표시·편집되지 않을 수 있습니다. 지원하지 않는 XML은 CDXML 저장 시 보존됩니다.",L"CDXML 열기",MB_OK|MB_ICONINFORMATION);
        title();redraw();
    };
    callbacks.close=[](const std::vector<std::wstring>& paths){
        for(size_t i=documents.size();i-->0;){auto path=i==activeDocument?filePath:documents[i].path;bool found=false;
            for(auto& source:paths)if(_wcsicmp(path.c_str(),source.c_str())==0||(projects::image(source)&&(_wcsicmp(path.c_str(),(source+L".cdxml").c_str())==0||_wcsicmp(path.c_str(),(source+L".ydraw").c_str())==0))){found=true;break;}
            if(found&&!closeDocumentTab(i))return false;
        }return true;
    };
    callbacks.preview=[](HDC dc,const RECT& area,const std::wstring& source){
        auto drawing=projects::imageDrawing(source);
        auto path=projects::image(source)&&fs::exists(drawing)?drawing.wstring():source;
        auto document=projects::image(path)?imageDocument(readFile(path)):fromCdxml(readFile(path));
        normalizeChemicalLabels(document);auto sc=makeScene(document,measure);auto b=sc.bounds;
        double scale=std::min(double(area.right-area.left-24)/std::max(1.,b.w),double(area.bottom-area.top-24)/std::max(1.,b.h));
        Graphics g(dc);g.SetClip(Gdiplus::Rect(area.left,area.top,area.right-area.left,area.bottom-area.top));g.SetSmoothingMode(SmoothingModeHighQuality);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.TranslateTransform(float(area.left+(area.right-area.left-b.w*scale)/2-b.x*scale),float(area.top+(area.bottom-area.top-b.h*scale)/2-b.y*scale));g.ScaleTransform(float(scale),float(scale));render(g,sc,false,true);
    };
    callbacks.writePng=[](const fs::path& drawing,const fs::path& png){
        auto document=fromCdxml(readFile(drawing.wstring()));
        normalizeChemicalLabels(document);
        writePreview(png.wstring(),document,true);
    };
    callbacks.saveForExport=[](const fs::path& folder){
        const auto initial=activeDocument;
        try{
            for(size_t i=0;i<documents.size();++i){
                const auto path=i==activeDocument?filePath:documents[i].path;
                if(!path.empty()&&_wcsicmp(fs::absolute(fs::path(path).parent_path()).lexically_normal().c_str(),fs::absolute(folder).lexically_normal().c_str())==0){
                    if(!switchDocumentTab(i)||(dirty&&!save())){switchDocumentTab(initial);return false;}
                }
            }
        }catch(...){switchDocumentTab(initial);throw;}
        switchDocumentTab(initial);return true;
    };
    projects::manage(win,callbacks,initial);title();redraw();
}
Document officeCurrentDocument(){
    if(officeDocument)return doc;
    for(auto& tab:documents)if(tab.office)return tab.document;
    return doc;
}
LRESULT CALLBACK documentTabProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR){
    if(msg==WM_NOTIFY&&reinterpret_cast<NMHDR*>(lp)->code==TTN_GETDISPINFOW){
        POINT point{};GetCursorPos(&point);ScreenToClient(hwnd,&point);
        TCHITTESTINFO hit{point,0};
        const int i=TabCtrl_HitTest(hwnd,&hit);
        static std::wstring label;
        label.clear();
        if(i>=0&&size_t(i)<documents.size()){
            const auto& path=size_t(i)==activeDocument?filePath:documents[i].path;
            label=path.empty()?L"제목 없음":fs::path(path).filename().wstring()+L"\n"+fs::absolute(path).wstring();
        }
        reinterpret_cast<NMTTDISPINFOW*>(lp)->lpszText=label.data();
        return 0;
    }
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_MOUSEMOVE){TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,hwnd,0};TrackMouseEvent(&tracking);InvalidateRect(hwnd,nullptr,FALSE);}
    if(msg==WM_MOUSELEAVE)InvalidateRect(hwnd,nullptr,FALSE);
    if(msg==WM_PAINT){
        PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);RECT client{};GetClientRect(hwnd,&client);
        Bitmap buffer(std::max(1L,client.right),std::max(1L,client.bottom),PixelFormat32bppARGB);Graphics g(&buffer);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        const auto& p=appearance::palette();g.Clear(p.chrome);POINT cursor{};GetCursorPos(&cursor);ScreenToClient(hwnd,&cursor);
        for(int i=0;i<TabCtrl_GetItemCount(hwnd);i++){RECT r{};if(!TabCtrl_GetItemRect(hwnd,i,&r))continue;bool selected=i==TabCtrl_GetCurSel(hwnd),hovered=PtInRect(&r,cursor)!=FALSE;
            RectF box(float(r.left+2),2.f,float(r.right-r.left-4),float(client.bottom-4));appearance::rounded(g,box,6,selected?p.raised:hovered?p.hover:p.chrome);
            if(selected)appearance::rounded(g,{box.X+12,box.GetBottom()-3,box.Width-24,2},1,p.accent);
            wchar_t label[512]{};TCITEMW item{};item.mask=TCIF_TEXT;item.pszText=label;item.cchTextMax=512;TabCtrl_GetItem(hwnd,i,&item);std::wstring name(label);auto close=name.rfind(L"   ×");if(close!=std::wstring::npos)name.resize(close);
            auto saved=g.Save();g.SetClip(RectF(box.X+10,box.Y,box.Width-34,box.Height));text(g,name,box.X+10,box.Y+6,12,selected?p.text:p.muted,selected);g.Restore(saved);
            Pen cross(hovered?p.text:p.muted,1.2f);float x=float(r.right-14),y=float(client.bottom)/2;g.DrawLine(&cross,x-3,y-3,x+3,y+3);g.DrawLine(&cross,x-3,y+3,x+3,y-3);
        }
        Graphics out(dc);ui::presentPixels(out,buffer);EndPaint(hwnd,&ps);std::vector<ui::HelpRegion> help;for(int i=0;i<TabCtrl_GetItemCount(hwnd);i++){RECT r{};if(!TabCtrl_GetItemRect(hwnd,i,&r))continue;RECT close=r;close.left=std::max(r.left,r.right-24);r.right=close.left;help.push_back({UINT_PTR(2*i+1),r,L"이 문서 탭으로 전환합니다. 다른 문서의 변경 내용은 유지됩니다."});help.push_back({UINT_PTR(2*i+2),close,L"이 문서 탭을 닫습니다. 저장하지 않은 변경이 있으면 저장 여부를 확인합니다."});}ui::setRegionHelp(hwnd,help);return 0;
    }
    if(msg==WM_LBUTTONUP){TCHITTESTINFO hit{{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)},0};int index=TabCtrl_HitTest(hwnd,&hit);RECT r{};
        if(index>=0&&TabCtrl_GetItemRect(hwnd,index,&r)&&hit.pt.x>=r.right-24){PostMessageW(win,WM_APP+3,index,0);return 0;}}
    return DefSubclassProc(hwnd,msg,wp,lp);
}
void createDocumentTabs(){
    if(isolatedStructureEditing){storeDocumentTab();return;}
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_TAB_CLASSES};InitCommonControlsEx(&controls);
    documentTabs=CreateWindowExW(0,WC_TABCONTROLW,L"",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|TCS_FOCUSNEVER|TCS_TOOLTIPS, left,89,ww-left-right,30,win,(HMENU)950,GetModuleHandleW(nullptr),nullptr);
    tabFont=CreateFontW(-14,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,ui::interfaceFont());
    SendMessageW(documentTabs,WM_SETFONT,(WPARAM)tabFont,TRUE);SetWindowSubclass(documentTabs,documentTabProc,1,0);
    TabCtrl_SetPadding(documentTabs,20,5);
    rememberDocument(filePath);storeDocumentTab();refreshDocumentTabs();
}

} // namespace yd::editor
