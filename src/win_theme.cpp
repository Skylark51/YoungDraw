#include "win_button_help.h"
#include "win_theme.h"
#include "win_ui.h"
#include "win_dialogs.h"
#include <iomanip>
#include <sstream>
#include <commctrl.h>
#include <dwmapi.h>
#include <shobjidl_core.h>
#include <windowsx.h>
#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <cmath>
#include <set>
#include <map>
#include <uxtheme.h>
#include "win_dialog_style.h"
namespace appearance {
using namespace Gdiplus;
namespace {
Color c(unsigned rgb,BYTE a=255){return Color(a,BYTE(rgb>>16),BYTE(rgb>>8),BYTE(rgb));}
const Palette themes[]={
 {c(0x101a2b),c(0x162237),c(0x1e2d45),c(0x2a3e58),c(0x30415a),c(0xe9eff8),c(0x98abc3),c(0xdcc28b),c(0x172238),c(0xffffff),c(0x202c3e),L"아틀리에",L"네이비·골드 도구 영역 · 밝은 캔버스",false,0},
 {c(0x0d1420),c(0x121d2c),c(0x1a293c),c(0x253c50),c(0x2b4053),c(0xe0edf3),c(0x8ca7b9),c(0x74d9d0),c(0x102029),c(0x142131),c(0xe1edf5),L"미드나이트",L"블루·민트 도구 영역 · 어두운 캔버스",true,0},
 {c(0xe9e2d6),c(0xf3ede2),c(0xfffbf4),c(0xe0d4c1),c(0xd0c5b3),c(0x3c3b38),c(0x7c7467),c(0x846640),c(0xfffbf4),c(0xfffcf3),c(0x39352c),L"아카이브",L"아이보리 도구 영역 · 밝은 노트 배경",false,0},
 {c(0x34301d),c(0x433d25),c(0x514b2c),c(0x665d35),c(0x756841),c(0xf4edca),c(0xbdb183),c(0xe7ce70),c(0x302b18),c(0xe9dfb4),c(0x322c18),L"백룸",L"노란 방 사진 · 밝은 캔버스",false,201},
 {c(0x2a253c),c(0x382f49),c(0x493c58),c(0x5c496a),c(0x705871),c(0xf8e7dd),c(0xc9aeb8),c(0xf2ba9a),c(0x3a2b3b),c(0xf5e7dc),c(0x473343),L"노스텔지아",L"비 오는 풍경 사진 · 밝은 캔버스",false,202},
 {c(0x110f17),c(0x1c1620),c(0x2b202b),c(0x412a38),c(0x51323e),c(0xeee5e6),c(0xb799a5),c(0xe79a9f),c(0x29151e),c(0x171d24),c(0xe9e7dd),L"공포",L"실험실 사진 · 어두운 캔버스",true,203},
 {c(0xe5ebf1),c(0xedf1f5),c(0xfbfcfe),c(0xced9e3),c(0xc7d1dc),c(0x34404b),c(0x667687),c(0x4c6278),c(0xffffff),c(0xedf1f5),c(0x283a4a),L"교수님이 보고있어",L"반투명 사진 · 2.4초마다 번쩍이는 눈빛",false,205}
};
Settings current{0,0,1};
std::vector<Settings> presets;
void rememberPreset(const Settings& value){
 if(value.theme!=7)return;
 for(auto& item:presets){
  if(item.customName==value.customName){item=value;return;}
 }
 presets.push_back(value);
}
std::wstring encodePreset(const Settings& item){
 std::wostringstream out;
 out<<std::quoted(item.customName)<<L' '<<std::quoted(item.backgroundImage)
    <<L' '<<item.pattern<<L' '<<item.intensity<<L' '<<item.patternSpacing
    <<L' '<<item.patternOpacity<<L' '<<item.imageOpacity;
 for(auto color:item.colors)out<<L' '<<color;
 return out.str();
}
void readPreset(const std::wstring& data){
 std::wistringstream in(data);
 Settings item;item.theme=7;
 if(!(in>>std::quoted(item.customName)>>std::quoted(item.backgroundImage)
      >>item.pattern>>item.intensity>>item.patternSpacing>>item.patternOpacity>>item.imageOpacity))return;
 if(item.customName.empty()||item.customName.size()>40||unsigned(item.pattern)>5||
    unsigned(item.intensity)>2||item.patternSpacing<8||item.patternSpacing>100||
    unsigned(item.patternOpacity)>100||unsigned(item.imageOpacity)>100)return;
 for(auto& color:item.colors)if(!(in>>color)||color>0xffffff)return;
 rememberPreset(item);
}
std::unique_ptr<Bitmap> customImage;
std::wstring customImagePath;
unsigned customRevision=0;
const Palette& customPalette(){
 static Palette result=themes[2];
 const auto& v=current.colors;
 result={c(v[0]),c(v[1]),c(v[2]),c(v[3]),c(v[4]),c(v[5]),c(v[6]),c(v[7]),c(v[8]),c(v[9]),c(v[10]),
     current.customName.c_str(),L"",(.2126*c(v[9]).GetR()+.7152*c(v[9]).GetG()+.0722*c(v[9]).GetB())<128,0};
 return result;
}
std::array<std::unique_ptr<Bitmap>,4> images;
std::array<IStream*,4> streams{};
std::unique_ptr<Bitmap> cached;
int cacheW=0,cacheH=0,cacheKey=-1;
const wchar_t* patternNames[]={L"없음",L"도트",L"격자",L"줄노트",L"등각 격자",L"육각 결합"};
const wchar_t* intensityNames[]={L"약하게",L"보통",L"강하게"};
void resetCache(){cached.reset();cacheKey=-1;++customRevision;}
Bitmap* image(int id){
 if((id<201||id>203)&&id!=205)return nullptr;size_t i=id==205?3:size_t(id-201);
 if(images[i])return images[i].get();
 HMODULE module=GetModuleHandleW(nullptr);HRSRC resource=FindResourceW(module,MAKEINTRESOURCEW(id),RT_RCDATA);if(!resource)return nullptr;
 DWORD size=SizeofResource(module,resource);const void* data=LockResource(LoadResource(module,resource));if(!size||!data)return nullptr;
 HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,size);if(!memory)return nullptr;void* dest=GlobalLock(memory);if(!dest){GlobalFree(memory);return nullptr;}memcpy(dest,data,size);GlobalUnlock(memory);
 if(FAILED(CreateStreamOnHGlobal(memory,TRUE,&streams[i]))){GlobalFree(memory);return nullptr;}
 auto bitmap=std::unique_ptr<Bitmap>(Bitmap::FromStream(streams[i]));if(!bitmap||bitmap->GetLastStatus()!=Ok){streams[i]->Release();streams[i]=nullptr;return nullptr;}images[i]=std::move(bitmap);return images[i].get();
}
void label(Graphics& g,const std::wstring& s,RectF box,float size,Color color,bool bold=false,bool center=false){ui::drawLabel(g,s,box,size,color,bold,center);}
void cover(Graphics& g,Bitmap* bitmap,RectF box){if(!bitmap)return;float iw=float(bitmap->GetWidth()),ih=float(bitmap->GetHeight());float scale=std::max(box.Width/iw,box.Height/ih),sw=box.Width/scale,sh=box.Height/scale;g.DrawImage(bitmap,box,(iw-sw)/2,(ih-sh)/2,sw,sh,UnitPixel);}
// Keep the complete portrait visible and use the same transform for both eyes.
RectF portraitBox(RectF box){
 auto* photo=image(205);if(!photo)return box;
 float scale=std::min(box.Width/photo->GetWidth(),box.Height/photo->GetHeight());
 float w=photo->GetWidth()*scale,h=photo->GetHeight()*scale;
 return {box.X+(box.Width-w)/2,box.Y+(box.Height-h)/2,w,h};
}
void eyeGlints(Graphics& g,RectF box,float pulse){
 const RectF photo=portraitBox(box);
 auto saved=g.Save();g.SetClip(box,CombineModeIntersect);
 const float radius=std::max(3.f,photo.Width*.037f);
 for(const auto& at:{PointF(.400f,.299f),PointF(.563f,.291f)}){
  PointF eye(photo.X+photo.Width*at.X,photo.Y+photo.Height*at.Y);
  GraphicsPath oval;oval.AddEllipse(eye.X-radius,eye.Y-radius,radius*2,radius*2);
  PathGradientBrush halo(&oval);halo.SetCenterColor(Color(BYTE(210*pulse),125,218,255));
  Color edge(0,125,218,255);INT count=1;halo.SetSurroundColors(&edge,&count);g.FillPath(&halo,&oval);
  Pen horizontal(Color(BYTE(205*pulse),195,240,255),std::max(.7f,radius*.06f));
  g.DrawLine(&horizontal,eye.X-radius*1.6f,eye.Y,eye.X+radius*1.6f,eye.Y);
  Pen vertical(Color(BYTE(160*pulse),215,245,255),std::max(.7f,radius*.05f));
  g.DrawLine(&vertical,eye.X,eye.Y-radius*.9f,eye.X,eye.Y+radius*.9f);
  SolidBrush core(Color(BYTE(255*pulse),245,253,255));float dot=std::max(1.2f,radius*.16f);
  g.FillEllipse(&core,eye.X-dot,eye.Y-dot,dot*2,dot*2);
 }
 g.Restore(saved);
}
void pattern(Graphics& g,RectF box,int kind,Color color,float spacing=24){
 auto saved=g.Save();g.SetClip(box,CombineModeIntersect);Pen p(color,1);SolidBrush b(color);
 if(kind==1)for(float y=box.Y+spacing/2;y<box.GetBottom();y+=spacing)for(float x=box.X+spacing/2;x<box.GetRight();x+=spacing)g.FillEllipse(&b,x,y,1.6f,1.6f);
 if(kind==2||kind==3){for(float y=box.Y+spacing;y<box.GetBottom();y+=spacing)g.DrawLine(&p,box.X,y,box.GetRight(),y);if(kind==2)for(float x=box.X+spacing;x<box.GetRight();x+=spacing)g.DrawLine(&p,x,box.Y,x,box.GetBottom());}
 if(kind==4){for(float y=box.Y;y<box.GetBottom();y+=spacing)g.DrawLine(&p,box.X,y,box.GetRight(),y);for(float x=box.X-box.Height*2;x<box.GetRight()+box.Height*2;x+=spacing*2){g.DrawLine(&p,x,box.Y,x+box.Height*.57735f,box.GetBottom());g.DrawLine(&p,x,box.Y,x-box.Height*.57735f,box.GetBottom());}}
 if(kind==5){float r=spacing*.65f;for(int row=0;row<int(box.Height/(1.732f*r))+2;row++)for(int col=0;col<int(box.Width/(1.5f*r))+2;col++){float x=box.X+col*1.5f*r,y=box.Y+(row+(col%2)*.5f)*1.732f*r;PointF pts[6];for(int k=0;k<6;k++){float a=k*3.14159265f/3;pts[k]={x+r*std::cos(a),y+r*std::sin(a)};}g.DrawPolygon(&p,pts,6);}}
 g.Restore(saved);
}
void scene(Graphics& g,RectF box,int theme,int strength,bool thumbnail){
 const auto& p=palette(theme);SolidBrush base(p.canvas);g.FillRectangle(&base,box);
 if(theme==7&&!current.backgroundImage.empty()){
  if(customImagePath!=current.backgroundImage){
   customImagePath=current.backgroundImage;customImage.reset(Bitmap::FromFile(customImagePath.c_str(),FALSE));
   if(customImage&&customImage->GetLastStatus()!=Ok)customImage.reset();
  }
  cover(g,customImage.get(),box);
  SolidBrush veil(Color(BYTE(255*(100-current.imageOpacity)/100),p.canvas.GetR(),p.canvas.GetG(),p.canvas.GetB()));g.FillRectangle(&veil,box);
 }else if(p.resource==205){
  if(auto* photo=image(205))g.DrawImage(photo,portraitBox(box));
  BYTE alpha=BYTE(thumbnail?80:strength==0?153:strength==1?102:76);
  SolidBrush veil(Color(alpha,p.canvas.GetR(),p.canvas.GetG(),p.canvas.GetB()));g.FillRectangle(&veil,box);
  if(thumbnail)eyeGlints(g,box,1.f);
 }else if(p.resource){
  cover(g,image(p.resource),box);
  BYTE alpha=BYTE(thumbnail?35:strength==0?216:strength==1?183:145);SolidBrush veil(Color(alpha,p.canvas.GetR(),p.canvas.GetG(),p.canvas.GetB()));g.FillRectangle(&veil,box);
  // A soft central pool keeps bonds and labels legible without flattening the atmosphere at the edges.
  if(!thumbnail){GraphicsPath oval;oval.AddEllipse(box.X-box.Width*.18f,box.Y-box.Height*.2f,box.Width*1.36f,box.Height*1.4f);PathGradientBrush light(&oval);light.SetCenterColor(Color(p.darkCanvas?45:72,p.canvas.GetR(),p.canvas.GetG(),p.canvas.GetB()));Color edge(0,p.canvas.GetR(),p.canvas.GetG(),p.canvas.GetB());INT count=1;light.SetSurroundColors(&edge,&count);g.FillRectangle(&light,box);}
 }else if(theme==2){pattern(g,box,3,c(0xb5a38c,35),thumbnail?12.f:28.f);}
}
void save(){
 HKEY key;if(RegCreateKeyExW(HKEY_CURRENT_USER,L"Software\\YoungDraw\\Appearance",0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)return;
 auto number=[&](const wchar_t* name,int value){DWORD n=DWORD(value);RegSetValueExW(key,name,0,REG_DWORD,reinterpret_cast<BYTE*>(&n),4);};
 auto text=[&](const wchar_t* name,const std::wstring& value){RegSetValueExW(key,name,0,REG_SZ,reinterpret_cast<const BYTE*>(value.c_str()),DWORD((value.size()+1)*sizeof(wchar_t)));};
 rememberPreset(current);
 for(size_t i=0;i<presets.size();++i)
  text((L"Preset"+std::to_wstring(i)).c_str(),encodePreset(presets[i]));
 number(L"PresetCount",int(presets.size()));
 number(L"Theme",current.theme);number(L"Pattern",current.pattern);number(L"Intensity",current.intensity);
 number(L"CustomSpacing",current.patternSpacing);number(L"CustomPatternOpacity",current.patternOpacity);number(L"CustomImageOpacity",current.imageOpacity);
 RegSetValueExW(key,L"CustomColors",0,REG_BINARY,reinterpret_cast<const BYTE*>(current.colors.data()),DWORD(sizeof(current.colors)));
 text(L"CustomName",current.customName);text(L"CustomImage",current.backgroundImage);RegCloseKey(key);
}
// The picker is painted as one surface. Native owner-drawn BUTTON children used to
// repaint independently, leaving seams and uneven outlines between adjacent cards.
struct Picker {
 HWND parent=nullptr,window=nullptr;
 bool done=false,accepted=false,tracking=false,keyboardFocus=false;
 int hover=-1,focus=100;
 Settings before;
 std::function<void()> refresh;
};
struct Target {RectF box;int id;};
constexpr float pickerWidth=624.f,pickerHeight=416.f;
std::array<Target,22> targets(){
 std::array<Target,22> result{};
 for(int i=0;i<8;i++)result[i]={{24.f+i*73.f,54.f,65.f,65.f},100+i};
 for(int i=0;i<6;i++)result[8+i]={{24.f+i*97.f,164.f,89.f,36.f},200+i};
 for(int i=0;i<3;i++)result[14+i]={{24.f+i*97.f,244.f,89.f,36.f},300+i};
 result[17]={{24.f,356.f,138.f,38.f},400};
 result[18]={{170.f,356.f,138.f,38.f},401};
 result[19]={{462.f,356.f,138.f,38.f},IDOK};
 result[20]={{316.f,356.f,138.f,38.f},IDCANCEL};
 result[21]={{316.f,244.f,284.f,36.f},402};
 return result;
}
void roundPath(GraphicsPath& path,RectF r,float radius){
 float d=std::min({radius*2,r.Width,r.Height});
 path.AddArc(r.X,r.Y,d,d,180,90);
 path.AddArc(r.GetRight()-d,r.Y,d,d,270,90);
 path.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);
 path.AddArc(r.X,r.GetBottom()-d,d,d,90,90);
 path.CloseFigure();
}
void outline(Graphics& g,RectF r,float radius,Color color,float width){
 GraphicsPath path;roundPath(path,r,radius);
 Pen pen(color,width);pen.SetLineJoin(LineJoinRound);g.DrawPath(&pen,&path);
}
void pickerCard(Graphics& g,const Picker& state,int theme,RectF box){
 const auto& pal=palette(),&look=palette(theme);
 bool selected=current.theme==theme,hot=state.hover==100+theme;
 rounded(g,box,12,look.panel);
 // Clip the entire thumbnail to rounded top corners. No rectangular image
 // can protrude through the antialiased card border.
 GraphicsPath boundary;roundPath(boundary,box,12);
 auto saved=g.Save();g.SetClip(&boundary,CombineModeIntersect);
 RectF picture{box.X+2,box.Y+2,box.Width-4,44.f};
 scene(g,picture,theme,2,true);
 g.Restore(saved);
 label(g,theme==7?L"내 테마":theme==6?L"교수님":look.name,
       {box.X,box.Y+45,box.Width,19},12,look.text,true,true);
 // One crisp outline after painting the contents avoids doubled 1px borders.
 outline(g,{box.X+1.f,box.Y+1.f,box.Width-2.f,box.Height-2.f},11,
     selected?pal.accent:hot?pal.hover:pal.edge,selected?2.4f:1.15f);
 if(selected){
     SolidBrush dot(pal.accent);
     g.FillEllipse(&dot,box.GetRight()-25.f,box.Y+11.f,12.f,12.f);
     Pen ring(look.panel,1.5f);
     g.DrawEllipse(&ring,box.GetRight()-25.f,box.Y+11.f,12.f,12.f);
 }
 if(state.keyboardFocus&&state.focus==100+theme){
     outline(g,{box.X+5.f,box.Y+5.f,box.Width-10.f,box.Height-10.f},
         8,pal.text,1.f);
 }
}
void pickerButton(Graphics& g,const Picker& state,int id,RectF box,
                  const wchar_t* caption,bool selected=false){
 const auto& pal=palette();
 bool hot=state.hover==id;
 Color bg=selected?pal.accent:hot?pal.hover:pal.raised;
 Color ink=selected?pal.onAccent:pal.text;
 rounded(g,box,9,bg);
 outline(g,{box.X+.7f,box.Y+.7f,box.Width-1.4f,box.Height-1.4f},
         8.5f,selected?pal.accent:hot?pal.muted:pal.edge,1.f);
 label(g,caption,{box.X+8.f,box.Y,box.Width-16.f,box.Height},15,ink,selected,true);
 if(state.keyboardFocus&&state.focus==id){
     outline(g,{box.X+4.f,box.Y+4.f,box.Width-8.f,box.Height-8.f},
         6,pal.text,1.f);
 }
}
void drawPicker(Graphics& g,const Picker& state){
 const auto& pal=palette();
 g.Clear(pal.chrome);
 g.SetSmoothingMode(SmoothingModeAntiAlias);
 g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
 g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
 g.SetCompositingQuality(CompositingQualityHighQuality);
 label(g,L"테마 선택",{24,12,130,32},19,pal.text,true);
 label(g,pal.name,{164,12,436,32},15,pal.muted);
 const auto items=targets();
 for(int i=0;i<8;i++)pickerCard(g,state,i,items[size_t(i)].box);
 label(g,L"배경 무늬",{24,132,576,26},15,pal.text,true);
 for(int i=0;i<6;i++)pickerButton(g,state,200+i,items[size_t(8+i)].box,
     patternNames[i],current.pattern==i);
 label(g,L"사진 배경 강도",{24,212,280,26},15,pal.text,true);
 for(int i=0;i<3;i++)pickerButton(g,state,300+i,items[size_t(14+i)].box,
     intensityNames[i],current.theme==7?current.imageOpacity==25+25*i:current.intensity==i);
 label(g,L"내 프리셋",{316,212,284,26},15,pal.text,true);
 pickerButton(g,state,402,items[21].box,(current.customName.substr(0,14)+L"  …").c_str());
 label(g,L"내 테마 편집에서 이름을 바꾸면 새 프리셋으로 저장됩니다.",{24,298,576,30},14,pal.muted);
 pickerButton(g,state,400,items[17].box,L"내 테마 편집");
 pickerButton(g,state,401,items[18].box,L"배경 사진…");
 pickerButton(g,state,IDCANCEL,items[20].box,L"취소");
 pickerButton(g,state,IDOK,items[19].box,L"적용",true);
}
int hitTest(float x,float y){
 const auto items=targets();
 for(const auto& item:items)
     if(x>=item.box.X&&y>=item.box.Y&&
        x<item.box.GetRight()&&y<item.box.GetBottom())return item.id;
 return -1;
}
PointF pointInPicker(HWND hwnd,LPARAM lp){
 RECT rc{};GetClientRect(hwnd,&rc);
 float w=float(std::max(1L,rc.right-rc.left)),h=float(std::max(1L,rc.bottom-rc.top));
 return {GET_X_LPARAM(lp)*pickerWidth/w,GET_Y_LPARAM(lp)*pickerHeight/h};
}
void customize(Picker& state){
 const auto before=current;
 auto hex=[](unsigned color){std::ostringstream s;s<<'#'<<std::hex<<std::setfill('0')<<std::setw(6)<<color;return s.str();};
 const int order[]={9,10,0,1,2,3,4,5,6,7,8};
 const wchar_t* names[]={L"배경",L"캔버스 글자·선",L"상단",L"사이드바",L"버튼",L"마우스를 올린 버튼",L"테두리",L"글자",L"보조 글자",L"강조",L"강조 버튼 글자"};
 std::vector<ui::Field> fields={{L"이름",ui::utf8(current.customName)}};
 for(size_t i=0;i<std::size(order);++i)fields.push_back({names[i],hex(current.colors[size_t(order[i])]),false,{},true});
 fields.push_back(ui::numericField(L"무늬 간격 (px)",current.patternSpacing,8,100,2));
 fields.push_back(ui::numericField(L"무늬 진하기 (%)",current.patternOpacity,0,100,5));
 fields.push_back(ui::numericField(L"사진 진하기 (%)",current.imageOpacity,0,100,5));
 fields.push_back({L"배경 사진",ui::utf8(current.backgroundImage)});
 auto preview=[&](const std::vector<std::string>& values)->std::wstring{
  try{
   Settings next=before;next.theme=7;next.customName=ui::wide(values[0]);
   if(next.customName.empty()||next.customName.size()>40)return L"이름은 1–40자로 입력하세요.";
   for(size_t i=0;i<std::size(order);++i){
    const auto& value=values[i+1];
    if(value.size()!=7||value[0]!='#'||value.find_first_not_of("0123456789abcdefABCDEF",1)!=std::string::npos)return L"색은 #RRGGBB 형식으로 입력하세요.";
    next.colors[size_t(order[i])]=unsigned(std::stoul(value.substr(1),nullptr,16));
   }
   auto number=[&](size_t i,int low,int high){size_t used=0;double n=std::stod(values[i],&used);if(used!=values[i].size()||!std::isfinite(n)||n<low||n>high)throw std::runtime_error("range");return int(std::round(n));};
   next.patternSpacing=number(12,8,100);next.patternOpacity=number(13,0,100);next.imageOpacity=number(14,0,100);
   next.backgroundImage=ui::wide(values[15]);
   if(!next.backgroundImage.empty()&&GetFileAttributesW(next.backgroundImage.c_str())==INVALID_FILE_ATTRIBUTES)return L"배경 사진 파일을 확인하세요.";
   current=std::move(next);resetCache();if(state.refresh)state.refresh();InvalidateRect(state.window,nullptr,FALSE);return {};
  }catch(const std::exception&){return L"간격은 8–100, 진하기는 0–100으로 입력하세요.";}
 };
 if(!ui::form(state.window,L"내 테마",fields,preview,
     {{L"작업 영역",{0,1,2,12,13,14,15}},{L"도구 영역",{3,4,5,6,7,8,9,10,11}}}))current=before;
 else {rememberPreset(before);rememberPreset(current);}
 titlebar(state.window);
 resetCache();if(state.refresh)state.refresh();InvalidateRect(state.window,nullptr,FALSE);
}
void choose(Picker& state,int id){
 if(id==402){
  rememberPreset(current);
  if(presets.empty()){customize(state);return;}
  std::vector<ui::SearchItem> entries;
  for(const auto& preset:presets)entries.push_back({preset.customName,L""});
  auto choice=ui::search(state.window,L"내 프리셋",entries,L"선택");
  if(!choice)return;
  current=presets.at(*choice);
 }
 else if(id>=100&&id<108){rememberPreset(current);current.theme=id-100;}
 else if(id==400){customize(state);return;}
 else if(id==401){
  wchar_t path[32768]{};OPENFILENAMEW file{sizeof(file)};file.hwndOwner=state.window;file.lpstrFile=path;file.nMaxFile=DWORD(std::size(path));
  file.lpstrFilter=L"사진 (PNG, JPEG, BMP)\0*.png;*.jpg;*.jpeg;*.bmp\0\0";file.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
  if(!openFileDialog(file))return;
  std::unique_ptr<Bitmap> candidate(Bitmap::FromFile(path,FALSE));
  if(!candidate||candidate->GetLastStatus()!=Ok){messageBox(state.window,L"사진을 읽을 수 없습니다.",L"배경 사진",MB_OK);return;}
  current.backgroundImage=path;current.theme=7;
 }
 else if(id>=200&&id<206)current.pattern=id-200;
 else if(id>=300&&id<303){current.intensity=id-300;if(current.theme==7)current.imageOpacity=25+25*(id-300);}
 else if(id==IDOK||id==IDCANCEL){
     state.accepted=id==IDOK;state.done=true;return;
 }else return;
 titlebar(state.window);
 resetCache();
 if(state.refresh)state.refresh();
 InvalidateRect(state.window,nullptr,FALSE);
}
LRESULT CALLBACK pickerProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
 auto* state=reinterpret_cast<Picker*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
 if(msg==WM_CREATE){ui::enableButtonHelp();
     state=static_cast<Picker*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
     state->window=hwnd;state->focus=100+current.theme;
     SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(state));
     return 0;
 }
 if(!state)return DefWindowProcW(hwnd,msg,wp,lp);
 switch(msg){
 // Preserve WM_COMMAND dispatch for automation, accessibility adapters and
 // existing theme regression tests even though buttons are painted in one view.
 case WM_COMMAND:{
     int id=LOWORD(wp);
     if((id>=100&&id<108)||(id>=200&&id<206)||
        (id>=300&&id<303)||id==400||id==401||id==402||id==IDOK||id==IDCANCEL){
         state->focus=id;choose(*state,id);
     }
     return 0;
 }
 case WM_ERASEBKGND:return 1; // The full opaque offscreen frame covers the client.
 case WM_PAINT:{
     PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);
     RECT rect{};GetClientRect(hwnd,&rect);
     int w=std::max(1L,rect.right-rect.left),h=std::max(1L,rect.bottom-rect.top);
     Bitmap buffer(w,h,PixelFormat32bppARGB);
     Graphics paint(&buffer);
     paint.ScaleTransform(float(w)/pickerWidth,float(h)/pickerHeight);
     drawPicker(paint,*state);
     paint.Flush(FlushIntentionSync);
     Graphics output(dc);ui::presentPixels(output,buffer);
     EndPaint(hwnd,&ps);
     std::vector<ui::HelpRegion> help;
     for(const auto& target:targets()){
         const int id=target.id;std::wstring text;
         if(id>=100&&id<108){
             const auto& look=palette(id-100);
             text=std::wstring(look.name)+L" · "+look.description+L". 클릭하여 미리 보고 적용으로 저장합니다.";
         }else if(id>=200&&id<206){
             text=std::wstring(patternNames[id-200])+L" 배경 무늬를 미리 봅니다.";
         }else if(id>=300&&id<303){
             text=std::wstring(intensityNames[id-300])+L": 사진 배경의 선명도를 미리 봅니다. 기본 배경과 무늬의 강도는 바뀌지 않습니다.";
         }else if(id==400)text=L"내 테마의 색상·사진·무늬 간격과 진하기를 편집합니다.";
         else if(id==402)text=L"저장한 프리셋을 선택합니다.";
         else if(id==401)text=L"내 테마의 배경 사진을 고릅니다.";
         else if(id==IDOK)text=L"미리 본 테마·배경 무늬·사진 강도를 저장하고 닫습니다.";
         else text=L"이 창을 열기 전의 테마·배경 무늬·사진 강도로 돌아갑니다. Esc로도 취소할 수 있습니다.";
         const auto b=target.box;
         help.push_back({UINT_PTR(id),{LONG(b.X*w/pickerWidth),LONG(b.Y*h/pickerHeight),LONG(b.GetRight()*w/pickerWidth),LONG(b.GetBottom()*h/pickerHeight)},text});
     }
     ui::setRegionHelp(hwnd,help);return 0;
 }
 case WM_MOUSEMOVE:{
     if(!state->tracking){
         TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,hwnd,0};
         TrackMouseEvent(&tracking);state->tracking=true;
     }
     auto point=pointInPicker(hwnd,lp);
     int hover=hitTest(point.X,point.Y);
     if(state->hover!=hover){
         state->hover=hover;InvalidateRect(hwnd,nullptr,FALSE);
     }
     return 0;
 }
 case WM_MOUSELEAVE:
     state->tracking=false;state->hover=-1;InvalidateRect(hwnd,nullptr,FALSE);return 0;
 case WM_SETCURSOR:
     if(LOWORD(lp)==HTCLIENT&&state->hover!=-1){
         SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;
     }
     break;
 case WM_LBUTTONDOWN:{
     SetFocus(hwnd);
     auto point=pointInPicker(hwnd,lp);int id=hitTest(point.X,point.Y);
     if(id!=-1){
         state->focus=id;state->keyboardFocus=false;choose(*state,id);
     }
     return 0;
 }
 case WM_KEYDOWN:{
     if(wp==VK_ESCAPE){choose(*state,IDCANCEL);return 0;}
     if(wp==VK_TAB){
         const auto items=targets();
         int index=0;
         for(size_t i=0;i<items.size();i++)
             if(items[i].id==state->focus){index=int(i);break;}
         index=(index+((GetKeyState(VK_SHIFT)&0x8000)?int(items.size())-1:1))
              %int(items.size());
         state->focus=items[size_t(index)].id;state->keyboardFocus=true;
         InvalidateRect(hwnd,nullptr,FALSE);return 0;
     }
     if(wp==VK_LEFT||wp==VK_RIGHT||wp==VK_UP||wp==VK_DOWN){
         int id=state->focus;
         if(id>=100&&id<108){
             int index=id-100,step=0;
             if(wp==VK_LEFT)step=-1;
             if(wp==VK_RIGHT)step=1;
             if(wp==VK_UP)step=-1;
             if(wp==VK_DOWN)step=1;
             state->focus=100+std::clamp(index+step,0,7);
         }else if(id>=200&&id<206){
             state->focus=200+std::clamp(id-200+
                 ((wp==VK_LEFT||wp==VK_UP)?-1:1),0,5);
         }else if(id>=300&&id<303){
             state->focus=300+std::clamp(id-300+
                 ((wp==VK_LEFT||wp==VK_UP)?-1:1),0,2);
         }
         state->keyboardFocus=true;InvalidateRect(hwnd,nullptr,FALSE);return 0;
     }
     if(wp==VK_RETURN||wp==VK_SPACE){
         choose(*state,state->focus);return 0;
     }
     break;
 }
 case WM_CLOSE:state->done=true;return 0;
 case WM_SIZE:InvalidateRect(hwnd,nullptr,FALSE);return 0;
 }
 return DefWindowProcW(hwnd,msg,wp,lp);
}
}
const Palette& palette(){return palette(current.theme);}const Palette& palette(int index){return index==7?customPalette():themes[std::clamp(index,0,6)];}Settings settings(){return current;}
void load(){
 presets.clear();current=Settings{0,0,1};HKEY key;if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\YoungDraw\\Appearance",0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS){resetCache();return;}
 auto read=[&](const wchar_t* name,int fallback,int low,int high){DWORD value=0,size=4,type=0;if(RegQueryValueExW(key,name,nullptr,&type,reinterpret_cast<BYTE*>(&value),&size)==ERROR_SUCCESS&&type==REG_DWORD&&size==4&&value>=DWORD(low)&&value<=DWORD(high))return int(value);return fallback;};
 auto text=[&](const wchar_t* name,std::wstring fallback){DWORD type=0,size=0;if(RegQueryValueExW(key,name,nullptr,&type,nullptr,&size)!=ERROR_SUCCESS||type!=REG_SZ||size<2||size>65536)return fallback;std::vector<wchar_t> value(size/2+1,0);if(RegQueryValueExW(key,name,nullptr,&type,reinterpret_cast<BYTE*>(value.data()),&size)!=ERROR_SUCCESS)return fallback;return std::wstring(value.data());};
 const int count=read(L"PresetCount",0,0,4096);
 for(int i=0;i<count;++i)readPreset(text((L"Preset"+std::to_wstring(i)).c_str(),L""));
 current.theme=read(L"Theme",0,0,7);current.pattern=read(L"Pattern",0,0,5);current.intensity=read(L"Intensity",1,0,2);
 current.patternSpacing=read(L"CustomSpacing",28,8,100);current.patternOpacity=read(L"CustomPatternOpacity",11,0,100);current.imageOpacity=read(L"CustomImageOpacity",45,0,100);
 DWORD type=0,size=DWORD(sizeof(current.colors));auto colors=current.colors;
 if(RegQueryValueExW(key,L"CustomColors",nullptr,&type,reinterpret_cast<BYTE*>(colors.data()),&size)==ERROR_SUCCESS&&type==REG_BINARY&&size==sizeof(colors)&&std::all_of(colors.begin(),colors.end(),[](unsigned v){return v<=0xffffff;}))current.colors=colors;
 current.customName=text(L"CustomName",L"내 테마");if(current.customName.empty()||current.customName.size()>40)current.customName=L"내 테마";
 current.backgroundImage=text(L"CustomImage",L"");rememberPreset(current);RegCloseKey(key);resetCache();
}
void shutdown(){customImage.reset();customImagePath.clear();cached.reset();for(auto& i:images)i.reset();for(auto& s:streams)if(s){s->Release();s=nullptr;}}
void rounded(Graphics& g,RectF r,float radius,Color color){if(r.Width<=0||r.Height<=0)return;float d=std::min({radius*2,r.Width,r.Height});GraphicsPath p;p.AddArc(r.X,r.Y,d,d,180,90);p.AddArc(r.GetRight()-d,r.Y,d,d,270,90);p.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);p.AddArc(r.X,r.GetBottom()-d,d,d,90,90);p.CloseFigure();SolidBrush b(color);g.FillPath(&b,&p);}
void background(Graphics& g,RectF box){int w=std::max(1,int(box.Width)),h=std::max(1,int(box.Height)),key=current.theme*100+current.pattern*10+current.intensity;if(!cached||cacheW!=w||cacheH!=h||cacheKey!=key){cached=std::make_unique<Bitmap>(w,h,PixelFormat32bppARGB);Graphics bg(cached.get());bg.SetSmoothingMode(SmoothingModeAntiAlias);bg.SetInterpolationMode(InterpolationModeHighQualityBicubic);scene(bg,{0,0,float(w),float(h)},current.theme,current.intensity,false);const auto& p=palette();pattern(bg,{0,0,float(w),float(h)},current.pattern,Color(BYTE(current.theme==7?255*current.patternOpacity/100:p.darkCanvas?24:28),p.canvasInk.GetR(),p.canvasInk.GetG(),p.canvasInk.GetB()),current.theme==7?float(current.patternSpacing):28.f);cacheW=w;cacheH=h;cacheKey=key;}g.DrawImage(cached.get(),box.X,box.Y);
 if(current.theme==6){float phase=float(GetTickCount64()%2400)/2400.f;
  float pulse=.16f+.84f*std::pow(.5f+.5f*std::cos(phase*6.2831853f),12.f);
  eyeGlints(g,box,pulse);
 }
}
Color documentColor(Color color,bool backing){const auto& p=palette();if(backing&&color.GetR()==255&&color.GetG()==255&&color.GetB()==255)return p.canvas;if(color.GetR()==color.GetG()&&color.GetG()==color.GetB()&&color.GetR()<190){BYTE v=color.GetR();if(v<40)return p.canvasInk;if(p.darkCanvas)return c(0xa4b2bf);}if(p.darkCanvas){float luminance=.2126f*color.GetR()+.7152f*color.GetG()+.0722f*color.GetB();if(luminance<155){auto lift=[](BYTE v){return BYTE(v+(255-v)*.35f);};return Color(color.GetA(),lift(color.GetR()),lift(color.GetG()),lift(color.GetB()));}}return color;}
namespace {
struct MenuBrushes {std::map<COLORREF,HBRUSH> values;~MenuBrushes(){for(auto& entry:values)DeleteObject(entry.second);}};
MenuBrushes menuBrushes;
std::set<std::wstring> menuLabels;
std::set<ULONG_PTR> menuData;
void themePopup(HMENU menu){
    auto& brush=menuBrushes.values[palette().panel.ToCOLORREF()];if(!brush)brush=CreateSolidBrush(palette().panel.ToCOLORREF());
    MENUINFO background{sizeof(background)};background.fMask=MIM_BACKGROUND;background.hbrBack=brush;SetMenuInfo(menu,&background);
    for(int i=0;i<GetMenuItemCount(menu);++i){
        wchar_t label[512]{};MENUITEMINFOW item{sizeof(item)};item.fMask=MIIM_FTYPE|MIIM_STRING|MIIM_SUBMENU;item.dwTypeData=label;item.cch=512;
        // A caller-owned menu row has its own data, measurement and painter.
        // Replacing that data with a label breaks icon menus and their width.
        if(!GetMenuItemInfoW(menu,i,TRUE,&item)||item.fType&(MFT_SEPARATOR|MFT_OWNERDRAW))continue;
        auto stored=menuLabels.insert(label).first;auto data=reinterpret_cast<ULONG_PTR>(stored->c_str());menuData.insert(data);
        item.fMask=MIIM_FTYPE|MIIM_DATA;item.fType|=MFT_OWNERDRAW;item.dwItemData=data;SetMenuItemInfoW(menu,i,TRUE,&item);
    }
}
struct NativeColors {ui::DialogColors colors;int theme=settings().theme;unsigned revision=customRevision;};
constexpr UINT_PTR windowThemeId=991;
constexpr auto messageBoxThemeProperty=L"YoungDraw.MessageBoxTheme";
thread_local bool themingMessageBox=false;

LRESULT CALLBACK themedWindow(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR paintClient){
    if(msg==WM_NCDESTROY){
        RemoveWindowSubclass(h,themedWindow,id);
        delete static_cast<NativeColors*>(RemovePropW(h,L"YoungDraw.NativeColors"));
        return DefSubclassProc(h,msg,wp,lp);
    }
    auto* state=static_cast<NativeColors*>(GetPropW(h,L"YoungDraw.NativeColors"));
    if(!state||state->theme!=settings().theme||state->revision!=customRevision){
        auto next=std::make_unique<NativeColors>();
        if(!SetPropW(h,L"YoungDraw.NativeColors",next.get()))return DefSubclassProc(h,msg,wp,lp);
        delete state;
        state=next.release();
    }
    auto& colors=state->colors;
    if(msg==WM_INITMENUPOPUP)themePopup(reinterpret_cast<HMENU>(wp));
    if(msg==WM_MEASUREITEM){auto* item=reinterpret_cast<MEASUREITEMSTRUCT*>(lp);if(item->CtlType==ODT_MENU&&menuData.count(item->itemData)){
        HDC dc=GetDC(h);auto old=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));SIZE size{};auto label=reinterpret_cast<const wchar_t*>(item->itemData);GetTextExtentPoint32W(dc,label,int(wcslen(label)),&size);SelectObject(dc,old);ReleaseDC(h,dc);item->itemWidth=size.cx+56;item->itemHeight=28;return TRUE;
    }}
    if(msg==WM_DRAWITEM){auto* item=reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if(paintClient&&(item->CtlType==ODT_BUTTON||item->CtlType==ODT_LISTBOX)){
            const auto preferred=SendMessageW(h,DM_GETDEFID,0,0);
            const int primary=HIWORD(preferred)==DC_HASDEFID?LOWORD(preferred):IDOK;
            colors.draw(*item,item->CtlID==primary);
            return TRUE;
        }

        if(item->CtlType==ODT_MENU&&menuData.count(item->itemData)){
            const auto& p=palette();bool selected=item->itemState&ODS_SELECTED;SetDCBrushColor(item->hDC,(selected?p.hover:p.panel).ToCOLORREF());FillRect(item->hDC,&item->rcItem,(HBRUSH)GetStockObject(DC_BRUSH));
            SetBkMode(item->hDC,TRANSPARENT);SetTextColor(item->hDC,((item->itemState&ODS_DISABLED)?p.muted:p.text).ToCOLORREF());
            std::wstring label=reinterpret_cast<const wchar_t*>(item->itemData);auto tab=label.find(L'\t');RECT r=item->rcItem;r.left+=20;r.right-=22;auto font=SelectObject(item->hDC,GetStockObject(DEFAULT_GUI_FONT));
            DrawTextW(item->hDC,label.substr(0,tab).c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_LEFT);
            if(tab!=std::wstring::npos)DrawTextW(item->hDC,label.substr(tab+1).c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_RIGHT);
            if(item->itemState&ODS_CHECKED){r=item->rcItem;r.right=r.left+18;DrawTextW(item->hDC,L"✓",-1,&r,DT_SINGLELINE|DT_VCENTER|DT_CENTER);}
            MENUITEMINFOW info{sizeof(info)};info.fMask=MIIM_SUBMENU;GetMenuItemInfoW((HMENU)item->hwndItem,item->itemID,FALSE,&info);if(info.hSubMenu){r=item->rcItem;r.left=r.right-18;DrawTextW(item->hDC,L"›",-1,&r,DT_SINGLELINE|DT_VCENTER);}
            SelectObject(item->hDC,font);return TRUE;
        }
        if(item->CtlType==ODT_TAB&&GetPropW(item->hwndItem,L"YoungDraw.NativeTab")){wchar_t label[128]{};TCITEMW tab{};tab.mask=TCIF_TEXT;tab.pszText=label;tab.cchTextMax=128;TabCtrl_GetItem(item->hwndItem,item->itemID,&tab);SetDCBrushColor(item->hDC,((item->itemState&ODS_SELECTED)?palette().raised:palette().panel).ToCOLORREF());FillRect(item->hDC,&item->rcItem,(HBRUSH)GetStockObject(DC_BRUSH));SetBkMode(item->hDC,TRANSPARENT);SetTextColor(item->hDC,palette().text.ToCOLORREF());auto r=item->rcItem;DrawTextW(item->hDC,label,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_CENTER);return TRUE;}
    }
    if(paintClient){
        // Windows paints a separate system-colored button band in MessageBox.
        // Paint the entire client ourselves; its text, icon and buttons remain
        // native child controls, with their original IDs and dialog behavior.
        if(msg==WM_PAINT&&GetPropW(h,messageBoxThemeProperty)){
            PAINTSTRUCT paint{};HDC dc=BeginPaint(h,&paint);
            FillRect(dc,&paint.rcPaint,colors.panel);EndPaint(h,&paint);return 0;
        }
        if(msg==WM_ERASEBKGND||msg==WM_PRINTCLIENT){
            RECT r{};GetClientRect(h,&r);
            FillRect(reinterpret_cast<HDC>(wp),&r,colors.panel);
            return TRUE;
        }
        if(msg==WM_CTLCOLORDLG)return reinterpret_cast<LRESULT>(colors.panel);
        if(msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORLISTBOX||msg==WM_CTLCOLORBTN)
            return colors.control(msg,reinterpret_cast<HDC>(wp));
    }
    if(msg==WM_NOTIFY){
        auto* notice=reinterpret_cast<NMHDR*>(lp);
        if(notice->code==TTN_SHOW)nativeControl(notice->hwndFrom);
        if(notice->code==NM_CUSTOMDRAW){
            wchar_t kind[32]{};GetClassNameW(notice->hwndFrom,kind,32);
            const auto type=GetWindowLongPtrW(notice->hwndFrom,GWL_STYLE)&BS_TYPEMASK;
            auto* custom=reinterpret_cast<NMCUSTOMDRAW*>(lp);
            if(!_wcsicmp(kind,L"Button")&&(type==BS_PUSHBUTTON||type==BS_DEFPUSHBUTTON)&&custom->dwDrawStage==CDDS_PREPAINT){
                DRAWITEMSTRUCT draw{};
                draw.CtlType=ODT_BUTTON;draw.hwndItem=notice->hwndFrom;
                draw.hDC=custom->hdc;draw.rcItem=custom->rc;draw.itemState=custom->uItemState;
                const auto preferred=SendMessageW(h,DM_GETDEFID,0,0);
                const int primary=HIWORD(preferred)==DC_HASDEFID?LOWORD(preferred):IDOK;
                colors.draw(draw,GetDlgCtrlID(notice->hwndFrom)==primary);
                return CDRF_SKIPDEFAULT;
            }
        }
    }
    return DefSubclassProc(h,msg,wp,lp);
}

bool isDark(Color color){
    return color.GetR()*299+color.GetG()*587+color.GetB()*114<128000;
}

void styleWindow(HWND hwnd,bool paintClient){
    SetWindowSubclass(hwnd,themedWindow,windowThemeId,paintClient);
    const auto& p=palette();
    const BOOL dark=isDark(p.chrome);
    const COLORREF border=p.edge.ToCOLORREF(),caption=p.chrome.ToCOLORREF(),text=p.text.ToCOLORREF();
    DwmSetWindowAttribute(hwnd,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof(dark));
    DwmSetWindowAttribute(hwnd,DWMWA_BORDER_COLOR,&border,sizeof(border));
    DwmSetWindowAttribute(hwnd,DWMWA_CAPTION_COLOR,&caption,sizeof(caption));
    DwmSetWindowAttribute(hwnd,DWMWA_TEXT_COLOR,&text,sizeof(text));
    EnumChildWindows(hwnd,[](HWND child,LPARAM)->BOOL{nativeControl(child);return TRUE;},0);
}

bool isSystemDialog(HWND hwnd){
    wchar_t type[16]{};
    GetClassNameW(hwnd,type,int(std::size(type)));
    return wcscmp(type,L"#32770")==0;
}

BOOL CALLBACK styleShellControl(HWND child,LPARAM){
    wchar_t type[64]{};
    GetClassNameW(child,type,int(std::size(type)));
    if(isSystemDialog(child))SetWindowSubclass(child,themedWindow,windowThemeId,TRUE);
    const auto& p=palette();
    if(!_wcsicmp(type,WC_LISTVIEWW)){
        ListView_SetBkColor(child,p.raised.ToCOLORREF());
        ListView_SetTextBkColor(child,p.raised.ToCOLORREF());
        ListView_SetTextColor(child,p.text.ToCOLORREF());
    }else if(!_wcsicmp(type,WC_TREEVIEWW)){
        TreeView_SetBkColor(child,p.raised.ToCOLORREF());
        TreeView_SetTextColor(child,p.text.ToCOLORREF());
    }
    return TRUE;
}

void styleNativeDialog(HWND root){
    if(!isSystemDialog(root))return;
    if(!GetWindowSubclass(root,themedWindow,windowThemeId,nullptr))styleWindow(root,true);
    EnumChildWindows(root,styleShellControl,0);
    if(themingMessageBox){
        SetPropW(root,messageBoxThemeProperty,reinterpret_cast<HANDLE>(1));
        EnumChildWindows(root,[](HWND child,LPARAM)->BOOL{
            wchar_t type[32]{};GetClassNameW(child,type,32);
            const auto style=GetWindowLongPtrW(child,GWL_STYLE),button=style&BS_TYPEMASK;
            if(!_wcsicmp(type,L"Button")&&(button==BS_PUSHBUTTON||button==BS_DEFPUSHBUTTON)){
                SendMessageW(child,BM_SETSTYLE,BS_OWNERDRAW,TRUE);
                InvalidateRect(child,nullptr,TRUE);
            }
            return TRUE;
        },0);
        InvalidateRect(root,nullptr,TRUE);
    }
}

// Keep Windows' file navigation, validation and keyboard behavior. Some shell
// dialogs build their controls after initialization, just before activation.
class NativeDialogTheme {
    bool previousMessageBox=themingMessageBox;
    static LRESULT CALLBACK observe(int code,WPARAM wp,LPARAM lp){
        if(code>=0){
            const auto& event=*reinterpret_cast<const CWPRETSTRUCT*>(lp);
            if((event.message==WM_INITDIALOG||event.message==WM_SHOWWINDOW)&&isSystemDialog(event.hwnd))
                styleNativeDialog(GetAncestor(event.hwnd,GA_ROOT));
        }
        return CallNextHookEx(nullptr,code,wp,lp);
    }
    static LRESULT CALLBACK activate(int code,WPARAM wp,LPARAM lp){
        if(code==HCBT_ACTIVATE)styleNativeDialog(reinterpret_cast<HWND>(wp));
        return CallNextHookEx(nullptr,code,wp,lp);
    }
    HHOOK initHook=SetWindowsHookExW(WH_CALLWNDPROCRET,observe,nullptr,GetCurrentThreadId());
    HHOOK activationHook=SetWindowsHookExW(WH_CBT,activate,nullptr,GetCurrentThreadId());
public:
    explicit NativeDialogTheme(bool messageBox=false){themingMessageBox=messageBox;}
    ~NativeDialogTheme(){
        themingMessageBox=previousMessageBox;
        if(activationHook)UnhookWindowsHookEx(activationHook);
        if(initHook)UnhookWindowsHookEx(initHook);
    }
};
}
void nativeControl(HWND h){
    if(!IsWindow(h))return;
    wchar_t cls[80]{};
    GetClassNameW(h,cls,int(std::size(cls)));
    const auto& p=palette();
    if(!_wcsicmp(cls,TOOLTIPS_CLASSW)){
        const auto theme=reinterpret_cast<HANDLE>(INT_PTR(settings().theme+1));
        constexpr auto tooltipTheme=L"YoungDraw.TooltipTheme";
        if(GetPropW(h,tooltipTheme)==theme)return;
        SetPropW(h,tooltipTheme,theme);
        SetWindowTheme(h,L"",L"");
        SendMessageW(h,TTM_SETTIPBKCOLOR,p.raised.ToCOLORREF(),0);
        SendMessageW(h,TTM_SETTIPTEXTCOLOR,p.text.ToCOLORREF(),0);
    }else if(!_wcsicmp(cls,PROGRESS_CLASSW)){
        SetWindowTheme(h,L"",L"");
        SendMessageW(h,PBM_SETBKCOLOR,0,p.raised.ToCOLORREF());
        SendMessageW(h,PBM_SETBARCOLOR,0,p.accent.ToCOLORREF());
    }else if(!_wcsicmp(cls,L"Edit")||!_wcsicmp(cls,L"ListBox")||!_wcsicmp(cls,L"ComboLBox")||
        !_wcsicmp(cls,L"ComboBox")||!_wcsicmp(cls,WC_LISTVIEWW)||!_wcsicmp(cls,WC_TREEVIEWW)){
        SetWindowTheme(h,isDark(p.panel)?L"DarkMode_Explorer":L"Explorer",nullptr);
    }else if(!_wcsicmp(cls,WC_TABCONTROLW)&&!(GetWindowLongPtrW(h,GWL_STYLE)&TCS_OWNERDRAWFIXED)){
        SetPropW(h,L"YoungDraw.NativeTab",(HANDLE)1);
        SetWindowTheme(h,L"",L"");
        SetWindowLongPtrW(h,GWL_STYLE,GetWindowLongPtrW(h,GWL_STYLE)|TCS_OWNERDRAWFIXED);
    }
}
void titlebar(HWND hwnd){
    auto instance=GetModuleHandleW(nullptr);
    static const auto largeIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));
    static const auto smallIcon=LoadImageW(instance,MAKEINTRESOURCEW(101),IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED);
    if(largeIcon)SendMessageW(hwnd,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(largeIcon));
    if(smallIcon)SendMessageW(hwnd,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(smallIcon));
    styleWindow(hwnd,false);
}
void dialog(HWND hwnd){
    titlebar(hwnd);
    SetWindowSubclass(hwnd,themedWindow,windowThemeId,TRUE);
}
int messageBox(HWND owner,const wchar_t* text,const wchar_t* caption,UINT type){
    NativeDialogTheme theme(true);
    return MessageBoxW(owner,text,caption,type);
}
BOOL openFileDialog(OPENFILENAMEW& options){
    NativeDialogTheme theme;
    return GetOpenFileNameW(&options);
}
BOOL saveFileDialog(OPENFILENAMEW& options){
    NativeDialogTheme theme;
    return GetSaveFileNameW(&options);
}
HRESULT showFileDialog(HWND owner,IFileDialog& dialog){
    NativeDialogTheme theme;
    return dialog.Show(owner);
}
void picker(HWND parent,const std::function<void()>& refresh){auto previousPresets=presets;Picker p;p.parent=parent;p.before=current;p.refresh=refresh;WNDCLASSW wc{};wc.lpfnWndProc=pickerProc;wc.hInstance=GetModuleHandleW(nullptr);wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.lpszClassName=L"YoungDrawAppearance";RegisterClassW(&wc);RECT r{0,0,624,416};AdjustWindowRectEx(&r,WS_CAPTION|WS_SYSMENU,FALSE,0);RECT parentRect{};GetWindowRect(parent,&parentRect);int width=r.right-r.left,height=r.bottom-r.top;HMONITOR monitor=MonitorFromWindow(parent,MONITOR_DEFAULTTONEAREST);MONITORINFO info{sizeof(info)};GetMonitorInfoW(monitor,&info);int x=std::clamp(int(parentRect.left+(parentRect.right-parentRect.left-width)/2),int(info.rcWork.left),std::max(int(info.rcWork.left),int(info.rcWork.right)-width));int y=std::clamp(int(parentRect.top+(parentRect.bottom-parentRect.top-height)/2),int(info.rcWork.top),std::max(int(info.rcWork.top),int(info.rcWork.bottom)-height));HWND hwnd=CreateWindowExW(0,wc.lpszClassName,L"YoungDraw · 배경과 테마",WS_CAPTION|WS_SYSMENU|WS_CLIPCHILDREN,x,y,width,height,parent,nullptr,wc.hInstance,&p);if(!hwnd)return;titlebar(hwnd);EnableWindow(parent,FALSE);ShowWindow(hwnd,SW_SHOW);SetFocus(hwnd);MSG msg{};bool quit=false;while(!p.done){BOOL result=GetMessageW(&msg,nullptr,0,0);if(result<=0){quit=result==0;break;}TranslateMessage(&msg);DispatchMessageW(&msg);}if(p.accepted)save();else {current=p.before;presets=std::move(previousPresets);}resetCache();EnableWindow(parent,TRUE);DestroyWindow(hwnd);SetActiveWindow(parent);refresh();if(quit)PostQuitMessage(int(msg.wParam));}
}
