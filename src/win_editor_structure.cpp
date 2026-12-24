#include "win_editor_clipboard.h"
#include "win_editor_files.h"
#include "win_editor_images.h"
#include "win_editor_plot.h"
#include "win_editor_reaction.h"
#include "win_editor_render.h"
#include "structure_templates.h"
#include "ligand_spatial.h"
#include "win_editor_state.h"
#include "win_editor_structure.h"
#include "win_editor_text.h"
#include "cdxml.h"
#include "win_dialogs.h"
#include "win_dialog_style.h"
#include "win_scripts.h"
#include "win_ui.h"
#include <commdlg.h>
#include <sstream>

namespace yd::editor {

void applyAtomElement(int id,int element){
    auto* atom=doc.atom(id);if(!atom)return;
    const bool suppress=element==8&&atom->element==8&&atom->label.empty()&&doc.hydrogens(id)==1;
    setAtomElement(doc,id,element);atom=doc.atom(id);atom->label.clear();atom->labelRuns.clear();atom->explicitH=suppress?0:-1;
}
void attachPhenyl(int id){
    auto* atom=doc.atom(id);if(!atom)return;const Vec from=atom->p;const int element=atom->element;
    Vec at=bondEndpoint(doc,id,from,BondKind::Single,6);if(element==6){auto v=at-from;at=from+v*(doc.style.bondLength*benzeneConnectorScale/v.length());}
    int attached=doc.addAtom(at);doc.addBond(id,attached);doc.attachRing(attached,0,6,true);
}
bool replaceCarbonWithBenzene(int id){
    const auto* atom=doc.atom(id);
    if(!atom||doc.isLocked(id)||atom->element!=6||!atom->label.empty())return false;
    int neighbors=0;
    for(const auto& bond:doc.bonds)if(bond.a==id||bond.b==id){
        if(bond.kind!=BondKind::Single)return false;
        ++neighbors;
    }
    if(neighbors>1)return false;
    history.checkpoint(doc);doc.attachRing(id,0,6,true);changed();return true;
}
void placeBenzene(Vec center,bool alternateOrientation){
    const auto first=doc.atoms.size();
    doc.ring(center,6,true);
    // Rotate only the new ring; saved documents and attached rings keep their geometry.
    if(!alternateOrientation)for(size_t i=first;i<doc.atoms.size();++i){
        const auto offset=doc.atoms[i].p-center;
        doc.atoms[i].p=center+Vec{-offset.y,offset.x};
    }
}

void editMullikenSpin(){
    if(selection.empty()||activeStructureTarget())
        throw std::runtime_error("스핀 값을 표시할 원자를 선택하세요. 구조 칸은 독립 편집 창에서 원자를 선택할 수 있습니다.");
    auto selected=doc.subset(groupedSelection(selection));
    ui::Table rows;
    std::vector<int> ids;
    for(const auto& a:selected.atoms){
        if(doc.isLocked(a.id))continue;
        rows.push_back({std::to_string(a.id),symbol(a.element),a.mullikenSpin?number(*a.mullikenSpin):""});
        ids.push_back(a.id);
    }
    if(rows.empty())throw std::runtime_error("스핀 값을 표시할 원자를 선택하세요.");
    auto read=[](const std::string& value)->std::optional<double>{
        const auto first=value.find_first_not_of(" \\t\\r\\n");
        if(first==std::string::npos)return {};
        const auto last=value.find_last_not_of(" \\t\\r\\n");
        return numeric(value.substr(first,last-first+1),-1000,1000);
    };
    auto result=ui::table(win,L"Mulliken 스핀 밀도", {L"원자 번호",L"원소",L"스핀 값"},rows,
        [&](const ui::Table& data)->std::wstring{
            if(data.size()!=rows.size())return L"선택된 원자 행을 유지하세요.";
            for(size_t i=0;i<data.size();++i){
                if(data[i][0]!=rows[i][0]||data[i][1]!=rows[i][1])return L"스핀 값 열만 편집하세요.";
                read(data[i][2]);
            }
            return {};
        },false,L"선택 원자에 계산 결과를 입력하거나 값 열에 붙여넣으세요. 빈칸이면 해당 원자의 표시를 지웁니다.");
    if(!result)return;
    Document candidate=doc;
    bool updated=false;
    for(size_t i=0;i<ids.size();++i){
        auto& spin=candidate.atom(ids[i])->mullikenSpin;
        auto value=read((*result)[i][2]);
        if((*result)[i][2]==rows[i][2])continue;
        updated|=spin!=value;
        spin=value;
    }
    if(updated){history.checkpoint(doc);doc=std::move(candidate);changed();}
}

namespace {
enum class MolecularField { Charge, Spin, MayerOrder, Distance, Angle };
struct MolecularInput {
    MolecularField kind;
    std::wstring name;
    MolecularValue initial;
    std::string defaultColor;
    double minimum,maximum;
};

std::wstring molecularTargetName(const Document& drawing,int id){
    if(const auto* atom=drawing.atom(id))
        return ui::wide(symbol(atom->element))+L" #"+std::to_wstring(id);
    const auto& bond=*drawing.bond(id);
    return molecularTargetName(drawing,bond.a)+L"–"+molecularTargetName(drawing,bond.b);
}

std::wstring molecularTargetName(const Document& drawing,const std::vector<int>& anchors){
    std::wstring text;
    for(int id:anchors){
        if(!text.empty())text+=L" / ";
        text+=molecularTargetName(drawing,id);
    }
    return text;
}

auto findMeasurement(Document& drawing,MeasurementKind kind,const std::vector<int>& anchors){
    return std::find_if(drawing.measurements.begin(),drawing.measurements.end(),[&](const auto& entry){
        return entry.kind==kind&&(entry.anchors==anchors||
            std::equal(entry.anchors.begin(),entry.anchors.end(),anchors.rbegin(),anchors.rend()));
    });
}

void editMolecularTargets(const std::vector<int>& anchors){
    std::vector<MolecularInput> inputs;
    std::vector<int> distanceAnchors=anchors;
    const int id=anchors.front();
    if(anchors.size()==1){
        if(const auto* atom=doc.atom(id)){
            inputs.push_back({MolecularField::Charge,L"부분 전하 (e)",atom->partialCharge,partialChargeColor,-1000,1000});
            inputs.push_back({MolecularField::Spin,L"Mulliken 스핀 밀도",
                {atom->mullikenSpin,atom->mullikenSpinColor},
                atom->mullikenSpin?atom->color.c_str():spinDensityColor,-1000,1000});
        }else{
            const auto& bond=*doc.bond(id);
            inputs.push_back({MolecularField::MayerOrder,L"MBO (Mayer 결합 차수)",bond.mayerOrder,mayerOrderColor,-1000,1000});
            distanceAnchors={bond.a,bond.b};
        }
    }
    auto addMeasurement=[&](MolecularField field,MeasurementKind kind,const std::vector<int>& targets,
        const wchar_t* title,const char* color,double maximum){
        auto existing=findMeasurement(doc,kind,targets);
        inputs.push_back({field,title,existing==doc.measurements.end()?MolecularValue{}:existing->label,color,0,maximum});
    };
    if(distanceAnchors.size()==2)
        addMeasurement(MolecularField::Distance,MeasurementKind::Distance,distanceAnchors,L"거리 (Å)",distanceLabelColor,1e8);
    if(anchors.size()==3||(anchors.size()==2&&doc.bond(anchors[0])&&doc.bond(anchors[1])))
        addMeasurement(MolecularField::Angle,MeasurementKind::Angle,anchors,L"각도 (°)",angleLabelColor,360);

    std::vector<ui::Field> fields;
    for(const auto& input:inputs)
        fields.push_back({input.name,input.initial.value?number(*input.initial.value):""});
    for(const auto& input:inputs)
        fields.push_back({input.name+L" 색",input.initial.color.empty()?input.defaultColor:input.initial.color,false,{},true});

    const Document before=doc;
    auto update=[&](const std::vector<std::string>& values)->std::wstring{
        Document candidate=before;
        for(size_t i=0;i<inputs.size();++i){
            const auto& input=inputs[i];
            const auto first=values[i].find_first_not_of(" \t\r\n");
            MolecularValue value;
            if(first!=std::string::npos){
                const auto last=values[i].find_last_not_of(" \t\r\n");
                value.value=values[i]==fields[i].value?input.initial.value:
                    std::optional<double>(numeric(values[i].substr(first,last-first+1),input.minimum,input.maximum));
                value.color=colorValue(values[i+inputs.size()]);
            }
            switch(input.kind){
            case MolecularField::Charge:
                candidate.atom(id)->partialCharge=std::move(value);
                break;
            case MolecularField::Spin:{
                auto& atom=*candidate.atom(id);
                atom.mullikenSpin=value.value;
                if(!input.initial.color.empty()||value.value!=input.initial.value||values[i+inputs.size()]!=fields[i+inputs.size()].value)
                    atom.mullikenSpinColor=std::move(value.color);
                break;
            }
            case MolecularField::MayerOrder:
                candidate.bond(id)->mayerOrder=std::move(value);
                break;
            case MolecularField::Distance:case MolecularField::Angle:{
                const bool distance=input.kind==MolecularField::Distance;
                const auto kind=distance?MeasurementKind::Distance:MeasurementKind::Angle;
                const auto& targets=distance?distanceAnchors:anchors;
                auto existing=findMeasurement(candidate,kind,targets);
                if(!value.value){
                    if(existing!=candidate.measurements.end())candidate.measurements.erase(existing);
                }else if(existing==candidate.measurements.end())candidate.measurements.push_back({kind,targets,std::move(value)});
                else existing->label=std::move(value);
                break;
            }
            }
        }
        doc=std::move(candidate);
        redraw();
        return {};
    };
    const auto title=L"분자 주석 · "+molecularTargetName(before,anchors)+L" · 빈칸은 생략";
    if(!ui::form(win,title,fields,update)){
        doc=before;
        redraw();
        return;
    }
    if(toNative(doc)!=toNative(before)){
        history.checkpoint(before);
        if(!doc.showMolecularAnnotations)status=L"값을 저장했습니다. 보기 → 분자 주석 표시에서 확인할 수 있습니다.";
        changed();
    }
}
}

void editMolecularAnnotations(){
    std::vector<int> anchors;
    for(int id:selection)if(doc.atom(id)||doc.bond(id))anchors.push_back(id);
    if(anchors.size()==1||anchors.size()==2||(anchors.size()==3&&
        std::all_of(anchors.begin(),anchors.end(),[](int id){return doc.atom(id)!=nullptr;}))){
        editMolecularTargets(anchors);
        return;
    }

    const auto scope=selection.empty()?doc:doc.subset(selection);
    std::vector<ui::SearchItem> entries;
    std::vector<std::vector<int>> targets;
    auto add=[&](std::vector<int> ids,const wchar_t* type,const wchar_t* detail){
        entries.push_back({std::wstring(type)+L" · "+molecularTargetName(scope,ids),detail});
        targets.push_back(std::move(ids));
    };
    for(const auto& atom:scope.atoms)add({atom.id},L"원자",L"부분 전하 · Mulliken 스핀 밀도");
    for(const auto& bond:scope.bonds)add({bond.id},L"결합",L"MBO · 거리");
    for(const auto& entry:scope.measurements){
        if(entry.kind==MeasurementKind::Distance)add(entry.anchors,L"거리",L"거리 값과 표시 색");
        else add(entry.anchors,L"각도",L"각도 값과 표시 색");
    }
    if(entries.empty()){
        status=L"분자 주석을 달 원자 또는 결합을 그리세요.";
        redraw();
        return;
    }
    if(auto chosen=ui::search(win,L"분자 주석 · 대상 선택",entries,L"편집",true))
        editMolecularTargets(targets[*chosen]);
}

void abbreviateGroups(){
    if(selection.empty())throw std::runtime_error("약어로 바꿀 작용기가 들어 있는 구조를 선택하세요.");
    auto ids=groupedSelection(selection);
    if(activeStructureTarget()){
        if(auto* r=reaction(targetContainer))ids=r->slots.at(targetSlot).members;
        if(auto* p=plot(targetContainer))ids=targetAbove?p->states.at(targetSlot).above:p->states.at(targetSlot).below;
    }
    std::vector<std::wstring> names={L"모든 지원 작용기",L"Ph · Phenyl"};
    for(const auto& entry:functionalGroups())names.push_back(ui::wide(entry.abbreviation)+L" · "+ui::wide(entry.name));
    const Document before=doc;
    Document candidate=before;
    int count=0;
    auto preview=[&](const auto& values)->std::wstring{
        const size_t index=std::stoul(values.front());
        candidate=before;
        count=0;
        if(index<2)count+=collapsePhenyl(candidate,ids);
        if(index!=1)count+=collapseFunctionalGroups(candidate,ids,index==0?"":functionalGroups().at(index-2).abbreviation);
        doc=candidate;
        hoverAtom=hoverBond=0;
        redraw();UpdateWindow(win);
        return count?L"":L"선택한 범위에서 일치하는 작용기를 찾지 못했습니다.";
    };
    auto result=ui::form(win,L"작용기 약어 · 미리보기",{{L"바꿀 작용기","0",false,names}},preview);
    doc=before;
    if(result){
        preview(*result);
        doc=before;
        if(count){
            history.checkpoint(before);
            doc=std::move(candidate);
            auto remaining=doc.allIds();
            selection.erase(std::remove_if(selection.begin(),selection.end(),[&](int id){return !contains(remaining,id);}),selection.end());
            status=L"작용기 "+std::to_wstring(count)+L"개를 약어로 바꿨습니다. Ctrl+Z: 되돌리기";
            changed();
        }
    }
    redraw();
}

void clean(){
    Document before=doc;auto originalSelection=selection;auto chosen=selection;
    bool emptySlot=false;
    if(selection.size()==1&&selection.front()==targetContainer){
        if(auto* r=reaction(targetContainer);r&&targetSlot<r->slots.size())chosen=r->slots[targetSlot].members;
        if(auto* p=plot(targetContainer);p&&targetSlot<p->states.size())chosen=targetAbove?p->states[targetSlot].above:p->states[targetSlot].below;
        emptySlot=chosen.empty();
    }
    auto subset=emptySlot?Document{}:chosen.empty()?before:before.subset(chosen);std::set<int> requested;
    for(auto& a:subset.atoms)requested.insert(a.id);
    for(auto& b:before.bonds)if(contains(chosen,b.id)){requested.insert(b.a);requested.insert(b.b);}
    std::vector<std::vector<int>> components;std::set<int> visited;
    for(auto& a:before.atoms)if(requested.count(a.id)&&!visited.count(a.id)){auto ids=before.component(a.id);visited.insert(ids.begin(),ids.end());components.push_back(std::move(ids));}
    CleanupReport report;
    auto update=[&](const std::vector<std::string>& values)->std::wstring{
        if(components.empty())return L"정리할 원자나 결합을 선택한 후 다시 열어 주세요.";
        Document candidate=before;double degrees=numeric(values[1],-36000,36000),factor=numeric(values[2],1,1000)/100.;
        if(values[4]=="0"&&!chosen.empty()){
            report=cleanSelectedStructure(candidate,chosen,values[0]=="1",values[0]=="0",degrees,factor,values[3]=="1",values[3]=="2");
            doc=std::move(candidate);redraw();UpdateWindow(win);return {};
        }
        normalizeChemicalLabels(candidate,chosen);report=cleanStructure(candidate,chosen,values[0]=="1",values[0]=="0");
        std::vector<int> members;for(auto& ids:components)members.insert(members.end(),ids.begin(),ids.end());
        if(degrees||values[3]!="0")transformStructures(candidate,members,degrees,values[3]=="1",values[3]=="2");
        if(factor!=1)scaleStructures(candidate,members,factor);
        std::vector<std::pair<int,bool>> affected;
        for(auto& r:candidate.reactions){bool changedSlot=false;for(auto& slot:r.slots)for(int id:slot.members)if(auto* a=candidate.atom(id);a&&before.atom(id)&&(a->p-before.atom(id)->p).length()>.001)changedSlot=true;if(changedSlot)affected.push_back({r.id,r.cyclic});}
        for(auto& r:affected)optimizeMechanism(candidate,{r.first},r.second);
        doc=std::move(candidate);redraw();UpdateWindow(win);return {};
    };
    std::vector<int> compared;
    for(const auto& comp:components)compared.insert(compared.end(),comp.begin(),comp.end());
    auto drawComparison=[&](HDC dc,const RECT& box,const auto&){
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        const auto& palette=appearance::palette();
        const float width=float(box.right-box.left)/2, height=float(box.bottom-box.top)-28;
        if(compared.empty()){
            ui::drawLabel(g,L"정리할 구조가 없습니다.",{float(box.left),float(box.top),2*width,height},14,palette.text,true,true);
            return;
        }
        const auto original=makeScene(before.subset(compared),measure);
        const auto revised=makeScene(doc.subset(compared),measure);
        const float scale=float(std::min({2.,(width-28)/std::max({1.,original.bounds.w,revised.bounds.w}),
                                            (height-12)/std::max({1.,original.bounds.h,revised.bounds.h})}));
        const auto draw=[&](const Scene& sc,float x,const std::wstring& title){
            ui::drawLabel(g,title,{x,float(box.top),width,24},12,palette.text,true);
            auto saved=g.Save();
            const auto& b=sc.bounds;
            g.TranslateTransform(x+width/2,float(box.top)+26+height/2);
            g.ScaleTransform(scale,scale);
            g.TranslateTransform(float(-b.x-b.w/2),float(-b.y-b.h/2));
            render(g,sc,false,true);
            g.Restore(saved);
        };
        draw(original,float(box.left),L"정리 전");
        auto title=report.referenceComponents?L"적용 미리보기 · 기준 그림 "+std::to_wstring(report.referenceComponents)+L"개":L"적용 미리보기";
        size_t movedAtoms=0;
        for(int id:compared){
            auto* a=before.atom(id);
            auto* b=doc.atom(id);
            if(a&&b&&(a->p-b->p).length()>.01)++movedAtoms;
        }
        draw(revised,float(box.left)+width,title+L" · 이동 "+std::to_wstring(movedAtoms)+L"개");
    };
    auto result=ui::form(win,L"구조 정리 · 미리보기",{
        {L"정리 방식","0",false,{L"권장 · 일치하는 고리 기준 그림 + 2D 정리",L"원본 형태·방향 우선 / 크기 맞춤",L"2D 결합·고리 정리"}},
        {L"추가 회전 (도, +: 시계방향)","0"},{L"배율 (%)","100"},{L"반전","0",false,{L"없음",L"좌우",L"상하"}},
        {L"정리 범위",chosen.empty()?"1":"0",false,{L"선택한 부분만 · 연결 경계와 나머지 원자 고정",L"선택한 부분이 속한 분자 전체"}}
    },update,{},drawComparison);
    if(!result){doc=before;selection=originalSelection;redraw();return;}
    update(*result);if(toNative(doc)!=toNative(before)){history.checkpoint(before);changed();fit();}
    status=L"구조 "+std::to_wstring(report.components)+L"개 정리 · 기준 그림 "+std::to_wstring(report.referenceComponents)+L"개 적용 · 원본 배치 "+std::to_wstring(report.protectedComponents)+L"개 보호 · Ctrl+Z: 되돌리기";redraw();
}
// Keep selection feedback consistent with the model's group-aware move/copy/delete.
std::vector<int> groupedSelection(std::vector<int> ids){
    bool more=true;while(more){size_t before=ids.size();
        for(const auto& group:doc.groups)if(contains(ids,group.id)||std::any_of(group.members.begin(),group.members.end(),[&](int id){return contains(ids,id);}))
            for(int id:group.members)if(!doc.isLocked(id)&&!contains(ids,id))ids.push_back(id);
        more=ids.size()!=before;
    }
    auto valid=doc.editableIds();ids.erase(std::remove_if(ids.begin(),ids.end(),[&](int id){return !contains(valid,id);}),ids.end());
    return ids;
}
bool groupedObject(int id){for(const auto& group:doc.groups)if(contains(group.members,id))return true;return false;}
void groupSelected(bool ungroup){
    pruneLockedSelection();selection=groupedSelection(selection);
    if(ungroup){
        auto candidate=doc;candidate.groups.erase(std::remove_if(candidate.groups.begin(),candidate.groups.end(),[&](const Group& group){
            return std::any_of(group.members.begin(),group.members.end(),[&](int id){return contains(selection,id);});}),candidate.groups.end());
        if(candidate.groups.size()==doc.groups.size()){status=L"해제할 그룹을 선택하세요.";redraw();return;}
        history.checkpoint(doc);doc=std::move(candidate);status=L"그룹을 해제했습니다. Ctrl+Z: 실행 취소";changed();return;
    }
    // A selected bond needs its endpoints to move and survive copy/paste as a unit.
    for(const auto& bond:doc.bonds)if(contains(selection,bond.id)){for(int id:{bond.a,bond.b})if(!contains(selection,id))selection.push_back(id);}
    selection=doc.subset(selection).editableIds();
    if(selection.size()<2){status=L"그룹으로 묶을 객체를 두 개 이상 선택하세요. Shift+클릭 또는 드래그로 선택합니다.";redraw();return;}
    for(const auto& group:doc.groups){auto members=group.members,chosen=selection;std::sort(members.begin(),members.end());std::sort(chosen.begin(),chosen.end());
        if(members==chosen){status=L"이미 같은 그룹으로 묶여 있습니다.";redraw();return;}}
    history.checkpoint(doc);doc.groups.push_back({doc.nextId++,selection});tool=Select;targetContainer=0;
    status=L"그룹을 만들었습니다. 클릭하여 함께 이동 · Ctrl+Shift+G: 그룹 해제";changed();
}
std::vector<int> orbitalMembers(int id){
    auto tagged=[&](int member){for(auto& o:doc.objects)if(o.id==member)return o.text.rfind("YoungDraw.Orbital:",0)==0;return false;};
    if(!tagged(id))return {};
    for(auto& group:doc.groups)if(contains(group.members,id)&&std::all_of(group.members.begin(),group.members.end(),tagged))return group.members;
    return {};
}
bool editOrbital(int id){
    auto members=orbitalMembers(id);if(members.empty())return false;
    auto first=std::find_if(doc.objects.begin(),doc.objects.end(),[&](const Object& o){return o.id==members.front();});
    if(first==doc.objects.end()||first->points.size()<2)return false;
    int shape=0,phase=0;char separator=0;std::istringstream metadata(first->text.substr(18));metadata>>shape>>separator>>phase;
    Vec at=first->points[0],v;
    if(first->kind==ObjectKind::Ellipse){at=(first->points[0]+first->points[1])*.5;v={(first->points[1].x-first->points[0].x)/2,0};}
    else if(first->points.size()>=4)v=first->points[3]-at;else return false;
    auto values=ui::form(win,L"오비탈 편집",{ui::orbitalChoice(false,shape),ui::orbitalChoice(true,phase),
        {L"중심에서 로브 끝까지 (pt)",number(v.length())},{L"방향 (도, +는 시계방향)",number(std::atan2(v.y,v.x)*180/pi)}});
    if(!values)return true;
    double length=numeric((*values)[2],1,2000),angle=numeric((*values)[3],-36000,36000)*pi/180;
    Document candidate=doc;candidate.erase(members);auto ids=addOrbital(candidate,at,at+Vec{std::cos(angle),std::sin(angle)}*length,OrbitalKind(std::stoi((*values)[0])),std::stoi((*values)[1]));
    history.checkpoint(doc);doc=std::move(candidate);selection=std::move(ids);changed();return true;
}

void editObject(int id){if(editOrbital(id))return;if(doc.isLocked(id)){status=L"레이어의 잠금을 해제한 뒤 편집하세요.";redraw();return;}if(auto* a=doc.atom(id)){
    const Document before=doc;
    auto update=[&](const std::vector<std::string>& v)->std::wstring{
        int e=atomicNumber(v[0]);if(!e)throw std::runtime_error("알 수 없는 원소 기호입니다.");
        int q=int(numeric(v[2],-8,8)),isotope=int(numeric(v[3],0,300));
        std::optional<double> alignment;
        if(v[8]=="1")alignment=0.;else if(v[8]=="2")alignment=.5;else if(v[8]=="3")alignment=1.;
        else if(v[8]=="4"&&!v[5].empty())alignment=numeric(v[5],0,100)/100.;
        Vec adjustment{numeric(v[6],-1000,1000),numeric(v[7],-1000,1000)};
        Document candidate=before;auto* atom=candidate.atom(id);setAtomElement(candidate,id,e);
        const auto label=chemicalScripts(v[1]);if(label!=atom->label){atom->label=label;atom->labelRuns.clear();}
        atom->charge=q;atom->isotope=isotope;atom->protect=v[4]=="1";
        if(e!=before.atom(id)->element||label!=before.atom(id)->label)atom->explicitH=-1;
        atom->labelAlignment=alignment;atom->labelAdjustment=adjustment;
        doc=std::move(candidate);redraw();UpdateWindow(win);return {};
    };
    auto r=ui::form(win,L"원자·라벨 · 결합 위치 미세조정",{
        {L"원소 기호",symbol(a->element)},
        {L"라벨 (빈칸: 자동)",a->label,false,{},false,4,true},
        {L"형식 전하",std::to_string(a->charge)},
        {L"동위원소 (0: 자연 조성)",std::to_string(a->isotope)},
        {L"현재 구조 형태 보호",a->protect?"1":"0",false,{L"아니요",L"예"}},
        {L"직접 입력 기준 (%) · 직접 입력 선택 시\nOO: 첫 O는 25, 둘째 O는 75",a->labelAlignment?number(*a->labelAlignment*100):""},
        {L"텍스트 X 미세 이동 (pt, 오른쪽 +)",number(a->labelAdjustment.x)},
        {L"텍스트 Y 미세 이동 (pt, 아래 +)\n초기화: 자동 선택, X·Y는 0",number(a->labelAdjustment.y)},
        {L"결합 기준 위치",!a->labelAlignment?"0":*a->labelAlignment==0?"1":*a->labelAlignment==.5?"2":*a->labelAlignment==1?"3":"4",false,{L"자동",L"좌 · 왼쪽",L"중 · 가운데",L"우 · 오른쪽",L"직접 입력 · 미세조정"}}
    },update,{{L"원자·라벨",{0,1,2,3,4}},{L"결합 위치 미세조정",{8,5,6,7}}});
    doc=before;if(!r){redraw();return;}
    update(*r);if(toNative(doc)!=toNative(before)){history.checkpoint(before);changed();}
    status=L"라벨의 결합 기준 위치를 적용했습니다. · Ctrl+Z: 되돌리기";redraw();return;
}
 for(auto& o:doc.objects)if(o.id==id){std::string transformValue=o.kind==ObjectKind::Image?"1":"12";if(o.kind==ObjectKind::Curve&&o.points.size()==4){if(o.autoRoute)transformValue="자동";else{Vec delta=o.points.back()-o.points.front();double len=delta.length();if(len>.001){Vec n{-delta.y/len,delta.x/len};Vec bend=o.points[1]-o.points.front()-delta*(1./3);transformValue=number(bend.x*n.x+bend.y*n.y);}}}auto r=ui::form(win,L"그리기 속성",{{L"텍스트 (Ctrl+= / Ctrl+Shift+=)",o.text,true,{},false,4,true},{L"색상 (#RRGGBB)",o.color},{L"선 굵기 (pt)",number(o.width)},{L"선 종류",std::to_string(o.dash),false,{L"실선",L"파선",L"점선"}},{L"글자 크기 (pt)",number(o.fontSize)},{L"화살촉",std::to_string(o.head),false,{L"없음",L"전체 화살촉",L"반쪽 화살촉",L"공명 (양쪽 화살촉)",L"평형 · 같은 길이",L"평형 · 위쪽 우세",L"평형 · 아래쪽 우세"}},{L"곡률 (자동 또는 숫자) / 이미지 배율",transformValue}});if(!r)return;Object update=o;update.text=chemicalScripts((*r)[0]);update.color=colorValue((*r)[1]);update.width=numeric((*r)[2],.1,10);update.dash=std::stoi((*r)[3]);update.fontSize=numeric((*r)[4],4,100);update.head=std::stoi((*r)[5]);update.runs.clear();if(update.kind==ObjectKind::Curve&&(*r)[6]=="자동")update.autoRoute=true;else if(update.kind==ObjectKind::Curve&&update.points.size()==4&&(*r)[6]!=transformValue){update.points=routeArrow(doc,update);update.sourceAtom=update.targetAtom=update.sourceBond=update.targetBond=0;update.autoRoute=false;double bend=numeric((*r)[6],-200,200);Vec a=update.points.front(),b=update.points.back(),v=b-a;double len=v.length();if(len>.001){Vec n{-v.y/len,v.x/len};update.points[1]=a+v*(1./3)+n*bend;update.points[2]=a+v*(2./3)+n*bend;}}if(update.kind==ObjectKind::Image){double scale=numeric((*r)[6],.05,20);update.points[1]=update.points[0]+(update.points[1]-update.points[0])*scale;}history.checkpoint(doc);o=update;changed();return;}}
void edit(){if(activeStructureTarget()){editTargetStructure();return;}int id=primary();if(auto* o=textObject(id)){if(tool!=Text)return;beginInline(InlineTarget{id,0,-1,o->points[0],o->fontSize},o->points[0]);return;}if(reaction(id))editReaction(id);else if(plot(id))editPlot(id);else editObject(id);}
void addImage(Vec p){auto path=fileDialog(false,3);if(!path)return;insert(imageDocument(readFile(*path)),p);tool=Select;}


void editLigandSpatial(){
    if(selection.empty())throw std::runtime_error("입체로 바꿀 구조나 메커니즘의 구조 영역을 먼저 선택하세요.");
    const Document before=doc;const auto originalSelection=selection;
    auto chosen=selection;
    if(activeStructureTarget()){
        if(auto* r=reaction(targetContainer))chosen=r->slots.at(targetSlot).members;
        if(auto* p=plot(targetContainer))chosen=targetAbove?p->states.at(targetSlot).above:p->states.at(targetSlot).below;
    }
    const auto ids=spatialSelection(before,chosen);
    if(ids.empty())throw std::runtime_error("선택한 구조 영역에 원자·결합이 없습니다.");
    std::vector<const LigandTemplate*> references;
    std::vector<std::wstring> names={L"자동 · BQCN / MeSiP₂ 골격 인식",L"현재 입체 좌표 유지"};
    for(const auto& entry:ligandTemplates())if(entry.spatial){references.push_back(&entry);names.push_back(ui::wide(entry.name));}
    const bool existing=std::all_of(ids.begin(),ids.end(),[&](int id){return before.atom(id)->depth.has_value();});
    Document candidate=before;std::map<size_t,Document> prepared;
    const auto originalScene=makeScene(before.subset(ids),measure);auto revisedScene=originalScene;

    auto update=[&](const std::vector<std::string>& values)->std::wstring{
        try{
            const size_t reference=std::stoul(values[0]);
            if(prepared.count(reference))candidate=prepared.at(reference);else {candidate=before;
            if(reference==0){
                bool matched=false;
                // A bound reference wins over a free ligand, retaining pendant co-ligands.
                for(bool bound:{true,false})for(const auto* entry:references)if(!matched&&entry->bound==bound&&!entry->compact){
                    auto attempt=before;if(applyLigandSpatial(attempt,ids,entry->drawing)){candidate=std::move(attempt);matched=true;}
                }
                if(!matched)return L"BQCN / MeSiP₂의 원자·결합 연결이 일치하지 않습니다. 템플릿을 삽입하거나 원래 골격을 선택하세요.";
            }else if(reference>1){
                if(reference-2>=references.size()||!applyLigandSpatial(candidate,ids,references[reference-2]->drawing))
                    return L"선택한 입체 기준과 원자·결합 또는 입체 표기가 일치하지 않습니다.";
            }
            prepared[reference]=candidate;}
            double x=numeric(values[2],-36000,36000),y=numeric(values[3],-36000,36000),z=numeric(values[4],-36000,36000);
            if(values[1]=="1")y+=45;else if(values[1]=="2")y+=90;else if(values[1]=="3")x+=90;
            rotateSpatial(candidate,ids,x,y,z,numeric(values[5],0,85));
            revisedScene=makeScene(candidate.subset(ids),measure);doc=candidate;redraw();return {};
        }catch(const std::exception& e){return ui::wide(e.what());}
    };
    auto illustration=[&](HDC dc,const RECT& box,const auto&){
        Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
        const auto& palette=appearance::palette();
        const float width=float(box.right-box.left)/2,height=float(box.bottom-box.top)-28;
        const auto& left=originalScene;const auto& right=revisedScene;
        const float scale=float(std::min({1.5,(width-24)/std::max({1.,left.bounds.w,right.bounds.w}),(height-14)/std::max({1.,left.bounds.h,right.bounds.h})}));
        auto draw=[&](const Scene& scene,float x,const wchar_t* title){
            ui::drawLabel(g,title,{x,float(box.top),width,24},12,palette.text,true);
            auto state=g.Save();g.SetClip(RectF(x,float(box.top)+26,width,height));
            const auto& b=scene.bounds;g.TranslateTransform(x+width/2,float(box.top)+26+height/2);g.ScaleTransform(scale,scale);g.TranslateTransform(float(-b.x-b.w/2),float(-b.y-b.h/2));render(g,scene,false,true);g.Restore(state);
        };
        draw(left,float(box.left),L"변환 전");draw(right,float(box.left)+width,L"입체 미리보기");
    };
    const auto result=ui::form(win,L"입체 변환·회전 · BQCN / Co–Si",{
        {L"입체 기준",existing?"1":"0",false,names},
        {L"보기 방향","0",false,{L"기준 시점",L"비스듬히 45°",L"옆면 90°",L"위에서 90°"}},
        ui::numericField(L"상하 회전 (도)",0,-36000,36000,5),
        ui::numericField(L"좌우 회전 (도)",0,-36000,36000,5),
        ui::numericField(L"화면 안 회전 (도)",0,-36000,36000,5),
        ui::numericField(L"뒤쪽 교차 구간 회색 (%)\n0: 원래 결합 색",60,0,85,5)
    },update,{},illustration,280);
    doc=before;selection=originalSelection;
    if(result){const auto error=update(*result);if(!error.empty()){doc=before;redraw();throw std::runtime_error(ui::utf8(error));}
        if(toNative(doc)!=toNative(before)){history.checkpoint(before);tool=Select;changed();status=L"논문용 입체 도식과 뒤쪽 교차 표시를 적용했습니다. Ctrl+Z: 되돌리기 · 편집 > 입체 변환·회전에서 다시 조절";}
    }
    redraw();
}

void transformSelected(int operation){
    if(selection.empty())throw std::runtime_error("회전·반전할 구조의 원자나 결합을 먼저 선택하세요.");Document before=doc;auto originalSelection=selection;
    if(operation==164){
        auto result=ui::form(win,L"선택 구조 회전",{{L"회전 각도 (도, +는 시계방향)","0"}},[&](const std::vector<std::string>& values)->std::wstring{
            try{Document preview=before;auto ids=transformStructures(preview,originalSelection,numeric(values[0],-36000,36000),false,false,nullptr,false);doc=std::move(preview);selection=std::move(ids);redraw();UpdateWindow(win);return {};}catch(const std::exception& e){return ui::wide(e.what());}
        });
        if(!result){doc=before;selection=originalSelection;redraw();return;}if(toNative(doc)==toNative(before))return;history.checkpoint(before);
    }else{Document result=before;selection=transformStructures(result,originalSelection,operation==162?-90:operation==163?90:0,operation==160,operation==161,nullptr,false);history.checkpoint(before);doc=std::move(result);}
    tool=Select;changed();status=L"선택 구조를 회전·반전했습니다. Ctrl+Z로 되돌릴 수 있습니다.";
}

bool activeStructureTarget(){
    if(!targetContainer||selection.size()!=1||selection.front()!=targetContainer)return false;
    if(auto* r=reaction(targetContainer))return targetSlot<r->slots.size();
    if(auto* p=plot(targetContainer))return targetSlot<p->states.size();
    return false;
}
namespace {
LRESULT CALLBACK structureViewportProc(HWND window,UINT message,WPARAM wp,LPARAM lp){
    auto* colors=reinterpret_cast<ui::DialogColors*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_CREATE){
        colors=static_cast<ui::DialogColors*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(colors));
        for(int i=0;i<2;++i){
            auto button=CreateWindowW(L"BUTTON",i?L"취소":L"적용",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
                0,0,100,30,window,reinterpret_cast<HMENU>(INT_PTR(186+i)),nullptr,nullptr);
            SendMessageW(button,WM_SETFONT,WPARAM(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
        }
        return 0;
    }
    if(message==WM_SIZE){
        RECT bounds{};GetClientRect(window,&bounds);
        for(int i=0;i<2;++i)MoveWindow(GetDlgItem(window,186+i),int(bounds.right)-214+i*108,
            std::max(0,int(bounds.bottom)-36),100,30,TRUE);
        return 0;
    }
    if(message==WM_ERASEBKGND&&colors){
        RECT bounds{};GetClientRect(window,&bounds);FillRect(reinterpret_cast<HDC>(wp),&bounds,colors->panel);return 1;
    }
    if(message==WM_DRAWITEM&&colors){
        const auto& item=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);colors->draw(item,item.CtlID==186);return TRUE;
    }
    if(message==WM_COMMAND&&(LOWORD(wp)==186||LOWORD(wp)==187)){
        if(auto editor=FindWindowExW(window,nullptr,L"YoungDrawWindow",nullptr))
            PostMessageW(editor,WM_COMMAND,LOWORD(wp),0);
        return 0;
    }
    return DefWindowProcW(window,message,wp,lp);
}
}
void closeStructureEditor(HWND window){
    // Re-enable the owning editor before the active window disappears. Waiting
    // for process exit lets Windows activate an unrelated application instead.
    const HWND owner=GetWindow(window,GW_OWNER);
    if(owner&&IsWindow(owner)){
        EnableWindow(owner,TRUE);
        SetForegroundWindow(owner);
    }
    DestroyWindow(window);
}
void restoreStructureEditorFocus(HWND owner,HWND previousFocus){
    if(!IsWindow(owner))return;
    SetForegroundWindow(owner);
    // Activation belongs to the parent's UI thread; the child process cannot
    // reliably activate it on a non-input Windows desktop.
    SetActiveWindow(owner);
    SetFocus(IsWindow(previousFocus)&&(previousFocus==owner||IsChild(owner,previousFocus))?previousFocus:owner);
}
std::optional<Document> runStructureEditor(const Document& fragment,HWND owner){
    wchar_t temporary[32768]{},name[32768]{},exe[32768]{};
    if(!GetTempPathW(32768,temporary)||!GetTempFileNameW(temporary,L"YDS",0,name)||!GetModuleFileNameW(nullptr,exe,32768))throw std::runtime_error("구조 편집용 임시 파일을 만들 수 없습니다.");
    fs::path folder(name);fs::remove(folder);fs::create_directory(folder);
    struct Cleanup {fs::path path;~Cleanup(){std::error_code error;fs::remove_all(path,error);}} cleanup{folder};
    auto input=folder/L"structure.ydraw",result=folder/L"result.ydraw";writeFile(input.wstring(),toNative(fragment));
    std::wstring commandLine=L"\""+std::wstring(exe)+L"\" --edit-structure \""+input.wstring()+L"\" \""+result.wstring()+L"\"";
    MONITORINFO monitor{sizeof(monitor)};
    int width=1440,height=940;
    if(GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&monitor)){
        width=std::min(width,int(monitor.rcWork.right-monitor.rcWork.left));
        height=std::min(height,int(monitor.rcWork.bottom-monitor.rcWork.top));
    }
    auto* host=ui::inlineDialogHost();
    HWND viewport=nullptr;
    ui::DialogColors viewportColors;
    if(host){
        WNDCLASSW wc{};wc.lpfnWndProc=structureViewportProc;wc.hInstance=GetModuleHandleW(nullptr);
        wc.lpszClassName=L"YoungDrawStructurePane";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassW(&wc);
        viewport=CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"구조 편집",
            WS_CHILD|WS_CLIPCHILDREN,0,0,1,1,host->window,nullptr,wc.hInstance,&viewportColors);
        if(!viewport)throw std::runtime_error("구조 편집 영역을 만들 수 없습니다.");
        host->mount(viewport);
        commandLine+=L" "+std::to_wstring(reinterpret_cast<UINT_PTR>(viewport));
    }
    else commandLine+=L" --owner "+std::to_wstring(reinterpret_cast<UINT_PTR>(owner));
    struct ViewportGuard {
        HWND child;
        ui::InlineDialogHost* host;
        ~ViewportGuard(){if(child){DestroyWindow(child);host->mount(nullptr);}}
    } viewportGuard{viewport,host};
    const RECT placement=ui::ownedWindowRect(owner,width,height);
    STARTUPINFOW startup{};startup.cb=sizeof(startup);
    startup.dwFlags=STARTF_USESHOWWINDOW|STARTF_USEPOSITION|STARTF_USESIZE;
    startup.wShowWindow=SW_SHOWNORMAL;startup.dwX=placement.left;startup.dwY=placement.top;
    startup.dwXSize=width;startup.dwYSize=height;
    const HWND previousFocus=GetFocus();
    const bool enabled=IsWindowEnabled(owner)!=FALSE;
    if(enabled)EnableWindow(owner,FALSE);
    PROCESS_INFORMATION process{};
    if(!CreateProcessW(exe,commandLine.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process)){
        if(enabled)EnableWindow(owner,TRUE);
        throw std::runtime_error("독립 구조 편집 창을 열 수 없습니다.");
    }
    CloseHandle(process.hThread);
    bool quit=false;int quitCode=0;
    while(WaitForSingleObject(process.hProcess,0)==WAIT_TIMEOUT){
        if(viewport)if(auto editor=FindWindowExW(viewport,nullptr,L"YoungDrawWindow",nullptr)){
            RECT fitted{},current{};
            GetClientRect(viewport,&fitted);GetClientRect(editor,&current);
            fitted.bottom=std::max(1L,fitted.bottom-42);
            if(fitted.right!=current.right||fitted.bottom!=current.bottom)
                SetWindowPos(editor,nullptr,0,0,fitted.right,fitted.bottom,SWP_NOZORDER|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS);
        }
        if(MsgWaitForMultipleObjects(1,&process.hProcess,FALSE,100,QS_ALLINPUT)==WAIT_OBJECT_0+1){MSG message;while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){
            if(message.message==WM_QUIT){quit=true;quitCode=int(message.wParam);continue;}
            TranslateMessage(&message);DispatchMessageW(&message);
        }}
    }
    DWORD exitCode=0;GetExitCodeProcess(process.hProcess,&exitCode);CloseHandle(process.hProcess);
    if(enabled)EnableWindow(owner,TRUE);
    if(!viewport)restoreStructureEditorFocus(owner,previousFocus);
    if(quit)PostQuitMessage(quitCode);
    if(exitCode)throw std::runtime_error("구조 편집 창이 종료되었습니다. 원래 메커니즘은 유지됩니다.");
    if(!fs::exists(result))return {};return fromNative(readFile(result.wstring()));
}
std::function<std::optional<Document>(const Document&)> structureEditor=[](const Document& fragment){return runStructureEditor(fragment,win);};
void editTargetStructure(){
    if(isolatedStructureEditing)return;
    if(!activeStructureTarget()){
        auto chosen=selection;bool found=false;
        for(auto& r:doc.reactions)for(size_t i=0;i<r.slots.size()&&!found;i++)if(std::any_of(r.slots[i].members.begin(),r.slots[i].members.end(),[&](int id){return contains(chosen,id);})){targetContainer=r.id;targetSlot=i;targetAbove=false;selection={r.id};found=true;}
        if(!found)for(auto& p:doc.plots)for(size_t i=0;i<p.states.size()&&!found;i++)for(bool above:{false,true}){auto& members=above?p.states[i].above:p.states[i].below;if(std::any_of(members.begin(),members.end(),[&](int id){return contains(chosen,id);})){targetContainer=p.id;targetSlot=i;targetAbove=above;selection={p.id};found=true;break;}}
    }
    if(!activeStructureTarget())throw std::runtime_error("먼저 수정할 단계의 구조 영역을 선택하세요.");
    if(doc.isLocked(targetContainer))return;
    if(!finishInline(true))return;
    const int container=targetContainer;const size_t slot=targetSlot;const bool above=targetAbove;
    const Document before=doc;const auto fragment=structureInSlot(before,container,slot,above);
    auto result=structureEditor(fragment);if(!result||toNative(*result)==toNative(fragment))return;
    Document candidate=before;replaceSlotStructure(candidate,*result,container,slot,above,true);
    history.checkpoint(before);doc=std::move(candidate);selection={container};targetContainer=container;targetSlot=slot;targetAbove=above;
    status=L"이 단계의 구조만 수정했습니다. 다른 단계와 배치는 유지됩니다. Ctrl+Z: 되돌리기";changed();
}
void insertStructureTarget(const Document& fragment){
    // Build before committing so invalid targets cannot partially change the document.
    Document candidate=doc;fillSlot(candidate,fragment,targetContainer,targetSlot,targetAbove);
    history.checkpoint(doc);doc=std::move(candidate);changed();status=L"선택한 영역에 구조를 삽입했습니다. Ctrl+Z로 되돌릴 수 있습니다.";
}
void pasteStructure(const Document& fragment){
    if(activeStructureTarget())insertStructureTarget(fragment);
    else insert(fragment,canvas(mouse)?world(mouse):center());
}
std::vector<int> resizeStructure(Document& candidate,const std::vector<int>& ids,double factor,int container,size_t slot,bool above){
    std::optional<Vec> anchor;
    for(auto& r:candidate.reactions)if(r.id==container)anchor=reactionSlot(r,slot);
    for(auto& p:candidate.plots)if(p.id==container)anchor=plotAnchor(p,slot,above);
    auto affected=scaleStructures(candidate,ids,factor,anchor);if(factor==1)return affected;auto bounds=makeScene(candidate.subset(affected)).bounds;
    for(auto& r:candidate.reactions)if(r.id==container){auto before=r;r.slotWidth=std::max(r.slotWidth,bounds.w+6);r.slotHeight=std::max(r.slotHeight,bounds.h+6);r.spacing=std::max(r.spacing,r.slotWidth+90);
        for(size_t i=0;i<r.slots.size();i++)candidate.translate(r.slots[i].members,reactionSlot(r,i)-reactionSlot(before,i));}
    for(auto& p:candidate.plots)if(p.id==container){auto before=p;p.width=std::max(p.width,(bounds.w+14)*std::max(size_t(1),p.states.size()-1)+114);
        for(size_t i=0;i<p.states.size();i++){candidate.translate(p.states[i].above,plotAnchor(p,i,true)-plotAnchor(before,i,true));candidate.translate(p.states[i].below,plotAnchor(p,i,false)-plotAnchor(before,i,false));}}
    return affected;
}
void resizeSelected(){
    Document before=doc;auto originalSelection=selection;bool inSlot=activeStructureTarget();auto ids=selection;
    int container=inSlot?targetContainer:0;size_t slot=targetSlot;bool above=targetAbove;
    if(inSlot){if(auto* r=reaction(container))ids=r->slots[slot].members;else if(auto* p=plot(container))ids=above?p->states[slot].above:p->states[slot].below;}
    if(ids.empty())throw std::runtime_error("크기를 조정할 구조·이미지를 선택하세요. 빈 삽입 영역에는 먼저 구조를 넣으세요.");
    constexpr double minPercent=1,maxPercent=1000;
    auto update=[&](const std::vector<std::string>& values)->std::wstring{
        Document candidate=before;auto affected=resizeStructure(candidate,ids,numeric(values[0],minPercent,maxPercent)/100.,container,slot,above);
        doc=std::move(candidate);selection=inSlot?originalSelection:affected;redraw();UpdateWindow(win);return {};
    };
    auto scale=ui::numericField(L"배율 (100%: 원래 크기)\n휠 또는 + / − : 5%p씩 조절",100,minPercent,maxPercent,5);
    scale.stepWithSigns=true;
    auto result=ui::form(win,L"구조 크기 조정 · Ctrl+K",{scale},update);
    if(!result){doc=before;selection=originalSelection;redraw();return;}
    update(*result);if(toNative(doc)!=toNative(before)){history.checkpoint(before);changed();status=L"선택한 부분의 크기를 조정했습니다. Ctrl+Z로 되돌릴 수 있습니다.";}
}
void pasteClipboard(){
    if(auto fragment=clipboardDocument())pasteStructure(*fragment);
    else {status=L"클립보드에 구조 또는 GIF 원본이 없습니다. GIF 파일을 복사하거나 이미지 삽입을 사용하세요.";redraw();}
}
static std::optional<std::wstring> chooseStructureFile(){
    std::error_code error;
    auto folder=filePath.empty()?fs::current_path(error):fs::path(filePath).parent_path();
    if(folder.empty())folder=fs::current_path(error);
    for(;;){
        std::vector<std::wstring> entries;
        if(folder.has_parent_path()&&folder.parent_path()!=folder)entries.push_back(L"..");
        std::vector<std::wstring> folders,files;
        for(fs::directory_iterator it(folder,fs::directory_options::skip_permission_denied,error),end;it!=end;it.increment(error)){
            if(error)break;
            std::error_code check;
            if(it->is_directory(check))folders.push_back(it->path().filename().wstring());
            else if(it->is_regular_file(check)){
                auto extension=it->path().extension().wstring();
                CharLowerBuffW(extension.data(),DWORD(extension.size()));
                if(extension==L".cdxml"||extension==L".ydraw"||extension==L".gif"||extension==L".png"||
                   extension==L".jpg"||extension==L".jpeg")files.push_back(it->path().filename().wstring());
            }
        }
        std::sort(folders.begin(),folders.end());std::sort(files.begin(),files.end());
        entries.insert(entries.end(),folders.begin(),folders.end());
        entries.insert(entries.end(),files.begin(),files.end());
        auto chosen=ui::form(win,L"구조 파일 삽입",{
            {L"현재 폴더",ui::utf8(folder.wstring())},
            {L"파일·폴더 이름 또는 경로","",false,std::move(entries),false,4,false,true}
        },[](const auto& values)->std::wstring{
            std::error_code pathError;
            auto path=fs::path(ui::wide(values[1]));
            if(path.empty())return L"파일 또는 폴더를 선택하세요.";
            if(path.is_relative())path=fs::path(ui::wide(values[0]))/path;
            if(fs::exists(path,pathError))return {};
            return L"입력한 경로를 찾을 수 없습니다.";
        });
        if(!chosen)return {};
        auto path=fs::path(ui::wide((*chosen)[1]));
        if(path.is_relative())path=fs::path(ui::wide((*chosen)[0]))/path;
        path=path.lexically_normal();
        if(fs::is_directory(path,error)){folder=path;continue;}
        return path.wstring();
    }
}
void fillTarget(bool file){
    if(!targetContainer)throw std::runtime_error("먼저 구조 삽입 영역을 클릭하세요.");
    std::optional<Document> fragment;
    if(file){auto path=ui::inlineDialogHost()?chooseStructureFile():fileDialog(false,4);if(!path)return;auto bytes=readFile(*path);fragment=imageMime(bytes).empty()?fromCdxml(bytes):imageDocument(bytes);}else fragment=clipboardDocument();
    if(!fragment)throw std::runtime_error("구조 또는 GIF 파일을 복사한 뒤 붙여넣거나 구조·이미지 파일을 선택하세요.");
    insertStructureTarget(*fragment);
}
static std::optional<std::string> chooseDrawingColor(const std::string& color){
    const auto chosen=ui::chooseColor(win,rgb(color).ToCOLORREF());
    if(!chosen)return std::nullopt;
    char value[8];sprintf_s(value,"#%02x%02x%02x",GetRValue(*chosen),GetGValue(*chosen),GetBValue(*chosen));
    return std::string(value);
}

void atomColorPalette(){
    auto chosen=selectedDocument();if(chosen.atoms.empty()){status=L"색을 바꿀 원자를 먼저 선택하세요.";redraw();return;}
    auto color=chooseDrawingColor(chosen.atoms.front().color);if(!color)return;
    const auto& value=*color;
    bool different=false;for(auto& atom:chosen.atoms){different=different||atom.color!=value;for(auto& run:atom.labelRuns)different=different||run.color!=value;}if(!different)return;
    history.checkpoint(doc);
    for(auto& atom:chosen.atoms)if(auto* target=doc.atom(atom.id)){target->color=value;for(auto& run:target->labelRuns)run.color=value;}
    status=L"선택한 원자 "+std::to_wstring(chosen.atoms.size())+L"개의 색상을 변경했습니다. · Ctrl+Z: 되돌리기";changed();
}

void arrowColorPalette(){
    const auto ids=groupedSelection(selection);
    std::vector<int> arrows;
    std::string initial=arrowColor;
    for(const auto& object:doc.objects){
        if((object.kind!=ObjectKind::Line&&object.kind!=ObjectKind::Curve)||!object.head||!contains(ids,object.id))continue;
        if(arrows.empty())initial=object.color;
        arrows.push_back(object.id);
    }
    auto color=chooseDrawingColor(initial);
    if(!color)return;
    if(arrows.empty()){
        arrowColor=*color;
        status=L"새 화살표의 색상을 설정했습니다.";
        redraw();
        return;
    }
    bool edited=false;
    for(auto& object:doc.objects)if(contains(arrows,object.id)&&object.color!=*color){
        if(!edited)history.checkpoint(doc);
        object.color=*color;
        edited=true;
    }
    if(edited){
        status=L"선택한 화살표의 색상을 변경했습니다. Ctrl+Z: 되돌리기";
        changed();
    }
}

} // namespace yd::editor
