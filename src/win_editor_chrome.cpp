#include "win_button_help.h"
#include "win_editor_chrome.h"
#include "win_editor_commands.h"
#include "win_editor_tool_options.h"
#include "win_editor_shortcuts.h"
#include "win_editor_state.h"
#include "win_editor_tabs.h"
#include "win_dialogs.h"
#include "win_theme.h"
#include "win_ui.h"
#include <commctrl.h>

namespace yd::editor {

HBRUSH menuBackground=nullptr;
Color ink(255,28,36,49),muted(255,101,114,131),accent(255,0,123,112),border(255,222,229,234),white(255,255,255,255),black(255,0,0,0);
std::vector<Hit> hits;
void text(Graphics& g,const std::wstring& s,float x,float y,float size,Color c,bool bold){FontFamily ff(ui::interfaceFont());Font f(&ff,size,bold?FontStyleBold:FontStyleRegular,UnitPixel);SolidBrush b(c);StringFormat fmt(StringFormat::GenericTypographic());g.DrawString(s.c_str(),-1,&f,PointF(x,y),&fmt,&b);}
void fill(Graphics& g,RectF r,Color c){SolidBrush b(c);g.FillRectangle(&b,r);}
void rule(Graphics& g,float x,float y,float z,float w,Color c){Pen p(c,1);g.DrawLine(&p,x,y,z,w);}
void icon(Graphics& g,int id,RectF box,Color color){
    const float unit=std::min(box.Width,box.Height)/48.f;
    if(unit<=0)return;
    const auto st=g.Save();
    g.TranslateTransform(box.X+box.Width/2,box.Y+box.Height/2);
    g.ScaleTransform(unit,unit);
    // Preserve small-icon contrast, then scale strokes with the vector geometry.
    const float strokePixels=std::max(1.5f,3.f*unit);
    Pen pen(color,strokePixels/unit);
    // GDI+ 1.0 headers omit the 8x8 mode exposed by newer runtimes.
    constexpr auto smooth8x8=static_cast<SmoothingMode>(5);
    if(g.SetSmoothingMode(smooth8x8)!=Ok)g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    const auto& theme=appearance::palette();
    const Color detail=color.GetValue()==theme.onAccent.GetValue()?color:theme.accent;
    Pen accentPen(detail,strokePixels/unit);
    for(auto* stroke:{&pen,&accentPen}){
        stroke->SetStartCap(LineCapRound);
        stroke->SetEndCap(LineCapRound);
        stroke->SetLineJoin(LineJoinRound);
    }
    SolidBrush brush(color),accentBrush(detail);
    auto accentLine=[&](float x,float y,float a,float b){g.DrawLine(&accentPen,x,y,a,b);};
    auto line=[&](float x,float y,float a,float b){g.DrawLine(&pen,x,y,a,b);};
    auto ring=[&](int n,bool benzene){std::vector<PointF> p;for(int i=0;i<n;i++){double a=-pi/2+pi/n+(benzene?pi/2:0)+2*pi*i/n;p.push_back({float(17*std::cos(a)),float(17*std::sin(a))});}g.DrawPolygon(&pen,p.data(),n);if(benzene)for(int i=0;i<6;i+=2)accentLine(p[i].X*.56f,p[i].Y*.56f,p[(i+1)%6].X*.56f,p[(i+1)%6].Y*.56f);};
    auto arrow=[&](){line(-20,0,19,0);accentLine(19,0,10,-8);accentLine(19,0,10,8);};
    switch(id){
    case 100:{
        PointF page[]={{-14,-19},{4,-19},{14,-9},{14,19},{-14,19}};
        g.DrawPolygon(&pen,page,5);line(4,-19,4,-9);line(4,-9,14,-9);
        accentLine(-7,4,7,4);accentLine(0,-3,0,11);break;}
    case 185:case 101:{
        PointF folder[]={{-19,15},{-19,-15},{-6,-15},{-1,-10},{15,-10},{15,-4}};
        g.DrawLines(&pen,folder,6);line(-19,15,14,15);line(14,15,20,-4);
        accentLine(-19,15,-13,-4);accentLine(-13,-4,20,-4);
        if(id==185){line(-8,3,9,3);line(-8,9,5,9);}break;}
    case molecularAnnotationsCommand:
        line(-16,5,0,15);line(0,15,16,5);
        for(int x:{-16,16})g.FillEllipse(&brush,x-3,2,6,6);
        accentLine(-16,-10,16,-10);for(int x:{-16,16})accentLine(x,-15,x,-5);break;
    case copyPngCommand:
        line(-19,10,-19,-18);line(-19,-18,10,-18);line(10,-18,10,-10);line(-19,10,-10,10);
        g.DrawRectangle(&pen,-10,-10,29,28);g.FillEllipse(&accentBrush,8,-6,6,6);
        line(-10,12,0,2);line(0,2,8,10);line(8,10,13,5);line(13,5,19,11);break;
    case 184:
        g.DrawEllipse(&pen,-19,-19,38,38);
        for(int x:{-10,0,10})g.FillEllipse(&accentBrush,x-3,-9,6,6);
        line(-6,10,6,10);break;
    case 102:{
        PointF disk[]={{-18,-18},{10,-18},{18,-10},{18,18},{-18,18}};
        g.DrawPolygon(&pen,disk,5);g.DrawRectangle(&pen,-10,-18,17,12);
        g.DrawRectangle(&pen,-11,3,22,15);accentLine(-5,10,5,10);break;}
    case 104:case 105:{
        auto mirror=g.Save();if(id==105)g.ScaleTransform(-1.f,1.f);
        g.DrawArc(&pen,-18,-12,36,36,205,155);
        accentLine(-16,-2,-18,-14);accentLine(-16,-2,-5,-5);g.Restore(mirror);break;}
    case 107:
        g.DrawEllipse(&pen,-19,-19,28,28);line(5,5,18,18);
        accentLine(-12,-5,2,-5);accentLine(-5,-12,-5,2);break;
    case 125:
        for(int y:{-13,0,13})g.DrawRectangle(&pen,-8,y-3,26,6);
        accentLine(-16,-16,-16,16);for(int y:{-16,16})accentLine(-19,y,-13,y);break;
    case 160:case 161:{
        auto rotation=g.Save();if(id==161)g.RotateTransform(90);
        for(int y=-18;y<18;y+=10)line(0,y,0,y+6);
        PointF a[]={{-18,-14},{-6,0},{-18,14}},b[]={{18,-14},{6,0},{18,14}};
        g.DrawPolygon(&pen,a,3);g.DrawPolygon(&accentPen,b,3);g.Restore(rotation);break;}
    case 162:case 163:case 164:case rotateToolCommand:{
        // Screen y grows downwards: positive sweep is clockwise.
        const double start=id==162?-135*pi/180:-45*pi/180,sweep=(id==162?-280.:280.)*pi/180;
        g.DrawArc(&pen,-15.f,-15.f,30.f,30.f,float(start*180/pi),float(sweep*180/pi));
        double end=start+sweep,direction=sweep>0?1.:-1.;
        Vec tip{15*std::cos(end),15*std::sin(end)},tangent{-std::sin(end)*direction,std::cos(end)*direction},normal{-tangent.y,tangent.x};
        PointF head[]={{float(tip.x),float(tip.y)},{float(tip.x-tangent.x*7+normal.x*3.5),float(tip.y-tangent.y*7+normal.y*3.5)},{float(tip.x-tangent.x*7-normal.x*3.5),float(tip.y-tangent.y*7-normal.y*3.5)}};
        g.FillPolygon(&accentBrush,head,3);
        if(id==164){line(-5,6,9,6);line(-5,6,3,-7);g.DrawArc(&pen,-1.f,-2.f,10.f,10.f,-60.f,60.f);}
        else if(id==rotateToolCommand){line(-5,0,5,0);line(0,-5,0,5);}
        break;}
    case 170:
        for(int x:{-18,-4,10})for(int y:{-18,-4,10})
            if(x==-4&&y==-4)g.FillRectangle(&accentBrush,x,y,8,8);
            else g.DrawRectangle(&pen,x,y,8,8);
        break;
    case 171:{
        PointF ringPoints[]={{0,-10},{13,0},{8,15},{-8,15},{-13,0}};
        g.DrawPolygon(&pen,ringPoints,5);accentLine(0,-10,0,-19);accentLine(-13,0,-19,-4);break;}
    case 172:
        ring(6,false);for(int i=0;i<6;i++)line(0,0,float(17*std::cos(i*pi/3)),float(17*std::sin(i*pi/3)));
        g.FillEllipse(&accentBrush,-5,-5,10,10);break;
    case 173:
        line(-19,9,-9,-4);line(-9,-4,1,9);line(1,9,11,-4);
        g.DrawEllipse(&accentPen,9,-13,10,10);break;
    case 174:
        line(-10,-18,10,-18);for(int d:{-1,1}){line(d*6,-18,d*6,-5);line(d*6,-5,d*18,17);}
        line(-18,17,18,17);accentLine(-12,6,12,6);g.FillEllipse(&accentBrush,-4,-3,5,5);break;
    case 200:{PointF p[]={{-10,-19},{-10,17},{-2,8},{6,21},{12,17},{4,4},{16,3}};g.FillPolygon(&brush,p,7);break;}
    case atomToolCommand:g.DrawArc(&pen,-14.f,-17.f,30.f,34.f,42.f,276.f);break;
    case 201:
        line(-20,13,-14,-13);
        for(float x:{-9.f,-3.f})accentLine(x-3,13,x+3,-13);
        for(float x:{6.f,12.f,18.f})line(x-3,13,x+3,-13);
        break;
    case 202:line(-20,6,18,-15);line(-17,14,21,-7);break;
    case 203:for(int i=-1;i<=1;i++)line(-20,9+i*6.f,20,-13+i*6.f);break;
    case 204:{PointF p[]={{-19,10},{15,-18},{23,-4}};g.FillPolygon(&brush,p,3);break;}
    case 205:for(int i=0;i<=5;i++){float t=i/5.f,x=-19+38*t,y=10-20*t;line(x-4*t,y-7*t,x+4*t,y+7*t);}break;
    case 206:ring(5,false);break;
    case 207:
        if(selectedRingTemplate==RingTemplate::Chair){
            PointF chair[]={{-20,-11},{-11,3},{9,3},{20,11},{11,-3},{-9,-3}};
            g.DrawPolygon(&pen,chair,6);
        }else ring(selectedRingSides(),selectedRingTemplate==RingTemplate::Benzene);
        break;
    case 208:ring(6,true);break;
    case 209:{PointF p[]={{-18,7},{4,-17},{20,-3},{0,18}};g.DrawPolygon(&pen,p,4);line(-9,-3,10,11);line(-18,20,22,20);break;}
    case 210:case irreversibleArrowCommand:case equilibriumArrowCommand:case upperFavoredArrowCommand:case lowerFavoredArrowCommand:{
        const int head=id==210?reactionArrowHead:id==irreversibleArrowCommand?1:id-equilibriumArrowCommand+4;
        if(head==1){arrow();break;}
        const float upper=head==6?12.f:21.f,lower=head==5?12.f:21.f;
        line(-upper,-6,upper,-6);accentLine(upper,-6,upper-7,-12);
        line(lower,6,-lower,6);accentLine(-lower,6,-lower+7,12);break;}
    case 177:case 178:case lockMechanismLayerCommand:
        g.DrawRectangle(&pen,-13.f,-2.f,26.f,22.f);g.DrawArc(&pen,-9.f,-20.f,18.f,24.f,180.f,180.f);accentLine(0,5,0,12);break;
    case imageVisibilityCommand:case graphVisibilityCommand:
        g.DrawEllipse(&pen,-23.f,-12.f,46.f,24.f);g.FillEllipse(&brush,-5.f,-5.f,10.f,10.f);break;
    case delocalizedBondOptionCommand:case partialTripleBondOptionCommand:
        line(-22,-7,22,-7);if(id==partialTripleBondOptionCommand)line(-22,0,22,0);pen.SetDashStyle(DashStyleDash);line(-22,9,22,9);break;
    case 211:case 212:
        g.DrawBezier(&pen,PointF(-11,6),PointF(-5,-20),PointF(15,-20),PointF(19,9));
        accentLine(19,9,9,3);
        if(id==211){
            accentLine(19,9,21,-3);
            for(float y:{3.f,12.f})g.FillEllipse(&accentBrush,-22.f,y,6.f,6.f);
        }else g.FillEllipse(&accentBrush,-22.f,7.5f,6.f,6.f);
        break;
    case 213:{
        FontFamily ff(L"Arial");Font f(&ff,32,FontStyleRegular,UnitPixel);
        StringFormat fmt;fmt.SetAlignment(StringAlignmentCenter);fmt.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(L"Aa",-1,&f,PointF(0,0),&fmt,&brush);break;}
    case 214:g.DrawRectangle(&pen,-21.f,-17.f,42.f,34.f);g.FillEllipse(&accentBrush,6.f,-12.f,9.f,9.f);line(-18,12,-5,-5);line(-5,-5,5,8);line(5,8,12,2);line(12,2,20,12);break;
    case 4305:g.DrawRectangle(&pen,-23.f,-22.f,46.f,44.f);ring(6,false);break;
    case dottedBondCommand:
        line(-21,0,-14,0);line(14,0,21,0);
        for(float x:{-7.f,0.f,7.f})g.FillEllipse(&accentBrush,x-2,-2.f,4.f,4.f);
        break;
    case interactionToolCommand:for(int i=-2;i<=2;i++)g.FillEllipse(&brush,float(i*9-2),-2.f,4.f,4.f);break;
    case 215:line(-22,0,22,0);break;
    case 216:arrow();accentLine(-20,0,-13,-5);accentLine(-20,0,-13,5);break;
    case 217:if(partialTripleBond){line(-20,-4,18,-25);}line(-20,5,18,-16);pen.SetDashStyle(DashStyleDash);line(-16,14,22,-7);break;
    case 218:{GraphicsPath positive,negative;
        positive.AddBezier(0.f,0.f,-16.f,-23.f,-27.f,-12.f,-20.f,0.f);positive.AddBezier(-20.f,0.f,-27.f,12.f,-16.f,23.f,0.f,0.f);positive.CloseFigure();g.FillPath(&accentBrush,&positive);
        negative.AddBezier(0.f,0.f,16.f,-23.f,27.f,-12.f,20.f,0.f);negative.AddBezier(20.f,0.f,27.f,12.f,16.f,23.f,0.f,0.f);negative.CloseFigure();g.DrawPath(&pen,&negative);break;}
    case 127:case 137:case 219:g.DrawEllipse(&pen,-12.f,-12.f,24.f,24.f);g.DrawEllipse(&pen,-4.f,-4.f,8.f,8.f);for(int i=0;i<8;i++){double a=i*pi/4;line(float(13*std::cos(a)),float(13*std::sin(a)),float(20*std::cos(a)),float(20*std::sin(a)));}break;
    case plotLegendCommand:for(int y:{-14,0,14}){line(-21,y,-7,y);line(0,y,20,y);}break;
    case 240:case 241:case plotFontCommand:{FontFamily ff(L"Arial");Font f(&ff,26,FontStyleBold,UnitPixel);g.DrawString(L"Aa",-1,&f,PointF(-20,-18),&brush);line(-19,18,20,18);break;}
    case 242:case 243:line(-19,19,21,19);line(-19,19,-19,-21);if(id==242)accentLine(-19,19,21,19);else accentLine(-19,19,-19,-21);break;
    case 244:g.DrawBezier(&accentPen,PointF(-22,10),PointF(-8,-24),PointF(7,24),PointF(22,-13));break;
    case 245:ring(6,false);accentLine(-15,12,15,-12);break;
    case 246:line(15,-22,15,22);line(-18,-14,-18,14);line(-14,0,9,0);line(-14,0,-8,-4);line(9,0,3,4);break;
    case plotAxisLengthsCommand:line(-20,19,21,19);line(-20,19,-20,-21);line(-13,-13,17,-13);line(-13,-13,-7,-17);line(17,-13,11,-9);break;
    case plotWaveWidthCommand:case plotWaveGapCommand:if(id==plotWaveWidthCommand)pen.SetWidth(3);for(float dx:{-5.f,5.f}){g.DrawBezier(&pen,PointF(dx-4,-20),PointF(dx-4,-5),PointF(dx+4,-5),PointF(dx+4,0));g.DrawBezier(&pen,PointF(dx+4,0),PointF(dx+4,5),PointF(dx-4,5),PointF(dx-4,20));}break;
    case 131:
        g.DrawRectangle(&pen,-18,-15,36,30);
        line(-18,5,18,5);line(-6,-5,-6,15);line(6,-5,6,15);
        accentLine(-18,-5,18,-5);accentLine(-13,-10,-4,-10);break;
    case energyGapStyleCommand:case addEnergyGapCommand:
        for(int s:{-1,1}){
            line(-17,17*s,17,17*s);
            accentLine(0,14*s,-5,8*s);accentLine(0,14*s,5,8*s);
        }
        accentLine(0,-14,0,14);break;
    case plotAnnotationsCommand:
        g.DrawRectangle(&pen,-17,-16,24,32);
        line(-12,-7,0,-7);line(-12,0,0,0);line(-12,7,-5,7);
        accentLine(14,-15,14,-5);accentLine(9,-10,19,-10);break;
    case 130:case reactionProfilePlotCommand:
        g.DrawBezier(&accentPen,-21,10,-9,10,-11,-17,0,-17);
        g.DrawBezier(&accentPen,0,-17,11,-17,8,16,21,16);break;
    case plotManagerCommand:case changePlotStyleCommand:
        line(-18,-17,-18,17);line(-18,17,19,17);
        g.DrawBezier(&pen,-14,10,-2,-20,5,19,18,-14);
        g.FillEllipse(&accentBrush,-2.f,-2.5f,5.f,5.f);break;
    case spinMultiplicityPlotCommand:
        line(-18,-17,-18,17);line(-18,17,19,17);
        for(int i=0;i<3;++i){
            int x=-14+12*i,y=-7+9*i;
            line(x,y,x+8,y);accentLine(x+4,y-2,x+4,y-11);accentLine(x+4,y-11,x+1,y-7);
        }
        break;
    case 132:
        g.DrawBezier(&pen,-19,10,-11,-20,11,-20,19,10);
        accentLine(-17,16,0,-4);accentLine(0,-4,17,16);break;
    case 133:
        line(-18,-9,18,-9);
        for(int x=-18;x<18;x+=8)line(x,9,x+4,9);
        g.FillEllipse(&accentBrush,-3,-12,6,6);break;
    case 151:{
        for(int s:{-1,1}){line(-18,13*s,-6,4*s);line(6,4*s,18,13*s);}
        PointF diamond[]={{0,-8},{8,0},{0,8},{-8,0}};
        g.DrawPolygon(&accentPen,diamond,4);break;}
    case 110:
        line(-17,17,6,-6);line(-12,12,-9,15);line(-9,15,9,-3);
        accentLine(9,-19,9,-5);accentLine(2,-12,16,-12);
        accentLine(-15,-13,-15,-5);accentLine(-19,-9,-11,-9);break;
    case 111:case 112:case 113:{
        g.DrawRectangle(&pen,-18,-17,29,32);
        PointF hex[]={{-14,-2},{-9,-11},{1,-11},{6,-2},{1,7},{-9,7}};
        g.DrawPolygon(&pen,hex,6);
        if(id==112){accentLine(14,7,14,17);accentLine(9,12,19,12);}
        else g.DrawEllipse(&accentPen,-9,-7,10,10);
        break;}
    case mechanismManagerCommand:case includeMechanismCommand:case 120:{
        g.DrawEllipse(&pen,-19,-5,10,10);
        PointF product[]={{14,-6},{19,0},{14,6},{9,0}};
        g.DrawPolygon(&pen,product,4);
        accentLine(-6,0,6,0);accentLine(6,0,2,-4);accentLine(6,0,2,4);break;}
    case recognizeMechanismCommand:
        for(int x:{-19,19})for(int y:{-16,16}){
            accentLine(x,y,x+(x<0?7:-7),y);accentLine(x,y,x,y+(y<0?7:-7));
        }
        line(-7,0,7,0);line(7,0,3,-4);line(7,0,3,4);
        g.DrawEllipse(&pen,-16,-3,6,6);g.DrawEllipse(&pen,10,-3,6,6);break;
    case 182:
        g.DrawEllipse(&pen,-19,-16,10,10);g.DrawEllipse(&pen,9,6,10,10);
        accentLine(-7,-6,7,6);accentLine(7,6,0,6);accentLine(7,6,7,-1);break;
    case 183:
        line(-18,-17,-18,17);line(-18,17,19,17);
        accentLine(-13,9,-3,-8);accentLine(-3,-8,7,3);accentLine(7,3,18,-14);break;
    case 169:
        line(-19,0,-5,0);
        for(int s:{-1,1}){
            line(-5,0,16,15*s);accentLine(16,15*s,8,15*s);accentLine(16,15*s,16,7*s);
        }
        g.FillEllipse(&accentBrush,-7,-2,4,4);break;
    case 143:case 144:
        g.DrawRectangle(&pen,-18,-15,36,30);line(-18,-7,18,-7);
        accentLine(-7,4,7,4);
        if(id==143)accentLine(0,-3,0,11);
        break;
    case 145:case 147:
        g.DrawEllipse(&pen,-19,-4,8,8);g.DrawEllipse(&pen,11,-4,8,8);
        if(id==145){accentLine(-9,0,9,0);accentLine(9,0,3,-5);accentLine(9,0,3,5);}
        else{line(-11,0,-7,0);line(7,0,11,0);accentLine(-4,-4,4,4);accentLine(-4,4,4,-4);}
        break;
    case 146:
        for(int x:{-19,4}){
            g.DrawRectangle(&pen,x,-16,15,23);line(x+4,-9,x+11,-9);line(x+4,-3,x+9,-3);
        }
        accentLine(-13,15,13,15);accentLine(13,15,8,11);accentLine(13,15,8,19);break;
    case 149:
        line(-18,7,18,7);line(18,7,10,0);line(18,7,10,14);
        accentLine(-18,-11,18,-11);accentLine(-18,-16,-18,-6);accentLine(18,-16,18,-6);break;
    case 135:line(20,0,1,0);line(1,0,-18,-14);line(1,0,-18,14);
        line(-18,-14,-10,-13);line(-18,-14,-15,-7);line(-18,14,-10,13);line(-18,14,-15,7);break;
    case 4405:
        g.DrawBezier(&pen,-19.f,17.f,2.f,23.f,-15.f,1.f,1.f,4.f);
        g.DrawBezier(&pen,1.f,4.f,16.f,8.f,1.f,-10.f,17.f,-16.f);
        line(17,-16,8,-18);line(17,-16,15,-7);break;
    case 4402:
        line(-22,0,-4,0);line(-4,0,18,-13);line(-4,0,18,13);
        line(18,-13,10,-13);line(18,-13,15,-7);line(18,13,10,13);line(18,13,15,7);break;
    case 136:
        line(-22,13,-9,13);line(9,-13,22,-13);line(-9,13,9,-13);
        g.FillEllipse(&brush,-12.f,10.f,6.f,6.f);g.FillEllipse(&brush,6.f,-16.f,6.f,6.f);break;
    case 138:g.DrawRectangle(&pen,-15.f,-20.f,30.f,40.f);
        line(-8,-10,8,-10);line(-8,-2,8,-2);line(-8,6,5,6);line(-8,13,5,13);break;
    case 139:arrow();line(-10,-17,10,-17);line(0,-17,0,-6);break;
    case 142:{
        const Color colors[]={Color(221,76,65),Color(57,157,130),Color(66,118,222)};
        for(int i=0;i<3;i++){SolidBrush swatch(colors[i]);g.FillRectangle(&swatch,-20.f+14*i,-7.f,12.f,14.f);}
        break;}
    case 186:g.DrawRectangle(&pen,-21.f,-15.f,36.f,30.f);
        line(-21,-8,15,-8);line(-3,10,21,-14);line(-3,10,2,9);break;
    case bondAnimationCommand:{
        g.DrawEllipse(&pen,-22.f,-15.f,9.f,9.f);
        g.DrawEllipse(&pen,13.f,-15.f,9.f,9.f);
        pen.SetDashStyle(DashStyleDash);line(-13,-10.5f,13,-10.5f);
        PointF play[]={{-6,-1},{-6,19},{11,9}};g.FillPolygon(&brush,play,3);break;}
    case 140:case 141:{
        PointF folder[]={{-20,-14},{-5,-14},{0,-9},{20,-9},{20,16},{-20,16}};
        g.DrawPolygon(&pen,folder,6);
        if(id==140){line(-10,5,10,5);line(10,5,5,0);line(10,5,5,10);}
        else{line(-12,9,-5,1);line(-5,1,3,7);line(3,7,12,-2);}
        break;}
    case 121:line(-15,17,16,-15);line(-15,17,-18,22);line(-18,22,-10,20);line(12,-18,19,-11);break;
    case 122:arrow();accentLine(0,-22,0,-8);accentLine(-7,-15,7,-15);break;
    case 124:g.DrawRectangle(&pen,-18.f,-19.f,31.f,36.f);line(3,-19,13,-9);
        line(3,-19,3,-9);line(3,-9,13,-9);line(20,7,-7,7);line(-7,7,-1,1);line(-7,7,-1,13);break;
    case 123:g.DrawRectangle(&pen,-17.f,-16.f,30.f,35.f);g.DrawRectangle(&pen,-8.f,-21.f,14.f,8.f);line(-9,2,19,2);line(19,2,12,-4);line(19,2,12,8);break;
    case 134:pen.SetDashStyle(DashStyleDash);g.DrawRectangle(&pen,-20.f,-17.f,40.f,34.f);line(-6,0,6,0);line(0,-6,0,6);break;
    case selectedBoldCommand:case selectedItalicCommand:case selectedUnderlineCommand:{
        FontFamily ff(L"Arial");
        const int face=id==selectedBoldCommand?FontStyleBold:id==selectedItalicCommand?FontStyleItalic:FontStyleUnderline;
        Font font(&ff,36,face,UnitPixel);
        g.DrawString(id==selectedBoldCommand?L"B":id==selectedItalicCommand?L"I":L"U",-1,&font,PointF(-16,-24),&brush);break;
    }
    case selectedFontSmallerCommand:case selectedFontLargerCommand:{
        FontFamily ff(L"Arial");Font font(&ff,31,FontStyleRegular,UnitPixel);
        g.DrawString(L"A",-1,&font,PointF(-23,-20),&brush);
        line(6,-12,22,-12);if(id==selectedFontLargerCommand)line(14,-20,14,-4);break;
    }
    case selectedStrokeThinnerCommand:case selectedStrokeThickerCommand:{
        line(4,-15,22,-15);if(id==selectedStrokeThickerCommand)line(13,-24,13,-6);
        pen.SetWidth(id==selectedStrokeThickerCommand?2.5f/unit:1.f/unit);
        line(-21,2,19,2);line(-21,17,19,17);break;
    }
    case 150:{FontFamily ff(L"Arial");Font f(&ff,29,FontStyleBold,UnitPixel);g.DrawString(L"B",-1,&f,PointF(-19,-22),&brush);accentLine(-17,18,20,18);break;}
    case 156:{line(-12,7,0,-20);line(0,-20,12,7);line(-8,-2,8,-2);
        const Color colors[]={Color(255,230,40,40),Color(255,35,90,225),Color(255,0,150,80)};
        for(int i=0;i<3;i++){SolidBrush swatch(colors[i]);g.FillRectangle(&swatch,-20.f+i*14,14.f,12.f,7.f);}break;}
    case arrowColorCommand:{
        line(-18,-6,17,-6);line(17,-6,8,-15);line(17,-6,8,3);
        const Color colors[]={Color(230,40,40),Color(35,90,225),Color(0,150,80)};
        for(int i=0;i<3;i++){SolidBrush swatch(colors[i]);g.FillRectangle(&swatch,-18.f+13*i,10.f,10.f,8.f);}
        break;
    }
    case 155:{const COLORREF colors[]={RGB(0,0,0),RGB(230,40,40),RGB(35,90,225),RGB(0,150,80),RGB(245,150,0),RGB(145,60,190),RGB(110,110,110),RGB(0,170,190),RGB(220,65,140)};
        for(int i=0;i<9;i++){SolidBrush swatch(Color(255,GetRValue(colors[i]),GetGValue(colors[i]),GetBValue(colors[i])));g.FillRectangle(&swatch,-20.f+(i%3)*14,-20.f+(i/3)*14,11.f,11.f);}break;}
    default:arrow();break;
    }g.Restore(st);
}
const std::vector<std::wstring> toolNames={L"선택·이동 [Esc / Space]",L"결합 [x] · 방향 미리보기",L"이중 결합",L"삼중 결합",L"쐐기·대시 [J] · 반복하여 전환",L"대시 결합 [J] · 반복하여 전환",L"5각 고리",L"6각 고리",L"벤젠 [a] · Shift: C 포함",L"지우개 · 드래그: 범위 삭제",L"반응 화살표 [e]",L"전자쌍 이동 화살표",L"단전자 이동 화살표",L"텍스트 [t] · 클릭하여 입력",L"이미지 삽입",L"직선 [l]",L"공명 화살표 ↔ [r]",L"공명 결합 (실선+파선)",L"오비탈 · 드래그: 방향·크기",L"상호작용 점선",L"점선 단일 결합",L"직접 회전 · 드래그",L"원자 · 클릭: 한 개 배치"};
void toolButton(Graphics& g,int id,RectF r,bool active){
    hits.push_back({id,r});bool hovered=r.Contains(float(mouse.x),float(mouse.y));appearance::rounded(g,r,7,active?accent:hovered?appearance::palette().hover:appearance::palette().raised);
    std::wstring key=id==atomToolCommand?L"원자":id==204?L"j":id==209?L"지우개":id==211?L"전자쌍":id==212?L"단전자":id==200?L"Esc":id==201?L"1  2  3":id==207?L"고리 ▾":id==208?L"a":id==210?L"e ▾":id==213?L"t":id==214?L"이미지":id==215?L"l":id==216?L"r":id==217?L"공명 ▾":id==218?L"오비탈 ▾":id==219?L"오비탈 옵션":id==dottedBondCommand?L"점선 ▾":id==interactionToolCommand?L"점선":L"";
    icon(g,id==204?stereoBondIcon():id,{r.X+11,r.Y+3,26,26},active?appearance::palette().onAccent:ink);
    if(!key.empty()){
        RectF strip{r.X+2,r.Y+r.Height-18,r.Width-4,18};
        ui::drawLabel(g,key,strip,key.size()>3?10.f:key.size()==3?11.f:13.f,active?appearance::palette().onAccent:appearance::palette().muted,true,true);
    }
}
void button(Graphics& g,int id,std::wstring label,RectF r,bool active){
    hits.push_back({id,r});
    if(id==150&&label==L"선택 서식 · 선택 필요"){
        ui::drawLabel(g,label,r,12.f,muted,false,true);
        return;
    }
    appearance::rounded(g,r,6,active?accent:r.Contains(float(mouse.x),float(mouse.y))?appearance::palette().hover:appearance::palette().raised);
    const auto color=active?appearance::palette().onAccent:ink;
    // Narrow paired buttons need their full width for readable Korean labels.
    const bool pictogram=id==copyPngCommand||(id>=110&&id<=150&&r.Width>=170);
    if(pictogram)icon(g,id,{r.X+8,r.Y+(r.Height-22)/2,22,22},color);
    RectF caption{r.X+(pictogram?36.f:6.f),r.Y,r.Width-(pictogram?42.f:12.f),r.Height};
    if(id==elementPresetCommand)caption=r;
    ui::drawLabel(g,label,caption,id==elementPresetCommand?11.f:14.f,color,active,true);
}

HWND tooltip=nullptr;bool tipActive=false;RECT tipRect{};int tipCommand=0;std::wstring tipText;
std::wstring helpText(int id){
    if(id==sharedCdxmlCommand)return L"외부 공유용 CDXML\n현재 그림에서 연결 표, 파일 경로, 원본 XML과 전용 편집 정보를 제외합니다.";
    if(id==elementPresetCommand)return L"원소 프리셋\n주기율표에서 각 칸에 표시할 원소를 선택합니다.";
    if(id==quickGuideCommand)return L"처음 사용하기\n구조 그리기부터 그래프, 메커니즘, 외부 공유까지 따라 해 보세요.";
    if(id==editAllTextCommand)return L"전체 수정\n현재 문서 전체 텍스트의 글꼴, 굵게, 크기를 한 번에 변경합니다. Ctrl+Z로 되돌릴 수 있습니다.";
    if(id>=selectedBoldCommand&&id<=selectedStrokeThickerCommand){
        static const wchar_t* labels[]={L"선택 글자 굵게",L"선택 글자 기울임",L"선택 글자 밑줄",L"선택 글자 작게",L"선택 글자 크게",L"선택 선 가늘게",L"선택 선 굵게"};
        return std::wstring(labels[id-selectedBoldCommand])+L"\n"+
            (id<=selectedUnderlineCommand?L"선택한 원자 라벨·텍스트에 바로 적용합니다. 혼합된 서식은 모두 켜고, 다시 누르면 끕니다. Ctrl+Z: 되돌리기.":
             id<=selectedFontLargerCommand?L"선택한 원자 라벨·텍스트의 글자 크기를 1 pt씩 조절합니다. 첨자 비율·색·글꼴을 유지합니다. Ctrl+Z: 되돌리기.":
             L"선택한 결합·선·화살표·윤곽 도형의 획을 15%씩 조절합니다. Shift와 + / - 키로도 조절할 수 있습니다. Ctrl+Z: 되돌리기.");
    }
    if(id>=irreversibleArrowCommand&&id<=partialTripleBondOptionCommand)return id<=lowerFavoredArrowCommand?L"반응 화살표 종류\n비가역 / 평형 / 위쪽 우세 / 아래쪽 우세. 평형은 위쪽 오른향·아래쪽 왼향의 분리된 반쪽 화살표입니다.":L"공명 결합 종류\n실선 + 파선 또는 실선 2개 + 파선의 부분 삼중 결합 표기를 선택합니다.";
    if(id==imageVisibilityCommand||id==graphVisibilityCommand)return L"레이어 표시 / 숨김\n다시 누르면 원래대로 표시합니다. 문서 저장과 Ctrl+Z를 지원합니다.";
    if(id==selectImageLayerCommand||id==selectGraphLayerCommand||id==selectMechanismLayerCommand)return L"레이어 항목 선택\n표시되고 잠금이 풀린 항목을 모두 선택합니다.";
    if(id==mechanismManagerCommand)return L"메커니즘 관리\n선택한 메커니즘을 독립 편집 창에서 수정합니다. 구조·단계·연결·배치·설명을 미리 보고 적용하며 취소하면 원본이 유지됩니다.";
    if(id==includeMechanismCommand)return L"메커니즘에 편입하기\n선택한 분자·이미지들을 단계로 묶고 새 창에서 배치를 미리 봅니다. 화살표 없이도 순서대로 연결하며 선택하지 않은 구조는 유지합니다.";
    if(id==plotManagerCommand)return L"그래프 관리\n선택한 그래프를 별도 창에서 편집합니다. 데이터·축·글꼴·구조·반응 주석·물결을 아이콘 도구로 조절하고 미리보기를 확인합니다.";
    if(id==plotFontCommand)return L"그래프 글꼴\n축·상태 이름·데이터 값·범례·반응 이름의 글꼴과 굵게·기울임 스타일을 그래프별로 설정합니다.";
    if(id==plotWaveWidthCommand||id==plotWaveGapCommand)return L"물결 관리\n물결 획의 굵기와 물결 주위의 곡선 여백을 한 창에서 각각 조정합니다.";
    if(id==plotLegendCommand)return L"범례 관리\n범례 표시, 글꼴·크기·스타일, X/Y 위치를 조절합니다. 위 미리보기에서 범례를 직접 끌어 옮길 수도 있습니다.";
    if(id==copyPngCommand)return L"투명 PNG로 복사\n선택한 항목을 배경이 투명한 PNG 그림으로 클립보드에 복사합니다. 선택이 없으면 문서 전체를 복사합니다. 격자·선택 테두리는 포함하지 않습니다.";
    if(id==exportPngCommand)return L"그림으로 내보내기 (PNG)\n문서 전체를 투명 배경의 PNG 파일로 저장합니다.";
    if(id==131)return L"에너지 표 편집\n상태 이름과 에너지를 수정하거나 Excel 표를 붙여넣습니다. 경로 이름은 열 제목을 더블클릭해 바꿉니다.";
    if(id==plotAppearanceLastCommand)return L"Y축 제목 간격\n축 제목과 축선·눈금 사이의 여백을 pt로 조절합니다. 값이 클수록 더 멀어지며 0은 자동 간격입니다. 축 위 제목 배치에도 적용됩니다. 미리보기·취소·Ctrl+Z를 지원합니다.";
    if(id>=plotAppearanceFirstCommand&&id<=plotAppearanceLastCommand)return L"개별 크기·굵기 조절\n선택한 그래프의 해당 항목만 바꿉니다. 입력 중 미리보기, 적용, 취소, Ctrl+Z를 지원합니다. 그림 선 굵기는 삽입한 벡터 구조에 적용됩니다.";
    if(id==plotAxisLengthsCommand)return L"그래프 축 길이·굵기\n가로·세로 축 길이를 따로 입력합니다. 선택 그래프의 축 끝 □를 드래그하거나 + / -로 전체 획 굵기를 조절할 수도 있습니다. 이름·주석·삽입 구조가 함께 따라갑니다.";
    if(id==changePlotStyleCommand)return L"그래프 스타일 변경\n현재 그래프를 곡선·직선·준위형으로 바꿉니다. 그림 카드로 미리보기하고 적용합니다. 데이터·색·구조·주석은 유지하며 취소·Ctrl+Z를 지원합니다.";
    if(id==addEnergyGapCommand)return L"에너지 갭 추가\n두 상태와 경로, 글꼴·크기·색상을 고른 뒤 캔버스에서 원하는 위치를 클릭합니다. 추가한 갭의 문구를 드래그하면 위치를 조정합니다.";
    if(id==energyGapStyleCommand)return L"에너지 갭 글꼴·색상\n기존 갭을 골라 글꼴·크기·색상·굵게·기울임을 따로 설정합니다. 미리보기·취소·Ctrl+Z를 지원합니다.";
    if(id==reactionProfilePlotCommand)return L"곡선 반응 프로필 예제\n봉우리·중간체·// 생략·자동 에너지 갭을 포함한 편집 가능한 그래프를 추가합니다.";
    if(id==plotAnnotationsCommand)return L"TS·갭·이름 위치\n상태별로 이름을 축 또는 곡선 위·아래에 놓고 이동합니다. TS 구조 대괄호·이중 대거, 다음 구간 //, 에너지 차이 화살표를 설정합니다.";
    if(id==151)return L"스핀 교차점\n교차 구간과 두 스핀 경로를 이름으로 고른 뒤 교차 에너지를 입력합니다. TS 양쪽에 각각 추가할 수 있습니다.";
    if(id==spinMultiplicityPlotCommand)return L"스핀 다중도 비교\n다중도(2S + 1)별 에너지를 독립 준위로 비교합니다. 에너지 표에서 다중도 이름과 값을 편집하세요.";
    if(id==recognizeMechanismCommand)return L"현재 파일 → 메커니즘 편집\n열린 그림에서 구조, 반응 화살표, 이름과 에너지를 인식합니다. 별도 창에서 원본과 비교하고 단계·연결·배치를 수정한 뒤 적용합니다.";
    if(id==143)return L"단계 추가\n기본값은 맨 끝입니다. 위치 번호를 바꾸면 기존 단계 앞에 삽입합니다.";
    if(id==144)return L"단계 삭제\n단계 번호를 지정하고 그 안의 구조를 캔버스에 남길지 선택합니다.";
    if(id==145)return L"드래그로 연결\n연결 모드를 켠 뒤 시작 칸에서 도착 칸으로 드래그합니다. 다시 누르거나 Esc를 눌러 종료합니다.";
    if(id==146)return L"두 단계 합치기\n지정한 단계의 구조와 연결을 다른 단계로 옮깁니다.";
    if(id==147)return L"선택 연결 삭제\n삭제할 메커니즘 화살표를 먼저 클릭하세요.";
    if(id==149)return L"화살표 길이\n별도 편집창의 슬라이더를 움직이면 길이와 배치가 즉시 바뀝니다. 자동 길이는 추가 설정에서 선택합니다.";
    if(id==140)return L"메커니즘 예제·도움말\n직선·촉매 순환·직선에서 순환·분기와 합류 예제를 설명과 함께 새 탭에 엽니다.";
    if(id==141)return L"에너지 그래프 예제\n현재 탭을 예제로 바꾸며 Ctrl+Z로 복원할 수 있습니다.";
    if(id==186)return L"구조 고치기\n선택한 단계의 구조만 독립 창에서 수정합니다. 적용하면 해당 구조만 교체하며 Ctrl+Z로 되돌릴 수 있습니다.";
    if(id==187)return L"취소\n독립 창의 수정을 버리고 메커니즘으로 돌아갑니다.";
    if(id==185)return L"내 프로젝트\n프로젝트 생성·열기·삭제, 구조·CDXML·이미지 보관, 이름·노트 편집과 드래그 순서 변경을 지원합니다.";
    if(id==184)return L"배경 · 테마\n색상·무늬·배경 사진을 고릅니다.";
    if(id==156)return L"텍스트 색상표\n단계 이름·설명을 편집하는 중에 누르면 해당 텍스트의 색을 바꿉니다. 반응 블록을 선택하면 블록 전체 텍스트에 적용합니다. 일반 텍스트도 지원합니다. Ctrl+Z: 되돌리기.";
    if(id==arrowColorCommand)return L"화살표 색상표\n선택한 화살표의 색을 바꿉니다. 선택한 화살표가 없으면 새 화살표에 사용할 색을 설정합니다. 반쪽 화살촉도 지원합니다.";
    if(id==atomToolCommand)return L"원자 한 개 배치\n아래 원소 버튼에서 C·N·O 등을 고른 뒤 빈 공간을 클릭하세요. 기존 원자를 클릭하면 원소를 바꿉니다. Ctrl+Z: 되돌리기, Space: 선택 도구.";
    if(id==rotateToolCommand)return L"직접 회전\n부분 선택 후 드래그: 선택한 원자·결합만 회전. 선택 없이 구조를 잡아 드래그: 분자 전체 회전. Shift: 15° 단위, Esc: 취소, Space: 선택 도구.";
    if(id==155)return L"원자 색상표\n원자를 선택한 뒤 색상표에서 색을 고르면 선택한 원자의 색을 바꿉니다. 여러 원자를 한 번에 변경할 수 있습니다. Ctrl+Z: 되돌리기.";
    if(id==218)return L"오비탈\n클릭: 그리기 · 길게 누르기 또는 우클릭: 종류·색상";
    if(id==207)return std::wstring(ringTemplateName())+L"\n클릭: 선택한 고리 배치 도구 · 길게 누르기 또는 우클릭: 고리 종류 선택 · 캔버스 클릭: 배치";
    if(id==lockMechanismLayerCommand)return L"메커니즘 잠금 / 해제\n단계 구조·화살표·이름·에너지를 선택·이동·편집·삭제에서 보호합니다. 문서 저장과 Ctrl+Z를 지원합니다.";if(id==219)return L"오비탈 설정\ns·p·d·혼성 로브 / 흑백 위상·윤곽선·청색/적색 위상을 선택합니다.";if(id==182||id==183)return L"작업별 도구\n메커니즘과 그래프의 추가·편집·배치·예제를 각각 한곳에서 찾습니다.";if(id==175)return L"작업 도구 표시\n레이어 잠금 대신 메커니즘·그래프·구조 작업 도구를 표시합니다.";if(id==176)return L"레이어 관리 표시\n이미지·그래프·메커니즘 레이어의 잠금과 편집 대상을 관리합니다.";if(id>=177&&id<=181)return L"이미지·그래프 레이어\n레이어를 잠그면 그림은 유지하면서 클릭·텍스트 편집·드래그·삭제를 막습니다. 이미지만 편집 / 그래프만 편집으로 빠르게 전환하세요. 잠금 상태는 문서에 저장되며 Ctrl+Z로 되돌릴 수 있습니다.";
    if(id==ligandSpatialCommand)return L"입체 변환·회전\nBQCN·MeSiP₂ 골격을 기준으로 입체 좌표를 적용합니다. 깊이에 따라 뒤쪽 결합을 회색으로 표시합니다.";
    if(id==165)return L"구조 크기 조정\n선택한 구조의 배율이나 결합 길이를 입력해 크기를 조정합니다. 독립 편집 중인 구조에만 적용됩니다.";
    if(id==162)return L"반시계 방향 90° 회전\n선택한 구조를 왼쪽으로 90° 회전합니다. Ctrl+Z: 되돌리기.";
    if(id==163)return L"시계 방향 90° 회전\n선택한 구조를 오른쪽으로 90° 회전합니다. Ctrl+Z: 되돌리기.";
    if(id>=160&&id<=164)return L"선택 구조 회전·반전\n원자나 결합을 선택한 뒤 실행하세요. 구조의 길이와 입체 표시를 보존하며, 각도 회전은 숫자로 입력할 수 있습니다. Ctrl+Z: 되돌리기.";
    if(id>=170&&id<=174){static const wchar_t* names[]={L"템플릿 전체",L"리간드",L"배위 착물",L"기질",L"산·시약"};return std::wstring(names[id-170])+L"\n구조 그림을 살펴보고 큰 미리보기를 확인한 뒤 삽입할 수 있습니다.";}
    if(id==dottedBondCommand)return L"점선\n클릭: 점선 결합 · 길게 누르기 또는 우클릭: 결합·상호작용 선택";
    if(id==interactionToolCommand)return L"상호작용 점선\n수소결합 등을 표시할 두 지점 사이를 드래그하세요. Shift: 수평·수직.";
    if(id==217)return L"공명 결합 (실선+파선)\n선택한 결합들을 변환하거나 클릭·드래그하여 그립니다. 같은 결합 재클릭: 파선 위치 전환.";if(id==216)return L"공명 화살표 ↔ [r]\n드래그하여 공명 구조 사이에 양방향 화살표를 그립니다. Shift: 수평·수직.";if(id==215)return L"직선 [l]\n드래그하여 화살촉 없는 직선을 그립니다. Shift: 수평·수직.";
    if(id>=200&&id<=214){static const std::vector<std::wstring> detail={L"클릭하거나 드래그하여 객체를 선택·이동합니다. Shift: 선택 추가, Ctrl+객체 드래그: 복제.",L"원자 주변 커서로 방향 선택, 점선 확인 후 클릭. 중심 클릭: 자동 배치. 드래그: 방향 지정. 기존 결합 클릭: 단일 → 이중 → 삼중 → 단일. 1 / 2 / 3: 결합 차수 선택.",L"드래그하여 이중 결합을 그립니다. 기존 결합을 클릭하면 차수를 바꿉니다.",L"드래그하여 삼중 결합을 그립니다.",L"앞으로 나오는 입체 결합을 그립니다. 같은 결합을 다시 클릭하면 방향을 바꿉니다.",L"뒤로 들어가는 입체 결합을 그립니다. 같은 결합을 다시 클릭하면 방향을 바꿉니다.",L"빈 공간에 5각 고리를 삽입하거나 원자·결합에 고리를 연결합니다.",L"빈 공간에 6각 고리를 삽입하거나 원자·결합에 고리를 연결합니다.",L"원자 위 a 또는 클릭: aryl 추가. 말단 C 위 Shift+A 또는 Shift+클릭: 현재 탄소를 고리에 포함. 결합 위 a 또는 클릭: 고리 융합. 빈 곳 클릭: 기본 방향, Shift+클릭: 90° 회전.",L"클릭한 원자·결합·그리기 객체를 삭제합니다. Ctrl+Z로 복원할 수 있습니다.",L"드래그하여 반응 화살표를 그립니다. 원자에서 원자로 연결하면 전자 이동 곡선으로 자동 전환됩니다. Shift: 수평·수직.",L"전자쌍의 이동을 곡선과 전체 화살촉으로 표시합니다. 원자·결합선과 여백을 두고 작게 휘도록 배치합니다. 선택 후 점을 드래그하면 곡선을 수정합니다.",L"전자 하나의 이동을 곡선과 반쪽 화살촉으로 표시합니다. 원자·결합선과 약간 떨어져 배치합니다. 선택 후 점을 드래그하면 곡선을 수정합니다.",L"캔버스나 기존 텍스트를 클릭하여 입력합니다. Ctrl+Enter: 완료, Esc: 취소.",L"GIF/PNG/JPEG 원본 이미지를 삽입합니다. GIF 애니메이션과 원본 데이터는 문서에 보관합니다."};return toolNames[id-200]+L"\n"+detail[id-200];}
    if(id>=301&&id<=418)return ui::wide(symbol(id-300))+L" 원소 선택\n다음 원자를 이 원소로 그립니다. 원자를 선택한 상태에서는 해당 원소로 바꿉니다.";
    static const std::map<int,std::wstring> help={
      {100,L"새 문서 (Ctrl+T / Ctrl+N)\n새 문서 탭을 만듭니다."},{101,L"열기 (Ctrl+O)\nYoungDraw 또는 CDXML 문서를 엽니다."},{102,L"저장 (Ctrl+S)\n구조·그래프·이미지와 편집 정보를 저장합니다."},{103,L"SVG 내보내기\n논문용 벡터 그림으로 저장합니다."},{106,L"JACS 출판용 SVG\n240/504 pt 열 너비를 선택하고 출력 시 글자·선 두께·그림 높이를 검사합니다."},{108,L"CDXML 내보내기\nChemDraw에서 편집할 수 있는 문서로 저장합니다."},{104,L"실행 취소 (Ctrl+Z)\n직전 편집을 되돌립니다."},{105,L"다시 실행 (Ctrl+Shift+Z)\n취소한 편집을 다시 적용합니다."},{107,L"화면 맞춤\n전체 그림이 보이도록 확대·축소합니다."},
      {110,L"분자 구조 정리 (Ctrl+Shift+K)\n결합 길이와 고리 모양을 정돈합니다. 입체 배치는 보존합니다."},{111,L"템플릿\n기본 구조 또는 저장한 개인 템플릿을 삽입합니다."},{112,L"템플릿 보관\n선택한 객체를 재사용할 템플릿 파일로 저장합니다."},{113,L"구조 파일 삽입\nCDXML/.ydraw 파일을 현재 문서에 삽입합니다."},
      {molecularAnnotationsCommand,L"분자 주석\n원자: 부분 전하·스핀 밀도 / 결합: MBO·거리 / Shift로 두 대상 또는 원자 세 개(가운데 원자를 두 번째로) 선택: 거리·각도"},
      {showMolecularAnnotationsCommand,L"분자 주석 표시\n현재 문서에서 주석 표시를 켜거나 끕니다."},
      {bondAnimationCommand,L"결합 애니메이션 GIF 만들기\n메커니즘의 여러 단계 또는 두 구조의 결합 변화를 반복 GIF로 저장합니다."},
      {120,L"반응 메커니즘 추가\n구조·단계 이름·화살표 설명을 담는 반응 블록을 만듭니다."},{121,L"선택 항목 편집\n메커니즘은 표로, 일반 객체는 속성창으로 편집합니다."},{122,L"반응 단계 추가\n선택한 메커니즘의 마지막에 새 단계를 추가합니다."},{123,L"구조 붙여넣기\n선택한 구조 삽입 영역에 복사한 구조·이미지를 크기와 위치를 맞춰 넣습니다."},{124,L"구조 파일 삽입\n선택한 구조 삽입 영역을 CDXML/.ydraw 또는 GIF/PNG/JPEG 파일로 채웁니다."},
      {125,L"자동 정렬\n선택한 구조나 반응 블록의 크기·단계 간격·이름 위치를 정돈합니다."},{126,L"촉매 순환 배치\n반응 단계를 원형으로 배치하고 마지막에서 첫 단계로 연결합니다."},{127,L"메커니즘 설정\n단위, 가로·순환 배치, 정방향·평형 화살표를 바꿉니다."},
      {130,L"새 에너지 그래프\n그림 카드에서 곡선·직선·준위형을 고르고 ΔE·ΔG 표기를 선택합니다."},{132,L"경로 추가\n선택한 그래프에 비교할 에너지 경로를 추가합니다."},{135,L"양쪽 분기 추가\n첫 상태를 중앙에 두고 기존 경로는 오른쪽, 새 경로는 왼쪽으로 이어집니다."},{133,L"경로 스타일\n이름·색·선 종류·굵기·표식을 바꿉니다."},{134,L"그림 영역 표시\n메커니즘과 그래프의 구조 삽입 영역을 표시하거나 숨깁니다. 내보내기에는 포함되지 않습니다."},{138,L"출판용 비율·여백 정돈\n선택 그래프의 가로·세로 비율과 글자 크기를 조정합니다. 데이터·색·선·축 범위는 유지합니다."},{139,L"반응 이름·화살표\n반응 이름을 화살표 가운데나 아래에 표시하고 여러 화살표를 한 줄에 놓습니다. 시작·끝 범위와 X·Y 위치를 조절할 수 있습니다."},{136,L"화살표 자석 배치\n준위의 왼쪽 끝·중앙·오른쪽 끝에서 두 점을 클릭하여 화살표 범위를 정합니다."},{142,L"구간별 색상\n같은 경로 안에서 준위·표식과 연결선 색상을 구간별로 설정합니다."},{137,L"그래프·축 설정\n제목·단위·크기·그래프 형태·y축 범위·눈금 간격·글자 크기·축 글자색·첨자를 설정합니다."},
      {140,L"메커니즘 예제\n영어 문구가 들어간 반응 메커니즘 예제를 엽니다. Ctrl+Z로 이전 문서를 복원합니다."},{141,L"에너지 그래프 예제\n구조가 연결된 에너지 프로필 예제를 엽니다. Ctrl+Z로 이전 문서를 복원합니다."},{150,L"선택 서식\n선택한 항목의 글꼴·크기·굵게와 선 굵기를 조정합니다."}};auto found=help.find(id);return found==help.end()?L"":found->second;
}
void hideTooltip(){KillTimer(win,911);if(!tooltip||!tipActive)return;TOOLINFOW info{};info.cbSize=TTTOOLINFOW_V1_SIZE;info.hwnd=win;info.uId=1;SendMessageW(tooltip,TTM_TRACKACTIVATE,FALSE,(LPARAM)&info);SendMessageW(tooltip,TTM_DELTOOLW,0,(LPARAM)&info);tipActive=false;tipCommand=0;}
void showTooltip(){KillTimer(win,911);if(!tipActive||drawing||dragging||boxing||panning||GetForegroundWindow()!=win)return;POINT point{};GetCursorPos(&point);POINT client=point;ScreenToClient(win,&client);if(!PtInRect(&tipRect,client))return;appearance::nativeControl(tooltip);TOOLINFOW info{};info.cbSize=TTTOOLINFOW_V1_SIZE;info.hwnd=win;info.uId=1;SendMessageW(tooltip,TTM_TRACKPOSITION,0,MAKELPARAM(point.x+16,point.y+22));SendMessageW(tooltip,TTM_TRACKACTIVATE,TRUE,(LPARAM)&info);}
void updateTooltip(){if(!tooltip)return;if(drawing||dragging||boxing||panning){hideTooltip();return;}const Hit* hit=nullptr;for(auto& h:hits)if(h.box.Contains(float(mouse.x),float(mouse.y))){hit=&h;break;}if(!hit){hideTooltip();return;}RECT rect{LONG(hit->box.X),LONG(hit->box.Y),LONG(hit->box.X+hit->box.Width),LONG(hit->box.Y+hit->box.Height)};if(tipActive&&tipCommand==hit->id&&EqualRect(&rect,&tipRect))return;hideTooltip();tipText=helpText(hit->id);if(tipText.empty())return;tipRect=rect;tipCommand=hit->id;TOOLINFOW info{};info.cbSize=TTTOOLINFOW_V1_SIZE;info.hwnd=win;info.uId=1;info.uFlags=TTF_TRACK|TTF_ABSOLUTE;info.rect=rect;info.lpszText=tipText.data();tipActive=SendMessageW(tooltip,TTM_ADDTOOLW,0,(LPARAM)&info)!=0;if(tipActive)SetTimer(win,911,450,nullptr);}
void createTooltip(){ui::enableButtonHelp();INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_WIN95_CLASSES};InitCommonControlsEx(&controls);tooltip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,win,nullptr,GetModuleHandleW(nullptr),nullptr);SendMessageW(tooltip,TTM_SETMAXTIPWIDTH,0,360);SendMessageW(tooltip,TTM_SETDELAYTIME,TTDT_INITIAL,450);SendMessageW(tooltip,TTM_SETDELAYTIME,TTDT_AUTOPOP,15000);SendMessageW(tooltip,TTM_SETDELAYTIME,TTDT_RESHOW,80);}
void menuBar(HWND hwnd){HMENU bar=CreateMenu();auto menu=[&](const wchar_t* label,std::initializer_list<std::pair<int,const wchar_t*>> items){HMENU m=CreatePopupMenu();for(auto& item:items)AppendMenuW(m,MF_STRING,item.first,item.second);AppendMenuW(bar,MF_POPUP|MF_OWNERDRAW,(UINT_PTR)m,label);MENUITEMINFOW info{sizeof(info)};info.fMask=MIIM_STRING;info.dwTypeData=const_cast<wchar_t*>(label);SetMenuItemInfoW(bar,UINT(GetMenuItemCount(bar)-1),TRUE,&info);};menu(L"파일(&F)",{{185,L"내 프로젝트…"},{233,L"최근 프로젝트·문서…"},{100,L"새 문서 탭\tCtrl+T / Ctrl+N"},{reopenClosedDocumentCommand,L"최근에 닫은 탭 다시 열기\tCtrl+Shift+T"},{101,L"열기…\tCtrl+O"},{102,L"저장\tCtrl+S"},{112,L"템플릿으로 저장…"},{109,L"현재 탭 닫기\tCtrl+W"},{108,L"편집용 CDXML 내보내기…"},{sharedCdxmlCommand,L"외부 공유용 CDXML…"},{quickGuideCommand,L"처음 사용하기…"},{103,L"SVG 내보내기…"},{exportPngCommand,L"그림으로 내보내기 (PNG)…"},{106,L"JACS 출판용 SVG…"}});menu(L"편집(&E)",{{186,L"구조 고치기 · 독립 창…"},{104,L"실행 취소\tCtrl+Z"},{105,L"다시 실행\tCtrl+Shift+Z"},{198,L"그룹 만들기\tCtrl+G"},{199,L"그룹 해제\tCtrl+Shift+G"},{121,L"선택 항목 편집…"},{copyPngCommand,L"투명 PNG로 복사"},{110,L"구조 정리\tCtrl+Shift+K"},{ligandSpatialCommand,L"선택 구조 입체 변환·회전…"},{153,L"선택 부분을 뒤쪽으로 (옅은 회색)"},{154,L"선택 부분을 앞쪽으로 (검정)"},{160,L"선택 구조 좌우 반전"},{161,L"선택 구조 상하 반전"},{162,L"선택 구조 반시계 90° 회전"},{163,L"선택 구조 시계 90° 회전"},{rotateToolCommand,L"직접 회전"},{164,L"선택 구조 각도 지정 회전…\tCtrl+R"},{165,L"선택 구조 크기 조정…\tCtrl+K"},{166,L"벤젠을 Ph로 축약\tCtrl+Shift+P"},{abbreviateGroupsCommand,L"선택 구조의 작용기 약어…"},{molecularAnnotationsCommand,L"분자 주석…"}, {mullikenSpinCommand,L"선택 원자의 Mulliken 스핀 값…"}});menu(L"삽입(&I)",{{atomToolCommand,L"원자 한 개 배치"},{111,L"템플릿…"},{113,L"구조 파일…"},{dottedBondCommand,L"점선 단일 결합"},{215,L"직선\tl"},{interactionToolCommand,L"상호작용 점선"},{216,L"공명 화살표 ↔\tr"},{arrowColorCommand,L"화살표 색상표…"},{217,L"공명 결합 (실선+파선)"},{218,L"오비탈 그리기"},{219,L"오비탈 종류·색…"},{externalMechanismCommand,L"첫 구조 없이 분기 메커니즘…"},{insertBranchArrowsCommand,L"세로선 분기 화살표…"},{120,L"반응 메커니즘…"},{bondAnimationCommand,L"결합 애니메이션 GIF…"},{130,L"에너지 그래프…"}});menu(L"배치(&L)",{});{auto layout=GetSubMenu(bar,3);
HMENU sub0=CreatePopupMenu();AppendMenuW(sub0,MF_STRING,mechanismManagerCommand,L"메커니즘 관리…");AppendMenuW(sub0,MF_STRING,includeMechanismCommand,L"메커니즘에 편입하기…");AppendMenuW(sub0,MF_STRING,recognizeMechanismCommand,L"현재 파일 → 메커니즘 편집…");AppendMenuW(sub0,MF_STRING,167,L"가져온 메커니즘 정리 (구조 보존)");AppendMenuW(sub0,MF_STRING,125,L"자동 정렬");AppendMenuW(sub0,MF_STRING,126,L"촉매 순환 배치");AppendMenuW(sub0,MF_STRING,127,L"메커니즘 설정…");AppendMenuW(layout,MF_POPUP,(UINT_PTR)sub0,L"메커니즘 관리·배치");
HMENU sub1=CreatePopupMenu();AppendMenuW(sub1,MF_STRING,143,L"단계 삽입…");AppendMenuW(sub1,MF_STRING,144,L"단계 제거…");AppendMenuW(sub1,MF_STRING,146,L"두 단계 합치기…");AppendMenuW(sub1,MF_STRING,145,L"드래그로 단계 연결");AppendMenuW(sub1,MF_STRING,147,L"선택한 연결 제거");AppendMenuW(sub1,MF_STRING,148,L"단계·연결 표 편집…");AppendMenuW(sub1,MF_STRING,149,L"화살표 길이…");AppendMenuW(sub1,MF_STRING,169,L"메커니즘 분기 추가…");AppendMenuW(sub1,MF_STRING,168,L"화살표 중앙 X 설정…");AppendMenuW(layout,MF_POPUP,(UINT_PTR)sub1,L"단계·연결·화살표");
HMENU sub2=CreatePopupMenu();AppendMenuW(sub2,MF_STRING,plotManagerCommand,L"그래프 관리…");AppendMenuW(sub2,MF_STRING,plotFontCommand,L"그래프 글꼴…");AppendMenuW(sub2,MF_STRING,changePlotStyleCommand,L"그래프 스타일 변경…");AppendMenuW(sub2,MF_STRING,137,L"그래프·축 설정…");AppendMenuW(sub2,MF_STRING,plotAxisLengthsCommand,L"그래프 축 길이·굵기…");AppendMenuW(sub2,MF_STRING,138,L"출판용 비율·여백 정돈");AppendMenuW(layout,MF_POPUP,(UINT_PTR)sub2,L"그래프 관리·모양");
HMENU sub3=CreatePopupMenu();AppendMenuW(sub3,MF_STRING,139,L"반응 이름·화살표…");AppendMenuW(sub3,MF_STRING,142,L"그래프 구간별 색상…");AppendMenuW(sub3,MF_STRING,151,L"스핀 교차점…");AppendMenuW(sub3,MF_STRING,plotAnnotationsCommand,L"그래프 TS·이름 위치…");AppendMenuW(sub3,MF_STRING,addEnergyGapCommand,L"에너지 갭…");AppendMenuW(sub3,MF_STRING,135,L"그래프 양쪽 분기 추가…");AppendMenuW(layout,MF_POPUP,(UINT_PTR)sub3,L"그래프 반응·주석");
HMENU sub4=CreatePopupMenu();AppendMenuW(sub4,MF_STRING,190,L"선택 객체 왼쪽 맞춤\tCtrl+Shift+Alt+L");AppendMenuW(sub4,MF_STRING,191,L"선택 객체 가로 중앙 맞춤\tCtrl+Shift+Alt+C");AppendMenuW(sub4,MF_STRING,192,L"선택 객체 오른쪽 맞춤\tCtrl+Shift+Alt+R");AppendMenuW(sub4,MF_STRING,193,L"선택 객체 위쪽 맞춤\tCtrl+Shift+Alt+T");AppendMenuW(sub4,MF_STRING,194,L"선택 객체 상하 중앙 맞춤\tCtrl+Shift+Alt+M");AppendMenuW(sub4,MF_STRING,195,L"선택 객체 아래쪽 맞춤\tCtrl+Shift+Alt+B");AppendMenuW(sub4,MF_STRING,196,L"선택 객체 가로 간격 배분\tCtrl+Shift+Alt+H");AppendMenuW(sub4,MF_STRING,197,L"선택 객체 세로 간격 배분\tCtrl+Shift+Alt+V");AppendMenuW(sub4,MF_STRING,498,L"가로 한 줄 균등 정렬");
AppendMenuW(sub4,MF_STRING,499,L"세로 한 줄 균등 정렬");
AppendMenuW(layout,MF_POPUP,(UINT_PTR)sub4,L"객체 맞춤·간격");
}menu(L"보기(&V)",{{230,L"명령 검색…\tCtrl+Shift+F"},{231,L"도움말…\tF1"},{232,L"단축키 호환…"},{thirdPartyNoticesCommand,L"오픈소스 라이선스…"},{184,L"배경 · 테마…"},{showMolecularAnnotationsCommand,L"분자 주석 표시"},{176,L"레이어 패널"},{107,L"화면 맞춤"},{134,L"그림 영역 표시"},{140,L"메커니즘 예제"}});if(isolatedStructureEditing){auto file=GetSubMenu(bar,0);while(GetMenuItemCount(file)>0)DeleteMenu(file,0,MF_BYPOSITION);AppendMenuW(file,MF_STRING,186,L"적용하고 돌아가기\tCtrl+S");AppendMenuW(file,MF_STRING,187,L"취소하고 돌아가기\tCtrl+W");AppendMenuW(file,MF_SEPARATOR,0,nullptr);AppendMenuW(file,MF_STRING,exportTiffCommand,L"고해상도 TIFF로 저장…");for(int id:{120,130,spinMultiplicityPlotCommand,167,169,insertBranchArrowsCommand,externalMechanismCommand,bondAnimationCommand,recognizeMechanismCommand,186,140,141})EnableMenuItem(bar,id,MF_BYCOMMAND|MF_GRAYED);EnableMenuItem(file,186,MF_BYCOMMAND|MF_ENABLED);}
 if(!isolatedStructureEditing){
    auto file=GetSubMenu(bar,0),edit=GetSubMenu(bar,1),layout=GetSubMenu(bar,3);
    AppendMenuW(file,MF_STRING,tocFigureCommand,L"TOC와 Graphical Abstract 규격…");
    AppendMenuW(edit,MF_STRING,publicationStyleCommand,L"논문 Figure 공통 서식…");
    AppendMenuW(edit,MF_STRING,chemicalTypographyCommand,L"화학 첨자 표기 점검…");
    auto graphs=GetSubMenu(layout,2);
    AppendMenuW(graphs,MF_STRING,energyComparisonCommand,L"경로와 스핀 비교 서식…");
    AppendMenuW(graphs,MF_STRING,linkEnergySourceCommand,L"원본 에너지 표 연결…");
    AppendMenuW(graphs,MF_STRING,refreshEnergySourceCommand,L"원본 에너지 갱신 미리보기…");
    AppendMenuW(GetSubMenu(layout,0),MF_STRING,mechanismLayoutAuditCommand,L"겹침 점검과 간격…");
    HMENU panels=CreatePopupMenu();
    AppendMenuW(panels,MF_STRING,registerFigurePanelCommand,L"선택 영역을 패널로 등록");
    AppendMenuW(panels,MF_STRING,arrangeFigurePanelsCommand,L"패널 순서와 간격…");
    AppendMenuW(layout,MF_POPUP,(UINT_PTR)panels,L"다중 패널 Figure");
 }
 if(!SetMenu(hwnd,bar))DestroyMenu(bar);refreshAppearance();}
void refreshAppearance(){const auto& p=appearance::palette();ink=p.text;muted=p.muted;accent=p.accent;border=p.edge;appearance::titlebar(win);HBRUSH old=menuBackground;menuBackground=CreateSolidBrush(RGB(p.chrome.GetR(),p.chrome.GetG(),p.chrome.GetB()));MENUINFO info{sizeof(info)};info.fMask=MIM_BACKGROUND;info.hbrBack=menuBackground;if(GetMenu(win))SetMenuInfo(GetMenu(win),&info);if(old)DeleteObject(old);DrawMenuBar(win);if(documentTabs)InvalidateRect(documentTabs,nullptr,FALSE);redraw();}

} // namespace yd::editor
