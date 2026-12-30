#include "win_editor_animation.h"
#include "win_editor_canvas.h"
#include "win_figure_tools.h"
#include "win_editor_chrome.h"
#include "win_editor_clipboard.h"
#include "win_editor_commands.h"
#include "win_editor_tool_options.h"
#include "win_editor_files.h"
#include "win_editor_plot.h"
#include "win_editor_pointer.h"
#include "win_plot_manager.h"
#include "win_editor_reaction.h"
#include "win_editor_render.h"
#include "win_mechanism_editor.h"
#include "win_editor_shortcuts.h"
#include "win_editor_state.h"
#include "win_editor_structure.h"
#include "win_editor_tabs.h"
#include "win_editor_templates.h"
#include "win_editor_text.h"
#include "cdxml.h"
#include "mechanism_data.h"
#include "office.h"
#include "plot_data.h"
#include "win_dialogs.h"
#include "win_theme.h"
#include "win_ui.h"
#include "third_party_notices.h"

namespace yd::editor {
static bool selectedBond(const std::vector<int>& ids,const Bond& b){
    return contains(ids,b.id)||(contains(ids,b.a)&&contains(ids,b.b));
}
SelectionStyle selectedStyle(){
    SelectionStyle s;
    s.value=doc.style;
    if(selection.empty())return s;
    const auto ids=groupedSelection(selection);
    auto label=[&](const std::string& font,int face,double size){
        if(s.labels){
            s.fontMixed|=s.value.labelFont!=font;
            s.boldMixed|=((s.value.labelFace^face)&1)!=0;
            s.sizeMixed|=std::abs(s.value.fontSize-size)>.0001;
        }else{
            s.value.labelFont=font;s.value.labelFace=face;s.value.fontSize=size;s.labels=true;
        }
    };
    auto line=[&](double width){
        if(s.lines)s.widthMixed|=std::abs(s.value.lineWidth-width)>.0001;
        else{s.value.lineWidth=width;s.lines=true;}
    };
    for(const auto& a:doc.atoms)if(contains(ids,a.id)&&!doc.isLocked(a.id))
        label(a.labelFont.empty()?doc.style.labelFont:a.labelFont,a.labelFace.value_or(doc.style.labelFace),a.labelSize.value_or(doc.style.fontSize));
    for(const auto& b:doc.bonds)if(selectedBond(ids,b)&&!doc.isLocked(b.id))line(b.lineWidth.value_or(doc.style.lineWidth));
    for(const auto& o:doc.objects)if(contains(ids,o.id)&&!doc.isLocked(o.id)){
        if(o.kind==ObjectKind::Text)label(o.font,o.face,o.fontSize);
        else if(o.kind!=ObjectKind::Image&&!o.filled)line(o.width);
    }
    return s;
}
SelectionFormatting selectionFormatting(){
    SelectionFormatting result;
    if(selection.empty()){result.commonFace=0;return result;}
    const auto ids=groupedSelection(selection);
    auto face=[&](int value,const std::vector<TextRun>& runs){
        result.commonFace&=value;
        for(const auto& run:runs)result.commonFace&=run.face;
    };
    for(const auto& atom:doc.atoms)if(contains(ids,atom.id)&&!doc.isLocked(atom.id)){
        result.atoms=true;
        if(atom.id==primary())result.properties=true;
        face(atom.labelFace.value_or(doc.style.labelFace),atom.labelRuns);
    }
    for(const auto& bond:doc.bonds)if(!doc.isLocked(bond.id)&&
        selectedBond(ids,bond))result.stroke=true;
    for(const auto& object:doc.objects)if(contains(ids,object.id)&&!doc.isLocked(object.id)){
        if(object.id==primary())result.properties=true;
        if(object.kind==ObjectKind::Text){result.text=true;face(object.face,object.runs);}
        if((object.kind==ObjectKind::Line||object.kind==ObjectKind::Curve)&&object.head)result.arrows=true;
        if(!object.filled&&(object.kind==ObjectKind::Line||object.kind==ObjectKind::Curve||
            object.kind==ObjectKind::Ellipse||object.kind==ObjectKind::Rectangle))result.stroke=true;
    }
    if(!result.labels())result.commonFace=0;
    return result;
}
std::vector<int> selectionFormattingCommands(const SelectionFormatting& formatting){
    std::vector<int> ids;
    if(formatting.properties)ids.push_back(121);
    if(formatting.labels())for(int id=selectedBoldCommand;id<=selectedFontLargerCommand;++id)ids.push_back(id);
    if(formatting.atoms)ids.push_back(155);
    if(formatting.text)ids.push_back(156);
    if(formatting.arrows)ids.push_back(arrowColorCommand);
    if(formatting.stroke){ids.push_back(selectedStrokeThinnerCommand);ids.push_back(selectedStrokeThickerCommand);}
    return ids;
}
void appendSelectionFormattingMenu(HMENU menu){
    const auto formatting=selectionFormatting();
    const auto ids=selectionFormattingCommands(formatting);
    bool separator=false;
    for(int id:ids){
        if(id==121)continue;
        if(!separator){AppendMenuW(menu,MF_SEPARATOR,0,nullptr);separator=true;}
        auto label=helpText(id);
        if(const auto line=label.find(L'\n');line!=std::wstring::npos)label.resize(line);
        UINT flags=MF_STRING;
        if(id>=selectedBoldCommand&&id<=selectedUnderlineCommand&&
            (formatting.commonFace&(1<<(id-selectedBoldCommand))))flags|=MF_CHECKED;
        AppendMenuW(menu,flags,id,label.c_str());
    }
}
namespace {
void formatSelection(int id){
    if(id==selectedStrokeThinnerCommand||id==selectedStrokeThickerCommand){
        if(adjustSelectedStrokeWidths(id==selectedStrokeThickerCommand))
            status=L"선택한 결합·도형의 선 굵기를 조절했습니다. Ctrl+Z: 되돌리기";
        redraw();return;
    }
    const auto formatting=selectionFormatting();
    if(!formatting.labels())return;
    const auto ids=groupedSelection(selection);
    const Document before=doc;
    const bool toggle=id<=selectedUnderlineCommand;
    const int mask=toggle?1<<(id-selectedBoldCommand):0;
    const bool enable=!(formatting.commonFace&mask);
    auto updateFace=[&](int face){return enable?face|mask:face&~mask;};
    auto nextSize=[&](double size){
        if(id==selectedFontLargerCommand)return size<144?std::clamp(size+1.,4.,144.):size;
        return size>4?std::max(4.,size-1.):size;
    };
    for(auto& atom:doc.atoms)if(contains(ids,atom.id)&&!doc.isLocked(atom.id)){
        if(toggle){
            const int old=atom.labelFace.value_or(doc.style.labelFace),next=updateFace(old);
            if(old!=next)atom.labelFace=next;
            for(auto& run:atom.labelRuns)run.face=updateFace(run.face);
        }else{
            const double old=atom.labelSize.value_or(doc.style.fontSize),next=nextSize(old);
            if(old!=next){atom.labelSize=next;for(auto& run:atom.labelRuns)run.size*=next/old;}
        }
    }
    for(auto& object:doc.objects)if(object.kind==ObjectKind::Text&&contains(ids,object.id)&&!doc.isLocked(object.id)){
        if(toggle){object.face=updateFace(object.face);for(auto& run:object.runs)run.face=updateFace(run.face);}
        else{
            const double old=object.fontSize,next=nextSize(old);
            if(old!=next){object.fontSize=next;for(auto& run:object.runs)run.size*=next/old;}
        }
    }
    if(toNative(doc)!=toNative(before)){
        history.checkpoint(before);changed();
        status=L"선택한 원자·텍스트의 서식을 변경했습니다. Ctrl+Z: 되돌리기";
    }
    redraw();
}
void editDocumentStyle(bool allText=false){
    if(!allText&&tool==Text&&selection.size()==1&&textObject(selection.front())){editSelectedTextStyle();return;}
    const Document before=doc;
    const auto ids=groupedSelection(selection);
    const auto summary=allText?SelectionStyle{}:selectedStyle();
    if(!allText&&!summary.labels&&!summary.lines){status=L"서식을 바꿀 원자, 텍스트 또는 선을 선택하세요.";redraw();return;}
    const auto old=allText?before.style:summary.value;
    const double maxFontSize=allText&&!before.plots.empty()?72:144;
    auto fields=std::vector<ui::Field>{
        {L"글꼴",old.labelFont,false,ui::fontFamilies(win),false,4,false,true},
        {L"굵게",(old.labelFace&1)?"1":"0",false,{L"보통",L"굵게"}},
        ui::numericField(L"글자 크기 (pt)\n휠 또는 ↑ / ↓ 키",old.fontSize,4,maxFontSize,1),
        ui::numericField(L"선 굵기 (pt)\n휠 또는 ↑ / ↓ 키",old.lineWidth,.1,30,.1)
    };
    const bool labels=allText||summary.labels;
    const bool lines=!allText&&summary.lines;
    if(summary.fontMixed)fields[0].value="혼합";
    if(summary.boldMixed){fields[1].choices.push_back(L"혼합");fields[1].value="2";}
    if(summary.sizeMixed){fields[2].label=L"글자 크기 (pt) · 혼합";fields[2].value="";}
    if(summary.widthMixed){fields[3].label=L"선 굵기 (pt) · 혼합";fields[3].value="";}
    if(!lines)fields.pop_back();
    if(!labels)fields.erase(fields.begin(),fields.begin()+3);
    auto preview=[&](const std::vector<std::string>& values)->std::wstring{
        Style updated=old;
        const bool setFont=labels&&values[0]!="혼합"&&(allText||summary.fontMixed||values[0]!=old.labelFont);
        const bool setBold=labels&&values[1]!="2"&&(allText||summary.boldMixed||(values[1]=="1")!=bool(old.labelFace&1));
        const bool setSize=labels&&!values[2].empty()&&(allText||summary.sizeMixed||values[2]!=number(old.fontSize));
        const bool setLine=lines&&!values.back().empty()&&(summary.widthMixed||values.back()!=number(old.lineWidth));
        if(setFont){
            const auto family=ui::wide(values[0]);FontFamily font(family.c_str());
            if(family.empty()||font.GetLastStatus()!=Ok)return L"설치된 글꼴을 선택하세요.";
            updated.labelFont=values[0];
        }
        if(setBold)updated.labelFace=(old.labelFace&~1)|(values[1]=="1"?1:0);
        if(setSize)updated.fontSize=numeric(values[2],4,maxFontSize);
        if(setLine)updated.lineWidth=numeric(values.back(),.1,30);
        auto candidate=before;
        if(allText)candidate.style=updated;
        auto restyle=[&](auto& runs,double oldSize,double next){
            for(auto& run:runs){
                if(setFont)run.font=updated.labelFont;
                if(setBold)run.face=(run.face&~1)|(updated.labelFace&1);
                if(setSize&&oldSize>0)run.size*=next/oldSize;
            }
        };
        for(auto& atom:candidate.atoms)if((allText||contains(ids,atom.id))&&!candidate.isLocked(atom.id)){
            const double oldSize=atom.labelSize.value_or(before.style.fontSize);
            if(setSize)atom.labelSize=updated.fontSize/(allText?std::max(.01,atom.drawingScale):1.);
            if(setFont)atom.labelFont=updated.labelFont;
            if(setBold)atom.labelFace=(atom.labelFace.value_or(before.style.labelFace)&~1)|(updated.labelFace&1);
            restyle(atom.labelRuns,oldSize,atom.labelSize.value_or(oldSize));
        }
        if(setLine)for(auto& bond:candidate.bonds)if(selectedBond(ids,bond)&&!candidate.isLocked(bond.id)){
            const double ratio=updated.lineWidth/std::max(.01,bond.lineWidth.value_or(before.style.lineWidth));
            bond.lineWidth=updated.lineWidth;
            bond.boldWidth=bond.boldWidth.value_or(before.style.boldWidth)*ratio;
        }
        for(auto& object:candidate.objects)if((allText||contains(ids,object.id))&&!candidate.isLocked(object.id)){
            if(object.kind==ObjectKind::Text){
                const double oldSize=object.fontSize;
                if(setFont)object.font=updated.labelFont;
                if(setBold)object.face=(object.face&~1)|(updated.labelFace&1);
                if(setSize)object.fontSize=updated.fontSize;
                restyle(object.runs,oldSize,object.fontSize);
            }else if(setLine&&object.kind!=ObjectKind::Image&&!object.filled)object.width=updated.lineWidth;
        }
        if(allText){
            for(auto& reaction:candidate.reactions)if(!candidate.isLocked(reaction.id)){
                reaction.fontFamily=updated.labelFont;reaction.captionFontSize=updated.fontSize;
            }
            for(auto& graph:candidate.plots)if(!candidate.isLocked(graph.id)){
                graph.fontFamily=graph.legendFontFamily=updated.labelFont;
                graph.fontFace=((graph.fontFace<0?old.labelFace:graph.fontFace)&~1)|(updated.labelFace&1);
                graph.legendFace=((graph.legendFace<0?graph.fontFace:graph.legendFace)&~1)|(updated.labelFace&1);
                graph.axisFontSize=graph.tickFontSize=graph.valueFontSize=graph.energyLabelFontSize=graph.stateFontSize=graph.legendFontSize=updated.fontSize;
                graph.fixedValueFontSize=true;
                for(auto& stage:graph.stages)stage.fontSize=updated.fontSize;
                for(auto& state:graph.states){state.gapStyle.fontFamily=updated.labelFont;state.gapStyle.fontSize=updated.fontSize;state.gapStyle.face=((state.gapStyle.face<0?graph.fontFace:state.gapStyle.face)&~1)|(updated.labelFace&1);}
            }
        }
        doc=std::move(candidate);redraw();UpdateWindow(win);
        return {};
    };
    const auto result=ui::form(win,allText?L"전체 수정":L"선택 서식",fields,preview);
    if(!result){doc=before;redraw();return;}
    if(toNative(doc)!=toNative(before)){
        history.checkpoint(before);changed();
        status=allText?L"전체 텍스트 서식을 적용했습니다. Ctrl+Z로 되돌릴 수 있습니다.":L"선택 서식을 적용했습니다. Ctrl+Z로 되돌릴 수 있습니다.";
    }
}
}

void command(int id){
 if(id==150&&inlineEdit&&textObject(inlineTarget.owner)){editSelectedTextStyle();return;}
 resetElementCycle();
 cancelStageCopy();if(isolatedStructureEditing){if(id==102)id=186;if(id==109)id=187;if((id>=143&&id<=149)||id==100||id==101||id==185||id==140||id==141||id==120||id==130||id==spinMultiplicityPlotCommand||id==reactionProfilePlotCommand||id==167||id==insertBranchArrowsCommand||id==externalMechanismCommand||id==bondAnimationCommand||id==recognizeMechanismCommand)return;}std::optional<InlineTarget> colorTarget;if(id==156&&inlineEdit)colorTarget=inlineTarget;if(!finishInline(true))return;snapPlot=0;snapStart.reset();pendingEnergyGap.reset();
 if(drawingOptionCommand(id)||layerPanelCommand(id))return;
 if(id==sharedCdxmlCommand){
    std::wstring info=L"현재 그림만 새 CDXML로 내보냅니다.\n연결된 에너지 원본 표, 경로, 원본 XML과 YoungDraw 편집 정보를 제외합니다.\n그래프와 반응 단계는 일반 그림 요소로 바뀝니다. 화면의 글자와 이미지는 포함됩니다.";
    if(!doc.importWarnings.empty())info+=L"\n\n주의: 추가 페이지나 표시되지 않은 요소가 빠질 수 있습니다. 공유 전에 결과를 확인하세요.";
    if(appearance::messageBox(win,info.c_str(),L"외부 공유용 CDXML",MB_OKCANCEL|MB_ICONINFORMATION)!=IDOK)return;
    if(auto path=fileDialog(true,7)){
        if(!filePath.empty()&&(_wcsicmp(path->c_str(),filePath.c_str())==0||
            (fs::exists(filePath)&&fs::exists(*path)&&fs::equivalent(*path,filePath))))
            throw std::runtime_error("공유용 파일은 원본과 다른 이름으로 저장하세요.");
        writeFile(*path,toSharedCdxml(doc));
        status=L"외부 공유용 CDXML 저장 완료 · 현재 작업 문서는 그대로 유지됩니다.";redraw();
    }
    return;
 }
 if(id==elementPresetCommand){editElementPresets();redraw();return;}
 if(id==quickGuideCommand){
    auto topic=ui::form(win,L"YoungDraw 0.5 · 처음 사용하기",{
        {L"연습할 작업","0",false,{L"분자 그리기와 서식",L"반응 메커니즘",L"에너지 그래프",L"저장과 외부 공유"}}});
    if(!topic)return;
    static const wchar_t* guides[]={
        L"1. 왼쪽에서 고리를 고르고 빈 캔버스를 클릭하세요.\n2. Esc로 선택 도구로 돌아와 구조를 드래그해 선택하세요.\n3. 왼쪽 선택 서식에서 굵게를 바꾸세요. 전체 수정은 문서 전체에 적용됩니다.\n4. Ctrl+Z로 되돌려 보세요.",
        L"1. 오른쪽 메커니즘에서 새 작성을 누르세요.\n2. 단계 안을 두 번 클릭해 구조를 넣으세요.\n3. 관리에서 단계와 화살표를 조정하세요.\n기존 그림을 단계로 옮길 때는 편입을 사용하세요.",
        L"1. 오른쪽 그래프에서 새 작성을 누르세요.\n2. 데이터 표에서 상태 이름과 에너지를 입력하세요.\n3. 기준 상태, 단위, ΔE 또는 ΔG를 확인하세요.\n4. 그래프를 선택하고 관리에서 축과 범례를 조정하세요.",
        L"1. Ctrl+S로 작업 문서를 보관하세요. 연결한 원본 표와 경로도 저장됩니다.\n2. 공동연구자에게는 외부 공유용 CDXML을 별도 이름으로 저장하세요.\n3. 다시 열어 결합·전하와 그림을 대조하세요. 논문에는 SVG 또는 PNG를 사용하세요."};
    appearance::messageBox(win,guides[std::stoi(topic->at(0))],L"따라 하기",MB_OK|MB_ICONINFORMATION);
    return;
 }
 if(id==editAllTextCommand){editDocumentStyle(true);return;}
 if(id==thirdPartyNoticesCommand){appearance::messageBox(win,ui::wide(thirdPartyNotices).c_str(),L"오픈소스 라이선스",MB_OK|MB_ICONINFORMATION);return;}
 if(id==184){appearance::picker(win,[](){refreshAppearance();});status.clear();redraw();return;}
 if(id==156){pruneLockedSelection();textColorPalette(colorTarget);return;}
 if(id==155){pruneLockedSelection();atomColorPalette();return;}
 if(id==arrowColorCommand){pruneLockedSelection();arrowColorPalette();return;}
 if(id==ligandSpatialCommand){pruneLockedSelection();editLigandSpatial();return;}
 if(id==rotateToolCommand){
    cancel();pruneLockedSelection();
    tool=tool==Rotate?Select:Rotate;
    targetContainer=0;
    status=tool==Rotate?L"직접 회전 · 구조에서 드래그 · Shift: 15° 단위 · Space: 선택 도구":L"선택·이동";
    redraw();return;
 }
 if(id==atomToolCommand){
    cancel();tool=AtomTool;selection.clear();hoverAtom=hoverBond=targetContainer=0;
    status=L"원자 · 아래 원소 선택 후 빈 공간 클릭: 한 개 배치 · 기존 원자 클릭: 원소 변경 · Space: 선택 도구";
    redraw();return;
 }
 if(id==204){toggleStereoBondTool();return;}
 if(id==198||id==199){groupSelected(id==199);return;}
 if((id>=190&&id<=197)||id==498||id==499){alignSelection(id);return;}
 if(id==110||id==125||id==126||(id>=160&&id<=165))repeatAction=[id](){command(id);};
 if(id==includeMechanismCommand){includeSelectedMechanism();return;}
  if(id==mechanismManagerCommand){if(!reaction(primary()))throw std::runtime_error("관리할 메커니즘을 선택하세요.");editReaction(primary());return;}
  if(id==plotManagerCommand){managePlot(primary());return;}
  if(id==plotFontCommand){editPlotFont(primary());return;}
  if(id==energyGapStyleCommand){editEnergyGapStyle(primary());return;}
  if(id==plotWaveWidthCommand||id==plotWaveGapCommand){editPlotAppearance(primary(),7);return;}
  if(id==plotLegendCommand){openPlotManagerTool(primary(),id);return;}
  if(id>=plotAppearanceFirstCommand&&id<=plotAppearanceLastCommand){editPlotAppearance(primary(),id-plotAppearanceFirstCommand);return;}
 if(id==182||id==183){sidebarPage=id-182;showLayers=false;redraw();return;}if(id==219){auto r=ui::form(win,L"오비탈 설정",{ui::orbitalChoice(false,int(orbitalKind)),ui::orbitalChoice(true,orbitalPhase)});if(r){orbitalKind=OrbitalKind(std::stoi((*r)[0]));orbitalPhase=std::stoi((*r)[1]);tool=Orbital;selection.clear();status=L"오비탈: 클릭하거나 중심에서 바깥으로 드래그하세요.";}redraw();return;}if(id==175||id==176){showLayers=id==176;redraw();return;}
 if((id>=177&&id<=181)||id==lockMechanismLayerCommand){
    bool images=doc.imagesLocked,graphs=doc.graphsLocked,mechanisms=doc.mechanismsLocked;
    if(id==177)images=!images;if(id==178)graphs=!graphs;
    if(id==lockMechanismLayerCommand)mechanisms=!mechanisms;
    if(id==179){images=false;graphs=mechanisms=true;}if(id==180){images=mechanisms=true;graphs=false;}if(id==181)images=graphs=mechanisms=false;
    if(images!=doc.imagesLocked||graphs!=doc.graphsLocked||mechanisms!=doc.mechanismsLocked){history.checkpoint(doc);doc.imagesLocked=images;doc.graphsLocked=graphs;doc.mechanismsLocked=mechanisms;pruneLockedSelection();status=L"레이어 잠금 적용 · 잠긴 항목은 보이지만 선택·이동·삭제되지 않습니다.";changed();}redraw();return;
 }
 pruneLockedSelection();
 if(id>=selectedBoldCommand&&id<=selectedStrokeThickerCommand){formatSelection(id);return;}
 if(id==dottedBondCommand){
    const auto ids=groupedSelection(selection);
    auto before=doc;bool edited=false;
    for(auto& bond:doc.bonds)if(contains(ids,bond.id)||(contains(ids,bond.a)&&contains(ids,bond.b))){
        if(bond.kind!=BondKind::Dot||!bond.customOrder.empty()||!bond.customDisplay.empty()){
            setBondKind(doc,bond.id,BondKind::Dot);bond.customOrder.clear();bond.customDisplay.clear();edited=true;
        }
    }
    if(edited){history.checkpoint(before);changed();}
    tool=DottedBond;status=L"점선 단일 결합: 기존 결합을 클릭하거나 원자 사이를 드래그하세요. 1 키: 실선 단일 결합.";redraw();return;
 }
 if(id==interactionToolCommand){tool=Interaction;selection.clear();redraw();return;}if(id>=200&&id<=218){if(id==217){auto before=doc;if(delocalizeBonds(doc,selection)){history.checkpoint(before);changed();}tool=Delocalized;}else{tool=Tool(id-200);selection.clear();}redraw();return;}if(id>=301&&id<=418){element=id-300;int aid=hoverAtom?hoverAtom:(doc.atom(primary())?primary():0);if(aid&&tool!=AtomTool){history.checkpoint(doc);applyAtomElement(aid,element);changed();}redraw();return;}
 firstUseGuide(id);
 switch(id){
 case 230:searchCommands();break;
 case 231:showHelp();break;
 case 232:shortcutSettings();break;
 case 233:showRecent();break;
 case reopenClosedDocumentCommand:reopenClosedDocumentTab();break;
 case publicationStyleCommand:editPublicationStyle();break;
 case energyComparisonCommand:editEnergyComparison();break;
 case linkEnergySourceCommand:linkEnergySource(false);break;
 case refreshEnergySourceCommand:linkEnergySource(true);break;
 case chemicalTypographyCommand:editChemicalTypography();break;
 case mechanismLayoutAuditCommand:inspectMechanismLayout();break;
 case registerFigurePanelCommand:registerFigurePanel();break;
 case arrangeFigurePanelsCommand:editFigurePanels();break;
 case tocFigureCommand:editTocFigure();break;
 case bondAnimationCommand:createBondAnimation();break;
 case 143:case 144:case 145:case 146:case 147:case 148:case 149:editMechanismControls(id);break;
 case 186:if(isolatedStructureEditing){writeFile(isolatedStructureResult,toNative(doc));dirty=false;closeStructureEditor(win);}else editTargetStructure();break;
 case 187:if(isolatedStructureEditing)closeStructureEditor(win);break;
 case 185:manageProjects();break;
 case mullikenSpinCommand:editMullikenSpin();break;
 case molecularAnnotationsCommand:editMolecularAnnotations();break;
 case showMolecularAnnotationsCommand:
    history.checkpoint(doc);
    doc.showMolecularAnnotations=!doc.showMolecularAnnotations;
    status=doc.showMolecularAnnotations?L"분자 주석을 표시합니다.":L"분자 주석을 숨겼습니다.";
    changed();break;
 case abbreviateGroupsCommand:abbreviateGroups();break;
 case 166:{auto candidate=doc;auto ids=groupedSelection(selection);if(activeStructureTarget()){if(auto* r=reaction(targetContainer))ids=r->slots.at(targetSlot).members;if(auto* p=plot(targetContainer))ids=targetAbove?p->states.at(targetSlot).above:p->states.at(targetSlot).below;}if(ids.empty())throw std::runtime_error("벤젠 고리, 연결 결합 또는 구조를 선택하세요.");int count=collapsePhenyl(candidate,ids);if(!count){status=L"Ph로 축약할 고리를 찾지 못했습니다. 벤젠 고리 또는 연결 결합을 선택하세요. 치환기 두 개 이상·융합 고리·주석 원자는 유지됩니다.";redraw();break;}history.checkpoint(doc);doc=std::move(candidate);const auto all=doc.allIds();selection.erase(std::remove_if(selection.begin(),selection.end(),[&](int id){return !contains(all,id);}),selection.end());status=L"벤젠 고리 "+std::to_wstring(count)+L"개를 Ph로 바꿨습니다. Ctrl+Z: 실행 취소";changed();break;}
 case 167:arrangeImported();break;
 case recognizeMechanismCommand:arrangeImported(true);break;
 case insertBranchArrowsCommand:insertBranchArrows();break;case externalMechanismCommand:externalMechanism();break;
 case 168:editArrowCross();break;case 169:branchMechanism();break;
 case 165:resizeSelected();break;case 160:case 161:case 162:case 163:case 164:transformSelected(id);break;case 170:library(L"전체");break;case 171:library(L"리간드");break;case 172:library(L"착물");break;case 173:library(L"기질");break;case 174:library(L"산·시약");break;case 100:newDocumentTab();break;case 109:closeDocumentTab(activeDocument);break;
 case 101:openDocuments(openDocumentFiles());break;
 case copyPngCommand:copyPng();break;
  case exportPngCommand:{auto path=fileDialog(true,5);if(path){writePreview(*path,doc,true);status=L"투명 PNG 그림을 내보냈습니다.";}break;}
  case exportTiffCommand:{auto path=fileDialog(true,6);if(path){writeTiff(*path,selection.empty()?doc:selectedDocument());status=L"고해상도 TIFF 그림을 저장했습니다.";}break;}
  case 102:save();break;case 103:{auto p=fileDialog(true,1);if(p){writeFile(*p,toSvg(scene()));status=L"SVG를 내보냈습니다. 가져온 미지원 객체는 결과를 확인하세요.";}break;}case 108:{auto p=fileDialog(true,2);if(p){writeFile(*p,toCdxml(doc));status=L"CDXML을 내보냈습니다.";}break;}
  case 106:{
      int choice=appearance::messageBox(win,L"JACS 출판용 SVG\n\n예: 단일 열 (240 pt)\n아니요: 두 열 (504 pt)\n취소: 내보내기 중단",
                             L"JACS Publication",MB_YESNOCANCEL|MB_ICONQUESTION);
      if(choice==IDCANCEL)break;
      const double widthPt=choice==IDYES?240.:504.;
      const Scene& prepared=scene();
      auto report=publicationCheck(prepared,widthPt);
      if(!report.warnings.empty()){
          std::wstring details=L"최종 출력: "+std::to_wstring(int(report.widthPt))+L" × "
                              +std::to_wstring(int(std::round(report.heightPt)))+L" pt\n\n";
          for(const auto& warning:report.warnings)details+=L"• "+ui::wide(warning)+L"\n";
          details+=L"\n경고를 검토했습니다. 그래도 SVG를 내보내시겠습니까?";
          if(appearance::messageBox(win,details.c_str(),L"JACS 출력 사전 검사",MB_OKCANCEL|MB_ICONWARNING)!=IDOK)break;
      }
      if(auto path=fileDialog(true,1)){
          writeFile(*path,toSvg(prepared,widthPt));
          status=L"JACS 출판 크기로 SVG를 내보냈습니다. 제출 전 최종 시각 검사를 수행하세요.";
      }
      break;
  }
 case 153:case 154:{auto chosen=selectedDocument();if(chosen.atoms.empty()&&chosen.bonds.empty())throw std::runtime_error("원자나 결합을 먼저 선택하세요.");history.checkpoint(doc);std::string color=id==153?"#a2a9b2":"#000000";for(auto& a:chosen.atoms)if(auto* target=doc.atom(a.id)){target->color=color;target->protect=true;for(auto& run:target->labelRuns)run.color=color;}for(auto& b:chosen.bonds)if(auto* target=doc.bond(b.id)){target->color=color;if(!target->depthColor.empty())target->depthColor=color;}changed();break;}
 case 104:if(history.undo(doc)){selection.clear();targetContainer=0;changed();}break;case 105:if(history.redo(doc)){selection.clear();targetContainer=0;changed();}break;case 107:fit();break;case 110:clean();break;case 111:library();break;
 case 112:saveCurrentTemplate();break;
 case 113:{auto p=fileDialog(false);if(p)insert(fromCdxml(readFile(*p)),center());break;}
 case 120:newReaction();break;
 case 121:if(reaction(primary()))editReaction(primary());else if(textObject(primary())&&tool!=Text)editObject(primary());else edit();break;case 122:case 128:{
     auto* r=reaction(primary());if(!r||doc.isLocked(r->id)||r->slots.empty()||r->slots.size()>=40||r->links.size()>=100)break;
     const int owner=r->id;const size_t source=targetContainer==owner?std::min(targetSlot,r->slots.size()-1):r->slots.size()-1;
     const bool branch=!r->cyclic&&source+1!=r->slots.size();
     auto details=branch?mechanismAdditionDetails(win,*r,source,true):std::optional<std::vector<std::string>>{};
     if(branch&&!details)break;
     Document candidate=doc;auto& edited=*std::find_if(candidate.reactions.begin(),candidate.reactions.end(),[&](auto& row){return row.id==owner;});
     if(edited.cyclic&&!edited.explicitConnections())splitMechanismLink(edited,source);else appendMechanismStage(edited,id==128,source);
     if(details){edited.slots[source].label=(*details)[0];edited.slots[source].energy=(*details)[1];edited.slots.back().label=(*details)[2];edited.slots.back().energy=(*details)[3];edited.above.back()=(*details)[4];edited.below.back()=(*details)[5];}
     optimizeMechanism(candidate,{owner},edited.cyclic);history.checkpoint(doc);doc=std::move(candidate);changed();fit();break;
 }case 123:fillTarget(false);break;case 124:fillTarget(true);break;
 case 130:case spinMultiplicityPlotCommand:case reactionProfilePlotCommand:{
     const auto choice=ui::graphChoice(win,id==spinMultiplicityPlotCommand?4:0);if(!choice)break;
     sidebarPage=1;history.checkpoint(doc);EnergyPlot p=newEnergyPlot(choice->mode,choice->freeEnergy);
     applyEnergyProfileStyle(p);
     p.id=doc.nextId++;
     Document graph;graph.style=doc.style;graph.plots.push_back(p);
     const auto bounds=makeScene(graph,measure).bounds;
     const auto view=canvasBox();
     const Vec target=center();
     zoom=std::min({zoom,std::max(1.,view.Width-65.)/bounds.w,std::max(1.,view.Height-110.)/bounds.h});
     const Vec midpoint{bounds.x+bounds.w/2,bounds.y+bounds.h/2};
     origin={view.X+view.Width/2-target.x*zoom,view.Y+view.Height/2-target.y*zoom};
     p.p=target-midpoint;
     doc.plots.push_back(p);selection={p.id};tool=Select;changed();editPlot(p.id);break;}
 case 131:if(plot(primary()))editPlot(primary());else throw std::runtime_error("에너지 그래프를 선택하세요.");break;case 132:if(plot(primary()))openPlotManagerTool(primary(),132);else throw std::runtime_error("에너지 그래프를 선택하세요.");break;case 133:if(plot(primary()))openPlotManagerTool(primary(),133);else throw std::runtime_error("에너지 그래프를 선택하세요.");break;
 case 125:case 126:{Document before=doc;try{optimizeMechanism(doc,selection,id==126);}catch(...){doc=before;throw;}history.checkpoint(before);selection.clear();changed();fit();break;}case 127:reactionSettings(primary());break;case 135:addBilateralBranch(primary());break;case 137:openPlotManagerTool(primary(),137);break;case changePlotStyleCommand:changePlotStyle(primary());break;case plotAxisLengthsCommand:editPlotAxisLengths(primary());break;case 138:publicationLayout(primary());break;case 139:openPlotManagerTool(primary(),139);break;case 136:snapPlotStages(primary());break;case 142:editPlotColors(primary());break;case 151:editPlotCrossings(primary());break;case plotAnnotationsCommand:editPlotAnnotations(primary());break;case addEnergyGapCommand:manageEnergyGaps(primary());break;case 150:editDocumentStyle();break;case 134:guides=!guides;break;case 140:newDocumentTab(mechanismGuide());sidebarPage=0;tool=Select;status=L"메커니즘 예제·도움말입니다. 확대하여 직선·촉매 순환·분기·합류 예제를 편집하고 CDXML로 저장할 수 있습니다.";changed();fit();break;case 141:sidebarPage=1;history.checkpoint(doc);doc=coordinateDemo();selection.clear();targetContainer=0;filePath.clear();tool=Select;status=L"배치 예제입니다. Ctrl+Z로 이전 문서를 복원합니다.";changed();fit();break;
 }redraw();}

} // namespace yd::editor
