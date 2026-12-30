#include "win_editor_render.h"
#include "drawing_geometry.h"
#include "win_editor_canvas.h"
#include "win_editor_chrome.h"
#include "win_editor_clipboard.h"
#include "win_editor_commands.h"
#include "win_editor_tool_options.h"
#include "win_editor_plot.h"
#include "win_editor_pointer.h"
#include "win_editor_tabs.h"
#include "win_editor_reaction.h"
#include "win_editor_state.h"
#include "win_editor_shortcuts.h"
#include "win_editor_structure.h"
#include "win_editor_text.h"
#include "cdxml.h"
#include "mechanism_data.h"
#include "plot_data.h"
#include "win_ui.h"
#include "win_dialogs.h"

namespace yd::editor {

static std::vector<int> dragSelection;
struct RotationDrag {
    Vec pivot;
    std::vector<int> ids;
};
static std::optional<RotationDrag> rotationDrag;
static std::optional<InlineTarget> energyDrag,stageArrowDrag;
static std::optional<CrossingCaption> crossingDrag,gapDrag;
struct PlotLevelDrag { int owner,state,path; PlotDragScale scale; bool horizontal; };
static std::optional<PlotLevelDrag> plotLevelDrag;
struct PlotAxisDrag {int owner;bool horizontal;double xLength,yLength,width,height;};
static std::optional<PlotAxisDrag> plotAxisDrag;
static bool beginPlotAxisDrag(const Scene& sc,Vec at){
    if(selection.size()!=1||doc.isLocked(selection[0]))return false;
    const auto found=sc.plotAxes.find(selection[0]);if(found==sc.plotAxes.end())return false;const auto& a=found->second;
    const double x=(screen(a.xEnd)-at).length(),y=(screen(a.yEnd)-at).length();if(std::min(x,y)>10)return false;
    const auto* p=plot(selection[0]);plotAxisDrag=PlotAxisDrag{p->id,x<=y,(a.xEnd-a.origin).length(),(a.yEnd-a.origin).length(),p->width,p->height};return true;
}
struct StagePositionDrag { int owner; size_t slot; };
static std::optional<StagePositionDrag> stagePositionDrag;

static bool beginPlotLevelDrag(const Scene& sc,Vec cursor,bool horizontal){
    double closest=8;
    for(auto owner=sc.plotSnapPoints.rbegin();owner!=sc.plotSnapPoints.rend();++owner){
        if(doc.isLocked(owner->first))continue;
        for(const auto& point:owner->second){
            const double distance=(screen(point.p)-cursor).length();
            if(distance>=closest)continue;
            closest=distance;
            plotLevelDrag=PlotLevelDrag{owner->first,point.state,point.path,sc.plotDragScales.at(owner->first),horizontal};
        }
    }
    if(!plotLevelDrag)return false;
    selection={plotLevelDrag->owner};
    targetContainer=plotLevelDrag->owner;targetSlot=size_t(plotLevelDrag->state);
    const auto& state=plot(targetContainer)->states[targetSlot];targetAbove=!state.above.empty()||state.below.empty();
    sidebarPage=1;
    status=horizontal?L"준위 가로 간격 조정 · Esc: 취소":
        L"에너지 높이 조정 · Shift: 축 눈금에 맞춤 · Alt+드래그: 가로 이동";
    return true;
}

static bool beginStagePositionDrag(Vec cursor){
    if(!guides)return false;
    double nearest=1e30;
    for(const auto& r:doc.reactions){
        if(r.cyclic||r.circularMerge||doc.isLocked(r.id))continue;
        for(size_t i=0;i<r.slots.size();++i){
            Vec offset=cursor-reactionSlot(r,i);
            if(std::abs(offset.x)>r.slotWidth/2||std::abs(offset.y)>r.slotHeight/2||offset.length()>=nearest)continue;
            nearest=offset.length();
            stagePositionDrag=StagePositionDrag{r.id,i};
        }
    }
    if(!stagePositionDrag)return false;
    targetContainer=stagePositionDrag->owner;
    targetSlot=stagePositionDrag->slot;
    selection={targetContainer};
    sidebarPage=0;
    status=L"단계 자유 배치 · Shift: 수평 또는 수직 · Esc: 취소";
    return true;
}

static void updatePlotLevel(Vec delta){
    const auto& edit=*plotLevelDrag;
    auto& graph=*plot(edit.owner);
    const auto i=size_t(edit.state);
    if(edit.horizontal){
        const double span=graph.width-154;
        if(span<=0)return;
        const double at=plotStateFraction(graph,i);
        const double previous=i?plotStateFraction(graph,i-1):0.;
        const double next=i+1<graph.states.size()?plotStateFraction(graph,i+1):1.;
        const double low=i?previous+std::min(.01,(at-previous)*.5):0.;
        const double high=i+1<graph.states.size()?next-std::min(.01,(next-at)*.5):1.;
        const double position=std::clamp(at+delta.x/span,low,high);
        if(std::abs(position-at)<1e-9)return;
        graph.states[i].position=position;
        auto movement=Vec{(position-at)*span,0};
        doc.translate(graph.states[i].above,movement,false);
        doc.translate(graph.states[i].below,movement,false);
        return;
    }
    auto& energy=graph.series.empty()?graph.states[i].energy:graph.series.at(edit.path).values[i];
    const double axisStep=energyAxis(graph).step;
    const double step=GetKeyState(VK_SHIFT)&0x8000?axisStep:std::min(.1,axisStep/10);
    const double low=std::clamp(edit.scale.low,-1e6,1e6), high=std::clamp(edit.scale.high,-1e6,1e6);
    const auto bands=energyDisplayBands(graph);double proposed=energy-delta.y*edit.scale.unitsPerPoint;
    if(!bands.empty()){
        const double base=displayEnergy(bands,low),span=displayEnergy(bands,high)-base;
        const double target=std::clamp((displayEnergy(bands,energy)-base-delta.y*edit.scale.unitsPerPoint)/span,0.,1.);
        double a=low,b=high;
        for(int pass=0;pass<44;++pass){const double value=(a+b)/2;energy=value;
            const auto candidate=energyDisplayBands(graph);const double start=displayEnergy(candidate,low),end=displayEnergy(candidate,high);
            if((displayEnergy(candidate,value)-start)/(end-start)<target)a=value;else b=value;
        }
        proposed=(a+b)/2;
    }
    const double next=std::round(proposed/step)*step;
    energy=std::clamp(next,low,high);
    setPlotEnergy(graph,size_t(edit.path),i,energy);
    status=L"에너지 "+ui::wide(number(energy)+" "+graph.unit)+L" · Esc: 취소";
    graph.yMin=edit.scale.low;
    graph.yMax=edit.scale.high;
}

static void updateStagePosition(Vec delta){
    auto& r=*reaction(stagePositionDrag->owner);
    std::vector<Vec> centers;
    for(size_t i=0;i<r.slots.size();++i)centers.push_back(reactionSlot(r,i));
    makeMechanismGraph(r);
    r.fixedFrames=true;
    const double pitch=r.slotHeight+std::max(r.rowGap,mechanismCaptionHeight(r,Style{})+80);
    const auto index=stagePositionDrag->slot;
    auto offset=centers[index]-r.p;
    delta.x=std::clamp(delta.x,-r.spacing*100-offset.x,r.spacing*100-offset.x);
    delta.y=std::clamp(delta.y,-pitch*100-offset.y,pitch*100-offset.y);
    centers[index]=centers[index]+delta;
    r.slotGrid.clear();
    for(auto center:centers)r.slotGrid.push_back({(center.x-r.p.x)/r.spacing,(center.y-r.p.y)/pitch});
    doc.translate(r.slots[index].members,delta,false);
}

static bool energyDestination(const Reaction& r,const Slot& slot){
    return !slot.members.empty()&&slot.energy.empty()&&!doc.isLocked(r.id)&&
        (!energyDrag->role||r.id==energyDrag->owner);
}
static Rect energyArea(const Reaction& r,size_t i){
    const Vec c=reactionSlot(r,i);
    return {c.x-r.slotWidth/2,c.y-r.slotHeight/2,r.slotWidth,r.slotHeight+4*mechanismFontSize(r,doc.style)};
}
static bool inside(Rect b,Vec p){return p.x>=b.x&&p.x<=b.x+b.w&&p.y>=b.y&&p.y<=b.y+b.h;}

Scene energyDragPreview(const Scene& scene){
    Scene preview;
    if(!dragging||!moved||!energyDrag)return preview;
    Vec offset=(mouse-down)*(1/zoom);
    const Vec cursor=world(mouse);
    bool valid=false;
    for(const auto& r:doc.reactions)for(size_t i=0;i<r.slots.size();++i){
        const auto b=energyArea(r,i);
        const bool hovered=inside(b,cursor),allowed=energyDestination(r,r.slots[i]);
        valid|=hovered&&allowed;
        if(!allowed&&!hovered)continue;
        Primitive outline;
        outline.type=Primitive::Line;
        outline.color=allowed?"#008778":"#d6203b";
        outline.width=(hovered?2.5:1.2)/zoom;
        outline.points={{b.x,b.y},{b.x+b.w,b.y},{b.x+b.w,b.y+b.h},{b.x,b.y+b.h},{b.x,b.y}};
        preview.items.push_back(std::move(outline));
    }
    for(auto item:scene.items)if(item.type==Primitive::Text&&item.owner==energyDrag->owner&&
        item.textRole==energyDrag->role&&item.textIndex==energyDrag->index){
        item.color=valid?"#008778":"#d6203b";
        for(auto& point:item.points)point=point+offset;
        preview.items.push_back(std::move(item));
    }
    return preview;
}

static void dropEnergy(Vec p){
    int owner=0;size_t slot=0;double best=1e30;
    for(auto& r:doc.reactions){
        if(doc.isLocked(r.id)||(energyDrag->role&&r.id!=energyDrag->owner))continue;
        for(size_t i=0;i<r.slots.size();i++){
            if(!energyDestination(r,r.slots[i])||!inside(energyArea(r,i),p))continue;
            Vec c=reactionSlot(r,i);
            double distance=(p-c).length();
            if(distance<best){best=distance;owner=r.id;slot=i;}
        }
    }
    if(owner&&attachMechanismEnergy(doc,energyDrag->owner,energyDrag->role,energyDrag->index,owner,slot)){
        history.checkpoint(dragBefore);
        selection={owner};
        status=L"구조 아래로 에너지를 옮겼습니다. Ctrl+Z: 되돌리기";
        changed();
    }else status=L"에너지 칸이 비어 있는 구조나 그 아래에 놓으세요.";
}

BondKind kind(){return tool==Double?BondKind::Double:tool==Triple?BondKind::Triple:tool==Wedge?BondKind::Wedge:tool==Hash?BondKind::Hash:tool==Delocalized?(partialTripleBond?BondKind::PartialTriple:BondKind::Aromatic):tool==DottedBond?BondKind::Dot:BondKind::Single;}
namespace {
struct WheelAngle {
    int atom=-1,remainder=0;
    Tool mode=Select;
    double direction=0,degrees=0;
    bool chosen=false;
};
WheelAngle wheelAngle;

constexpr int bondStepDegrees=10;
Vec directedBond(Vec center,Vec pointer,int id){
    constexpr double step=bondStepDegrees*pi/180;
    const Vec delta=pointer-center;
    const double angle=std::round(std::atan2(delta.y,delta.x)/step)*step;
    return center+Vec{std::cos(angle),std::sin(angle)}*defaultBondLength(doc,id,kind(),element);
}
bool angleTool(){return tool==Single||tool==Double||tool==Triple;}
bool angleActive(int id){
    return wheelAngle.chosen&&wheelAngle.atom==id&&wheelAngle.mode==tool&&angleTool();
}
Vec wheelEndpoint(int id){
    Vec originPoint=id?doc.atom(id)->p:world(down);
    double a=wheelAngle.direction;
    return originPoint+Vec{std::cos(a),std::sin(a)}*defaultBondLength(doc,id,kind(),element);
}
}
void resetBondAngle(){wheelAngle={};}
std::wstring bondAngleLabel(){
    if(!angleActive(drawing?startAtom:hoverAtom))return {};
    return ui::wide(number(std::min(wheelAngle.degrees,360-wheelAngle.degrees)))+L"°";
}

int bondGuideHit(Vec at,double pickRadius){
    const auto position=world(at);
    const int direct=atomHit(position,pickRadius);
    if(direct||!hoverAtom||!angleTool()||drawing||dragging||boxing||panning||inlineEdit)return direct;
    // Extend only the last acquired guide. Existing bonds remain clickable.

    const auto* anchor=doc.atom(hoverAtom);
    if(!anchor||doc.isLocked(hoverAtom))return 0;
    const double guideRadiusPx=std::max(38.0,defaultBondLength(doc,hoverAtom,kind(),element)*zoom+4.0);
    if((screen(anchor->p)-at).length()>guideRadiusPx)return 0;
    return doc.bondAt(position,5/zoom)?0:hoverAtom;
}

bool scrollBondAngle(Vec at,int delta){
    if(!angleTool()||dragging||boxing||panning||inlineEdit||!canvas(at))return false;
    int id=drawing?startAtom:bondGuideHit(at,atomPickRadius);
    if(!drawing&&!id)return false;
    if(id&&(!doc.atom(id)||doc.isLocked(id)))return false;
    if(!drawing){hoverAtom=id;hoverBond=0;mouse=at;}
    if(wheelAngle.atom!=id||wheelAngle.mode!=tool){
        resetBondAngle();
        wheelAngle.atom=id;
        wheelAngle.mode=tool;
    }
    wheelAngle.remainder+=delta;
    int steps=wheelAngle.remainder/WHEEL_DELTA;
    wheelAngle.remainder%=WHEEL_DELTA;
    if(!steps)return true;

    // Measure from the first existing bond, or the positive horizontal axis.
    const Vec center=id?doc.atom(id)->p:world(down);
    double base=0;
    std::vector<double> occupied;
    if(id)for(const auto& edge:doc.bonds){
        int other=edge.a==id?edge.b:edge.b==id?edge.a:0;
        if(!other)continue;
        Vec v=doc.atom(other)->p-center;
        if(v.length()>.001)occupied.push_back(std::atan2(v.y,v.x));
    }
    if(!occupied.empty())base=occupied.front();
    std::vector<double> stops;
    for(int i=0;i<360;i+=bondStepDegrees)stops.push_back(i);
    for(double a:{104.5,109.5}){stops.push_back(a);stops.push_back(360-a);}
    std::sort(stops.begin(),stops.end());
    stops.erase(std::remove_if(stops.begin(),stops.end(),[&](double degrees){
        double a=base-degrees*pi/180;
        return std::any_of(occupied.begin(),occupied.end(),[&](double b){
            return std::abs(std::remainder(a-b,2*pi))<.001;
        });
    }),stops.end());
    if(stops.empty())return true;
    Vec v=(drawing?endpoint(at):clickBondEndpoint(id,at))-center;
    double angle=wheelAngle.chosen?wheelAngle.degrees:
        std::fmod((base-std::atan2(v.y,v.x))*180/pi+360,360.);
    while(steps){
        if(steps>0){
            auto it=std::upper_bound(stops.begin(),stops.end(),angle+.0001);
            angle=it==stops.end()?stops.front():*it;
            --steps;
        }else{
            auto it=std::lower_bound(stops.begin(),stops.end(),angle-.0001);
            angle=it==stops.begin()?stops.back():*std::prev(it);
            ++steps;
        }
    }
    wheelAngle.chosen=true;
    wheelAngle.degrees=angle;
    wheelAngle.direction=base-angle*pi/180;
    redraw();
    return true;
}

Vec sproutPoint(int id){return bondEndpoint(doc,id,doc.atom(id)->p,kind());}
Vec clickBondEndpoint(int id,Vec pointer){
    if(angleActive(id))return wheelEndpoint(id);
    const auto at=doc.atom(id)->p;
    // A small dead zone preserves automatic placement for exact-center clicks.
    const bool directed=(pointer-screen(at)).length()>2;
    if(directed&&angleTool())return directedBond(at,world(pointer),id);
    const auto desired=directed?world(pointer):at;
    return bondEndpoint(doc,id,desired,kind(),element);
}
Vec endpoint(Vec p){
    if(angleActive(startAtom))return wheelEndpoint(startAtom);
    Vec a=startAtom?doc.atom(startAtom)->p:world(down);
    int target=atomHit(world(p),8);
    if(target&&target!=startAtom)return doc.atom(target)->p;
    if((p-down).length()<5)return startAtom?clickBondEndpoint(startAtom,down):
        a+Vec{std::cos(-pi/6),std::sin(-pi/6)}*defaultBondLength(doc,0,kind(),element);
    if(GetKeyState(VK_MENU)&0x8000)return world(p);
    if(angleTool())return directedBond(a,world(p),startAtom);
    if(startAtom)return bondEndpoint(doc,startAtom,world(p),kind(),element);
    return snapped(a,world(p),defaultBondLength(doc,0,kind(),element));
}
int objectAt(Vec p){auto sc=scene();for(auto it=doc.objects.rbegin();it!=doc.objects.rend();++it){if(doc.isLocked(it->id))continue;auto box=sc.objectBounds.find(it->id);if(box==sc.objectBounds.end())continue;auto b=box->second;double t=5/zoom;if(p.x<b.x-t||p.x>b.x+b.w+t||p.y<b.y-t||p.y>b.y+b.h+t)continue;if(hitObject(sc,it->id,p,t))return it->id;}
 for(auto& r:doc.reactions){if(doc.isLocked(r.id))continue;auto b=sc.objectBounds[r.id];if(p.x>=b.x-5&&p.x<=b.x+b.w+5&&p.y>=b.y-5&&p.y<=b.y+b.h+5)return r.id;}for(auto& plot:doc.plots){if(doc.isLocked(plot.id))continue;auto b=sc.objectBounds[plot.id];if(p.x>=b.x-5&&p.x<=b.x+b.w+5&&p.y>=b.y-5&&p.y<=b.y+b.h+5)return plot.id;}return 0;}
int drawingItemAt(Vec p){
    const Vec at=world(p);
    int id=atomHit(at,isBenzeneTool()?benzenePickRadius:atomPickRadius);
    if(!id)id=doc.bondAt(at,5/zoom);
    return id?id:objectAt(at);
}

static void beginRotation(Vec p){
    auto ids=selection;
    const int hit=drawingItemAt(p);
    const bool wholeMolecules=ids.empty()&&hit;
    if(wholeMolecules)ids=groupedSelection({hit});
    if(ids.empty())return;
    try{
        dragBefore=dragBase=doc;
        Vec pivot;
        selection=transformStructures(dragBase,ids,0,false,false,&pivot,wholeMolecules);
        rotationDrag=RotationDrag{pivot,selection};
        dragging=true;
        moved=copyDrag=false;
        SetCapture(win);
    }catch(const std::exception& e){
        status=ui::wide(e.what());
    }
    redraw();
}

static void updateRotation(){
    const Vec pivot=screen(rotationDrag->pivot);
    const Vec start=down-pivot,current=mouse-pivot;
    double degrees;
    if(start.length()<6){
        // At the pivot there is no starting angle. Use horizontal movement.
        degrees=mouse.x-down.x;
    }else{
        if(current.length()<2)return;
        degrees=std::atan2(start.x*current.y-start.y*current.x,start.x*current.x+start.y*current.y)*180/pi;
    }
    if(GetKeyState(VK_SHIFT)&0x8000)degrees=std::round(degrees/15)*15;
    doc=dragBase;
    transformStructures(doc,rotationDrag->ids,degrees,false,false,nullptr,false);
    status=L"회전 "+ui::wide(number(degrees))+L"° · Shift: 15° 단위 · Esc: 취소";
}

bool pickSlot(Vec p){if(!guides)return false;for(auto& r:doc.reactions)if(!doc.isLocked(r.id))for(size_t i=0;i<r.slots.size();i++){Vec c=reactionSlot(r,i);if(std::abs(p.x-c.x)<r.slotWidth/2&&std::abs(p.y-c.y)<r.slotHeight/2){targetContainer=r.id;targetSlot=i;targetAbove=false;sidebarPage=0;selection={r.id};status=L"구조 삽입 영역 선택: Ctrl+V로 복사한 구조를 삽입합니다.";redraw();return true;}}
 for(auto& plot:doc.plots)if(!doc.isLocked(plot.id))for(size_t i=0;i<plot.states.size();i++)for(bool above:{false,true}){Vec c=plotAnchor(plot,i,above);if(std::abs(p.x-c.x)<24&&std::abs(p.y-c.y)<27.5){targetContainer=plot.id;targetSlot=i;targetAbove=above;sidebarPage=1;selection={plot.id};status=L"그래프 삽입 영역 선택: Ctrl+V로 복사한 구조를 삽입합니다.";redraw();return true;}}return false;}
static bool beginArrowHandle(const Scene& sc,Vec p){
    if(selection.size()!=1||(GetKeyState(VK_CONTROL)&0x8000)||doc.isLocked(selection.front()))return false;
    const auto found=sc.arrowPaths.find(selection.front());
    if(found==sc.arrowPaths.end()||found->second.size()<2)return false;
    const auto& path=found->second;
    int handle=-1;
    double nearest=8;
    for(size_t i=0;i<path.size();++i){
        if(i!=0&&i+1!=path.size()&&path.size()!=4)continue;
        const double distance=(screen(path[i])-p).length();
        if(distance<nearest){handle=int(i);nearest=distance;}
    }
    if(handle<0)return false;
    dragBefore=doc;
    dragBase=doc;
    for(auto& object:dragBase.objects)if(object.id==selection.front()){
        object.points=path;
        object.autoRoute=false;
        object.sourceAtom=object.targetAtom=object.sourceBond=object.targetBond=0;
    }
    curveHandle=handle;
    curveOwner=selection.front();
    dragging=true;
    moved=copyDrag=false;
    SetCapture(win);
    status=L"화살표 조절점 이동 · Shift: 수평 또는 수직 · Esc: 취소";
    redraw();
    return true;
}
std::optional<yd::Rect> selectionFrame(const Scene& sc,const std::vector<int>& ids){
    std::optional<yd::Rect> frame;
    for(int id:ids){
        yd::Rect box;
        if(auto it=sc.objectBounds.find(id);it!=sc.objectBounds.end())box=it->second;
        else if(auto* a=doc.atom(id))box={a->p.x,a->p.y,0,0};
        else continue;
        if(!frame){frame=box;continue;}
        auto& b=*frame;
        const double x=std::min(b.x,box.x),y=std::min(b.y,box.y);
        b={x,y,std::max(b.x+b.w,box.x+box.w)-x,std::max(b.y+b.h,box.y+box.h)-y};
    }
    return frame;
}
namespace {
struct DuplicateOrigin {
    size_t tab;
    std::vector<int> ids;
    Vec origin;
};
DuplicateOrigin lastCopy{};
void appendCopy(const Document& fragment,Vec offset){
    const auto box=makeScene(fragment).bounds;
    int first=doc.nextId;
    doc.append(fragment,offset);
    selection.clear();
    for(int id:doc.allIds())if(id>=first)selection.push_back(id);
    lastCopy={activeDocument,selection,{box.x,box.y}};
}
struct CopyPreview {
    Scene scene;
    Vec start,offset;
    bool held=false;
};
std::optional<CopyPreview> previewCopy;
struct GapGuide {bool vertical;double first,second,length,cross;};
struct Alignment {
    std::vector<GapGuide> gaps;
    std::optional<std::pair<Vec,Vec>> reference;
    std::optional<yd::Rect> moving;
    std::vector<yd::Rect> targets;
    std::optional<double> x,y;
};
Alignment alignment;
void beginAlignment(){
    alignment={};
    if(!guides||selection.empty())return;
    // Standalone captions follow the pointer without snapping to adjacent arrows.
    if(selection.size()==1)for(const auto& object:doc.objects)
        if(object.id==selection.front()&&object.kind==ObjectKind::Text)return;
    // Moving a single node or a bond is a geometry edit.
    if(selection.size()==1&&(doc.atom(selection.front())||doc.bond(selection.front())))return;
    const auto& sc=sceneForPaint(true);
    alignment.moving=selectionFrame(sc,selection);
    if(!alignment.moving)return;
    std::set<int> visited(selection.begin(),selection.end());
    for(const auto& a:doc.atoms)if(!visited.count(a.id)){
        auto group=doc.component(a.id);
        const bool overlaps=std::any_of(group.begin(),group.end(),[&](int id){return visited.count(id)>0;});
        visited.insert(group.begin(),group.end());
        if(!overlaps)if(auto box=selectionFrame(sc,group))alignment.targets.push_back(*box);
    }
    for(const auto& [id,b]:sc.objectBounds)
        if(!visited.count(id)&&!doc.bond(id)&&!doc.atom(id))alignment.targets.push_back(b);
}
void matchSpacing(bool vertical,Vec delta,double& correction,std::optional<double>& line){
    auto b=*alignment.moving;
    double start=vertical?b.y+delta.y:b.x+delta.x;
    double size=vertical?b.h:b.w;
    double cross=vertical?b.x+delta.x+b.w/2:b.y+delta.y+b.h/2;
    struct Span {double lo,hi;};
    std::vector<Span> row;
    for(auto t:alignment.targets){
        double edge=vertical?t.x:t.y;
        if(cross<edge||cross>edge+(vertical?t.w:t.h))continue;
        row.push_back(vertical?Span{t.y,t.y+t.h}:Span{t.x,t.x+t.w});
    }
    std::sort(row.begin(),row.end(),[](Span a,Span b){return a.lo<b.lo;});
    std::optional<GapGuide> best;
    auto consider=[&](double position,double first,double second,double gap){
        if(gap<=0||std::abs(position-start)>=std::abs(correction))return;
        correction=position-start;
        best=GapGuide{vertical,first,second,gap,cross};
    };
    for(size_t i=1;i<row.size();++i){
        auto a=row[i-1],c=row[i];
        double gap=c.lo-a.hi;
        if(start>=a.hi&&start+size<=c.lo){
            double half=(gap-size)/2;
            consider(a.hi+half,a.hi,c.lo-half,half);
        }
        if(start>=c.hi&&(i+1==row.size()||c.hi+gap+size<=row[i+1].lo))
            consider(c.hi+gap,a.hi,c.hi,gap);
        if(start+size<=a.lo&&(i==1||a.lo-gap-size>=row[i-2].hi))
            consider(a.lo-gap-size,a.lo-gap,a.hi,gap);
    }
    if(best){line.reset();alignment.gaps.push_back(*best);}
}
Vec alignDrag(Vec delta){
    alignment.gaps.clear();
    alignment.x.reset();alignment.y.reset();
    if(!alignment.moving||!guides||(GetKeyState(VK_MENU)&0x8000))return delta;
    const auto b=*alignment.moving;
    double dx=5/zoom,dy=5/zoom;
    const bool constrained=(GetKeyState(VK_SHIFT)&0x8000)!=0;
    for(const auto& t:alignment.targets)for(double f:{0.,.5,1.}){
        const double x=t.x+t.w*f,y=t.y+t.h*f;
        const double mx=x-(b.x+b.w*f+delta.x),my=y-(b.y+b.h*f+delta.y);
        if((!constrained||delta.x!=0)&&std::abs(mx)<std::abs(dx)){dx=mx;alignment.x=x;}
        if((!constrained||delta.y!=0)&&std::abs(my)<std::abs(dy)){dy=my;alignment.y=y;}
    }
    if(!constrained||delta.x!=0)matchSpacing(false,delta,dx,alignment.x);
    if(!constrained||delta.y!=0)matchSpacing(true,delta,dy,alignment.y);
    if(alignment.x||std::abs(dx)<5/zoom)delta.x+=dx;
    if(alignment.y||std::abs(dy)<5/zoom)delta.y+=dy;
    return delta;
}
}
void matchArrow(Object& o,int handle){
    alignment.reference.reset();
    if(!guides||(GetKeyState(VK_MENU)&0x8000)||o.kind!=ObjectKind::Line||!o.head||o.points.size()!=2)return;
    Vec fixed=o.points[1-handle],v=o.points[handle]-fixed;
    const double len=v.length();
    if(len*zoom<5)return;
    const double tolerance=len*std::sin(3.141592653589793/60);
    if(std::abs(v.y)<=tolerance)v={std::copysign(len,v.x),0};
    else if(std::abs(v.x)<=tolerance)v={0,std::copysign(len,v.y)};
    o.points[handle]=fixed+v;
    Vec center=fixed+v*0.5;
    double best=1e100;
    for(const auto& other:doc.objects){
        if(other.id==o.id||other.kind!=ObjectKind::Line||!other.head||other.points.size()!=2)continue;
        Vec a=other.points[0],b=other.points[1];
        double target=(b-a).length(),error=std::abs(target-len);
        double distance=((a+b)*0.5-center).length();
        if(target>0&&error*zoom<=5&&distance<best){
            best=distance;
            o.points[handle]=fixed+v*(target/len);
            alignment.reference=std::make_pair(a,b);
        }
    }
}
void repeatDuplicate(){
    if(dragging||drawing||boxing||selection.empty())return;
    auto fragment=selectedDocument();
    if(fragment.allIds().empty())return;
    auto b=makeScene(fragment).bounds;
    Vec step{};
    if(lastCopy.tab==activeDocument&&lastCopy.ids==selection)
        step=Vec{b.x,b.y}-lastCopy.origin;
    if(step.length()<1e-6)step={b.w+doc.style.bondLength,0};
    beginAlignment();
    if(alignment.moving)alignment.targets.push_back(*alignment.moving);
    previewCopy=CopyPreview{makeScene(fragment,measure),step,step};
    for(auto& item:previewCopy->scene.items){
        item.dash=1;
        item.color="#2581cc";
        item.opacity=170;
        if(item.type==Primitive::Image)item.type=Primitive::Box;
        item.filled=false;
    }
    status=L"복제 위치 드래그 · 방향키 조정 · Enter 또는 클릭 · Esc 취소";
    redraw();
}
void confirmDuplicate(){
    if(!previewCopy)return;
    Vec offset=previewCopy->offset;
    previewCopy.reset();
    alignment={};
    dragging=false;
    ReleaseCapture();
    if(offset.length()<1e-6){redraw();return;}
    history.checkpoint(doc);
    appendCopy(selectedDocument(),offset);
    status=L"복제 완료";
    changed();
}
bool duplicateKey(int key){
    if(!previewCopy)return false;
    if(key==VK_ESCAPE){cancel();status=L"복제 취소";return true;}
    if(key==VK_RETURN){confirmDuplicate();return true;}
    if(!dragging&&key>=VK_LEFT&&key<=VK_DOWN){
        Vec delta{double((key==VK_RIGHT)-(key==VK_LEFT)),double((key==VK_DOWN)-(key==VK_UP))};
        previewCopy->start=previewCopy->offset=previewCopy->offset+delta*(1/zoom);
        redraw();
    }
    return true;
}
void drawAlignment(Graphics& g,Color color){
    if(previewCopy){
        auto saved=g.Save();
        Vec at=screen(previewCopy->offset);
        g.TranslateTransform(float(at.x),float(at.y));
        g.ScaleTransform(float(zoom),float(zoom));
        const auto& existing=sceneForPaint(true).objectBounds;
        bool overlap=false;
        for(auto [id,r]:previewCopy->scene.objectBounds){
            r.x+=previewCopy->offset.x;
            r.y+=previewCopy->offset.y;
            for(const auto& [owner,t]:existing){
                if(r.x<t.x+t.w&&t.x<r.x+r.w&&r.y<t.y+t.h&&t.y<r.y+r.h){
                    overlap=true;
                    break;
                }
            }
            if(overlap)break;
        }
        for(auto& item:previewCopy->scene.items)item.color=overlap?"#df481e":"#2581cc";
        render(g,previewCopy->scene);
        g.Restore(saved);
    }
    auto measure=[&](const Object& o,int handle){
        if(o.kind!=ObjectKind::Line||!o.head||o.points.size()!=2||doc.style.bondLength<=0)return;
        Vec v=o.points[1]-o.points[0],at=screen(o.points[handle]);
        if(v.length()*zoom<5)return;
        double angle=v.y==0?(v.x<0?180.:0.):std::atan2(-v.y,v.x)*180/3.141592653589793;
        wchar_t label[80];
        swprintf_s(label,L"%.2f×  %s%.1f°",v.length()/doc.style.bondLength,angle>0?L"+":L"",angle);
        Gdiplus::Font font(L"Arial",12,FontStyleRegular,UnitPixel);
        SolidBrush ink(color);
        g.DrawString(label,-1,&font,PointF(float(at.x)+10,float(at.y)-22),&ink);
    };
    if(drawing&&tool==Arrow)measure(draftArrow(mouse),1);
    else if(dragging&&moved&&curveHandle>=0)
        for(const auto& o:doc.objects)if(o.id==curveOwner)measure(o,curveHandle);
    if(guides&&alignment.reference&&((drawing&&tool==Arrow)||(dragging&&curveHandle>=0))){
        auto a=screen(alignment.reference->first),b=screen(alignment.reference->second);
        Pen glow(Color(115,color.GetR(),color.GetG(),color.GetB()),6.f);
        g.DrawLine(&glow,float(a.x),float(a.y),float(b.x),float(b.y));
    }
    if(!dragging||!guides)return;
    Pen pen(color,1.f);pen.SetDashStyle(DashStyleDash);
    for(auto gap:alignment.gaps){
        auto point=[&](double v){return screen(gap.vertical?Vec{gap.cross,v}:Vec{v,gap.cross});};
        Gdiplus::Font font(L"Arial",12,FontStyleRegular,UnitPixel);
        SolidBrush ink(color);
        wchar_t label[40];
        swprintf_s(label,L"%.1f",gap.length);
        for(double start:{gap.first,gap.second}){
            auto a=point(start),b=point(start+gap.length);
            g.DrawLine(&pen,float(a.x),float(a.y),float(b.x),float(b.y));
            g.DrawString(label,-1,&font,PointF(float((a.x+b.x)/2)+(gap.vertical?4.f:-12.f),
                float((a.y+b.y)/2)-(gap.vertical?7.f:17.f)),&ink);
        }
    }
    if(alignment.x){const float x=float(screen({*alignment.x,0}).x);g.DrawLine(&pen,x,float(top),x,float(wh-bottom));}
    if(alignment.y){const float y=float(screen({0,*alignment.y}).y);g.DrawLine(&pen,float(left),y,float(ww-right),y);}
}
void updateDrag(){
    if(!dragging)return;Vec delta=(mouse-down)*(1/zoom);if(GetKeyState(VK_SHIFT)&0x8000)delta=std::abs(delta.x)>std::abs(delta.y)?Vec{delta.x,0}:Vec{0,delta.y};
    if(previewCopy){
        previewCopy->offset=(mouse-down).length()<=2?previewCopy->start:alignDrag(previewCopy->start+delta);
        return;
    }
    if((mouse-down).length()<=2&&!moved)return;moved=true;
    if(rotationDrag){updateRotation();return;}
    if(energyDrag)return;doc=dragBase;
    if(plotAxisDrag){
        const auto& a=*plotAxisDrag;
        const double x=a.horizontal?std::clamp(a.xLength+delta.x,std::max(100.,a.xLength+180-a.width),std::min(4000.,a.xLength+4000-a.width)):a.xLength;
        const double y=a.horizontal?a.yLength:std::clamp(a.yLength-delta.y,std::max(70.,a.yLength+140-a.height),std::min(4000.,a.yLength+4000-a.height));
        try{doc=resizedPlotAxes(dragBase,a.owner,x,y,measure);}catch(const std::exception&){doc=dragBase;}
        return;
    }
    if(stageArrowDrag){
        auto& stage=plot(stageArrowDrag->owner)->stages.at(size_t(stageArrowDrag->index));
        const auto offset=stage.offset+delta;
        stage.offset={std::clamp(offset.x,-4000.,4000.),std::clamp(offset.y,-4000.,4000.)};
        return;
    }
    if(plotLevelDrag){updatePlotLevel((mouse-down)*(1/zoom));return;}
    if(stagePositionDrag){updateStagePosition(delta);return;}
    if(gapDrag){
        auto* graph=plot(gapDrag->owner);auto offset=gapDrag->offset+delta;
        graph->states.at(gapDrag->index).gapOffset={std::clamp(offset.x,-1e4,1e4),std::abs(offset.y)<1e-6?1e-6:std::clamp(offset.y,-1e4,1e4)};return;
    }
    if(crossingDrag){
        auto* graph=plot(crossingDrag->owner);
        auto offset=crossingDrag->offset+delta;
        graph->crossings.at(crossingDrag->index).labelOffset=Vec{
            std::clamp(offset.x,-1e4,1e4),std::clamp(offset.y,-1e4,1e4)};
        return;
    }
    if(annotationDrag){auto* a=doc.atom(annotationDrag);a->annotationManual=true;a->annotationOffset=annotationStart+delta-a->p;return;}
    if(curveHandle>=0){for(auto& o:doc.objects)if(o.id==curveOwner){o.points[size_t(curveHandle)]=o.points[size_t(curveHandle)]+delta;matchArrow(o,curveHandle);}return;}
    if(copyDrag){
        appendCopy(selectedDocument(),{});
        if(alignment.moving)alignment.targets.push_back(*alignment.moving);
        copyDrag=false;
        dragBase=doc;
    }
    doc.translate(selection,alignDrag(delta));
}
void cancel(){previewCopy.reset();resetBondAngle();alignment={};cancelToolHold();cancelStageCopy();mechanismConnecting=mechanismConnectionDrag=false;connectionEdge=-1;selectedCycleOwner=0;selectedCycleArrow=-1;snapPlot=0;snapStart.reset();pendingEnergyGap.reset();if(dragging){doc=dragBefore;if(rotationDrag||!dragSelection.empty())selection=dragSelection;}rotationDrag.reset();dragSelection.clear();energyDrag.reset();stageArrowDrag.reset();drawing=dragging=boxing=panning=rightPanning=false;curveHandle=-1;annotationDrag=0;crossingDrag.reset();gapDrag.reset();plotLevelDrag.reset();plotAxisDrag.reset();stagePositionDrag.reset();ReleaseCapture();redraw();}
void mouseDown(Vec p){
    if(previewCopy&&canvas(p)){
        down=mouse=p;
        dragBefore=doc;
        dragSelection=selection;
        previewCopy->held=dragging=true;
        SetCapture(win);
        return;
    }
    previewCopy.reset();
    alignment={};hideTooltip();for(auto& h:hits)if((h.id==150||h.id==156)&&h.box.Contains(float(p.x),float(p.y))){command(h.id);return;}if(!finishInline(true))return;for(auto& h:hits)if(h.box.Contains(float(p.x),float(p.y))){if(showDrawingToolOptions(h.id,{h.box.GetRight(),h.box.Y}))return;if(!beginToolHold(h.id,p))command(h.id);return;}if(!canvas(p))return;SetFocus(win);if(canvas(p)){
    const Vec at=world(p);int hit=atomHit(at);if(!hit)hit=doc.bondAt(at,5/zoom);if(!hit)hit=objectAt(at);
    if(plot(hit)){sidebarPage=1;showLayers=false;}
    else if(reaction(hit)){sidebarPage=0;showLayers=false;}
    else if(hit){
        for(const auto& r:doc.reactions)for(const auto& slot:r.slots)if(contains(slot.members,hit)){sidebarPage=0;showLayers=false;}
        for(const auto& graph:doc.plots)for(const auto& state:graph.states)if(contains(state.above,hit)||contains(state.below,hit)){sidebarPage=1;showLayers=false;}
    }
}if(stageCopyOwner){toggleStageCopy(p);return;}down=mouse=p;dragSelection=selection;annotationDrag=0;energyDrag.reset();stageArrowDrag.reset();crossingDrag.reset();gapDrag.reset();plotLevelDrag.reset();plotAxisDrag.reset();stagePositionDrag.reset();
 if(tool==Rotate){beginRotation(p);return;}
 if(tool==Erase){boxing=true;SetCapture(win);status=L"지우개 · 드래그: 사각형 범위 일괄 삭제 · 클릭: 한 항목 삭제 · Esc: 취소";redraw();return;}
 if(placeEnergyGap(p))return;
 if(tool==Select&&!(GetKeyState(VK_MENU)&0x8000)&&!mechanismConnecting&&!mechanismConnectionDrag&&!isolatedStructureEditing){
    int owner=0;size_t edge=0;double nearest=10;
    for(const auto& r:doc.reactions)if(!doc.isLocked(r.id))for(const auto& [index,at]:mechanismSplitButtons(r)){
        double distance=(at-p).length();
        if(distance<nearest){nearest=distance;owner=r.id;edge=index;}
    }
    if(owner){insertMechanismLinkStage(owner,edge);return;}
 }
 if(beginMechanismConnection(p))return;selectedCycleOwner=0;selectedCycleArrow=-1;
 if(tool==Select&&!(GetKeyState(VK_MENU)&0x8000))if(auto hit=cycleArrowAt(world(p))){selectedCycleOwner=hit->first;selectedCycleArrow=hit->second;selection={hit->first};targetContainer=0;status=L"화살표 선택 · Del: 연결 삭제 · 양끝 원 드래그: 연결 변경·길이 조절 · 우클릭: 추가 편집";redraw();return;}
 if(snapPlot){
    auto* graph=plot(snapPlot);if(!graph||doc.isLocked(snapPlot)){snapPlot=0;snapStart.reset();return;}
    auto hit=nearestPlotSnap(scene(),p);if(!hit){status=L"표시된 준위의 점 가까이를 클릭하세요. Esc: 취소";redraw();return;}
    if(!snapStart){snapStart=hit;status=L"첫 점 고정. 두 번째 끝점·중앙점을 클릭하세요 (좌우 순서 무관). Esc: 취소";redraw();return;}
    auto label=snapLabel;label.start=std::min(snapStart->percent,hit->percent);label.end=std::max(snapStart->percent,hit->percent);
    if(label.end-label.start<1){status=L"두 점을 더 떨어뜨려 선택하세요 (최소 범위 1%). Esc: 취소";redraw();return;}
    history.checkpoint(doc);if(snapStage<0)graph->stages.push_back(label);else graph->stages.at(size_t(snapStage))=label;
    snapPlot=0;snapStart.reset();status=L"준위에 맞춰 반응 이름·양쪽 화살표를 배치했습니다. Ctrl+Z: 되돌리기";changed();return;
 }
 if(tool==Select&&!(GetKeyState(VK_MENU)&0x8000))for(auto& r:doc.reactions)if(!r.cyclic&&!r.circularMerge&&r.slots.size()<40&&r.links.size()<100&&!r.slots.empty()&&!doc.isLocked(r.id) ){for(size_t slot=0;slot<r.slots.size();slot++){bool terminal=!r.explicitConnections()?slot+1==r.slots.size():std::none_of(r.links.begin(),r.links.end(),[&](const MechanismLink& l){return l.from==int(slot);});for(bool below:{false,true}){if((!terminal&&!below)||(below&&r.vertical))continue;if((p-mechanismAddPosition(r,below,slot)).length()<=13){selection={r.id};targetContainer=r.id;targetSlot=slot;command(below?128:122);return;}}}}
 if(tool==Select){
    auto sc=scene();
    if(beginArrowHandle(sc,p))return;
    const auto w=world(p);
    const bool alt=(GetKeyState(VK_MENU)&0x8000)!=0;
    if(beginPlotAxisDrag(sc,p)){
        dragBefore=dragBase=doc;curveHandle=-1;dragging=true;moved=copyDrag=false;SetCapture(win);redraw();return;
    }
    for(auto i=sc.gapCaptions.rbegin();i!=sc.gapCaptions.rend();++i){
        if(doc.isLocked(i->owner))continue;const auto& b=i->bounds;double pad=4/zoom;
        if(w.x<b.x-pad||w.x>b.x+b.w+pad||w.y<b.y-pad||w.y>b.y+b.h+pad)continue;
        gapDrag=*i;selection={i->owner};dragBefore=dragBase=doc;dragging=true;moved=copyDrag=false;curveHandle=-1;SetCapture(win);redraw();return;
    }
    if((alt&&beginStagePositionDrag(w))||beginPlotLevelDrag(sc,p,alt)){
        dragBefore=dragBase=doc;
        curveHandle=-1;
        dragging=true;moved=copyDrag=false;
        SetCapture(win);redraw();return;
    }
    for(auto i=sc.crossingCaptions.rbegin();i!=sc.crossingCaptions.rend();++i){
        if(doc.isLocked(i->owner))continue;
        const auto& box=i->bounds;
        const double padding=4/zoom;
        if(w.x<box.x-padding||w.x>box.x+box.w+padding||w.y<box.y-padding||w.y>box.y+box.h+padding)continue;
        crossingDrag=*i;
        dragBefore=dragBase=doc;
        selection={i->owner};
        targetContainer=0;curveHandle=-1;
        dragging=true;moved=copyDrag=false;
        SetCapture(win);
        status=L"교차점 라벨 이동 · Esc: 취소 · Ctrl+Z: 되돌리기";
        redraw();
        return;
    }
    for(auto i=sc.items.rbegin();i!=sc.items.rend();++i)if(i->textRole==13&&!doc.isLocked(i->owner)&&!groupedObject(i->owner)){Vec at=i->points[0];double width=measure(i->text,i->fontSize,i->font,i->face);if(w.x>=at.x-2&&w.x<=at.x+width+2&&w.y>=at.y-2&&w.y<=at.y+i->fontSize+2){annotationDrag=i->owner;annotationStart=at;dragBefore=dragBase=doc;selection={i->owner};curveHandle=-1;dragging=true;moved=copyDrag=false;SetCapture(win);status=L"전하·라디칼 표시 위치 이동 · Esc: 취소 · Ctrl+Z: 되돌리기";redraw();return;}}}
 curveHandle=-1;Vec w=world(p);int aid=bondGuideHit(p,isBenzeneTool()?benzenePickRadius:atomPickRadius),bid=doc.bondAt(w,5/zoom),oid=aid||bid?0:objectAt(w);if(hoverAtom!=aid)resetElementCycle();hoverAtom=aid;hoverBond=aid?0:bid;
 if((GetKeyState(VK_CONTROL)&0x8000)&&!aid&&!bid&&!oid){panning=true;panOrigin=origin;SetCapture(win);return;}
 if(tool==Select){
    if(auto target=textAt(w);target&&(target->role==3||target->role==9||
        ((GetKeyState(VK_MENU)&0x8000)&&target->role==0&&textObject(target->owner)&&!importedEnergy(textObject(target->owner)->text).empty()))){
        energyDrag=target;dragBefore=doc;dragging=true;moved=copyDrag=false;targetContainer=0;
        SetCapture(win);status=L"에너지 값을 구조나 구조 아래로 드래그하세요. Esc: 취소";redraw();return;
    }
    bool imageHit=false;for(auto& o:doc.objects)if(o.id==oid&&o.kind==ObjectKind::Image)imageHit=true;if(!aid&&!bid&&!imageHit&&!groupedObject(oid)&&pickSlot(w))return;targetContainer=0;int id=aid?aid:bid?bid:oid;bool shift=(GetKeyState(VK_SHIFT)&0x8000)!=0;if(id){if(shift){auto members=groupedSelection({id});if(contains(selection,id))selection.erase(std::remove_if(selection.begin(),selection.end(),[&](int member){return contains(members,member);}),selection.end());else{selection.insert(selection.end(),members.begin(),members.end());selection=groupedSelection(selection);}}else if(!contains(selection,id)){selection=groupedSelection({id});}if(!selection.empty()){dragSelection=selection;dragBefore=doc;dragBase=doc;beginAlignment();dragging=true;moved=false;copyDrag=(GetKeyState(VK_CONTROL)&0x8000)!=0;SetCapture(win);}}else{if(!shift)selection.clear();boxing=true;SetCapture(win);}redraw();return;}
 if(tool==AtomTool){
    // Bond clicks must not fall through to the bond drawing/change gesture.
    if(!aid&&(bid||oid))return;
    const auto before=doc;
    if(aid){
        auto* atom=doc.atom(aid);
        if(atom->element!=element||!atom->label.empty())applyAtomElement(aid,element);
        selection={aid};
    }
    else {aid=doc.addAtom(w,element);selection={aid};}
    doc.atom(aid)->explicitH=0;
    targetContainer=0;hoverAtom=aid;hoverBond=0;
    if(toNative(doc)!=toNative(before)){history.checkpoint(before);changed();}
    else redraw();
    return;
 }
 if(tool==Text){beginInline(textAt(w),w);return;}
 if(tool==ImageTool){addImage(w);return;}
 if(tool==Ring5||tool==Ring6||tool==Benzene){
     if(tool==Ring6&&selectedRingTemplate==RingTemplate::Chair){insert(chairTemplate(),w);return;}
     const int sides=tool==Ring5?5:tool==Ring6?selectedRingSides():6;
     const bool shift=(GetKeyState(VK_SHIFT)&0x8000)!=0;
     if(isBenzeneTool()&&aid&&shift){
         if(!replaceCarbonWithBenzene(aid))status=L"고리로 바꿀 말단 C에 Shift+클릭하세요. a: aryl 추가";
         return;
     }
     history.checkpoint(doc);
     if(isBenzeneTool()&&aid)attachPhenyl(aid);
     else if(aid||bid)doc.attachRing(aid,aid?0:bid,sides,isBenzeneTool());
     else if(isBenzeneTool())placeBenzene(w,shift);
     else doc.ring(w,sides);
     changed();return;
 }
 if(tool==Arrow||tool==Curve||tool==Fishhook||tool==Straight||tool==Resonance||tool==Interaction||tool==Orbital){drawing=true;startAtom=aid;startBond=aid?0:bid;SetCapture(win);return;}
 if((GetKeyState(VK_MENU)&0x8000)&&aid){selection={aid};editObject(aid);return;}
 if(!aid&&bid){history.checkpoint(doc);auto b=doc.bond(bid);if(b->kind==BondKind::Aromatic&&kind()==BondKind::Aromatic){Vec a=doc.atom(b->a)->p,v=doc.atom(b->b)->p-a;for(auto& stroke:scene().items)if(stroke.owner==bid&&stroke.dash&&stroke.points.size()==2){Vec offset=(stroke.points[0]+stroke.points[1])*.5-a;b->doubleSide=(v.x*offset.y-v.y*offset.x)>0?-1:1;break;}}else if(b->kind==kind()&&(kind()==BondKind::Wedge||kind()==BondKind::Hash))std::swap(b->a,b->b);else if(tool==Single&&(b->kind==BondKind::Single||b->kind==BondKind::Double||b->kind==BondKind::Triple))setBondKind(doc,bid,b->kind==BondKind::Single?BondKind::Double:b->kind==BondKind::Double?BondKind::Triple:BondKind::Single);else setBondKind(doc,bid,kind());b->customOrder.clear();b->customDisplay.clear();selection={bid};changed();return;}
 if(wheelAngle.atom!=aid)resetBondAngle();
 startAtom=aid;drawing=true;SetCapture(win);redraw();}
static void finishErase(Vec p){
    mouse=p;boxing=false;ReleaseCapture();
    std::vector<int> ids;
    const bool region=(p-down).length()>4;
    if(region){
        const Vec a=world(down),b=world(p);
        const Rect area{std::min(a.x,b.x),std::min(a.y,b.y),std::abs(a.x-b.x),std::abs(a.y-b.y)};
        for(const auto& atom:doc.atoms)if(!doc.isLocked(atom.id)&&inside(area,atom.p))ids.push_back(atom.id);
        for(const auto& [id,box]:scene().objectBounds)
            if(!doc.atom(id)&&!doc.isLocked(id)&&inside(area,{box.x,box.y})&&inside(area,{box.x+box.w,box.y+box.h}))ids.push_back(id);
    }else{
        if(auto hit=cycleArrowAt(world(down))){
            selectedCycleOwner=hit->first;selectedCycleArrow=hit->second;selection={hit->first};targetContainer=0;
            deleteSelectedCycleArrow();redraw();return;
        }
        const int id=drawingItemAt(down);
        if(id&&!doc.isLocked(id))ids.push_back(id);
    }
    if(!ids.empty()){
        history.checkpoint(doc);
        // A rectangle deletes only its contents, even if a user group spans its edge.
        if(region){
            for(auto& group:doc.groups)group.members.erase(std::remove_if(group.members.begin(),group.members.end(),[&](int id){return contains(ids,id);}),group.members.end());
            doc.groups.erase(std::remove_if(doc.groups.begin(),doc.groups.end(),[](const Group& g){return g.members.empty();}),doc.groups.end());
        }
        doc.erase(ids);selection.clear();targetContainer=0;selectedCycleOwner=0;selectedCycleArrow=-1;
        status=region?L"범위 안의 항목을 일괄 삭제했습니다. Ctrl+Z: 되돌리기":L"항목을 삭제했습니다. Ctrl+Z: 되돌리기";changed();
    }
    redraw();
}
void mouseUp(Vec p){
    if(previewCopy&&previewCopy->held){
        mouse=p;
        updateDrag();
        confirmDuplicate();
        return;
    }
    if(finishToolHold(p))return;if(tool==Erase&&boxing){finishErase(p);return;}if(mechanismConnectionDrag){finishMechanismConnection(p);return;}if(rightPanning)return;if(panning){panning=false;ReleaseCapture();redraw();return;}if(dragging&&energyDrag){dragging=false;if((p-down).length()>2)dropEnergy(world(p));energyDrag.reset();stageArrowDrag.reset();ReleaseCapture();redraw();return;}if(dragging){mouse=p;updateDrag();crossingDrag.reset();gapDrag.reset();
 if(plotLevelDrag&&!plotLevelDrag->horizontal&&moved){
    auto* graph=plot(plotLevelDrag->owner);
    for(const auto& original:dragBefore.plots)if(original.id==graph->id){graph->yMin=original.yMin;graph->yMax=original.yMax;break;}
    status=L"에너지 값을 변경했습니다. Ctrl+Z: 되돌리기";
 }
 if(plotLevelDrag&&plotLevelDrag->horizontal&&moved)status=L"준위의 가로 위치를 변경했습니다. Ctrl+Z: 되돌리기";
 if(plotAxisDrag&&moved)status=L"축 길이와 연결된 위치를 변경했습니다. Ctrl+Z: 되돌리기";
 if(curveHandle>=0&&moved){
    moved=toNative(doc)!=toNative(dragBefore);
    if(moved)status=L"화살표를 조정했습니다. Ctrl+Z: 되돌리기";
 }
 if(stagePositionDrag&&moved)status=L"메커니즘 단계의 위치를 변경했습니다. Ctrl+Z: 되돌리기";
 if(rotationDrag){
    moved=moved&&toNative(doc)!=toNative(dragBefore);
    rotationDrag.reset();
    status=L"직접 회전 · Shift: 15° 단위 · Space: 선택 도구";
    if(moved)status+=L" · Ctrl+Z: 되돌리기";
 }
 plotLevelDrag.reset();plotAxisDrag.reset();stagePositionDrag.reset();dragging=false;if(moved){history.checkpoint(dragBefore);changed();}else doc=dragBefore;curveHandle=-1;annotationDrag=0;ReleaseCapture();}if(boxing){boxing=false;ReleaseCapture();Vec a=world(down),b=world(p);double l=std::min(a.x,b.x),t=std::min(a.y,b.y),r=std::max(a.x,b.x),z=std::max(a.y,b.y);for(auto& atom:doc.atoms)if(!doc.isLocked(atom.id)&&atom.p.x>=l&&atom.p.x<=r&&atom.p.y>=t&&atom.p.y<=z&&!contains(selection,atom.id))selection.push_back(atom.id);auto sc=scene();for(auto& box:sc.objectBounds)if(!doc.atom(box.first)&&!doc.bond(box.first)&&!doc.isLocked(box.first)){auto q=box.second;if(q.x>=l&&q.y>=t&&q.x+q.w<=r&&q.y+q.h<=z&&!contains(selection,box.first))selection.push_back(box.first);}selection=groupedSelection(selection);redraw();}
 if(drawing){if(tool==Orbital){auto fragment=draftOrbital(p);drawing=false;ReleaseCapture();history.checkpoint(doc);int first=doc.nextId;doc.append(fragment);selection.clear();for(auto& o:doc.objects)if(o.id>=first)selection.push_back(o.id);changed();return;}if(tool==Arrow||tool==Curve||tool==Fishhook||tool==Straight||tool==Resonance||tool==Interaction){drawing=false;ReleaseCapture();if((p-down).length()<5)return;Object o=draftArrow(p);history.checkpoint(doc);o.id=doc.nextId++;doc.objects.push_back(o);selection={o.id};changed();return;}
 Vec end=endpoint(p),begin=startAtom?doc.atom(startAtom)->p:world(down);bool manual=angleActive(startAtom);
 int target=manual?doc.atomAt(end,.001):atomHit(end,8);
 resetBondAngle();drawing=false;ReleaseCapture();if(target==startAtom&&startAtom)return;if((end-begin).length()<1)return;history.checkpoint(doc);int a=startAtom?startAtom:doc.addAtom(begin),b=target?target:doc.addAtom(end,element);if(!target)doc.atom(b)->drawingScale=doc.atom(a)->drawingScale;doc.addBond(a,b,kind());if(!manual&&!(GetKeyState(VK_MENU)&0x8000))geometry::alignTerminalGroup(doc,a);selection={b};changed();}redraw();}

} // namespace yd::editor
