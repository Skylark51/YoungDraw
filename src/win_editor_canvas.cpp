// Custom canvas controls share the native button help system.
#include "win_button_help.h"
#include "win_editor_canvas.h"
#include "win_editor_chrome.h"
#include "win_editor_commands.h"
#include "win_editor_clipboard.h"
#include "win_editor_tool_options.h"
#include "win_editor_images.h"
#include "win_editor_plot.h"
#include "win_editor_pointer.h"
#include "win_editor_reaction.h"
#include "win_editor_render.h"
#include "win_editor_state.h"
#include "win_editor_text.h"
#include "mechanism_data.h"
#include "plot_data.h"
#include "win_dialogs.h"
#include "win_theme.h"
#include "win_ui.h"
#include "win_element_presets.h"

namespace yd::editor {
namespace {
constexpr int drawingPanelBottom=717;
int rightPanelBottom(){
    if(showLayers)return 737;
    if(isolatedStructureEditing)return 406;
    return right>=wideSidebar?404:500;
}
int topOffset=0,leftOffset=0,rightOffset=0,topLimit=0;
std::vector<int> favorites;
bool favoritesLoaded=false;
int heldTool=0;
Vec heldAt;
bool toolReleaseConsumed=false;

void loadFavorites(){
    if(favoritesLoaded)return;
    favoritesLoaded=true;
    for(int id=200;id<=dottedBondCommand;++id){
        if(id>219&&id!=interactionToolCommand&&id!=dottedBondCommand)continue;
        DWORD value=0,size=sizeof(value);
        const auto key=std::to_wstring(id);
        if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\YoungDraw\\Favorites",key.c_str(),RRF_RT_REG_DWORD,nullptr,&value,&size)==ERROR_SUCCESS&&value)
            favorites.push_back(id);
    }
}
}
bool beginToolHold(int id,Vec at){
    if(id!=218&&id!=207&&id!=dottedBondCommand)return false;
    heldTool=id;heldAt=at;toolReleaseConsumed=false;
    SetCapture(win);SetTimer(win,915,500,nullptr);return true;
}
void cancelToolHold(){
    KillTimer(win,915);heldTool=0;toolReleaseConsumed=false;
}
bool finishToolHold(Vec at){
    if(toolReleaseConsumed){toolReleaseConsumed=false;return true;}
    if(!heldTool)return false;
    const int id=heldTool;cancelToolHold();ReleaseCapture();
    if((at-heldAt).length()<14)command(id);
    return true;
}
static void openToolOptions(int id,Vec at){
    HMENU menu=CreatePopupMenu();
    if(id==218){
        AppendMenuW(menu,MF_STRING,218,L"오비탈 그리기");
        AppendMenuW(menu,MF_STRING,219,L"종류·색상…");
    }else if(id==207){
        AppendMenuW(menu,MF_STRING,206,L"5각 고리");
        AppendMenuW(menu,MF_STRING,207,L"6각 고리");
        AppendMenuW(menu,MF_STRING,208,L"벤젠");
        AppendMenuW(menu,MF_STRING,700,L"3각 고리");
        AppendMenuW(menu,MF_STRING,701,L"4각 고리");
        AppendMenuW(menu,MF_STRING,702,L"7각 고리");
        AppendMenuW(menu,MF_STRING,703,L"사이클로헥세인 · 의자형");
    }else{
        AppendMenuW(menu,MF_STRING,dottedBondCommand,L"점선 결합");
        AppendMenuW(menu,MF_STRING,interactionToolCommand,L"상호작용 점선");
    }
    POINT point{LONG(at.x),LONG(at.y)};ClientToScreen(win,&point);
    int chosen=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,point.x,point.y,0,win,nullptr);
    DestroyMenu(menu);
    if(id==207&&chosen){
        const auto value=chosen==206?RingTemplate::Pentagon:chosen==207?RingTemplate::Hexagon:
            chosen==208?RingTemplate::Benzene:chosen==700?RingTemplate::Triangle:
            chosen==701?RingTemplate::Square:chosen==702?RingTemplate::Heptagon:RingTemplate::Chair;
        selectRingTemplate(value);
    }else if(chosen)command(chosen);
}
void showHeldToolOptions(){
    if(!heldTool)return;
    const int id=heldTool;Vec at=heldAt;
    cancelToolHold();ReleaseCapture();toolReleaseConsumed=true;
    openToolOptions(id,at+Vec{36,24});toolReleaseConsumed=false;
}
bool toolOptions(Vec at){
    for(const auto& hit:hits)if((hit.id==218||hit.id==207||hit.id==dottedBondCommand)&&hit.box.Contains(float(at.x),float(at.y))){
        openToolOptions(hit.id,{hit.box.GetRight(),hit.box.Y});return true;
    }
    return false;
}
bool pinTool(Vec at){
    for(const auto& hit:hits){
        if((hit.id<200||(hit.id>219&&hit.id!=interactionToolCommand&&hit.id!=dottedBondCommand))||!hit.box.Contains(float(at.x),float(at.y)))continue;
        auto found=std::find(favorites.begin(),favorites.end(),hit.id);
        const bool pinned=found!=favorites.end();
        HMENU menu=CreatePopupMenu();
        AppendMenuW(menu,MF_STRING,1,pinned?L"상단 고정 해제":L"상단 도구 모음에 고정");
        POINT point{LONG(at.x),LONG(at.y)};ClientToScreen(win,&point);
        const auto choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,point.x,point.y,0,win,nullptr);
        DestroyMenu(menu);
        if(choice){
            if(pinned)favorites.erase(found);else favorites.push_back(hit.id);
            const DWORD value=!pinned;
            const auto key=std::to_wstring(hit.id);
            RegSetKeyValueW(HKEY_CURRENT_USER,L"Software\\YoungDraw\\Favorites",key.c_str(),REG_DWORD,&value,sizeof(value));
            redraw();
        }
        return true;
    }
    return false;
}
bool scrollTools(Vec at,int delta){
    int* offset=nullptr,limit=0;
    if(at.y<89){offset=&topOffset;limit=topLimit;}
    else if(at.x<left){offset=&leftOffset;limit=std::max(0,drawingPanelBottom-(wh-bottom));}
    else if(at.x>=ww-right){offset=&rightOffset;limit=std::max(0,rightPanelBottom()-(wh-bottom));}
    if(!offset)return false;
    *offset=std::clamp(*offset+delta,0,limit);
    hideTooltip();repaintOnly();return true;
}

static void clipHits(size_t first,const RectF& clip,float x,float y){
    for(size_t i=first;i<hits.size();){
        auto& box=hits[i].box;
        box.X+=x;box.Y+=y;
        if(!box.Intersect(clip))hits.erase(hits.begin()+i);
        else ++i;
    }
}


std::unique_ptr<Bitmap> paintBuffer;
double bondFraction(int id,Vec p){auto* b=doc.bond(id);if(!b)return .5;Vec a=doc.atom(b->a)->p,v=doc.atom(b->b)->p-a;double ll=v.x*v.x+v.y*v.y;return ll>1e-9?std::clamp(((p-a).x*v.x+(p-a).y*v.y)/ll,0.,1.):.5;}
Document draftOrbital(Vec pointer){Document preview;preview.style=doc.style;Vec at=startAtom&&doc.atom(startAtom)?doc.atom(startAtom)->p:world(down),tip=world(pointer);if((pointer-down).length()<5||(tip-at).length()<.01)tip=at+Vec{0,-doc.style.bondLength};else if(GetKeyState(VK_SHIFT)&0x8000)tip=snapped(at,tip,(tip-at).length());addOrbital(preview,at,tip,orbitalKind,orbitalPhase);return preview;}
Object draftArrow(Vec pointer){Object o;o.id=-1;Vec a=world(down),b=world(pointer);o.width=doc.style.lineWidth;o.color=arrowColor;
    if(tool==Interaction){
        o.color="#000000";o.dash=2;
        o.sourceAtom=startAtom;
        o.targetAtom=atomHit(b);
        if(o.targetAtom==o.sourceAtom)o.targetAtom=0;
        o.autoRoute=o.sourceAtom||o.targetAtom;
        if(auto* atom=doc.atom(o.sourceAtom))a=atom->p;
        if(auto* atom=doc.atom(o.targetAtom))b=atom->p;
        else if(GetKeyState(VK_SHIFT)&0x8000){Vec v=b-a;b=std::abs(v.x)>std::abs(v.y)?Vec{b.x,a.y}:Vec{a.x,b.y};}
        o.points={a,b};
        return o;
    }
    if(tool==Straight||tool==Resonance){o.head=tool==Resonance?3:0;if(!o.head)o.color="#000000";if(GetKeyState(VK_SHIFT)&0x8000){Vec v=b-a;b=std::abs(v.x)>std::abs(v.y)?Vec{b.x,a.y}:Vec{a.x,b.y};}o.points={a,b};return o;}
    o.head=tool==Fishhook?2:tool==Arrow?reactionArrowHead:1;o.sourceAtom=startAtom;o.targetAtom=atomHit(b);
    o.sourceBond=o.sourceAtom?0:startBond;o.targetBond=o.targetAtom?0:doc.bondAt(b,5/zoom);
    o.sourceBondT=bondFraction(o.sourceBond,a);o.targetBondT=bondFraction(o.targetBond,b);
    if(o.targetAtom==o.sourceAtom)o.targetAtom=0;
    if(auto* atom=doc.atom(o.sourceAtom))a=atom->p;
    if(auto* atom=doc.atom(o.targetAtom))b=atom->p;else if(!o.targetBond&&(GetKeyState(VK_SHIFT)&0x8000)){Vec v=b-a;b=std::abs(v.x)>std::abs(v.y)?Vec{b.x,a.y}:Vec{a.x,b.y};}
    bool electron=tool==Curve||tool==Fishhook||(o.head==1&&(o.sourceAtom||o.sourceBond)&&(o.targetAtom||o.targetBond));o.kind=electron?ObjectKind::Curve:ObjectKind::Line;o.autoRoute=electron;
    if(electron){Vec v=b-a;double len=v.length();Vec n=len>.001?Vec{-v.y/len,v.x/len}:Vec{0,1};double bend=std::clamp(len*.3,6.,24.);o.points={a,a+v*.28+n*bend,a+v*.72+n*bend,b};}
    else{o.sourceAtom=o.targetAtom=o.sourceBond=o.targetBond=0;o.points={a,b};}
    if(tool==Arrow)matchArrow(o,1);
    return o;
}

void presentBuffer(Graphics& out,Bitmap& buffer){
    // The point-only DrawImage overload scales by the bitmap/device DPI ratio.
    // UI geometry and native child controls both use client pixels, so copy 1:1.
    out.SetPageUnit(UnitPixel);
    out.DrawImage(&buffer,Gdiplus::Rect(0,0,INT(buffer.GetWidth()),INT(buffer.GetHeight())),0,0,
                  INT(buffer.GetWidth()),INT(buffer.GetHeight()),UnitPixel);
}
void paint(HDC dc,bool reuseScene){std::vector<ui::HelpRegion> regionHelp;const auto& palette=appearance::palette();ink=palette.text;muted=palette.muted;accent=palette.accent;border=palette.edge;
 const auto width=std::max(1,ww),height=std::max(1,wh);
 if(!paintBuffer||paintBuffer->GetWidth()!=UINT(width)||paintBuffer->GetHeight()!=UINT(height))
     paintBuffer=std::make_unique<Bitmap>(width,height,PixelFormat32bppARGB);
 Graphics g(paintBuffer.get());g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);g.Clear(palette.panel);hits.clear();fill(g,{0,0,float(ww),float(top)},palette.chrome);rule(g,0,87,float(ww),87,border);
 // One icon row beneath the native Korean menu; the same hit rectangles drive tooltips and commands.
 float toolbarX=12;
 loadFavorites();
 constexpr int structureHeaderWidth=418;
 const int toolbarWidth=isolatedStructureEditing?ww-structureHeaderWidth:ww;
 topLimit=std::max(0,(isolatedStructureEditing?988:1308)+int(favorites.size())*48-toolbarWidth);
 topOffset=std::min(topOffset,topLimit);
 const auto toolbarClip=RectF(0,0,float(toolbarWidth),63);
 auto toolbarState=g.Save();g.SetClip(toolbarClip);g.TranslateTransform(float(-topOffset),0);
 const auto topHits=hits.size();
 auto group=[&](std::initializer_list<int> ids){
     for(int id:ids){RectF box{toolbarX,18,44,44};hits.push_back({id,box});
         bool hovered=box.Contains(float(mouse.x),float(mouse.y));
         const bool active=id==rotateToolCommand&&tool==Rotate;
         if(active||hovered)appearance::rounded(g,box,8,active?palette.accent:palette.hover);
         Color tint=active?palette.onAccent:(id==101||id==102)?palette.accent:ink;
         icon(g,id,{box.X+9,box.Y+(id==184?9:0),26,26},tint);
         std::wstring label=helpText(id);auto cut=label.find_first_of(L"\n ·([");if(cut!=std::wstring::npos)label.resize(cut);
         switch(id){case 100:label=L"새 문서";break;case 104:label=L"실행 취소";break;case 105:label=L"다시 실행";break;case 107:label=L"맞춤";break;case 125:label=L"정렬";break;case molecularAnnotationsCommand:label=L"주석";break;case 155:label=L"원자 색";break;case arrowColorCommand:label=L"화살표 색";break;case rotateToolCommand:label=L"회전";break;case 156:label=L"글자 색";break;case 160:label=L"좌우";break;case 161:label=L"상하";break;case 162:label=L"반시계";break;case 163:label=L"시계";break;case 164:label=L"각도";break;case 185:label=L"프로젝트";break;case bondAnimationCommand:label=L"움짤";break;case copyPngCommand:label=L"그림복사";break;case 184:label=L"";break;}
         ui::drawLabel(g,label,{box.X-2,box.Y+28,48,15},9.5f,active?palette.onAccent:palette.text,false,true);toolbarX+=48;
     }
 };
 auto separator=[&](){rule(g,toolbarX+2,22,toolbarX+2,58,border);toolbarX+=16;};
 if(isolatedStructureEditing)group({102,molecularAnnotationsCommand,arrowColorCommand,155,156});
 else {
     group({100,101,102});
     separator();
     group({185});
     separator();group({104,105});separator();
     group({107,125,molecularAnnotationsCommand,arrowColorCommand,155,156});
 }
 separator();group({rotateToolCommand,162,163,160,161});
 if(isolatedStructureEditing){
     separator();group({104,105});
     separator();group({107,125});
 }
 separator();group({170});
 if(!isolatedStructureEditing){separator();group({bondAnimationCommand,copyPngCommand,184});}
 for(int id:favorites)group({id});
 g.Restore(toolbarState);
 clipHits(topHits,toolbarClip,float(-topOffset),0);
 if(isolatedStructureEditing){
     button(g,copyPngCommand,L"그림복사",{float(ww-structureHeaderWidth+8),23,66,34});
     button(g,184,L"",{float(ww-338),23,30,34});icon(g,184,{float(ww-336),27,26,26},ink);
     button(g,186,L"적용 · Ctrl+S",{float(ww-300),23,140,34});
     button(g,187,L"취소",{float(ww-152),23,136,34});
 }
 if(isolatedStructureEditing)text(g,L"이 창에서는 선택한 단계의 구조만 편집합니다. 적용하면 원래 메커니즘에 반영됩니다.",left+12,96,12,ink,true);
 // Selection formatting occupies the spare chrome row.
 const auto formatting=selectionFormatting();
 auto quickCommands=selectionFormattingCommands(formatting);
 quickCommands.erase(std::remove(quickCommands.begin(),quickCommands.end(),155),quickCommands.end());
 const bool showFormatting=!quickCommands.empty()&&!inlineEdit&&!drawing&&!dragging&&!boxing&&!panning&&!snapPlot&&!stageCopyOwner;
 if(showFormatting){
    float x=float(left+32);
    for(int id:quickCommands){
        const RectF box{x,64,26,22};
        const bool active=id>=selectedBoldCommand&&id<=selectedUnderlineCommand&&
            (formatting.commonFace&(1<<(id-selectedBoldCommand)));
        hits.push_back({id,box});
        appearance::rounded(g,box,4,active?palette.accent:box.Contains(float(mouse.x),float(mouse.y))?palette.hover:palette.raised);
        icon(g,id,{x+3,65,20,20},active?palette.onAccent:palette.text);
        x+=30;
    }
 }else if(topLimit)text(g,L"↔ 휠로 도구 모음 스크롤",float(left+32),69,11,muted);
 const RectF leftClip(0,89,float(left),float(std::max(0,wh-bottom-89)));
 leftOffset=std::min(leftOffset,std::max(0,drawingPanelBottom-(wh-bottom)));
 const auto leftHits=hits.size();auto leftState=g.Save();g.SetClip(leftClip);g.TranslateTransform(0,float(-leftOffset));
 text(g,L"그리기",16,101,11,muted,true);
 const std::vector<int> drawingTools={200,209,201,atomToolCommand,217,207,208,210,211,212,216,215,dottedBondCommand,204,214,218,213};
 for(size_t i=0;i<drawingTools.size();i++)toolButton(g,drawingTools[i],{float(12+(i%3)*54),float(122+(i/3)*54),48,48},drawingTools[i]==(tool==AtomTool?atomToolCommand:tool==Wedge||tool==Hash?204:tool==Double||tool==Triple?201:tool==DottedBond||tool==Interaction?dottedBondCommand:200+int(tool)));
 rule(g,12,452,168,452,border);
 text(g,L"원소",16,473,11,muted,true);
 button(g,elementPresetCommand,L"Preset",{118,464,49,26});
 const auto& elements=presets::current();
 for(int i=0;i<int(elements.size());i++)button(g,300+elements[i],ui::wide(symbol(elements[i])),{float(12+i%3*53),float(495+i/3*30),49,26},element==elements[i]);
 int shown=int(tool);for(auto& h:hits)if(h.box.Contains(float(mouse.x),float(mouse.y))){
     if(h.id==atomToolCommand)shown=AtomTool;
     else if(h.id==dottedBondCommand)shown=DottedBond;
     else if(h.id==interactionToolCommand)shown=Interaction;
     else if(h.id>=200&&h.id<=218)shown=h.id-200;
 }
 text(g,shown==Ring6?std::wstring(ringTemplateName())+L" · 클릭: 배치":toolNames[size_t(shown)],12,625,10,muted);
 const auto summary=selectedStyle();
 std::wstring caption=L"선택 서식 · 선택 필요";
 if(summary.labels)caption=summary.fontMixed||summary.boldMixed||summary.sizeMixed?L"선택 서식 · 혼합":
     ui::wide(summary.value.labelFont)+((summary.value.labelFace&1)?L" 굵게":L"")+L" / "+ui::wide(number(summary.value.fontSize))+L" pt";
 else if(summary.lines)caption=summary.widthMixed?L"선 굵기 혼합":L"선 "+ui::wide(number(summary.value.lineWidth))+L" pt";
 button(g,150,caption,{12,647,156,29});
 button(g,editAllTextCommand,L"전체 수정",{12,681,156,29});

 g.Restore(leftState);clipHits(leftHits,leftClip,0,float(-leftOffset));
 if(wh-bottom<drawingPanelBottom)text(g,L"↕ 휠",float(left-46),89,10,muted);

 auto cb=canvasBox();if(appearance::settings().theme==6)SetTimer(win,913,40,nullptr);else KillTimer(win,913);appearance::background(g,cb);auto state=g.Save();g.SetClip(cb);g.TranslateTransform(float(origin.x),float(origin.y));g.ScaleTransform(float(zoom),float(zoom));const Scene& sc=sceneForPaint(reuseScene);animationVisible=false;animationDelay=1000;render(g,sc,true,true);auto draggedEnergy=energyDragPreview(sc);if(!draggedEnergy.items.empty())render(g,draggedEnergy,false,true);if(animationVisible)SetTimer(win,912,animationDelay,nullptr);else KillTimer(win,912);g.Restore(state);
 state=g.Save();g.SetClip(cb);auto guide=[&](Vec c,double w,double h,std::wstring label,int owner,size_t index,bool above){Vec p=screen(c);RectF r(float(p.x-w*zoom/2),float(p.y-h*zoom/2),float(w*zoom),float(h*zoom));bool active=targetContainer==owner&&targetSlot==index&&targetAbove==above;Pen pen(active?accent:Color(255,201,215,223),active?1.6f:1);pen.SetDashStyle(DashStyleDash);g.DrawRectangle(&pen,r);auto clip=g.Save();g.SetClip(RectF(r.X+2,r.Y+2,std::max(1.f,r.Width-4),std::max(1.f,r.Height-4)),CombineModeIntersect);ui::drawLabel(g,label,{r.X+3,r.Y+3,std::max(1.f,r.Width-6),std::max(1.f,r.Height-6)},std::min(10.f,std::max(6.f,r.Width/9)),appearance::palette().canvasInk,false,true);g.Restore(clip);};
 if(snapPlot){
    auto hovered=nearestPlotSnap(sc,mouse);auto found=sc.plotSnapPoints.find(snapPlot);
    if(found!=sc.plotSnapPoints.end())for(auto& pt:found->second){Vec at=screen(pt.p);Pen pen(accent,1.5f);SolidBrush body(white);g.FillEllipse(&body,float(at.x-4),float(at.y-4),8.f,8.f);g.DrawEllipse(&pen,float(at.x-4),float(at.y-4),8.f,8.f);}
    auto highlight=[&](const PlotSnapPoint& pt){Vec at=screen(pt.p);Pen pen(accent,2.5f);g.DrawEllipse(&pen,float(at.x-7),float(at.y-7),14.f,14.f);pen.SetDashStyle(DashStyleDash);g.DrawLine(&pen,float(at.x),float(at.y+8),float(at.x),float(screen({0,sc.plotBaselines.at(snapPlot)}).y));};
    if(snapStart)highlight(*snapStart);
    if(hovered){highlight(*hovered);if(auto* graph=plot(snapPlot)){auto label=ui::wide(graph->states[size_t(hovered->state)].label)+L" · "+(hovered->edge<0?L"왼쪽 끝":hovered->edge>0?L"오른쪽 끝":L"중앙");Vec at=screen(hovered->p);text(g,label,float(at.x+10),float(at.y-25),11,accent,true);}}
 }
 if(auto* r=reaction(stageCopyOwner)){
    Scene retained;
    for(auto item:sc.items)if(item.owner==r->id&&item.reactionArrow>=0&&
        size_t(item.reactionArrow)<r->links.size()&&mechanismLinkSelected(r->links[size_t(item.reactionArrow)],stagesToCopy)){
        item.color="#008778";
        item.width+=1;
        retained.items.push_back(std::move(item));
    }
    auto saved=g.Save();
    g.TranslateTransform(float(origin.x),float(origin.y));
    g.ScaleTransform(float(zoom),float(zoom));
    render(g,retained);
    g.Restore(saved);
    for(size_t i=0;i<r->slots.size();++i){
        const bool selected=stagesToCopy.count(i)>0;
        Vec p=screen(reactionSlot(*r,i)-Vec{r->slotWidth/2,r->slotHeight/2});
        RectF frame(float(p.x),float(p.y),float(r->slotWidth*zoom),float(r->slotHeight*zoom));
        Pen outline(selected?accent:appearance::palette().canvasInk,selected?2.5f:1.f);
        if(!selected)outline.SetDashStyle(DashStyleDash);
        g.DrawRectangle(&outline,frame);
        text(g,std::to_wstring(i+1),frame.X+3,frame.Y-17,11,selected?accent:appearance::palette().canvasInk,true);
    }
 }
 if(guides&&!snapPlot){for(auto& r:doc.reactions)if(!doc.isLocked(r.id))for(size_t i=0;i<r.slots.size();i++)guide(reactionSlot(r,i),r.slotWidth,r.slotHeight,(mechanismConnecting?std::to_wstring(i+1)+L" · ":L"")+(r.slots[i].members.empty()?L"그림 영역":L""),r.id,i,false);for(auto& p:doc.plots)if(!doc.isLocked(p.id))for(size_t i=0;i<p.states.size();i++){guide(plotAnchor(p,i,true),48,55,p.states[i].above.empty()?L"+ 구조 삽입":L"",p.id,i,true);guide(plotAnchor(p,i,false),48,55,p.states[i].below.empty()?L"+ 구조 삽입":L"",p.id,i,false);}}
 if(tool==Select&&!inlineEdit){
    auto plus=[&](Vec p,float radius){
        SolidBrush body(white);Pen outline(accent,1.8f);
        const float x=float(p.x),y=float(p.y);
         regionHelp.push_back({UINT_PTR(regionHelp.size()+1),{LONG(x-radius),LONG(y-radius),LONG(x+radius),LONG(y+radius)},L"새 단계 또는 중간체를 이 위치에 추가합니다. 이름·에너지를 입력하고 배치를 확인할 수 있습니다."});
        g.FillEllipse(&body,x-radius,y-radius,2*radius,2*radius);
        g.DrawEllipse(&outline,x-radius,y-radius,2*radius,2*radius);
        g.DrawLine(&outline,x-5,y,x+5,y);g.DrawLine(&outline,x,y-5,x,y+5);
    };
    for(auto& r:doc.reactions)if(!r.cyclic&&!r.circularMerge&&r.slots.size()<40&&r.links.size()<100&&!r.slots.empty()&&!doc.isLocked(r.id)){
        if(!mechanismConnecting&&!mechanismConnectionDrag&&!stageCopyOwner&&!isolatedStructureEditing)
            for(const auto& button:mechanismSplitButtons(r))plus(button.second,9);
        for(size_t slot=0;slot<r.slots.size();slot++){
            bool terminal=!r.explicitConnections()?slot+1==r.slots.size():std::none_of(r.links.begin(),r.links.end(),[&](const MechanismLink& l){return l.from==int(slot);});
            for(bool below:{false,true})if((terminal||below)&&(!below||!r.vertical))plus(mechanismAddPosition(r,below,slot),12);
        }
    }
 }
 if(selectedCycleArrow>=0&&selection==std::vector<int>{selectedCycleOwner}){Scene highlight;for(auto item:sc.items)if(item.owner==selectedCycleOwner&&item.reactionArrow==selectedCycleArrow){item.color="#008778";item.width+=1;highlight.items.push_back(item);}auto saved=g.Save();g.TranslateTransform(float(origin.x),float(origin.y));g.ScaleTransform(float(zoom),float(zoom));render(g,highlight);g.Restore(saved);}
 if(mechanismConnectionDrag){Vec start=world(down);if(auto* r=reaction(connectionOwner);r&&connectionFrom>=0)start=reactionSlot(*r,size_t(connectionFrom));Object preview;preview.head=1;preview.color="#008778";preview.width=2;preview.points={start,world(mouse)};auto saved=g.Save();g.TranslateTransform(float(origin.x),float(origin.y));g.ScaleTransform(float(zoom),float(zoom));Scene outline;outline.items=arrowPrimitives(preview);render(g,outline);g.Restore(saved);}
 if(selectedCycleArrow>=0&&selection==std::vector<int>{selectedCycleOwner}){auto path=mechanismConnectionPath(selectedCycleOwner,selectedCycleArrow);if(!path.empty()){Pen outline(accent,2);SolidBrush body(white);for(auto at:{path.front(),path.back()}){auto p=screen(at);g.FillEllipse(&body,float(p.x-6),float(p.y-6),12.f,12.f);g.DrawEllipse(&outline,float(p.x-6),float(p.y-6),12.f,12.f);}}}
 if(tool==Select&&selection.size()==1&&!snapPlot&&!inlineEdit){
    const auto axes=sc.plotAxes.find(selection.front());
    if(axes!=sc.plotAxes.end()&&!doc.isLocked(axes->first)){
        Pen border(accent,1.5f);SolidBrush body(white);
        for(auto point:{axes->second.xEnd,axes->second.yEnd}){auto at=screen(point);g.FillRectangle(&body,float(at.x-5),float(at.y-5),10.f,10.f);g.DrawRectangle(&border,float(at.x-5),float(at.y-5),10.f,10.f);}
    }
    auto levels=sc.plotSnapPoints.find(selection.front());
    if(levels!=sc.plotSnapPoints.end()&&!doc.isLocked(levels->first)){
        Pen outline(accent,1.4f);
        for(const auto& point:levels->second)if(point.edge==0){
            Vec at=screen(point.p);
            g.DrawEllipse(&outline,float(at.x-4),float(at.y-4),8.f,8.f);
        }
    }
 }
 if(!inlineEdit)for(int id:selection){auto it=sc.objectBounds.find(id);if(it!=sc.objectBounds.end()){auto r=it->second;Vec p=screen({r.x,r.y});Pen pen(Color(150,0,135,120),1.5);pen.SetDashStyle(DashStyleDash);g.DrawRectangle(&pen,float(p.x-4),float(p.y-4),float(r.w*zoom+8),float(r.h*zoom+8));}else if(auto a=doc.atom(id)){Vec p=screen(a->p);Pen pen(accent,1.5);g.DrawRectangle(&pen,float(p.x-atomPickRadius),float(p.y-atomPickRadius),float(atomPickRadius*2),float(atomPickRadius*2));}}
 if(tool==Select&&selection.size()==1&&!snapPlot&&!inlineEdit&&!doc.isLocked(selection.front())){
    const auto found=sc.arrowPaths.find(selection.front());
    if(found!=sc.arrowPaths.end()&&found->second.size()>=2){
        const auto& path=found->second;
        Pen outline(accent,1.5f);
        SolidBrush body(white),control(accent);
        auto handle=[&](Vec point,SolidBrush& brush){
            const auto at=screen(point);
            g.FillEllipse(&brush,float(at.x-5),float(at.y-5),10.f,10.f);
            g.DrawEllipse(&outline,float(at.x-5),float(at.y-5),10.f,10.f);
        };
        if(path.size()==4){
            Pen guidePen(Color(170,0,135,120),1);
            guidePen.SetDashStyle(DashStyleDash);
            for(int i:{0,2}){
                const auto a=screen(path[i]),b=screen(path[i+1]);
                g.DrawLine(&guidePen,float(a.x),float(a.y),float(b.x),float(b.y));
            }
            handle(path[1],control);
            handle(path[2],control);
        }
        handle(path.front(),body);
        handle(path.back(),body);
    }
 }
 auto angleHint=[&](Vec end){
    auto label=bondAngleLabel();
    if(label.empty())return;
    const float x=std::clamp(float(end.x)+12,float(left+2),float(ww-right-62));
    const float y=std::clamp(float(end.y)-28,float(top+2),float(wh-bottom-25));
    RectF badge{x,y,60,22};
    appearance::rounded(g,badge,4,palette.accent);
    ui::drawLabel(g,label,badge,12,palette.onAccent,true,true);
 };
 if((tool==Single||tool==Double||tool==Triple)&&!drawing&&!dragging&&!boxing&&!panning&&canvas(mouse)){
    if(auto* atom=doc.atom(hoverAtom);atom&&!doc.isLocked(atom->id)){
        const auto begin=screen(atom->p),end=screen(clickBondEndpoint(atom->id,mouse));
        Pen preview(accent,1.5f);preview.SetDashStyle(DashStyleDash);
        g.DrawLine(&preview,float(begin.x),float(begin.y),float(end.x),float(end.y));
        angleHint(end);
    }
 }
 drawAlignment(g,accent);
 if(showFormatting&&tool==Select&&!mechanismConnecting&&!pendingEnergyGap){
    const auto box=selectionFrame(sc,selection);
    auto tools=selectionFormattingCommands(formatting);
    if(formatting.labels())tools.insert(tools.begin(),150);
    const float width=float(tools.size()*26+6);
    if(box&&width<cb.Width-12&&!tools.empty()){
        auto a=screen({box->x,box->y}),b=screen({box->x+box->w,box->y+box->h});
        float x=std::clamp(float((a.x+b.x-width)/2),cb.X+5,cb.GetRight()-width-5);
        float y=float(a.y)-44;
        if(y<cb.Y+4)y=float(b.y)+14;
        if(y>=cb.Y+4&&y+30<cb.GetBottom()&&a.x<cb.GetRight()&&b.x>cb.X&&a.y<cb.GetBottom()&&b.y>cb.Y){
            appearance::rounded(g,{x,y,width,30},6,palette.panel);
            for(int id:tools){
                const RectF buttonBox{x+3,y+3,24,24};
                const bool active=id>=selectedBoldCommand&&id<=selectedUnderlineCommand&&
                    (formatting.commonFace&(1<<(id-selectedBoldCommand)));
                hits.push_back({id,buttonBox});
                appearance::rounded(g,buttonBox,4,active?palette.accent:buttonBox.Contains(float(mouse.x),float(mouse.y))?palette.hover:palette.raised);
                icon(g,id,{x+5,y+5,20,20},active?palette.onAccent:palette.text);
                x+=26;
            }
        }
    }
 }
 if(auto* hovered=doc.atom(hoverAtom)){Vec p=screen(hovered->p);Pen pen(accent,1);const float radius=float(isBenzeneTool()?benzenePickRadius:atomPickRadius);g.DrawRectangle(&pen,float(p.x)-radius,float(p.y)-radius,radius*2,radius*2);}if(boxing){Pen p(accent,1);p.SetDashStyle(DashStyleDash);g.DrawRectangle(&p,float(std::min(down.x,mouse.x)),float(std::min(down.y,mouse.y)),float(std::abs(down.x-mouse.x)),float(std::abs(down.y-mouse.y)));}if(drawing){if(tool==Orbital){auto transform=g.Save();g.TranslateTransform(float(origin.x),float(origin.y));g.ScaleTransform(float(zoom),float(zoom));render(g,makeScene(draftOrbital(mouse),measure),false,true);g.Restore(transform);}else if(tool==Arrow||tool==Curve||tool==Fishhook||tool==Straight||tool==Resonance||tool==Interaction){Document preview=doc;preview.objects.push_back(draftArrow(mouse));auto all=makeScene(preview,measure);Scene arrow;for(auto& item:all.items)if(item.owner==-1)arrow.items.push_back(item);auto transform=g.Save();g.TranslateTransform(float(origin.x),float(origin.y));g.ScaleTransform(float(zoom),float(zoom));render(g,arrow,false,true);g.Restore(transform);}else{Pen p(accent,1.5);p.SetDashStyle(DashStyleDash);const auto begin=startAtom?screen(doc.atom(startAtom)->p):down,end=screen(endpoint(mouse));g.DrawLine(&p,float(begin.x),float(begin.y),float(end.x),float(end.y));angleHint(end);}}g.Restore(state);
 float rx=float(ww-right);fill(g,{rx,float(top),float(right),float(wh-top-bottom)},palette.panel);const RectF rightClip(rx,89,float(right),float(std::max(0,wh-bottom-89)));
 rightOffset=std::min(rightOffset,std::max(0,rightPanelBottom()-(wh-bottom)));
 const auto rightHits=hits.size();auto rightState=g.Save();g.SetClip(rightClip);g.TranslateTransform(0,float(-rightOffset));
 button(g,175,L"도구",{rx+12,91,float((right-30)/2),28},!showLayers);button(g,176,L"레이어",{rx+18+(right-30)/2,91,float((right-30)/2),28},showLayers);
 if(showLayers){
    drawLayerPanel(g,rx,right);
 }else if(isolatedStructureEditing){
    button(g,110,L"구조 정리  Ctrl+Shift+K",{rx+12,124,float(right-24),30});button(g,113,L"구조·이미지 파일 삽입",{rx+12,204,float(right-24),30});button(g,165,L"크기 조정  Ctrl+K",{rx+12,244,float(right-24),30});
    text(g,L"이 단계의 구조만 편집합니다.",rx+16,304,13,ink,true);text(g,L"상단 적용 또는 Ctrl+S: 반영",rx+16,342,12,muted);text(g,L"취소 / 창 닫기: 변경 버리기",rx+16,372,12,muted);
 }else{
    const int columns=right>=wideSidebar?4:2;
    const int pitch=sidebarTile+sidebarGap;
    Gdiplus::Font font(ui::interfaceFont(),10.f,FontStyleRegular,UnitPixel);
    StringFormat format(StringFormat::GenericTypographic());
    format.SetAlignment(StringAlignmentCenter);
    format.SetLineAlignment(StringAlignmentCenter);
    format.SetFormatFlags(StringFormatFlagsNoWrap);
    auto grid=[&](float y,std::initializer_list<std::pair<int,const wchar_t*>> tools){
        int i=0;
        for(auto [id,label]:tools){
            int row=i/columns;
            int count=std::min(columns,int(tools.size())-row*columns);
            float x=rx+(right-count*pitch+sidebarGap)/2+(i%columns)*pitch;
            RectF box{x,y+row*pitch,sidebarTile,sidebarTile};
            bool active=id==mechanismManagerCommand||id==plotManagerCommand||
                        (id==182&&sidebarPage==0)||(id==183&&sidebarPage==1);
            hits.push_back({id,box});
            const auto fg=active?palette.onAccent:palette.text;
            const bool hovered=box.Contains(float(mouse.x),float(mouse.y));
            appearance::rounded(g,box,5,active?palette.accent:hovered?palette.hover:palette.raised);
            // The mechanism glyphs occupy only the upper half of the icon canvas.
            bool upper=id==mechanismManagerCommand||id==includeMechanismCommand||id==120;
            icon(g,id,{box.X+9,box.Y+(upper?8.f:2.f),26,26},fg);
            SolidBrush brush(fg);
            auto state=g.Save();
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            g.DrawString(label,-1,&font,RectF(box.X,box.Y+26,box.Width,16),&format,&brush);
            g.Restore(state);
            ++i;
        }
        return y+((i+columns-1)/columns)*pitch;
    };
    float y=grid(130,{{110,L"정리"},{112,L"보관"},{182,L"메커니즘"},{183,L"그래프"}});
    if(sidebarPage==1){
        y=grid(y,{{plotManagerCommand,L"관리"},{130,L"새 작성"}});
        ui::drawLabel(g,L"그래프를 선택 → 관리",{rx,y+4,float(right),18},11,muted,false,true);
        y+=24;
    }else{
        y=grid(y,{{mechanismManagerCommand,L"관리"},{includeMechanismCommand,L"편입"},{120,L"새 작성"},{recognizeMechanismCommand,L"인식"}});
    }
    y+=8;
    rule(g,rx+12,y,rx+float(right-12),y,border);
    text(g,L"선택 속성",rx+12,y+10,12,ink);
    if(summary.labels||summary.lines){
        if(summary.labels){
            auto family=ui::wide(summary.value.labelFont);
            if(family.size()>14)family=family.substr(0,13)+L"…";
            text(g,summary.fontMixed?L"글꼴 혼합":family,rx+12,y+34,11,ink);
            text(g,(summary.sizeMixed?std::wstring(L"크기 혼합"):ui::wide(number(summary.value.fontSize))+L" pt")+
                (summary.boldMixed?L" · 굵기 혼합":(summary.value.labelFace&1)?L" · 굵게":L" · 보통"),rx+12,y+54,11,muted);
        }
        if(summary.lines)text(g,summary.widthMixed?L"선 굵기 혼합":L"선 "+ui::wide(number(summary.value.lineWidth))+L" pt",rx+12,y+74,11,muted);
        text(g,L"왼쪽 서식에서 편집",rx+12,y+96,11,muted);
    }else{
        text(g,L"구조나 글자를 선택하면",rx+12,y+34,11,muted);
        text(g,L"서식이 표시됩니다.",rx+12,y+54,11,muted);
    }
    button(g,quickGuideCommand,L"처음 사용하기",{rx+12,y+121,float(right-24),30});

 }
 g.Restore(rightState);clipHits(rightHits,rightClip,0,float(-rightOffset));
 if(wh-bottom<rightPanelBottom())text(g,L"↕ 휠",rx+float(right-44),91,10,muted);
 fill(g,{0,float(wh-bottom),float(ww),float(bottom)},palette.chrome);rule(g,0,float(wh-bottom),float(ww),float(wh-bottom),border);text(g,status,14,float(wh-bottom+9),11,muted);Graphics out(dc);presentBuffer(out,*paintBuffer);ui::setRegionHelp(win,regionHelp);}

} // namespace yd::editor
