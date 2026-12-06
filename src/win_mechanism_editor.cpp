#include "win_button_help.h"
#include "win_mechanism_editor.h"
#include "win_editor_render.h"
#include "win_editor_state.h"
#include "win_editor_chrome.h"
#include "win_editor_structure.h"
#include "win_editor_clipboard.h"
#include "win_editor_files.h"
#include "win_editor_images.h"
#include <commdlg.h>
#include "win_dialog_style.h"
#include "win_dialogs.h"
#include "win_ui.h"
#include "mechanism_data.h"
#include "cdxml.h"
#include <commctrl.h>
#include <windowsx.h>
#include <algorithm>

namespace yd::editor {
namespace {
struct Editor {
    Document draft,source;
    MechanismEditorCallbacks callbacks;
    HWND tooltip=nullptr;
    int owner=0,stage=-1,edge=-1,connectFrom=-1,dragStage=-1,toolPage=0;
    bool comparing=false,connecting=false,updating=false,accepted=false,lengthGesture=false;
    int propertyGesture=0;
    bool propertyInvalid=false,lengthInvalid=false;
    HWND window=nullptr,list=nullptr,message=nullptr;
    HFONT font=nullptr;
    ui::DialogColors colors;
    RECT canvas{};
    std::vector<std::pair<int,int>> listTargets;bool rightDragging=false;Vec panDown,panOffset;
    int buttonSize=58;
    int closingEdge(){auto& r=reaction();if(r.cyclic)return int(r.slots.size())-1;if(r.cycleStages.size()>1)for(size_t i=0;i<r.links.size();++i)if(r.links[i].from==r.cycleStages.back()&&r.links[i].to==r.cycleStages.front())return int(i);return -1;}
    double scale=1;
    Vec offset,down,start,dragPoint;
    std::vector<Document> undo,redo;
    struct Plus {Vec point;int stage,edge;bool branch;int horizontal=1;};
    std::vector<Plus> pluses;
    ~Editor(){if(font)DeleteObject(font);}
    Reaction& reaction(){auto it=std::find_if(draft.reactions.begin(),draft.reactions.end(),[&](const auto& r){return r.id==owner;});if(it==draft.reactions.end())throw std::runtime_error("편집할 메커니즘이 없습니다.");return *it;}
    Vec screen(Vec p)const{return p*scale+offset;}
    Vec world(Vec p)const{return (p-offset)*(1/scale);}
    void say(const wchar_t* text){SetWindowTextW(message,text);}
    HWND control(const wchar_t* type,const wchar_t* text,int id,DWORD style=0){
        HWND result=CreateWindowExW(0,type,text,WS_CHILD|WS_VISIBLE|style,0,0,1,1,window,(HMENU)INT_PTR(id),GetModuleHandleW(nullptr),nullptr);
        SendMessageW(result,WM_SETFONT,(WPARAM)font,TRUE);return result;
    }
    void checkpoint(){undo.push_back(draft);if(undo.size()>80)undo.erase(undo.begin());redo.clear();}
    void fit(){
        const auto& document=comparing?source:draft;auto sc=makeScene(document,measure);auto b=sc.bounds;
        for(const auto& r:document.reactions)if(r.id==owner)for(size_t i=0;i<r.slots.size();++i){
            auto p=reactionSlot(r,i);double left=std::min(b.x,p.x-r.slotWidth/2),top=std::min(b.y,p.y-r.slotHeight/2);
            double right=std::max(b.x+b.w,p.x+r.slotWidth/2),bottom=std::max(b.y+b.h,p.y+r.slotHeight/2+mechanismCaptionHeight(r,document.style));
            b={left,top,right-left,bottom-top};
        }
        if(!comparing)for(size_t i=0;i<reaction().links.size();++i)if(reaction().links[i].structureSpace&&reaction().links[i].members.empty()){auto area=tsBox(i);double right=std::max(b.x+b.w,area.x+area.w),bottom=std::max(b.y+b.h,area.y+area.h);b.x=std::min(b.x,area.x);b.y=std::min(b.y,area.y);b.w=right-b.x;b.h=bottom-b.y;}
        scale=std::clamp(std::min((canvas.right-canvas.left-100)/std::max(1.,b.w),
                                 (canvas.bottom-canvas.top-100)/std::max(1.,b.h)),.03,3.);
        offset={double(canvas.left+canvas.right)/2-(b.x+b.w/2)*scale,
                double(canvas.top+canvas.bottom)/2-(b.y+b.h/2)*scale};
        InvalidateRect(window,nullptr,TRUE);
    }
    void layout(bool refit=true){
        RECT r{};GetClientRect(window,&r);int w=r.right,h=r.bottom;
        const int side=std::clamp(w/5,190,240),tools=std::clamp(w/5,200,260),left=side+20,right=w-tools-20;
        auto place=[&](int id,int x,int y,int width,int height){MoveWindow(GetDlgItem(window,id),x,y,std::max(1,width),std::max(1,height),TRUE);};
        place(10,10,10,side,23);place(11,10,35,side,220);place(67,10,71,side,30);place(68,10,104,side,120);ShowWindow(GetDlgItem(window,12),SW_HIDE);ShowWindow(GetDlgItem(window,13),SW_HIDE);place(14,10,132,side,23);place(15,10,157,side,220);place(16,10,193,side,30);place(17,10,228,side-66,30);place(29,side-50,228,60,28);place(28,10,262,side,42);place(18,10,307,side,23);place(19,10,333,side,28);place(64,10,333,side,28);place(21,10,370,side,23);MoveWindow(list,10,400,side,std::max(1,h-470),TRUE);
        const int sx=w-tools-10,tabWidth=(tools-8)/3,tileWidth=(tools-8)/2,tileHeight=std::clamp((h-300)/6,32,58);
        for(int i=0;i<3;i++)place(70+i,sx+i*(tabWidth+4),10,tabWidth,30);
        const wchar_t* titles[]={L"구조·단계·연결",L"배치·설정",L"보기·원본 비교"};SetDlgItemTextW(window,23,titles[toolPage]);place(23,sx,50,tools,20);
        for(int id:{24,25,26})ShowWindow(GetDlgItem(window,id),SW_HIDE);
        const std::vector<std::vector<int>> pages={{60,61,62,63,30,32,90,91,69,33,65,66},{34,35,31},{40,41,44,45}};
        for(int id:{30,31,32,33,34,35,40,41,44,45,60,61,62,63,65,66,69,90,91})ShowWindow(GetDlgItem(window,id),SW_HIDE);
        auto& shown=pages[size_t(toolPage)];for(size_t i=0;i<shown.size();i++){place(shown[i],sx+int(i%2)*(tileWidth+8),78+int(i/2)*(tileHeight+8),tileWidth,tileHeight);ShowWindow(GetDlgItem(window,shown[i]),SW_SHOW);}
        SetDlgItemTextW(window,27,L"편집 기록");place(27,sx,h-164,tools,20);place(42,sx,h-138,tileWidth,60);place(43,sx+tileWidth+8,h-138,tileWidth,60);
        place(22,left,10,right-left,36);canvas={left,54,right,h-60};
        const bool properties=!comparing&&(stage>=0||edge>=0);
        for(int id=80;id<=86;++id)ShowWindow(GetDlgItem(window,id),properties&&((id!=82&&id!=85)||edge>=0)?SW_SHOW:SW_HIDE);
        ShowWindow(GetDlgItem(window,92),properties&&edge>=0?SW_SHOW:SW_HIDE);
        ShowWindow(GetDlgItem(window,87),properties&&edge>=0?SW_SHOW:SW_HIDE);ShowWindow(GetDlgItem(window,88),properties&&edge>=0?SW_SHOW:SW_HIDE);
        if(properties){
            const int top=h-60-(edge>=0?204:106),labelWidth=58;
            canvas.bottom=top-8;
            place(86,left+6,top,right-left-12,22);
            if(edge>=0){place(92,left+6,top+162,right-left-12,27);place(88,left+6,top+130,labelWidth,25);place(87,left+labelWidth+8,top+127,right-left-labelWidth-14,28);}
            for(int i=0;i<3;++i){place(83+i,left+6,top+28+i*34,labelWidth,25);place(80+i,left+labelWidth+8,top+25+i*34,right-left-labelWidth-14,28);}
        }
        place(50,10,h-52,w-210,42);place(IDOK,w-180,h-48,80,32);place(IDCANCEL,w-90,h-48,80,32);
        if(refit)fit();else InvalidateRect(window,nullptr,TRUE);
    }
    void sync(bool refreshProperties=true){
        updating=true;auto& r=reaction();
        SendMessageW(list,LB_RESETCONTENT,0,0);
        listTargets.clear();int widest=0;auto graph=r;makeMechanismGraph(graph);std::set<int> shown,shownEdges;
        auto addRow=[&](std::wstring label,int slot,int connection){const auto row=SendMessageW(list,LB_ADDSTRING,0,(LPARAM)label.c_str());SendMessageW(list,LB_SETITEMDATA,row,slot>=0?slot+1:-(connection+1));listTargets.push_back({slot,connection});HDC dc=GetDC(list);auto previous=SelectObject(dc,font);SIZE size{};GetTextExtentPoint32W(dc,label.c_str(),int(label.size()),&size);widest=std::max(widest,int(size.cx)+16);SelectObject(dc,previous);ReleaseDC(list,dc);};
        std::function<void(int,int)> visit=[&](int node,int depth){if(!shown.insert(node).second)return;
            addRow(std::wstring(size_t(std::min(depth,6))*2,L' ')+L"단계 "+std::to_wstring(node+1)+L"  "+ui::wide(r.slots[size_t(node)].label),node,-1);
            for(size_t i=0;i<graph.links.size();++i)if(graph.links[i].from==node&&shownEdges.insert(int(i)).second){const auto& link=graph.links[i];
                auto name=i<r.above.size()&&!r.above[i].empty()?ui::wide(r.above[i]):L"연결 "+std::to_wstring(i+1);if(!link.name.empty())name+=L" ("+ui::wide(link.name)+L")";
                addRow(std::wstring(size_t(std::min(depth,6))*2,L' ')+L"  연결 "+std::to_wstring(i+1)+L"  "+name+(shown.count(link.to)?L" [단계 "+std::to_wstring(link.to+1)+L"로 연결]":L""),-1,int(i));int outgoing=int(std::count_if(graph.links.begin(),graph.links.end(),[&](const auto& l){return l.from==node;}));visit(link.to,depth+(outgoing>1?1:0));
            }};
        for(size_t i=0;i<r.slots.size();++i)if(std::none_of(graph.links.begin(),graph.links.end(),[&](const auto& link){return link.to==int(i);}))visit(int(i),0);
        for(size_t i=0;i<r.slots.size();++i)visit(int(i),0);
        int selected=-1;for(size_t i=0;i<listTargets.size();++i)if(listTargets[i]==std::pair{stage,edge})selected=int(i);
        SendMessageW(list,LB_SETHORIZONTALEXTENT,widest,0);SendMessageW(list,LB_SETCURSEL,selected,0);
        int closing=closingEdge();bool open=closing>=0&&contains(r.hiddenArrows,closing);
        int mode=!r.cycleStages.empty()?7:r.circularMerge?5:r.cyclic?(open?6:3):r.explicitConnections()?4:r.vertical?1:r.wrapColumns>0?2:0;
        SendDlgItemMessageW(window,11,CB_SETCURSEL,mode,0);
        SetDlgItemTextW(window,13,ui::wide(r.unit).c_str());
        SendDlgItemMessageW(window,68,CB_SETCURSEL,r.energySymbol=="ΔE"?1:r.energySymbol=="ΔG"?2:0,0);
        SendDlgItemMessageW(window,15,CB_SETCURSEL,edge>=0?mechanismArrowType(r,size_t(edge)):r.arrowType,0);
        SendDlgItemMessageW(window,17,TBM_SETPOS,TRUE,LONG(std::clamp(mechanismArrowLength(r,draft.style),20.,600.)));
        const std::wstring length=L"화살표 선 길이 (전체, pt)";SetDlgItemTextW(window,29,std::to_wstring(int(mechanismArrowLength(r,draft.style))).c_str());
        SetDlgItemTextW(window,28,(L"□  ← "+std::to_wstring(int(mechanismArrowLength(r,draft.style)))+L" pt →  □\n그림 영역 사이 · 전체 연결").c_str());
        SetDlgItemTextW(window,16,length.c_str());
        SetDlgItemTextW(window,19,std::to_wstring(r.wrapColumns>0?r.wrapColumns:3).c_str());
        bool round=r.cyclic||!r.cycleStages.empty();ShowWindow(GetDlgItem(window,19),round?SW_HIDE:SW_SHOW);ShowWindow(GetDlgItem(window,64),round?SW_SHOW:SW_HIDE);
        SetDlgItemTextW(window,18,round?L"원형 경로 · 마지막 화살표":L"여러 줄 · 한 줄의 그림 수 (1~40)");
        SendDlgItemMessageW(window,64,BM_SETCHECK,closing>=0&&!open?BST_CHECKED:BST_UNCHECKED,0);
        SetDlgItemTextW(window,14,edge>=0?(L"연결 "+std::to_wstring(edge+1)+L" · 화살표 모양").c_str():L"화살표 모양 · 연결을 먼저 클릭");
        SendDlgItemMessageW(window,92,BM_SETCHECK,edge>=0&&size_t(edge)<r.links.size()&&r.links[size_t(edge)].structureSpace?BST_CHECKED:BST_UNCHECKED,0);
        if(refreshProperties)syncProperties();updating=false;updateActions();const LONG previousBottom=canvas.bottom;layout(false);if(previousBottom!=canvas.bottom)fit();InvalidateRect(window,nullptr,TRUE);
    }
    void syncProperties(){
        const bool previous=updating;updating=true;propertyGesture=0;propertyInvalid=false;
        std::string name,energy,bend,branch;
        auto& r=reaction();
        if(stage>=0&&size_t(stage)<r.slots.size()){name=r.slots[stage].label;energy=r.slots[stage].energy;}
        else if(edge>=0){auto copy=r;makeMechanismGraph(copy);if(size_t(edge)<copy.links.size()){
            branch=copy.links[size_t(edge)].name;name=size_t(edge)<copy.above.size()?copy.above[edge]:"";energy=size_t(edge)<copy.below.size()?copy.below[edge]:"";bend=number(copy.links[edge].bend);
        }}
        SetDlgItemTextW(window,80,ui::wide(name).c_str());SetDlgItemTextW(window,81,ui::wide(energy).c_str());SetDlgItemTextW(window,82,ui::wide(bend).c_str());
        SetDlgItemTextW(window,87,ui::wide(branch).c_str());SetDlgItemTextW(window,83,stage>=0?L"이름":L"TS 설명");
        updating=previous;
    }
    void propertyChanged(int id){
        if(updating||comparing||(stage<0&&edge<0))return;
        const int length=GetWindowTextLengthW(GetDlgItem(window,id));std::wstring value(size_t(length)+1,0);
        GetDlgItemTextW(window,id,value.data(),length+1);value.resize(length);
        Document candidate=draft;auto& r=*std::find_if(candidate.reactions.begin(),candidate.reactions.end(),[&](const auto& r){return r.id==owner;});
        if(id==87&&edge>=0){makeMechanismGraph(r);r.links.at(size_t(edge)).name=ui::utf8(value);}
        else if(stage>=0&&size_t(stage)<r.slots.size()){
            if(id==80)r.slots[stage].label=ui::utf8(value);else if(id==81)r.slots[stage].energy=ui::utf8(value);else return;
        }else if(edge>=0){
            auto copy=r;makeMechanismGraph(copy);if(size_t(edge)>=copy.links.size())return;
            if(id==82){
                double bend=0;try{bend=numeric(ui::utf8(value),-2,2);}catch(const std::exception&){propertyInvalid=true;say(L"곡률은 −2~2의 숫자로 입력하세요. 유효한 값만 미리보기에 반영합니다.");return;}
                propertyInvalid=false;if(r.explicitConnections()||bend!=0){makeMechanismGraph(r);r.links[edge].bend=bend;}
            }else{
                r.above.resize(copy.links.size());r.below.resize(copy.links.size());
                if(id==80)r.above[edge]=ui::utf8(value);else r.below[edge]=ui::utf8(value);
            }
        }
        optimizeMechanism(candidate,{owner},r.cyclic);
        if(toNative(candidate)==toNative(draft))return;
        if(propertyGesture!=id){checkpoint();propertyGesture=id;}
        draft=std::move(candidate);
        sync(false);fit();say(L"이름·에너지를 즉시 미리봅니다. Tab: 다음 입력 · Enter: 그림으로 · 최종 적용 전까지 원본 유지");
    }
    bool canBranch()const{const auto& r=const_cast<Editor*>(this)->reaction();return !comparing&&stage>=0&&size_t(stage)<r.slots.size()&&!r.circularMerge&&!r.vertical&&r.slots.size()<40&&r.links.size()<100;}
    bool canInsert()const{const auto& r=const_cast<Editor*>(this)->reaction();const auto count=r.explicitConnections()?r.links.size():(r.slots.empty()?0:r.slots.size()-(r.cyclic?0:1));return !comparing&&edge>=0&&size_t(edge)<count&&r.slots.size()<40&&r.links.size()<100&&(!r.explicitConnections()||r.links[edge].from>=0)&&!contains(r.hiddenArrows,edge);}
    void updateActions(){
        auto& r=reaction();const bool selected=stage>=0&&size_t(stage)<r.slots.size()&&!comparing;
        for(int id:{60,61,62})EnableWindow(GetDlgItem(window,id),selected||(!comparing&&edge>=0));
        EnableWindow(GetDlgItem(window,65),!comparing&&(edge>=0||(selected&&r.slots.size()>1)));EnableWindow(GetDlgItem(window,66),selected&&r.slots.size()>1);
        for(int id:{90,91})EnableWindow(GetDlgItem(window,id),selected&&!r.cyclic&&!r.circularMerge);EnableWindow(GetDlgItem(window,69),selected&&!r.cyclic&&!r.circularMerge);EnableWindow(GetDlgItem(window,33),canBranch());EnableWindow(GetDlgItem(window,63),canInsert());
        EnableWindow(GetDlgItem(window,30),!comparing&&(selected||edge>=0));
        EnableWindow(GetDlgItem(window,15),!comparing&&edge>=0);EnableWindow(GetDlgItem(window,64),!comparing&&closingEdge()>=0);
        for(int id:{11,13,17,19,29,31,32,34,35,67,68})EnableWindow(GetDlgItem(window,id),!comparing);
        EnableWindow(GetDlgItem(window,42),!comparing&&!undo.empty());EnableWindow(GetDlgItem(window,43),!comparing&&!redo.empty());
        SetDlgItemTextW(window,22,comparing?L"원본 비교 중 · ‘편집 결과’로 돌아가면 수정할 수 있습니다.":selected?L"그림 영역 선택됨  →  그리기 · 붙여넣기 · 파일 넣기 | 영역 더블클릭: 구조 편집":edge>=0?L"TS 연결 선택됨 → TS 구조 입력 · 이름·에너지 · 분기명 편집":L"① 그림 영역 클릭   ② 그리기 · 붙여넣기 · 파일 넣기   |   +: 단계 추가 · 분기");
    }
    void commit(Document candidate,bool refit=true){
        auto it=std::find_if(candidate.reactions.begin(),candidate.reactions.end(),[&](auto& r){return r.id==owner;});
        if(it==candidate.reactions.end())return;
        optimizeMechanism(candidate,{owner},it->cyclic);
        if(toNative(candidate)==toNative(draft))return;
        checkpoint();draft=std::move(candidate);changed(refit);
    }
    void changed(bool refit=true){sync();if(refit)fit();}
    void arrange(){auto& r=reaction();optimizeMechanism(draft,{owner},r.cyclic);}
    int stageAt(Vec point){auto& r=reaction();auto p=world(point);double best=1e30;int result=-1;for(size_t i=0;i<r.slots.size();++i){auto c=reactionSlot(r,i);if(std::abs(p.x-c.x)<=r.slotWidth/2+6/scale&&std::abs(p.y-c.y)<=r.slotHeight/2+6/scale&&(p-c).length()<best){best=(p-c).length();result=int(i);}}return result;}
    bool selectCaption(Vec point){
        auto scene=makeScene(draft,measure);const auto p=world(point);
        for(auto it=scene.items.rbegin();it!=scene.items.rend();++it){const auto& t=*it;
            if(t.owner!=owner||t.type!=Primitive::Text||t.text.empty()||t.points.empty()||t.textIndex<0)continue;
            if(t.textRole!=1&&t.textRole!=2&&t.textRole!=3&&t.textRole!=9&&t.textRole!=11)continue;
            auto a=t.points.front();double width=measure(t.text,t.fontSize,t.font,t.face);
            if(p.x<a.x-4/scale||p.x>a.x+width+4/scale||p.y<a.y-4/scale||p.y>a.y+t.fontSize*1.4+4/scale)continue;
            stage=(t.textRole==1||t.textRole==9)?t.textIndex:-1;edge=stage<0?t.textIndex:-1;return true;
        }return false;
    }
    Rect tsBox(size_t index){auto& r=reaction();auto c=mechanismStructureCenter(r,index,draft.style,r.slotWidth,r.slotHeight);return {c.x-r.slotWidth/2,c.y-r.slotHeight/2,r.slotWidth,r.slotHeight};}
    int tsAt(Vec point){auto p=world(point);auto& r=reaction();for(size_t i=0;i<r.links.size();++i)if(r.links[i].structureSpace&&r.links[i].members.empty()&&!contains(r.hiddenArrows,int(i))){auto b=tsBox(i);if(p.x>=b.x&&p.x<=b.x+b.w&&p.y>=b.y&&p.y<=b.y+b.h)return int(i);}return -1;}
    int edgeAt(Vec point){int box=tsAt(point);if(box>=0)return box;auto sc=makeScene(draft,measure);double best=9;int found=-1;
        auto segment=[&](Vec a,Vec b,int edge){a=screen(a);b=screen(b);auto v=b-a;double n=v.x*v.x+v.y*v.y;double t=n>1e-9?std::clamp(((point-a).x*v.x+(point-a).y*v.y)/n,0.,1.):0;double distance=(point-a-v*t).length();if(distance<best){best=distance;found=edge;}};
        for(size_t i=0;i<reaction().links.size();++i)if(!reaction().links[i].members.empty()){const auto b=makeScene(draft.subset(reaction().links[i].members),measure).bounds;const auto p=world(point);if(p.x>=b.x&&p.x<=b.x+b.w&&p.y>=b.y&&p.y<=b.y+b.h)return int(i);}
        for(const auto& p:sc.items)if(p.owner==owner&&p.reactionArrow>=0){
            if(p.type==Primitive::Line)for(size_t i=1;i<p.points.size();++i)segment(p.points[i-1],p.points[i],p.reactionArrow);
            if(p.type==Primitive::Bezier)for(size_t i=0;i+3<p.points.size();i+=3){Vec previous=p.points[i];for(int j=1;j<=40;++j){double t=j/40.,u=1-t;auto at=p.points[i]*(u*u*u)+p.points[i+1]*(3*u*u*t)+p.points[i+2]*(3*u*t*t)+p.points[i+3]*(t*t*t);segment(previous,at,p.reactionArrow);previous=at;}}
        }return found;
    }
    void add(int from,bool branch,bool downward=false,int horizontal=0){
        const auto original=reaction();
        if(comparing||from<0||size_t(from)>=original.slots.size()||original.slots.size()>=40||original.links.size()>=100)return;
        if(branch&&(original.circularMerge||original.vertical))return;
        auto values=mechanismAdditionDetails(window,original,size_t(from),branch);
        if(!values)return;
        Document candidate=draft;auto& r=*std::find_if(candidate.reactions.begin(),candidate.reactions.end(),[&](auto& r){return r.id==owner;});
        r.slots[from].label=(*values)[0];r.slots[from].energy=(*values)[1];
        if(original.cyclic&&!branch){stage=int(splitMechanismLink(r,size_t(from)));r.above[stage]=size_t(from)<original.above.size()?original.above[from]:"";r.below[stage]=size_t(from)<original.below.size()?original.below[from]:"";r.above[size_t(from)]=(*values)[4];r.below[size_t(from)]=(*values)[5];
            if(size_t(from)+1==original.slots.size()&&contains(original.hiddenArrows,from)){r.hiddenArrows.erase(std::remove(r.hiddenArrows.begin(),r.hiddenArrows.end(),from),r.hiddenArrows.end());r.hiddenArrows.push_back(stage);}}
        else{if(downward||horizontal)makeMechanismGraph(r);if(branch)addMechanismBranch(r,size_t(from));else appendMechanismStage(r,false,size_t(from));stage=int(r.slots.size()-1);r.above.back()=(*values)[4];r.below.back()=(*values)[5];}
        if(downward){r.fixedFrames=true;r.circularMerge=false;Vec next=r.slotGrid[from]+Vec{0,1};while(std::any_of(r.slotGrid.begin(),r.slotGrid.end()-1,[&](Vec p){return (p-next).length()<.5;}))next.y++;r.slotGrid[stage]=next;}
        if(horizontal){
            r.fixedFrames=true;r.circularMerge=false;
            Vec next=r.slotGrid[from]+Vec{double(horizontal),0};
            while(std::any_of(r.slotGrid.begin(),r.slotGrid.end()-1,[&](Vec p){return (p-next).length()<.5;}))next.x+=horizontal;
            r.slotGrid[stage]=next;
        }
        r.slots[stage].label=(*values)[2];r.slots[stage].energy=(*values)[3];edge=-1;
        commit(std::move(candidate));say(branch?L"분기점 에너지와 새 TS를 함께 추가했습니다. Ctrl+Z: 되돌리기":L"기존 연결을 유지하며 단계를 추가했습니다. Ctrl+Z: 되돌리기");
    }
    void insertIntermediate(){
        if(!canInsert())return;
        Document candidate=draft;auto& r=*std::find_if(candidate.reactions.begin(),candidate.reactions.end(),[&](auto& r){return r.id==owner;});
        stage=int(splitMechanismLink(r,size_t(edge)));edge=-1;commit(std::move(candidate));say(L"선택한 연결에 중간체를 삽입했습니다. 이름·에너지에서 내용을 수정하세요.");
    }
    std::optional<Document> chooseFile(){
        if(callbacks.chooseStructure)return callbacks.chooseStructure(window);
        wchar_t path[32768]{};OPENFILENAMEW file{};file.lStructSize=sizeof(file);file.hwndOwner=window;file.lpstrFile=path;file.nMaxFile=32768;
        file.lpstrFilter=L"구조 및 이미지\0*.cdxml;*.ydraw;*.png;*.jpg;*.jpeg;*.gif\0\0";file.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
        if(!appearance::openFileDialog(file))return {};
        auto bytes=readFile(path);return imageMime(bytes).empty()?fromCdxml(bytes):imageDocument(bytes);
    }
    void structure(int action){
        if(comparing||(stage<0&&edge<0))return;
        Document original;
        if(stage>=0)original=structureInSlot(draft,owner,size_t(stage));
        else{auto copy=reaction();makeMechanismGraph(copy);const auto& ids=copy.links.at(size_t(edge)).members;Document flat=draft;flat.reactions.clear();flat.plots.clear();flat.groups.clear();original=flat.subset(ids);original.translate(original.allIds(),mechanismLinkCaption(copy,size_t(edge),draft.style)*-1);}
        std::optional<Document> result;
        if(action==60)result=callbacks.editStructure?callbacks.editStructure(original,window):runStructureEditor(original,window);
        if(action==61)result=callbacks.clipboard?callbacks.clipboard():clipboardDocument();
        if(action==62)result=chooseFile();
        if(!result){if(action==61)say(L"복사한 구조가 없습니다. ChemDraw나 YoungDraw에서 구조를 복사하거나 파일 넣기를 사용하세요.");return;}
        Document candidate=draft;
        if(stage>=0)replaceSlotStructure(candidate,*result,owner,size_t(stage));
        else{
            if(!result->reactions.empty()||!result->plots.empty())throw std::runtime_error("TS에는 구조·텍스트·이미지만 넣을 수 있습니다.");
            auto& r=*std::find_if(candidate.reactions.begin(),candidate.reactions.end(),[&](const auto& r){return r.id==owner;});makeMechanismGraph(r);const auto ids=r.links.at(size_t(edge)).members;
            candidate.erase(ids);auto fragment=*result;fragment.rebaseStructureStyle(candidate.style);const int first=candidate.nextId;candidate.append(fragment);
            auto& target=*std::find_if(candidate.reactions.begin(),candidate.reactions.end(),[&](const auto& r){return r.id==owner;});target.links.at(size_t(edge)).members.clear();
            for(int id:candidate.allIds())if(id>=first)target.links.at(size_t(edge)).members.push_back(id);
        }
        commit(std::move(candidate));
        say(L"선택한 그림 영역에 구조를 반영했습니다. 메커니즘 ‘적용’ 전에는 원본이 바뀌지 않습니다.");
    }
    void remove(){
        if(comparing)return;
        if(edge>=0){checkpoint();if(reaction().cyclic||!reaction().cycleStages.empty()){if(!contains(reaction().hiddenArrows,edge))reaction().hiddenArrows.push_back(edge);}else{if(size_t(edge)<reaction().links.size()){const auto members=reaction().links[size_t(edge)].members;draft.erase(members);}removeMechanismConnection(reaction(),size_t(edge));}edge=-1;say(L"선택한 연결을 삭제했습니다. Ctrl+Z로 복구할 수 있습니다.");changed(false);return;}
        if(stage>=0){if(reaction().slots.size()<=1){say(L"마지막 그림 영역입니다. 내용은 그림 그리기에서 수정할 수 있습니다.");return;}checkpoint();removeMechanismStage(draft,owner,size_t(stage),-1,true);stage=edge=-1;arrange();changed();say(L"선택한 단계와 그림을 삭제했습니다. Ctrl+Z: 복구");}
    }
    void editText(){
        if(comparing)return;auto& r=reaction();
        if(stage<0&&edge<0){say(L"편집할 그림 영역이나 화살표를 먼저 클릭하세요.");return;}
        if(stage>=0){auto& slot=r.slots.at(size_t(stage));auto result=ui::form(window,L"단계 이름·에너지",{{L"이름",slot.label,false,{},false,4,true},{L"에너지 (S=0:값 / S=1:값)",slot.energy,false,{},false,4,true}});if(result){checkpoint();slot.label=(*result)[0];slot.energy=(*result)[1];arrange();changed();}}
        else{auto copy=r;makeMechanismGraph(copy);auto result=ui::form(window,L"연결 설명·에너지",{{L"화살표 위 설명 / TS 이름",size_t(edge)<copy.above.size()?copy.above[edge]:"",false,{},false,4,true},{L"화살표 아래 에너지",size_t(edge)<copy.below.size()?copy.below[edge]:"",false,{},false,4,true},{L"곡률 (−2~2, 0: 직선)",number(copy.links.at(size_t(edge)).bend)},{L"분기 이름",copy.links.at(size_t(edge)).name,false,{},false,4,true}});if(result){double bend=numeric((*result)[2],-2,2);checkpoint();if(r.explicitConnections()||bend!=0||!(*result)[3].empty())makeMechanismGraph(r);r.above.resize(copy.links.size());r.below.resize(copy.links.size());r.above[edge]=(*result)[0];r.below[edge]=(*result)[1];if(r.explicitConnections()){r.links[edge].bend=bend;r.links[edge].name=(*result)[3];}arrange();changed();}}
    }
    void table(){
        if(comparing)return;auto original=reaction();
        if(!original.explicitConnections()){
            auto rows=ui::table(window,L"데이터 편집",{L"구분 (중간체 / TS)",L"이름 / 설명",L"S",L"에너지"},mechanismRows(original),{},true,L"행 추가·삭제도 가능합니다. 그림에서는 + / Delete로 직접 편집합니다.",true);
            if(rows){auto result=mechanismGridData(original,*rows);checkpoint();reaction()=std::move(result);arrange();changed();}
        }else{
            makeMechanismGraph(original);ui::Table cells;
            for(size_t i=0;i<original.slots.size();++i)cells.push_back({"구조",std::to_string(i+1),number(original.slotGrid[i].x),number(original.slotGrid[i].y),original.slots[i].label,original.slots[i].energy,""});
            for(size_t i=0;i<original.links.size();++i)cells.push_back({"화살표",std::to_string(i+1),std::to_string(original.links[i].from+1),std::to_string(original.links[i].to+1),original.above[i],original.below[i],number(original.links[i].bend)});
            auto rows=ui::table(window,L"데이터 편집",{L"구분",L"번호",L"열 / 시작",L"행 / 도착",L"이름 / 설명",L"에너지",L"곡률"},cells,{},true,L"좌표와 연결 번호를 함께 편집할 수 있습니다.",false,4);
            if(rows){auto result=mechanismGraphData(original,*rows);checkpoint();reaction()=std::move(result);arrange();changed();}
        }
        stage=edge=-1;sync();
    }
    void setting(int id){
        if(updating||comparing)return;auto old=draft;auto& r=reaction();
        try{
            if(id==11){int mode=int(SendDlgItemMessageW(window,11,CB_GETCURSEL,0,0));
                bool chain=r.links.size()+1==r.slots.size()&&r.cycleStages.empty();for(size_t i=0;i<r.links.size()&&chain;i++)chain=r.links[i].from==int(i)&&r.links[i].to==int(i+1)&&r.links[i].members.empty()&&!r.links[i].structureSpace;
                if(chain&&mode!=4&&mode!=5&&mode!=7){r.links.clear();r.manualConnections=false;r.fixedFrames=false;r.slotGrid.clear();}
                if(!r.cycleStages.empty()&&(mode==3||mode==6||mode==7)){
                    if(mode!=7){int last=closingEdge();r.hiddenArrows.erase(std::remove(r.hiddenArrows.begin(),r.hiddenArrows.end(),last),r.hiddenArrows.end());if(mode==6&&last>=0)r.hiddenArrows.push_back(last);}
                }else{
                if(r.explicitConnections()&&mode!=4&&mode!=5&&!(mode==7&&!r.cycleStages.empty())){say(L"분기 연결이 있는 그림은 자유 배치를 유지합니다. 그림 영역을 직접 드래그하세요.");sync();return;}
                r.cyclic=mode==3||mode==6;r.vertical=mode==1;r.wrapColumns=mode==2?3:0;
                if(mode==4||mode==5){makeMechanismGraph(r);r.cycleStages.clear();r.fixedFrames=true;r.circularMerge=mode==5;if(mode==5&&!arrangeCircularMerge(r,draft.style))throw std::runtime_error("한 곳에서 갈라져 다시 합류하는 두 경로에 사용할 수 있습니다.");}else for(auto& slot:r.slots)slot.startsRow=false;
                if(r.cyclic){int last=int(r.slots.size())-1;r.hiddenArrows.erase(std::remove(r.hiddenArrows.begin(),r.hiddenArrows.end(),last),r.hiddenArrows.end());if(mode==6)r.hiddenArrows.push_back(last);}
                }
            }
            if(id==68){int kind=int(SendDlgItemMessageW(window,68,CB_GETCURSEL,0,0));r.energySymbol=kind==1?"ΔE":kind==2?"ΔG":"";}
            if(id==13){wchar_t unit[128]{};GetDlgItemTextW(window,13,unit,128);r.unit=ui::utf8(unit);}
            if(id==15&&edge>=0)setMechanismArrowType(r,size_t(edge),int(SendDlgItemMessageW(window,15,CB_GETCURSEL,0,0)));
            if(id==64){int last=closingEdge();if(last>=0){r.hiddenArrows.erase(std::remove(r.hiddenArrows.begin(),r.hiddenArrows.end(),last),r.hiddenArrows.end());if(SendDlgItemMessageW(window,64,BM_GETCHECK,0,0)!=BST_CHECKED)r.hiddenArrows.push_back(last);}}
            if(id==19){wchar_t value[16]{};GetDlgItemTextW(window,19,value,16);if(!*value)return;int n=std::stoi(value);if(n<1||n>40)return;if(!r.explicitConnections()&&!r.cyclic&&r.wrapColumns>0){r.wrapColumns=n;r.vertical=false;}}
            if(toNative(draft)!=toNative(old)){undo.push_back(old);redo.clear();arrange();changed();}
        }catch(...){draft=std::move(old);throw;}
    }
    void length(int value,bool save){
        if(updating||comparing)return;
        if(save&&std::abs(mechanismArrowLength(reaction(),draft.style)-value)<.001)return;
        if(save)checkpoint();reaction().arrowLength=value;arrange();changed();
    }
    void paint(HDC dc){
        RECT all{};GetClientRect(window,&all);FillRect(dc,&all,colors.panel);
        Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
        SolidBrush white(Color::White);g.FillRectangle(&white,Gdiplus::Rect(INT(canvas.left),INT(canvas.top),INT(canvas.right-canvas.left),INT(canvas.bottom-canvas.top)));
        auto saved=g.Save();g.SetClip(Gdiplus::Rect(INT(canvas.left),INT(canvas.top),INT(canvas.right-canvas.left),INT(canvas.bottom-canvas.top)));
        auto transform=[&](){g.TranslateTransform(float(offset.x),float(offset.y));g.ScaleTransform(float(scale),float(scale));};
        auto sc=makeScene(comparing?source:draft,measure);auto local=g.Save();transform();render(g,sc,false,false);g.Restore(local);
        pluses.clear();
        if(!comparing){auto& r=reaction();Pen active(Color(255,0,139,128),2),frame(Color(150,90,110,125),1);frame.SetDashStyle(DashStyleDash);
            auto plus=[&](Vec p,int from,int link,bool branch,int horizontal=1){if(p.x<canvas.left+12||p.x>canvas.right-12||p.y<canvas.top+12||p.y>canvas.bottom-12)return;pluses.push_back({p,from,link,branch,horizontal});g.FillEllipse(&white,float(p.x-9),float(p.y-9),18.f,18.f);g.DrawEllipse(&active,float(p.x-9),float(p.y-9),18.f,18.f);g.DrawLine(&active,float(p.x-4),float(p.y),float(p.x+4),float(p.y));g.DrawLine(&active,float(p.x),float(p.y-4),float(p.x),float(p.y+4));};
            for(size_t i=0;i<r.slots.size();++i){auto p=screen(reactionSlot(r,i));RectF box(float(p.x-r.slotWidth*scale/2),float(p.y-r.slotHeight*scale/2),float(r.slotWidth*scale),float(r.slotHeight*scale));g.DrawRectangle(stage==int(i)?&active:&frame,box);
                if(r.slots[i].members.empty()){
                    auto clip=g.Save();g.SetClip(box,CombineModeIntersect);SolidBrush empty(Color(245,232,247,245));g.FillRectangle(&empty,box);
                    float size=std::max(12.f,std::min({34.f,box.Width-12,box.Height-25}));icon(g,186,{box.X+(box.Width-size)/2,box.Y+5,size,size},Color(255,0,139,128));
                    ui::drawLabel(g,L"더블클릭 · 그림 그리기",{box.X+3,box.GetBottom()-20,std::max(1.f,box.Width-6),18},10,Color(255,0,120,110),false,true);g.Restore(clip);
                    g.DrawRectangle(stage==int(i)?&active:&frame,box);
                }
                if(r.slots.size()<40&&r.links.size()<100&&!connecting){bool terminal=!r.explicitConnections()?i+1==r.slots.size():std::none_of(r.links.begin(),r.links.end(),[&](auto& l){return l.from==int(i);});if(r.cyclic){plus({box.GetRight()+20,p.y},int(i),-1,false);if(stage==int(i))plus({p.x,box.GetBottom()+mechanismCaptionHeight(r,draft.style)*scale+24},int(i),-1,true);}else if(!r.circularMerge){if(terminal){plus({box.GetRight()+20,p.y},int(i),-1,false,1);plus({box.X-20,p.y},int(i),-1,false,-1);}bool downwardChild=std::any_of(r.links.begin(),r.links.end(),[&](const auto& l){return l.from==int(i)&&l.to>=0&&std::abs(reactionSlot(r,size_t(l.to)).x-reactionSlot(r,i).x)<1&&reactionSlot(r,size_t(l.to)).y>reactionSlot(r,i).y;});plus({p.x-(downwardChild?box.Width/2+20:0),box.GetBottom()+mechanismCaptionHeight(r,draft.style)*scale+24},int(i),-1,true);}}
            }
            for(size_t i=0;i<r.links.size();++i)if(r.links[i].structureSpace&&r.links[i].members.empty()&&!contains(r.hiddenArrows,int(i))){auto b=tsBox(i);auto at=screen({b.x,b.y});RectF box(float(at.x),float(at.y),float(b.w*scale),float(b.h*scale));g.DrawRectangle(edge==int(i)?&active:&frame,box);auto clip=g.Save();g.SetClip(box,CombineModeIntersect);ui::drawLabel(g,L"TS 구조\n더블클릭하여 입력",box,10,Color(255,0,120,110),false,true);g.Restore(clip);}
            if(edge>=0){auto localState=g.Save();transform();Scene selected;for(auto p:sc.items)if(p.owner==owner&&p.reactionArrow==edge){p.color="#008b80";p.width+=1;selected.items.push_back(p);}render(g,selected);g.Restore(localState);if(size_t(edge)<r.links.size()&&!r.links[size_t(edge)].members.empty()){auto bounds=makeScene(draft.subset(r.links[size_t(edge)].members),measure).bounds;const auto at=screen({bounds.x,bounds.y});g.DrawRectangle(&active,float(at.x-4),float(at.y-4),float(bounds.w*scale+8),float(bounds.h*scale+8));}}
            if(connectFrom>=0){auto a=screen(reactionSlot(r,size_t(connectFrom)));g.DrawLine(&active,float(a.x),float(a.y),float(start.x),float(start.y));int target=stageAt(start);if(target>=0&&target!=connectFrom){auto p=screen(reactionSlot(r,size_t(target)));g.DrawEllipse(&active,float(p.x-12),float(p.y-12),24.f,24.f);}}
        }
        if(dragStage>=0&&(dragPoint-down).length()>3){auto& r=reaction();auto p=screen(reactionSlot(r,size_t(dragStage)))+dragPoint-down;Pen ghost(Color(255,0,139,128),2);ghost.SetDashStyle(DashStyleDash);g.DrawRectangle(&ghost,float(p.x-r.slotWidth*scale/2),float(p.y-r.slotHeight*scale/2),float(r.slotWidth*scale),float(r.slotHeight*scale));}
        g.Restore(saved);
    }
    void draw(){PAINTSTRUCT ps{};auto dc=BeginPaint(window,&ps);paint(dc);EndPaint(window,&ps);
        std::vector<ui::HelpRegion> help;for(size_t i=0;i<pluses.size();i++){auto p=pluses[i].point;help.push_back({UINT_PTR(i+1),{LONG(p.x-11),LONG(p.y-11),LONG(p.x+11),LONG(p.y+11)},pluses[i].branch?L"아래로 직선 추가 또는 분기 추가를 선택합니다.":pluses[i].horizontal<0?L"왼쪽으로 다음 단계를 추가합니다.":L"오른쪽으로 다음 단계를 추가합니다."});}ui::setRegionHelp(window,help);
    }
    void energySettings(){
        if(comparing)return;const auto before=draft;const auto r=reaction();
        ui::Field symbol{L"에너지 표기",r.energySymbol=="ΔE"?"1":r.energySymbol=="ΔG"?"2":"0",false,{L"단위만",L"ΔE",L"ΔG"}};
        symbol.quickChoices={{0,L"단위만"},{1,L"ΔE"},{2,L"ΔG"}};symbol.buttonsOnly=true;
        auto update=[&](const std::vector<std::string>& values)->std::wstring{try{
            draft=before;auto& current=reaction();current.energySymbol=values[0]=="1"?"ΔE":values[0]=="2"?"ΔG":"";
            current.unit=values[1]==ui::utf8(L"kcal mol⁻¹")?"kcal mol^{-1}":values[1]==ui::utf8(L"kJ mol⁻¹")?"kJ mol^{-1}":values[1];
            sync(false);fit();UpdateWindow(window);return {};
        }catch(const std::exception& e){return ui::wide(e.what());}};
        const auto unit=r.unit=="kcal mol^{-1}"?ui::utf8(L"kcal mol⁻¹"):r.unit=="kJ mol^{-1}"?ui::utf8(L"kJ mol⁻¹"):r.unit;
        const auto result=ui::form(window,L"에너지 표기·단위",{symbol,{L"단위 (빈칸: 숨김)",unit,false,{L"kcal/mol",L"kcal mol⁻¹",L"kJ/mol",L"kJ mol⁻¹",L"eV",L""},false,4,true,true}},update);
        if(result){update(*result);if(toNative(draft)!=toNative(before)){undo.push_back(before);redo.clear();}}
        else draft=before;sync();fit();say(result?L"에너지 표기와 단위를 변경했습니다. 입력한 에너지 수치는 유지됩니다.":L"에너지 표기 변경을 취소했습니다.");
    }
    void action(int id){
        if(id==IDOK){if(lengthInvalid){SetFocus(GetDlgItem(window,29));say(L"화살표 길이는 20~600 pt의 숫자로 입력하세요.");return;}if(propertyInvalid){SetFocus(GetDlgItem(window,82));say(L"곡률은 −2~2의 숫자로 입력하세요.");return;}accepted=true;DestroyWindow(window);return;}if(id==IDCANCEL){DestroyWindow(window);return;}
        if(id==67){energySettings();return;}
        if(id==40){comparing=!comparing;SetDlgItemTextW(window,40,comparing?L"편집 결과":L"원본 비교");sync();fit();return;}
        if(id==41){fit();return;}
        if(id==44){scale=std::min(6.,scale*1.2);InvalidateRect(window,nullptr,TRUE);return;}
        if(id==45){scale=std::max(.03,scale/1.2);InvalidateRect(window,nullptr,TRUE);return;}
        if(comparing){say(L"원본을 보고 있습니다. ‘편집 결과’로 돌아와 수정하세요.");return;}
        if(id==42){if(!undo.empty()){redo.push_back(draft);draft=std::move(undo.back());undo.pop_back();stage=edge=-1;changed();}return;}
        if(id==43){if(!redo.empty()){undo.push_back(draft);draft=std::move(redo.back());redo.pop_back();stage=edge=-1;changed();}return;}
        if(id==65){remove();return;}
        if(id==66){if(stage<0||reaction().slots.size()<2)return;std::vector<std::wstring> labels;for(size_t i=0;i<reaction().slots.size();i++)labels.push_back(std::to_wstring(i+1)+L" · "+ui::wide(reaction().slots[i].label));auto chosen=ui::form(window,L"단계 합치기",{{L"구조·연결을 받을 단계",std::to_string(stage?0:1),false,labels}});if(!chosen)return;int target=std::stoi(chosen->front());if(target==stage)throw std::runtime_error("다른 단계를 선택하세요.");Document candidate=draft;removeMechanismStage(candidate,owner,size_t(stage),target,false);stage=edge=-1;commit(std::move(candidate));return;}
        if(id>=60&&id<=62){structure(id);return;}if(id==63){insertIntermediate();return;}
        if(id==30){editText();return;}if(id==31){table();return;}
        if(id==32){connecting=!connecting;connectFrom=-1;say(connecting?L"시작 그림 영역 → 도착 그림 영역을 클릭하거나 드래그하세요. Esc: 종료":L"연결 모드를 종료했습니다.");InvalidateRect(window,nullptr,TRUE);return;}
        if(id==33){if(canBranch())add(stage,true);return;}
        if(id==92&&edge>=0){Document candidate=draft;auto& r=*std::find_if(candidate.reactions.begin(),candidate.reactions.end(),[&](const auto& r){return r.id==owner;});makeMechanismGraph(r);r.links.at(size_t(edge)).structureSpace=SendDlgItemMessageW(window,92,BM_GETCHECK,0,0)==BST_CHECKED;commit(std::move(candidate));return;}
        if(id==90||id==91){if(stage>=0&&!reaction().cyclic&&!reaction().circularMerge)add(stage,false,false,id==90?-1:1);return;}
        if(id==69){if(stage>=0&&!reaction().cyclic&&!reaction().circularMerge)add(stage,false,true);return;}
        if(id==35){auto& r=reaction();auto result=ui::form(window,L"여백·글자·자동 길이",{{L"줄 사이 여백 (pt)",number(r.rowGap)},{L"글자 크기 (pt, 0: 자동)",number(r.captionFontSize)},{L"화살표 길이",r.arrowLength==0?"0":"1",false,{L"설명에 맞춰 자동",L"현재 슬라이더 값 유지"}},{L"삭제한 순환 화살표","0",false,{L"현재 상태 유지",L"모두 복원"}}});if(result){double gap=numeric((*result)[0],0,4000),fontSize=numeric((*result)[1],0,100);checkpoint();r.rowGap=gap;r.captionFontSize=fontSize;if((*result)[2]=="0")r.arrowLength=0;if((*result)[3]=="1")r.hiddenArrows.clear();arrange();changed();}return;}
        if(id==34){checkpoint();arrange();changed();say(L"자동 정렬했습니다. Ctrl+Z: 되돌리기");return;}
    }
    void drawButton(const DRAWITEMSTRUCT& draw){
        FillRect(draw.hDC,&draw.rcItem,colors.panel);
        Graphics g(draw.hDC);g.SetSmoothingMode(SmoothingModeAntiAlias);const auto& p=appearance::palette();
        const bool enabled=(draw.itemState&ODS_DISABLED)==0;
        const bool active=(draw.itemState&ODS_SELECTED)||(draw.CtlID==32&&connecting)||(draw.CtlID==40&&comparing);
        RectF box(float(draw.rcItem.left),float(draw.rcItem.top),float(draw.rcItem.right-draw.rcItem.left),float(draw.rcItem.bottom-draw.rcItem.top));
        auto fillColor=active?p.accent:enabled?p.raised:p.panel;auto fg=enabled?(active?p.onAccent:p.text):p.muted;
        RectF tile(box.X+2,box.Y+2,box.Width-4,box.Height-4);appearance::rounded(g,tile,6,fillColor);
        if(draw.CtlID>=70&&draw.CtlID<=72){bool selected=int(draw.CtlID)-70==toolPage;appearance::rounded(g,tile,6,selected?p.accent:p.raised);wchar_t label[64]{};GetWindowTextW(draw.hwndItem,label,64);ui::drawLabel(g,label,tile,12.f,selected?p.onAccent:p.text,selected,true);return;}
        if(draw.CtlID==IDOK||draw.CtlID==IDCANCEL){colors.draw(draw,draw.CtlID==IDOK);return;}
        int symbol=121;switch(draw.CtlID){case 90:case 91:symbol=143;break;case 67:symbol=137;break;case 60:symbol=186;break;case 61:symbol=123;break;case 62:symbol=124;break;case 63:symbol=143;break;case 65:symbol=144;break;case 66:symbol=146;break;case 31:symbol=131;break;case 32:symbol=145;break;case 33:symbol=169;break;case 34:symbol=125;break;case 35:symbol=127;break;case 40:symbol=140;break;case 41:symbol=107;break;case 42:symbol=104;break;case 43:symbol=105;break;case 44:case 45:symbol=107;break;}
        if(draw.CtlID==44||draw.CtlID==45){Pen mark(fg,1.8f);float x=box.X+box.Width/2-3,y=box.Y+17;g.DrawEllipse(&mark,x-9,y-9,18.f,18.f);g.DrawLine(&mark,x+7,y+7,x+15,y+15);g.DrawLine(&mark,x-4,y,x+4,y);if(draw.CtlID==44)g.DrawLine(&mark,x,y-4,x,y+4);}
        else if(draw.CtlID==67){ui::drawLabel(g,L"에너지 단위 설정",tile,12,fg,false,true);return;}
        else icon(g,symbol,{box.X+(box.Width-26)/2,box.Y+4,26,26},fg);
        wchar_t label[128]{};GetWindowTextW(draw.hwndItem,label,128);ui::drawLabel(g,label,{box.X+2,box.GetBottom()-19,box.Width-4,16},10,fg,active,true);
        if(draw.itemState&ODS_FOCUS){Pen outline(p.accent,1);g.DrawRectangle(&outline,box.X+1,box.Y+1,box.Width-2,box.Height-2);}
    }
    static LRESULT CALLBACK procedure(HWND h,UINT msg,WPARAM wp,LPARAM lp){
        auto* self=reinterpret_cast<Editor*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(msg==WM_NCCREATE){self=static_cast<Editor*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);self->window=h;SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)self);}
        if(!self)return DefWindowProcW(h,msg,wp,lp);
        try{switch(msg){
        case WM_CREATE:{ui::enableButtonHelp();
            self->font=CreateFontW(-15,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,ui::interfaceFont());
            self->control(L"STATIC",L"배치 · 그림에서 직접 이동 가능",10);
            self->control(L"COMBOBOX",L"",11,CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP);
            for(auto label:{L"→ 직선",L"↓ 세로",L"↪ 여러 줄",L"⟳ 촉매 순환",L"직접 배치",L"⤵ 원형 분기·합류",L"◯ 원형 · 마지막 연결 없음",L"⟳ 촉매 순환 · 외부 분기"})SendDlgItemMessageW(h,11,CB_ADDSTRING,0,(LPARAM)label);
            self->control(L"BUTTON",L"에너지 표기·단위",67,BS_OWNERDRAW|WS_TABSTOP);
            self->control(L"COMBOBOX",L"",68,CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP);
            for(auto label:{L"종류 선택 (현재: 단위만)",L"ΔE",L"ΔG"})SendDlgItemMessageW(h,68,CB_ADDSTRING,0,(LPARAM)label);self->control(L"STATIC",L"에너지 단위",12);
            self->control(L"COMBOBOX",L"",13,CBS_DROPDOWN|WS_VSCROLL|WS_TABSTOP);
            for(auto label:{L"kcal mol^{-1}",L"kJ mol^{-1}",L"eV",L"단위 숨김"})SendDlgItemMessageW(h,13,CB_ADDSTRING,0,(LPARAM)label);
            self->control(L"STATIC",L"화살표 모양",14);self->control(L"COMBOBOX",L"",15,CBS_DROPDOWNLIST|WS_TABSTOP);
            for(auto label:{L"→ 정방향",L"⇌ 평형",L"← 역방향"})SendDlgItemMessageW(h,15,CB_ADDSTRING,0,(LPARAM)label);
            self->control(L"STATIC",L"화살표 길이",16);self->control(TRACKBAR_CLASSW,L"",17,TBS_HORZ|TBS_NOTICKS|WS_TABSTOP);SendDlgItemMessageW(h,17,TBM_SETRANGE,TRUE,MAKELONG(20,600));
            self->control(L"STATIC",L"여러 줄 · 한 줄의 그림 수 (1~40)",18);self->control(L"EDIT",L"3",19,WS_BORDER|ES_NUMBER|WS_TABSTOP);
            const wchar_t* tools[]={L"이름·에너지",L"데이터 편집",L"연결하기",L"분기 추가",L"자동 정렬",L"추가 설정"};for(int i=0;i<6;++i)self->control(L"BUTTON",tools[i],30+i,BS_OWNERDRAW|WS_TABSTOP);
            self->list=self->control(L"LISTBOX",L"",20,LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|WS_VSCROLL|WS_HSCROLL|WS_TABSTOP);
            const wchar_t* tools2[]={L"원본 비교",L"화면 맞춤",L"되돌리기",L"다시 실행",L"확대 +",L"축소 −"};for(int i=0;i<6;++i)self->control(L"BUTTON",tools2[i],40+i,BS_OWNERDRAW|WS_TABSTOP);
            self->control(L"STATIC",L"단계·연결 (더블클릭 편집)",21);self->control(L"STATIC",L"",28);self->control(L"EDIT",L"",29,WS_BORDER|ES_NUMBER|WS_TABSTOP);
            self->control(L"BUTTON",L"TS 구조 공간 (선택 사항)",92,BS_AUTOCHECKBOX|WS_TABSTOP);
            self->control(L"EDIT",L"",87,WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL);self->control(L"STATIC",L"분기명",88);
            self->control(L"BUTTON",L"⟳ 마지막 → 처음 연결",64,BS_AUTOCHECKBOX|WS_TABSTOP);
            const wchar_t* groups[]={L"구조 입력",L"단계 · 연결",L"배치 · 설정",L"보기",L"편집 기록"};for(int i=0;i<5;++i)self->control(L"STATIC",groups[i],23+i);
            self->control(L"STATIC",L"",22,SS_ENDELLIPSIS);
            for(int i=0;i<3;++i){self->control(L"EDIT",L"",80+i,WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL);self->control(L"STATIC",i==0?L"이름":i==1?L"에너지":L"곡률",83+i,SS_ENDELLIPSIS);}
            self->control(L"STATIC",L"선택 항목 · 즉시 미리보기",86,SS_ENDELLIPSIS);
            const wchar_t* drawingTools[]={L"그림 그리기",L"붙여넣기",L"파일 넣기",L"중간체 삽입"};for(int i=0;i<4;++i)self->control(L"BUTTON",drawingTools[i],60+i,BS_OWNERDRAW|WS_TABSTOP);
            self->control(L"BUTTON",L"단계·연결 삭제",65,BS_OWNERDRAW|WS_TABSTOP);self->control(L"BUTTON",L"단계 합치기",66,BS_OWNERDRAW|WS_TABSTOP);self->control(L"BUTTON",L"아래로 직선 추가",69,BS_OWNERDRAW|WS_TABSTOP);self->control(L"BUTTON",L"왼쪽으로 추가",90,BS_OWNERDRAW|WS_TABSTOP);self->control(L"BUTTON",L"오른쪽으로 추가",91,BS_OWNERDRAW|WS_TABSTOP);
            const wchar_t* toolPages[]={L"구조",L"배치",L"보기"};for(int i=0;i<3;i++)self->control(L"BUTTON",toolPages[i],70+i,BS_OWNERDRAW|WS_TABSTOP);
            self->tooltip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,0,0,0,0,h,nullptr,GetModuleHandleW(nullptr),nullptr);
            SendMessageW(self->tooltip,TTM_SETMAXTIPWIDTH,0,340);
            for(int id:{30,31,32,33,34,35,40,41,42,43,44,45,60,61,62,63}){wchar_t label[128]{};auto control=GetDlgItem(h,id);GetWindowTextW(control,label,128);TOOLINFOW tip{sizeof(tip)};tip.uFlags=TTF_IDISHWND|TTF_SUBCLASS;tip.hwnd=h;tip.uId=UINT_PTR(control);tip.lpszText=label;SendMessageW(self->tooltip,TTM_ADDTOOLW,0,(LPARAM)&tip);}
            self->message=self->control(L"STATIC",L"+ : 추가 / 분기 · 그림 영역 드래그: 이동 · 더블클릭: 구조 그리기 · F2: 이름·에너지 · Delete: 단계·연결 삭제",50);
            self->control(L"BUTTON",L"적용",IDOK,BS_OWNERDRAW|WS_TABSTOP);self->control(L"BUTTON",L"취소",IDCANCEL,BS_OWNERDRAW|WS_TABSTOP);
            self->sync();self->layout();ui::attachWindowHelp(h);return 0;}
        case WM_SIZE:self->layout();return 0;
        case WM_GETMINMAXINFO:{MONITORINFO m{sizeof(m)};GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&m);reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize={std::min(760L,m.rcWork.right-m.rcWork.left),std::min(620L,m.rcWork.bottom-m.rcWork.top)};return 0;}
        case WM_ERASEBKGND:return TRUE;
        case WM_PAINT:self->draw();return 0;
        case WM_PRINTCLIENT:self->paint((HDC)wp);return 0;
        case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:return self->colors.control(msg,(HDC)wp);
        case WM_MEASUREITEM:{auto* item=reinterpret_cast<MEASUREITEMSTRUCT*>(lp);if(item->CtlID==20){item->itemHeight=28;return TRUE;}break;}
        case WM_DRAWITEM:{auto& item=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);if(item.CtlID==20){if(item.itemID==UINT(-1))return TRUE;const auto& p=appearance::palette();Graphics g(item.hDC);bool active=item.itemState&ODS_SELECTED;SolidBrush brush(active?p.accent:p.panel);g.FillRectangle(&brush,RectF(float(item.rcItem.left),float(item.rcItem.top),float(item.rcItem.right-item.rcItem.left),float(item.rcItem.bottom-item.rcItem.top)));std::wstring text(size_t(SendMessageW(item.hwndItem,LB_GETTEXTLEN,item.itemID,0))+1,0);SendMessageW(item.hwndItem,LB_GETTEXT,item.itemID,(LPARAM)text.data());bool stage=int(item.itemData)>0;ui::drawLabel(g,text.c_str(),{float(item.rcItem.left+6),float(item.rcItem.top+3),float(item.rcItem.right-item.rcItem.left-12),22},stage?12.f:11.f,active?p.onAccent:stage?p.text:p.muted,stage,false);return TRUE;}self->drawButton(item);return TRUE;}
        case WM_COMMAND:{int id=LOWORD(wp),code=HIWORD(wp);
            if(id>=70&&id<=72&&code==BN_CLICKED){self->toolPage=id-70;self->layout(false);return 0;}
            if((id>=80&&id<=82)||id==87){if(code==EN_SETFOCUS)self->propertyGesture=0;if(code==EN_CHANGE)self->propertyChanged(id);return 0;}
            if(id==20&&code==LBN_SELCHANGE&&!self->updating){int row=int(SendMessageW(self->list,LB_GETCURSEL,0,0));if(row<0||size_t(row)>=self->listTargets.size())return 0;self->stage=self->listTargets[size_t(row)].first;self->edge=self->listTargets[size_t(row)].second;self->syncProperties();self->updateActions();self->layout();return 0;}
            if(id==20&&code==LBN_DBLCLK){self->editText();return 0;}
            if((id==11||id==13||id==15||id==68)&&(code==CBN_SELCHANGE||code==CBN_EDITCHANGE)){if(id==13&&code==CBN_SELCHANGE){int n=int(SendDlgItemMessageW(h,13,CB_GETCURSEL,0,0));wchar_t text[128]{};SendDlgItemMessageW(h,13,CB_GETLBTEXT,n,(LPARAM)text);SetDlgItemTextW(h,13,n==3?L"":text);}self->setting(id);return 0;}
            if(id==64&&code==BN_CLICKED){self->setting(id);return 0;}
            if(id==29&&code==EN_KILLFOCUS&&!self->updating){wchar_t number[32]{};GetDlgItemTextW(h,29,number,32);try{const int value=int(numeric(ui::utf8(number),20,600));self->lengthInvalid=false;self->length(value,true);}catch(const std::exception&){self->lengthInvalid=true;self->say(L"화살표 길이는 20~600 pt의 숫자로 입력하세요.");}return 0;}
            if(id==19&&code==EN_KILLFOCUS){self->setting(id);return 0;}
            if(code==BN_CLICKED)self->action(id);return 0;}
        case WM_HSCROLL:if((HWND)lp==GetDlgItem(h,17)){const int code=LOWORD(wp);if(!self->lengthGesture){self->checkpoint();self->lengthGesture=true;}self->length(int(SendDlgItemMessageW(h,17,TBM_GETPOS,0,0)),false);if(code==TB_ENDTRACK)self->lengthGesture=false;}return 0;
        case WM_LBUTTONDOWN:{Vec point{double(GET_X_LPARAM(lp)),double(GET_Y_LPARAM(lp))};POINT pt{LONG(point.x),LONG(point.y)};if(!PtInRect(&self->canvas,pt)||self->comparing)return 0;
            for(auto button:self->pluses)if((button.point-point).length()<11){
                if(button.branch&&!self->reaction().cyclic){HMENU menu=CreatePopupMenu();AppendMenuW(menu,MF_STRING,1,L"아래로 직선 추가");AppendMenuW(menu,self->canBranch()||!self->reaction().vertical?MF_STRING:MF_STRING|MF_GRAYED,2,L"분기 추가");POINT at{LONG(point.x),LONG(point.y)};ClientToScreen(h,&at);int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,at.x,at.y,0,h,nullptr);DestroyMenu(menu);if(choice)self->add(button.stage,choice==2,choice==1);
                }else self->add(button.stage,button.branch,false,self->reaction().cyclic?0:button.horizontal);return 0;}
            int stage=self->stageAt(point);if(self->connecting){if(stage<0){self->say(L"그림 영역 안에서 시작·도착을 지정하세요.");return 0;}if(self->connectFrom>=0&&self->connectFrom!=stage){self->checkpoint();connectMechanismStages(self->reaction(),self->connectFrom,stage);self->connectFrom=-1;self->changed(false);self->say(L"연결했습니다. 다른 두 단계를 선택하거나 Esc로 연결 모드를 종료하세요.");return 0;}self->connectFrom=stage;self->start=point;SetCapture(h);InvalidateRect(h,nullptr,TRUE);return 0;}
            self->stage=stage;self->edge=stage<0?self->edgeAt(point):-1;if(stage<0)self->selectCaption(point);self->sync();SetFocus(h);
            if(stage>=0){self->dragStage=stage;self->down=self->dragPoint=point;self->start=reactionSlot(self->reaction(),size_t(stage));SetCapture(h);}return 0;}
        case WM_CONTEXTMENU:{if((HWND)wp!=self->list||self->comparing)break;
            POINT at{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};if(at.x!=-1){POINT local=at;ScreenToClient(self->list,&local);auto hit=SendMessageW(self->list,LB_ITEMFROMPOINT,0,MAKELPARAM(local.x,local.y));if(HIWORD(hit))return 0;SendMessageW(self->list,LB_SETCURSEL,LOWORD(hit),0);SendMessageW(h,WM_COMMAND,MAKEWPARAM(20,LBN_SELCHANGE),0);}else{GetCursorPos(&at);}
            HMENU menu=CreatePopupMenu();AppendMenuW(menu,MF_STRING,30,L"이름·에너지 편집");AppendMenuW(menu,MF_STRING,60,L"구조 편집");AppendMenuW(menu,self->stage>=0&&!self->reaction().cyclic&&!self->reaction().circularMerge?MF_STRING:MF_STRING|MF_GRAYED,69,L"아래로 직선 추가");AppendMenuW(menu,self->canBranch()?MF_STRING:MF_STRING|MF_GRAYED,33,L"분기 추가");for(int id:{90,91})AppendMenuW(menu,self->stage>=0&&!self->reaction().cyclic&&!self->reaction().circularMerge?MF_STRING:MF_STRING|MF_GRAYED,id,id==90?L"왼쪽으로 추가":L"오른쪽으로 추가");AppendMenuW(menu,MF_STRING,65,L"단계·연결 삭제");int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,at.x,at.y,0,h,nullptr);DestroyMenu(menu);if(choice)self->action(choice);return 0;}
        case WM_RBUTTONDOWN:{POINT point{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};if(PtInRect(&self->canvas,point)){self->rightDragging=true;self->panDown={double(point.x),double(point.y)};self->panOffset=self->offset;SetCapture(h);}return 0;}
        case WM_RBUTTONUP:self->rightDragging=false;if(GetCapture()==h)ReleaseCapture();return 0;
        case WM_CAPTURECHANGED:self->rightDragging=false;return 0;
        case WM_MOUSEMOVE:{Vec point{double(GET_X_LPARAM(lp)),double(GET_Y_LPARAM(lp))};if(self->rightDragging){self->offset=self->panOffset+point-self->panDown;InvalidateRect(h,nullptr,FALSE);return 0;}if(self->dragStage>=0){self->dragPoint=point;InvalidateRect(h,nullptr,TRUE);}if(self->connectFrom>=0){self->start=point;InvalidateRect(h,nullptr,TRUE);}return 0;}
        case WM_LBUTTONUP:{Vec point{double(GET_X_LPARAM(lp)),double(GET_Y_LPARAM(lp))};ReleaseCapture();
            if(self->connecting&&self->connectFrom>=0){int target=self->stageAt(point);if(target>=0&&target!=self->connectFrom){self->checkpoint();connectMechanismStages(self->reaction(),self->connectFrom,target);self->connectFrom=-1;self->changed(false);self->say(L"연결했습니다. 화살표 클릭 → Delete: 삭제 · 자동 정렬: 재배치");}return 0;}
            if(self->dragStage>=0){int moved=self->dragStage;self->dragStage=-1;if((point-self->down).length()>3){self->checkpoint();auto& r=self->reaction();makeMechanismGraph(r);r.fixedFrames=true;r.circularMerge=false;auto delta=(point-self->down)*(1/self->scale);double stepX=r.spacing;double stepY=r.slotHeight+std::max(r.rowGap,mechanismCaptionHeight(r,Style{})+80);auto originalPosition=reactionSlot(r,size_t(moved));r.slotGrid[moved]=r.slotGrid[moved]+Vec{delta.x/std::max(1.,stepX),delta.y/std::max(1.,stepY)};self->draft.translate(r.slots[moved].members,reactionSlot(r,size_t(moved))-originalPosition);self->arrange();self->changed(false);self->say(L"그림 영역을 이동했습니다. Ctrl+Z: 되돌리기");}}return 0;}
        case WM_LBUTTONDBLCLK:{if(self->comparing)return 0;Vec point{double(GET_X_LPARAM(lp)),double(GET_Y_LPARAM(lp))};int ts=self->tsAt(point);if(ts>=0){self->stage=-1;self->edge=ts;self->structure(60);self->sync();return 0;}if(self->selectCaption(point)){self->editText();self->sync();return 0;}int hit=self->stageAt(point);if(hit>=0){self->stage=hit;self->edge=-1;self->structure(60);}else{self->stage=-1;self->edge=self->edgeAt(point);if(self->edge>=0){if(size_t(self->edge)<self->reaction().links.size()&&!self->reaction().links[size_t(self->edge)].members.empty())self->structure(60);else self->editText();}}return 0;}
        case WM_MOUSEWHEEL:{POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(h,&p);if(PtInRect(&self->canvas,p)){Vec before=self->world({double(p.x),double(p.y)});self->scale=std::clamp(self->scale*(GET_WHEEL_DELTA_WPARAM(wp)>0?1.15:1/1.15),.03,6.);self->offset=Vec{double(p.x),double(p.y)}-before*self->scale;InvalidateRect(h,nullptr,TRUE);}return 0;}
        case WM_CLOSE:DestroyWindow(h);return 0;
        }}catch(const std::exception& error){const bool internal=dynamic_cast<const std::out_of_range*>(&error)!=nullptr;self->say(internal?L"선택한 항목이 바뀌었습니다. 그림 영역이나 연결을 다시 선택하세요.":ui::wide(error.what()).c_str());}
        return DefWindowProcW(h,msg,wp,lp);
    }
};
}
std::optional<std::vector<std::string>> mechanismAdditionDetails(HWND parent,const Reaction& reaction,size_t from,bool branch){
    if(from>=reaction.slots.size())return {};
    return ui::form(parent,branch?L"분기 이름·에너지":L"단계 추가 · 이름·에너지",{
            {branch?L"분기점 이름":L"시작 단계 이름",reaction.slots[from].label,false,{},false,4,true},
            {branch?L"분기점 에너지":L"시작 단계 에너지",reaction.slots[from].energy,false,{},false,4,true},
            {L"새 단계 이름","Intermediate "+std::to_string(reaction.slots.size()+1),false,{},false,4,true},
            {L"새 단계 에너지","",false,{},false,4,true},
            {L"새 연결 TS 이름","TS"+std::to_string(reaction.slots.size()+1),false,{},false,4,true},
            {L"TS 에너지","",false,{},false,4,true}});
}
std::optional<Document> mechanismEditor(HWND parent,const Document& draft,int owner,const Document* original,const MechanismEditorCallbacks& callbacks){
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_BAR_CLASSES};InitCommonControlsEx(&controls);
    WNDCLASSW wc{};wc.lpfnWndProc=Editor::procedure;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"YoungDrawMechanismEditor";wc.style=CS_DBLCLKS;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassW(&wc);
    Editor editor;editor.draft=draft;editor.source=original?*original:draft;editor.owner=owner;editor.callbacks=callbacks;
    MONITORINFO m{sizeof(m)};GetMonitorInfoW(MonitorFromWindow(parent,MONITOR_DEFAULTTONEAREST),&m);
    int width=std::min(1280L,m.rcWork.right-m.rcWork.left),height=std::min(900L,m.rcWork.bottom-m.rcWork.top);auto r=ui::ownedWindowRect(parent,width,height);
    HWND window=CreateWindowExW(0,wc.lpszClassName,original?L"메커니즘 변환 미리보기 · 적용 전 편집":L"메커니즘 편집 · 그림에서 직접 수정",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,r.left,r.top,width,height,parent,nullptr,wc.hInstance,&editor);
    if(!window)throw std::runtime_error("메커니즘 편집창을 열 수 없습니다.");appearance::titlebar(window);EnableWindow(parent,FALSE);ShowWindow(window,SW_SHOW);
    MSG msg{};while(IsWindow(window)){
        auto result=GetMessageW(&msg,nullptr,0,0);if(result<=0){if(result==0)PostQuitMessage(int(msg.wParam));break;}
        if(msg.message==WM_KEYDOWN){bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;bool edit=false;wchar_t cls[32]{};GetClassNameW(GetFocus(),cls,32);edit=wcscmp(cls,L"Edit")==0;
            if(edit&&GetParent(msg.hwnd)==window&&GetDlgCtrlID(msg.hwnd)==29&&msg.wParam==VK_RETURN){SendMessageW(window,WM_COMMAND,MAKEWPARAM(29,EN_KILLFOCUS),reinterpret_cast<LPARAM>(msg.hwnd));if(!editor.lengthInvalid)SetFocus(editor.list);continue;}
            if(edit&&GetParent(msg.hwnd)==window&&GetDlgCtrlID(msg.hwnd)>=80&&GetDlgCtrlID(msg.hwnd)<=82&&msg.wParam==VK_RETURN){if(!editor.propertyInvalid)SetFocus(editor.list);continue;}
            if(!edit&&(msg.wParam==VK_DELETE||msg.wParam==VK_BACK)){try{editor.remove();}catch(const std::exception& e){editor.say(ui::wide(e.what()).c_str());}continue;}
            if(!edit&&ctrl&&(msg.wParam=='Z'||msg.wParam=='Y')){editor.action(msg.wParam=='Z'?42:43);continue;}
            if(msg.wParam==VK_ESCAPE&&(editor.connecting||editor.comparing)){editor.connecting=false;editor.connectFrom=-1;if(editor.comparing)editor.action(40);InvalidateRect(window,nullptr,TRUE);continue;}
            if(!edit&&ctrl&&msg.wParam=='V'){try{editor.structure(61);}catch(const std::exception& e){editor.say(ui::wide(e.what()).c_str());}continue;}
            if(!edit&&msg.wParam==VK_F2){editor.editText();continue;}
        }
        if(!IsDialogMessageW(window,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    }
    if(IsWindow(window))DestroyWindow(window);EnableWindow(parent,TRUE);SetActiveWindow(parent);
    if(editor.accepted)return std::move(editor.draft);return {};
}
}
