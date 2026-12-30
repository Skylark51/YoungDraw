#include "drawing_geometry.h"
#include "cdxml.h"
#include "plot_data.h"
#include "figure_tools.h"
#include "scene.h"
#include "ligand_spatial.h"
#include <windows.h>
#include <xmllite.h>
#include <shlwapi.h>
#include <wrl/client.h>
#include <map>
#include <set>
#include <sstream>
#include <iomanip>
#include <stdexcept>
#include <regex>
#include <functional>
using Microsoft::WRL::ComPtr;
namespace yd {
namespace {
struct X {std::string tag,text;std::map<std::string,std::string> a;std::vector<X> c;};
std::string u8(const wchar_t* p){int n=WideCharToMultiByte(CP_UTF8,0,p,-1,nullptr,0,nullptr,nullptr);std::string s(n,0);WideCharToMultiByte(CP_UTF8,0,p,-1,s.data(),n,nullptr,nullptr);s.pop_back();return s;}
std::string get(const X& x,std::string k,std::string def=""){auto i=x.a.find(k);return i==x.a.end()?def:i->second;}
double number(std::string s,double def=0){if(s.empty())return def;size_t n;double v=std::stod(s,&n);if(n!=s.size()||!std::isfinite(v)||std::abs(v)>1e8)throw std::runtime_error("Invalid numeric XML value");return v;}
int integer(std::string s,int def=0){double v=number(s,def);if(v!=std::floor(v))throw std::runtime_error("Invalid integer XML value");return int(v);}
std::string num(double v){std::ostringstream s;s.imbue(std::locale::classic());s<<std::setprecision(10)<<v;return s.str();}
std::vector<double> nums(std::string s){std::istringstream in(s);in.imbue(std::locale::classic());double v;std::vector<double> out;while(in>>v){if(!std::isfinite(v)||std::abs(v)>1e8)throw std::runtime_error("Invalid coordinate");out.push_back(v);}if(!in.eof())throw std::runtime_error("Invalid numeric list");return out;}
std::vector<Vec> points(std::string s){auto v=nums(s);if(v.size()%2)throw std::runtime_error("Odd coordinate list");std::vector<Vec> out;for(size_t i=0;i<v.size();i+=2)out.push_back({v[i],v[i+1]});return out;}
Vec pos(const X& x,std::string key="p"){auto v=nums(get(x,key));if(v.size()<2)throw std::runtime_error("Missing position: "+x.tag);return {v[0],v[1]};}
std::string point(Vec p){return num(p.x)+" "+num(p.y);}
std::string plist(const std::vector<Vec>& v){std::string s;for(auto p:v)s+=(s.empty()?"":" ")+point(p);return s;}
std::string ilist(const std::vector<int>& v){std::string s;for(int n:v)s+=(s.empty()?"":" ")+num(n);return s;}
std::vector<int> ids(std::string s){std::vector<int> v;for(double n:nums(s)){if(n<=0||n!=std::floor(n))throw std::runtime_error("Invalid id");v.push_back(int(n));}return v;}
std::string esc(std::string s){std::string o;for(char c:s)switch(c){case '&':o+="&amp;";break;case '<':o+="&lt;";break;case '>':o+="&gt;";break;case '"':o+="&quot;";break;case '\n':o+="&#10;";break;case '\r':o+="&#13;";break;case '\t':o+="&#9;";break;default:o+=c;}return o;}
std::string xml(const X& x){std::string s="<"+x.tag;for(auto& a:x.a)s+=" "+a.first+"=\""+esc(a.second)+"\"";if(x.c.empty()&&x.text.empty())return s+"/>";s+='>';s+=esc(x.text);for(auto& c:x.c)s+=xml(c);return s+"</"+x.tag+">";}
X node(std::string tag,std::map<std::string,std::string> a={}){return {tag,"",std::move(a),{}};}
X parse(std::string input){
 if(input.size()>64*1024*1024)throw std::runtime_error("XML limit: 64 MB");auto dt=input.find("<!DOCTYPE");if(dt!=std::string::npos){auto end=input.find('>',dt);static std::regex known(R"(<!DOCTYPE\s+CDXML\s+SYSTEM\s+["'][^<>\[\]"\']+["']\s*>)");if(end==std::string::npos||!std::regex_match(input.substr(dt,end-dt+1),known))throw std::runtime_error("Custom DTDs and entities are prohibited");input.erase(dt,end-dt+1);}
 ComPtr<IStream> stream;stream.Attach(SHCreateMemStream((const BYTE*)input.data(),UINT(input.size())));ComPtr<IXmlReader> r;if(!stream||FAILED(CreateXmlReader(__uuidof(IXmlReader),(void**)r.GetAddressOf(),nullptr)))throw std::runtime_error("Cannot create XML reader");r->SetProperty(XmlReaderProperty_DtdProcessing,DtdProcessing_Prohibit);r->SetProperty(XmlReaderProperty_MaxElementDepth,64);r->SetInput(stream.Get());
 X root;std::vector<X*> stack;bool found=false;int count=0;XmlNodeType type;HRESULT hr;
 while((hr=r->Read(&type))==S_OK){const wchar_t* p=nullptr;if(type==XmlNodeType_Element){if(++count>200000)throw std::runtime_error("XML element limit");r->GetQualifiedName(&p,nullptr);X x=node(u8(p));if(r->MoveToFirstAttribute()==S_OK){do{r->GetQualifiedName(&p,nullptr);std::string k=u8(p);r->GetValue(&p,nullptr);x.a[k]=u8(p);}while(r->MoveToNextAttribute()==S_OK);r->MoveToElement();}X* target;if(stack.empty()){if(found)throw std::runtime_error("Multiple roots");root=std::move(x);target=&root;found=true;}else{stack.back()->c.push_back(std::move(x));target=&stack.back()->c.back();}if(!r->IsEmptyElement())stack.push_back(target);}
 else if(type==XmlNodeType_EndElement){if(stack.empty())throw std::runtime_error("Bad XML nesting");stack.pop_back();}
 else if(type==XmlNodeType_Text||type==XmlNodeType_CDATA||type==XmlNodeType_Whitespace){r->GetValue(&p,nullptr);std::string s=u8(p);if(!stack.empty()&&(stack.back()->tag=="s"||s.find_first_not_of(" \r\n\t")!=std::string::npos))stack.back()->text+=s;}}
 if(FAILED(hr)||!found||!stack.empty())throw std::runtime_error("Malformed XML");return root;
}
std::string flatten(const X& x){std::string s=x.text;for(auto& c:x.c)s+=flatten(c);return s;}
std::string hash(const X& x){uint64_t h=1469598103934665603ULL;for(unsigned char c:xml(x)){h^=c;h*=1099511628211ULL;}std::ostringstream s;s<<std::hex<<h;return s.str();}
std::string hexColor(double r,double g,double b){char s[8];sprintf_s(s,"#%02x%02x%02x",int(std::clamp(r,0.,1.)*255+.5),int(std::clamp(g,0.,1.)*255+.5),int(std::clamp(b,0.,1.)*255+.5));return s;}
std::string validColor(std::string s){static std::regex pattern("#[0-9a-fA-F]{6}");if(!std::regex_match(s,pattern))throw std::runtime_error("Use #RRGGBB colors");return s;}
void putStyle(X& x,const Style& s){x.a["BondLength"]=num(s.bondLength);x.a["LineWidth"]=num(s.lineWidth);x.a["BoldWidth"]=num(s.boldWidth);x.a["MarginWidth"]=num(s.margin);x.a["HashSpacing"]=num(s.hashSpacing);x.a["BondSpacing"]=num(s.bondSpacing*100);x.a["LabelSize"]=num(s.fontSize);x.a["LabelFace"]=num(s.labelFace);}
Style readStyle(const X& x,Style s={14.4,.6,2,1.6,2.5,.18,10,0}){s.bondLength=number(get(x,"BondLength"),s.bondLength);s.lineWidth=number(get(x,"LineWidth"),s.lineWidth);s.boldWidth=number(get(x,"BoldWidth"),s.boldWidth);s.margin=number(get(x,"MarginWidth"),s.margin);s.hashSpacing=number(get(x,"HashSpacing"),s.hashSpacing);s.bondSpacing=number(get(x,"BondSpacing"),s.bondSpacing*100)/100;s.fontSize=number(get(x,"LabelSize"),s.fontSize);s.labelFace=integer(get(x,"LabelFace"),s.labelFace)&3;if(s.bondLength<=0||s.lineWidth<=0||s.hashSpacing<=0||s.fontSize<=0)throw std::runtime_error("Invalid drawing style");return s;}
void validate(Document& d){std::set<int> seen;for(int id:d.allIds()){if(id<=0||!seen.insert(id).second)throw std::runtime_error("Duplicate object id");d.nextId=std::max(d.nextId,id+1);}for(auto& g:d.groups){if(g.id<=0||!seen.insert(g.id).second)throw std::runtime_error("Duplicate group id");d.nextId=std::max(d.nextId,g.id+1);}for(auto& b:d.bonds)if(!d.atom(b.a)||!d.atom(b.b)||b.a==b.b)throw std::runtime_error("Invalid bond reference");auto refs=[&](const std::vector<int>& v,int owner){for(int id:v)if(!seen.count(id)||id==owner)throw std::runtime_error("Invalid member reference");};for(auto& r:d.reactions){for(auto& s:r.slots)refs(s.members,r.id);for(auto& l:r.links)refs(l.members,r.id);}for(auto& p:d.plots)for(auto& s:p.states){refs(s.above,p.id);refs(s.below,p.id);}for(auto& g:d.groups)refs(g.members,g.id);}
template<class T> void putOverride(X& x,const char* key,const std::optional<T>& value){
    if(value)x.a[key]=num(*value);
}
std::optional<double> readOverride(const X& x,const char* key){
    if(get(x,key).empty())return {};
    return number(get(x,key));
}
X nativeTree(const Document& d){X root=node("YoungDraw",{{"Version","3"},{"bondGeometryVersion",num(d.bondGeometryVersion)},{"imagesLocked",num(d.imagesLocked)},{"graphsLocked",num(d.graphsLocked)},{"mechanismsLocked",num(d.mechanismsLocked)}});putStyle(root,d.style);if(d.style.labelFont!="Arial")root.a["labelFontFamily"]=d.style.labelFont;
 if(d.figureWidthPt>0&&d.figureHeightPt>0){root.a["figureWidthPt"]=num(d.figureWidthPt);root.a["figureHeightPt"]=num(d.figureHeightPt);}
 if(!d.imagesVisible)root.a["imagesVisible"]="0";
 if(!d.graphsVisible)root.a["graphsVisible"]="0";
 if(!d.showMolecularAnnotations)root.a["showMolecularAnnotations"]="0";
 for(auto& a:d.atoms){X x=node("atom",{{"id",num(a.id)},{"p",point(a.p)},{"e",num(a.element)},{"q",num(a.charge)},{"iso",num(a.isotope)},{"h",num(a.explicitH)},{"radical",num(a.radical)},{"label",a.label},{"protect",num(a.protect)},{"offset",point(a.labelOffset)},{"annotationOffset",point(a.annotationOffset)},{"drawingScale",num(a.drawingScale)},{"annotationManual",num(a.annotationManual)},{"color",a.color}});putOverride(x,"depth",a.depth);putOverride(x,"mullikenSpin",a.mullikenSpin);putOverride(x,"partialCharge",a.partialCharge.value);if(!a.partialCharge.color.empty())x.a["partialChargeColor"]=a.partialCharge.color;if(!a.mullikenSpinColor.empty())x.a["mullikenSpinColor"]=a.mullikenSpinColor;putOverride(x,"labelAlignment",a.labelAlignment);x.a["labelAdjustment"]=point(a.labelAdjustment);putOverride(x,"labelSize",a.labelSize);putOverride(x,"labelMargin",a.labelMargin);putOverride(x,"labelFace",a.labelFace);if(!a.labelFont.empty())x.a["labelFont"]=a.labelFont;for(auto& r:a.labelRuns)x.c.push_back(node("run",{{"text",r.text},{"color",r.color},{"font",r.font},{"size",num(r.size)},{"face",num(r.face)}}));root.c.push_back(x);}
 for(auto& b:d.bonds){X x=node("bond",{{"id",num(b.id)},{"a",num(b.a)},{"b",num(b.b)},{"kind",num(int(b.kind))},{"side",num(b.doubleSide)},{"customOrder",b.customOrder},{"customDisplay",b.customDisplay},{"drawingScale",num(b.drawingScale)},{"color",b.color}});if(b.zOrder)x.a["zOrder"]=num(*b.zOrder);if(!b.depthColor.empty())x.a["depthColor"]=b.depthColor;if(!b.depthRearColor.empty())x.a["depthRearColor"]=b.depthRearColor;
     putOverride(x,"lineWidth",b.lineWidth);putOverride(x,"boldWidth",b.boldWidth);
     putOverride(x,"hashSpacing",b.hashSpacing);putOverride(x,"doubleGap",b.doubleGap);
     putOverride(x,"mayerOrder",b.mayerOrder.value);if(!b.mayerOrder.color.empty())x.a["mayerOrderColor"]=b.mayerOrder.color;
     root.c.push_back(std::move(x));}
 for(const auto& entry:d.measurements)if(d.validMeasurement(entry))
     root.c.push_back(node("measurement",{{"kind",entry.kind==MeasurementKind::Distance?"distance":"angle"},
         {"anchors",ilist(entry.anchors)},{"value",num(*entry.label.value)},{"color",entry.label.color}}));
 for(auto& o:d.objects){X x=node("object",{{"id",num(o.id)},{"kind",num(int(o.kind))},{"points",plist(o.points)},{"text",o.text},{"color",o.color},{"width",num(o.width)},{"size",num(o.fontSize)},{"font",o.font},{"dash",num(o.dash)},{"head",num(o.head)},{"sourceAtom",num(o.sourceAtom)},{"targetAtom",num(o.targetAtom)},{"sourceBond",num(o.sourceBond)},{"targetBond",num(o.targetBond)},{"sourceBondT",num(o.sourceBondT)},{"targetBondT",num(o.targetBondT)},{"autoRoute",num(o.autoRoute)},{"face",num(o.face)},{"closed",num(o.closed)},{"filled",num(o.filled)},{"image",o.imageHex},{"mime",o.mime},{"centerText",num(o.centerText)},{"cross",num(o.cross.enabled)},{"crossWidth",num(o.cross.width)},{"crossSize",num(o.cross.size)},{"crossColor",o.cross.color}});if(o.textAlignment>=0)x.a["textAlignment"]=num(o.textAlignment);if(o.panelLabel)x.a["panelLabel"]="1";for(auto& r:o.runs)x.c.push_back(node("run",{{"text",r.text},{"color",r.color},{"font",r.font},{"size",num(r.size)},{"face",num(r.face)}}));root.c.push_back(x);}
 for(auto& r:d.reactions){X x=node("reaction",{{"id",num(r.id)},{"p",point(r.p)},{"spacing",num(r.spacing)},{"slotWidth",num(r.slotWidth)},{"slotHeight",num(r.slotHeight)},{"type",num(r.arrowType)},{"cyclic",num(r.cyclic)},{"unit",r.unit},{"energySymbol",r.energySymbol},{"centerLabel",r.centerLabel},{"captionFontSize",num(r.captionFontSize)},{"cycleRadius",num(r.cycleRadius)},{"hiddenArrows",ilist(r.hiddenArrows)},{"arrowTypes",ilist(r.arrowTypes)},{"cycleStages",ilist(r.cycleStages)},{"textColor",r.textColor},{"wrapColumns",num(r.wrapColumns)},{"vertical",num(r.vertical)},{"rowGap",num(r.rowGap)},{"manualConnections",num(r.manualConnections)},{"fixedFrames",num(r.fixedFrames)},{"circularMerge",num(r.circularMerge)},{"arrowLength",num(r.arrowLength)}});if(!r.fontFamily.empty())x.a["captionFontFamily"]=r.fontFamily;if(r.arrowWidth>0)x.a["arrowWidth"]=num(r.arrowWidth);for(auto& l:r.links)x.c.push_back(node("link",{{"from",num(l.from)},{"to",num(l.to)},{"members",ilist(l.members)},{"bend",num(l.bend)},{"name",l.name},{"structureSpace",num(l.structureSpace)}}));for(auto p:r.slotGrid)x.c.push_back(node("frame",{{"p",point(p)}}));for(auto& m:r.crosses)x.c.push_back(node("cross",{{"index",num(m.index)},{"enabled",num(m.enabled)},{"width",num(m.width)},{"size",num(m.size)},{"color",m.color}}));for(auto& c:r.captionColors)x.c.push_back(node("captionColor",{{"role",num(c.role)},{"index",num(c.index)},{"color",c.color}}));for(auto& s:r.slots)x.c.push_back(node("slot",{{"label",s.label},{"members",ilist(s.members)},{"energy",s.energy},{"startsRow",num(s.startsRow)}}));for(size_t i=0;i<r.above.size();i++)x.c.push_back(node("step",{{"above",r.above[i]},{"below",i<r.below.size()?r.below[i]:""}}));root.c.push_back(x);}
 for(auto& p:d.plots){X x=node("plot",{{"id",num(p.id)},{"p",point(p.p)},{"width",num(p.width)},{"height",num(p.height)},{"title",p.title},{"unit",p.unit},{"mode",num(p.mode)},{"values",num(p.showValues)},{"xLabel",p.xLabel},{"yLabel",p.yLabel},{"xColor",p.xColor},{"yColor",p.yColor},{"valueGap",num(p.valueGap)},{"yAxisWidth",num(p.yAxisWidth)},{"yTitleGap",num(p.yTitleGap)},{"xAxisWidth",num(p.xAxisWidth)},{"curveWidth",num(p.curveWidth)},{"structureInkScale",num(p.structureInkScale)},{"stateFontSize",num(p.stateFontSize)},{"legendFontSize",num(p.legendFontSize)},{"legendVisibility",num(p.legendVisibility)},{"legendFace",num(p.legendFace)},{"legendFontFamily",p.legendFontFamily},{"fontFamily",p.fontFamily},{"fontFace",num(p.fontFace)},{"waveWidth",num(p.waveWidth)},{"waveGap",num(p.waveGap)},{"fixedValueFontSize",num(p.fixedValueFontSize)},{"yTickStep",num(p.yTickStep)},{"yMin",p.yMin?num(*p.yMin):""},{"yMax",p.yMax?num(*p.yMax):""},{"axisFontSize",num(p.axisFontSize)},{"tickFontSize",num(p.tickFontSize)},{"valueFontSize",num(p.valueFontSize)},{"energyLabelFontSize",num(p.energyLabelFontSize)},{"axisScale",num(p.axisScale)},{"thinLines",num(p.thinLines)},{"connectGaps",num(p.connectGaps)},{"boldLevels",num(p.boldLevels)},{"showXAxis",num(p.showXAxis)},{"showYAxis",num(p.showYAxis)},{"showYTicks",num(p.showYTicks)},{"energyAtTop",num(p.energyAtTop)},{"shortYAxis",num(p.shortYAxis)},{"stackFunctionals",num(p.stackFunctionals)},{"comparisonColumn",num(p.referencePath)},{"yUnitParenthetical",num(p.yUnitParenthetical)},{"legendOffset",point(p.legendOffset)},{"energySymbol",p.energySymbol},{"inkScale",num(p.inkScale)}});for(const auto& crossing:p.crossings)x.c.push_back(node("crossing",{{"label",crossing.label},{"segment",num(crossing.segment)},{"firstPath",num(crossing.firstPath)},{"secondPath",num(crossing.secondPath)},{"position",num(crossing.position)},{"energy",num(crossing.energy)},{"labelOffset",crossing.labelOffset?point(*crossing.labelOffset):""},{"leaderWidth",num(crossing.leaderWidth)}}));for(auto& stage:p.stages)x.c.push_back(node("mechanismStage",{{"label",stage.label},{"start",num(stage.start)},{"end",num(stage.end)},{"fontSize",num(stage.fontSize)},{"arrowWidth",num(stage.arrowWidth)},{"arrowHeadSize",num(stage.arrowHeadSize)},{"captionBelow",num(stage.captionBelow)},{"offset",point(stage.offset)},{"row",num(stage.row)},{"levelRange",num(stage.levelRange)}}));if(p.source){x.a["sourcePath"]=p.source->path;x.a["sourceTable"]=p.source->table;x.a["sourceUnit"]=p.source->unit;x.a["sourceQuantity"]=p.source->quantity;x.a["referenceState"]=p.source->referenceState;x.a["referencePath"]=p.source->referencePath;}
 if(p.profileStyle)x.a["profileStyle"]="1";
 for(auto& s:p.states){X state=node("state",{{"label",s.label},{"energy",num(s.energy)},{"above",ilist(s.above)},{"below",ilist(s.below)},{"marker",num(s.marker)},{"position",s.position?num(*s.position):""},{"labelPlacement",num(s.labelPlacement)},{"labelPath",num(s.labelPath)},{"labelOffset",point(s.labelOffset)},{"transitionState",num(s.transitionState)},{"breakAfter",num(s.breakAfter)},{"breakPosition",num(s.breakPosition)},{"breakOmit",num(s.breakOmit)},{"breakUpperScale",num(s.breakUpperScale)},{"breakStyle",num(s.breakStyle)},{"breakLow",s.breakLow?num(*s.breakLow):""},{"breakHigh",s.breakHigh?num(*s.breakHigh):""},{"breakScale",num(s.breakScale)},{"breakPath",num(s.breakPath)},{"gapFrom",num(s.gapFrom)},{"gapPath",num(s.gapPath)},{"gapOffset",point(s.gapOffset)},{"gapLabel",s.gapLabel},{"gapFontFamily",s.gapStyle.fontFamily},{"gapFontSize",num(s.gapStyle.fontSize)},{"gapFontFace",num(s.gapStyle.face)},{"gapColor",s.gapStyle.color},{"photoPath",num(s.photoPath)}});
     for(bool above:{true,false}){
         const auto& border=above?s.aboveBorder:s.belowBorder;
         if(border.enabled||border.color!="#000000"||border.padding!=8||border.width!=1)
             state.c.push_back(node("structureBorder",{{"above",num(above)},{"enabled",num(border.enabled)},
                 {"color",border.color},{"padding",num(border.padding)},{"width",num(border.width)}}));
     }
     x.c.push_back(std::move(state));
 }for(auto& s:p.series){std::string mask;for(bool bit:s.present)mask+=bit?'1':'0';std::string levelColors,segmentColors;for(auto& c:s.levelColors)levelColors+=(levelColors.empty()?"":" ")+(c.empty()?"auto":c);for(auto& c:s.segmentColors)segmentColors+=(segmentColors.empty()?"":" ")+(c.empty()?"auto":c);std::string v;for(double n:s.values)v+=(v.empty()?"":" ")+num(n);x.c.push_back(node("series",{{"name",s.name},{"color",s.color},{"data",v},{"dash",num(s.dash)},{"width",num(s.width)},{"marker",num(s.marker)},{"markerSize",num(s.markerSize)},{"present",mask},{"levelColors",levelColors},{"segmentColors",segmentColors},{"sharedStart",num(s.sharedStart)}}));
   if(s.branchSource>=0){x.c.back().a["branchSource"]=num(s.branchSource);x.c.back().a["branchState"]=num(s.branchState);}
   for(size_t i=0;i<s.valueLabels.size();++i)if(!s.valueLabels[i].empty())
     x.c.back().c.push_back(node("valueLabel",{{"index",num(i)},{"text",s.valueLabels[i]}}));
 }
 if(p.xAxisHeadLength>0)x.a["xAxisHeadLength"]=num(p.xAxisHeadLength);
 if(p.xAxisHeadWidth>0)x.a["xAxisHeadWidth"]=num(p.xAxisHeadWidth);
 if(p.yAxisHeadLength>0)x.a["yAxisHeadLength"]=num(p.yAxisHeadLength);
 if(p.yAxisHeadWidth>0)x.a["yAxisHeadWidth"]=num(p.yAxisHeadWidth);
 root.c.push_back(x);}
 for(auto& w:d.importWarnings)root.c.push_back(node("warning",{{"text",w}}));for(auto& g:d.groups)root.c.push_back(node("group",{{"id",num(g.id)},{"members",ilist(g.members)},{"figurePanel",num(g.figurePanel)}}));if(!d.sourceXml.empty()){X x=node("source",{{"owned",ilist(std::vector<int>(d.sourceOwned.begin(),d.sourceOwned.end()))},{"groups",ilist(std::vector<int>(d.sourceGroups.begin(),d.sourceGroups.end()))}});x.text=d.sourceXml;root.c.push_back(x);}return root;
}
Document readNative(const X& root){if(root.tag!="YoungDraw"||(get(root,"Version")!="2"&&get(root,"Version")!="3"))throw std::runtime_error("Unsupported YoungDraw project version");Document d;d.figureWidthPt=number(get(root,"figureWidthPt"));d.figureHeightPt=number(get(root,"figureHeightPt"));if(d.figureWidthPt||d.figureHeightPt)tocFigure(d,d.figureWidthPt,d.figureHeightPt);d.style=readStyle(root);d.style.labelFont=get(root,"labelFontFamily","Arial");d.bondGeometryVersion=integer(get(root,"bondGeometryVersion"));d.imagesLocked=integer(get(root,"imagesLocked"))!=0;d.graphsLocked=integer(get(root,"graphsLocked"))!=0;d.mechanismsLocked=integer(get(root,"mechanismsLocked"))!=0;d.imagesVisible=integer(get(root,"imagesVisible"),1)!=0;d.graphsVisible=integer(get(root,"graphsVisible"),1)!=0;
 d.showMolecularAnnotations=integer(get(root,"showMolecularAnnotations"),1)!=0;
 for(auto& x:root.c){int id=integer(get(x,"id"));if(x.tag=="atom"){Atom a;a.id=id;a.labelFont=get(x,"labelFont");a.p=pos(x);a.element=integer(get(x,"e"));if(a.element<1||a.element>118)throw std::runtime_error("Invalid element");a.charge=integer(get(x,"q"));a.isotope=integer(get(x,"iso"));a.explicitH=integer(get(x,"h"),-1);a.radical=integer(get(x,"radical"));a.label=get(x,"label");a.protect=integer(get(x,"protect"))!=0;a.color=validColor(get(x,"color","#000000"));if(x.a.count("offset"))a.labelOffset=pos(x,"offset");if(x.a.count("annotationOffset"))a.annotationOffset=pos(x,"annotationOffset");a.drawingScale=number(get(x,"drawingScale"),1);if(a.drawingScale<=0||a.drawingScale>10000)throw std::runtime_error("Invalid atom scale");a.depth=readOverride(x,"depth");a.annotationManual=integer(get(x,"annotationManual"))!=0;if(x.a.count("mullikenSpin"))a.mullikenSpin=number(get(x,"mullikenSpin"));a.partialCharge.value=readOverride(x,"partialCharge");if(x.a.count("partialChargeColor"))a.partialCharge.color=validColor(get(x,"partialChargeColor"));if(x.a.count("mullikenSpinColor"))a.mullikenSpinColor=validColor(get(x,"mullikenSpinColor"));a.labelAlignment=readOverride(x,"labelAlignment");if(a.labelAlignment&&(*a.labelAlignment<0||*a.labelAlignment>1))throw std::runtime_error("Invalid label alignment");if(x.a.count("labelAdjustment"))a.labelAdjustment=pos(x,"labelAdjustment");a.labelSize=readOverride(x,"labelSize");a.labelMargin=readOverride(x,"labelMargin");if(x.a.count("labelFace"))a.labelFace=integer(get(x,"labelFace"))&3;for(auto& r:x.c)a.labelRuns.push_back({get(r,"text"),validColor(get(r,"color","#000000")),get(r,"font","Arial"),number(get(r,"size"),10),integer(get(r,"face"))});d.atoms.push_back(a);}
 else if(x.tag=="bond"){int k=integer(get(x,"kind"));if(k<0||k>int(BondKind::PartialTriple))throw std::runtime_error("Invalid bond kind");d.bonds.push_back({id,integer(get(x,"a")),integer(get(x,"b")),BondKind(k),integer(get(x,"side")),get(x,"customOrder"),get(x,"customDisplay"),validColor(get(x,"color","#000000")),number(get(x,"drawingScale"),1)});auto& b=d.bonds.back();if(x.a.count("zOrder"))b.zOrder=integer(get(x,"zOrder"));if(x.a.count("depthColor"))b.depthColor=validColor(get(x,"depthColor"));if(x.a.count("depthRearColor"))b.depthRearColor=validColor(get(x,"depthRearColor"));b.lineWidth=readOverride(x,"lineWidth");b.boldWidth=readOverride(x,"boldWidth");b.hashSpacing=readOverride(x,"hashSpacing");b.doubleGap=readOverride(x,"doubleGap");b.mayerOrder.value=readOverride(x,"mayerOrder");if(x.a.count("mayerOrderColor"))b.mayerOrder.color=validColor(get(x,"mayerOrderColor"));if(b.drawingScale<=0||b.drawingScale>10000)throw std::runtime_error("Invalid bond scale");}
 else if(x.tag=="object"){Object o;o.id=id;int k=integer(get(x,"kind"));if(k<0||k>int(ObjectKind::Image))throw std::runtime_error("Invalid object kind");o.kind=ObjectKind(k);o.points=points(get(x,"points"));if((o.kind==ObjectKind::Text&&o.points.empty())||(o.kind!=ObjectKind::Text&&o.points.size()<2)||(o.kind==ObjectKind::Curve&&(o.points.size()<4||(o.points.size()-1)%3)))throw std::runtime_error("Invalid object geometry");o.text=get(x,"text");o.color=validColor(get(x,"color","#000000"));o.width=number(get(x,"width"),.6);o.fontSize=number(get(x,"size"),10);o.font=get(x,"font","Arial");o.dash=integer(get(x,"dash"));o.head=integer(get(x,"head"));o.sourceAtom=integer(get(x,"sourceAtom"));o.targetAtom=integer(get(x,"targetAtom"));o.sourceBond=integer(get(x,"sourceBond"));o.targetBond=integer(get(x,"targetBond"));o.sourceBondT=std::clamp(number(get(x,"sourceBondT"),.5),0.,1.);o.targetBondT=std::clamp(number(get(x,"targetBondT"),.5),0.,1.);o.autoRoute=integer(get(x,"autoRoute"))!=0;o.face=integer(get(x,"face"));o.closed=integer(get(x,"closed"))!=0;o.filled=integer(get(x,"filled"))!=0;o.imageHex=get(x,"image");o.mime=get(x,"mime","image/png");o.panelLabel=integer(get(x,"panelLabel"))!=0;o.centerText=integer(get(x,"centerText"))!=0;o.textAlignment=integer(get(x,"textAlignment","-1"));if(o.textAlignment< -1||o.textAlignment>3)throw std::runtime_error("Invalid text alignment");o.cross.enabled=integer(get(x,"cross"))!=0;o.cross.width=number(get(x,"crossWidth"),4);o.cross.size=number(get(x,"crossSize"),14);o.cross.color=validColor(get(x,"crossColor","#ff0000"));if(o.cross.width<=0||o.cross.width>30||o.cross.size<2||o.cross.size>200)throw std::runtime_error("Invalid arrow cross");for(auto& r:x.c)o.runs.push_back({get(r,"text"),validColor(get(r,"color","#000000")),get(r,"font","Arial"),number(get(r,"size"),10),integer(get(r,"face"))});d.objects.push_back(o);}
 else if(x.tag=="reaction"){Reaction r;r.id=id;r.p=pos(x);r.spacing=number(get(x,"spacing"),120);r.slotWidth=number(get(x,"slotWidth"),64);r.slotHeight=number(get(x,"slotHeight"),65);r.arrowType=integer(get(x,"type"));r.cyclic=integer(get(x,"cyclic"))!=0;r.unit=get(x,"unit","kcal mol^{-1}");r.energySymbol=get(x,"energySymbol");r.centerLabel=get(x,"centerLabel");for(double value:nums(get(x,"arrowTypes"))){if(value!=std::floor(value)||value< -1||value>2||r.arrowTypes.size()>=100)throw std::runtime_error("Invalid connection style");r.arrowTypes.push_back(int(value));}for(double value:nums(get(x,"cycleStages"))){if(value!=std::floor(value)||value<0||value>=40)throw std::runtime_error("Invalid cycle stage");r.cycleStages.push_back(int(value));}r.fontFamily=get(x,"captionFontFamily");r.arrowWidth=number(get(x,"arrowWidth"));if(r.arrowWidth<0||r.arrowWidth>10)throw std::runtime_error("Invalid mechanism arrow width");r.captionFontSize=number(get(x,"captionFontSize"));r.cycleRadius=number(get(x,"cycleRadius"));for(double arrow:nums(get(x,"hiddenArrows"))){if(arrow<0||arrow>=100||arrow!=std::floor(arrow))throw std::runtime_error("Invalid cycle arrow");r.hiddenArrows.push_back(int(arrow));}if(!std::isfinite(r.captionFontSize)||r.captionFontSize<0||r.captionFontSize>100||!std::isfinite(r.cycleRadius)||r.cycleRadius<0||r.cycleRadius>1e7)throw std::runtime_error("Invalid cycle geometry");r.textColor=get(x,"textColor");r.wrapColumns=integer(get(x,"wrapColumns"));r.vertical=integer(get(x,"vertical"))!=0;r.rowGap=number(get(x,"rowGap"),100);r.manualConnections=integer(get(x,"manualConnections"))!=0;r.fixedFrames=integer(get(x,"fixedFrames"))!=0;r.circularMerge=integer(get(x,"circularMerge"))!=0;r.arrowLength=number(get(x,"arrowLength"));if(!std::isfinite(r.arrowLength)||r.arrowLength<0||r.arrowLength>10000)throw std::runtime_error("Invalid arrow length");if(r.wrapColumns<0||r.wrapColumns>40||!std::isfinite(r.rowGap)||r.rowGap<0||r.rowGap>4000)throw std::runtime_error("Invalid mechanism row layout");for(auto& s:x.c){if(s.tag=="link")r.links.push_back({integer(get(s,"from")),integer(get(s,"to")),ids(get(s,"members")),number(get(s,"bend")),get(s,"name"),integer(get(s,"structureSpace"))!=0});if(s.tag=="frame")r.slotGrid.push_back(pos(s));if(s.tag=="cross"){ArrowCross m;m.index=integer(get(s,"index"));m.enabled=integer(get(s,"enabled"))!=0;m.width=number(get(s,"width"),4);m.size=number(get(s,"size"),14);m.color=validColor(get(s,"color","#ff0000"));if(m.index<0||m.index>=100||m.width<=0||m.width>30||m.size<2||m.size>200)throw std::runtime_error("Invalid arrow cross");r.crosses.push_back(m);}if(s.tag=="captionColor")r.captionColors.push_back({integer(get(s,"role")),integer(get(s,"index")),get(s,"color")});if(s.tag=="slot")r.slots.push_back({get(s,"label"),ids(get(s,"members")),get(s,"energy"),integer(get(s,"startsRow"))!=0});if(s.tag=="step"){r.above.push_back(get(s,"above"));r.below.push_back(get(s,"below"));}}if(r.spacing<40||r.slots.size()>40)throw std::runtime_error("Invalid reaction geometry");if(r.explicitConnections()&&r.slotGrid.size()!=r.slots.size())throw std::runtime_error("Invalid reaction frames");for(auto l:r.links)if(!std::isfinite(l.bend)||std::abs(l.bend)>2||l.from<-1||l.to<0||(l.from>=0&&size_t(l.from)>=r.slots.size())||size_t(l.to)>=r.slots.size()||l.from==l.to)throw std::runtime_error("Invalid reaction link");{std::set<int> ring;for(int stage:r.cycleStages)if(stage<0||size_t(stage)>=r.slots.size()||!ring.insert(stage).second)throw std::runtime_error("Invalid cycle backbone");if(!r.cycleStages.empty()&&(!r.explicitConnections()||r.cycleStages.size()<2))throw std::runtime_error("Invalid cycle backbone");}d.reactions.push_back(r);}
 else if(x.tag=="plot"){EnergyPlot p;p.id=id;p.p=pos(x);p.width=number(get(x,"width"),320);p.height=number(get(x,"height"),155);p.title=get(x,"title");p.unit=get(x,"unit");if(p.title=="반응 좌표")p.title="Reaction coordinate";p.xLabel=get(x,"xLabel","Reaction coordinate");p.yLabel=get(x,"yLabel","Energy");p.xColor=validColor(get(x,"xColor","#000000"));p.yColor=validColor(get(x,"yColor","#000000"));if(p.xLabel=="반응 좌표")p.xLabel="Reaction coordinate";if(p.yLabel=="에너지")p.yLabel="Energy";if(!get(x,"yMin").empty())p.yMin=number(get(x,"yMin"));if(!get(x,"yMax").empty())p.yMax=number(get(x,"yMax"));
 p.yTitleGap=number(get(x,"yTitleGap"),0);if(!std::isfinite(p.yTitleGap)||p.yTitleGap<0||p.yTitleGap>300)throw std::runtime_error("Invalid Y-axis title gap");
  p.profileStyle=integer(get(x,"profileStyle"),0)!=0;
  p.fontFamily=get(x,"fontFamily","Arial");p.fontFace=integer(get(x,"fontFace"),-1);
  p.legendVisibility=integer(get(x,"legendVisibility"),0);p.legendFace=integer(get(x,"legendFace"),-1);
  p.legendFontFamily=get(x,"legendFontFamily");
  if(p.legendVisibility<0||p.legendVisibility>2||p.legendFace< -1||p.legendFace>3)throw std::runtime_error("Invalid legend style");
  p.legendFontSize=number(get(x,"legendFontSize"),0);p.waveWidth=number(get(x,"waveWidth"),0);p.waveGap=number(get(x,"waveGap"),-1);
  p.fixedValueFontSize=integer(get(x,"fixedValueFontSize"),0)!=0;p.stateFontSize=number(get(x,"stateFontSize"),0);p.xAxisWidth=number(get(x,"xAxisWidth"),0);p.curveWidth=number(get(x,"curveWidth"),0);p.structureInkScale=number(get(x,"structureInkScale"),1);
  p.xAxisHeadLength=number(get(x,"xAxisHeadLength"),0);p.xAxisHeadWidth=number(get(x,"xAxisHeadWidth"),0);
  p.yAxisHeadLength=number(get(x,"yAxisHeadLength"),0);p.yAxisHeadWidth=number(get(x,"yAxisHeadWidth"),0);
  for(double width:{p.xAxisWidth,p.curveWidth})if(!std::isfinite(width)||width<0||width>100)throw std::runtime_error("Invalid plot line width");
  if(!std::isfinite(p.structureInkScale)||p.structureInkScale<.25||p.structureInkScale>4)throw std::runtime_error("Invalid structure ink scale");
  if(!get(x,"sourceTable").empty()){EnergySource source;source.path=get(x,"sourcePath");source.table=get(x,"sourceTable");source.unit=get(x,"sourceUnit");source.quantity=get(x,"sourceQuantity");source.referenceState=get(x,"referenceState");source.referencePath=get(x,"referencePath");if((source.quantity!="ΔE"&&source.quantity!="ΔG")||(source.unit!="Hartree"&&source.unit!="kcal/mol"&&source.unit!="kJ/mol"))throw std::runtime_error("Invalid source energy metadata");readEnergySourceTable(source.table);p.source=std::move(source);}
  p.inkScale=number(get(x,"inkScale"),1);p.energySymbol=get(x,"energySymbol");p.showXAxis=integer(get(x,"showXAxis"),1)!=0;p.showYAxis=integer(get(x,"showYAxis"),1)!=0;p.showYTicks=integer(get(x,"showYTicks"),1)!=0;p.shortYAxis=integer(get(x,"shortYAxis"),0)!=0;p.stackFunctionals=integer(get(x,"stackFunctionals"),0)!=0;p.referencePath=std::max(0,integer(get(x,"comparisonColumn"),0));p.energyAtTop=integer(get(x,"energyAtTop"),0)!=0;p.yUnitParenthetical=integer(get(x,"yUnitParenthetical"),0)!=0;
 auto legend=nums(get(x,"legendOffset","0 0"));if(legend.size()!=2||!std::isfinite(legend[0])||!std::isfinite(legend[1])||std::abs(legend[0])>10000||std::abs(legend[1])>10000)throw std::runtime_error("Invalid legend offset");p.legendOffset={legend[0],legend[1]};
 p.connectGaps=integer(get(x,"connectGaps"),0)!=0;p.thinLines=integer(get(x,"thinLines"),0)!=0;p.boldLevels=integer(get(x,"boldLevels"),0)!=0;
 p.axisScale=number(get(x,"axisScale"),1);if(p.axisScale<.5||p.axisScale>3)throw std::runtime_error("Invalid axis scale");p.axisFontSize=number(get(x,"axisFontSize"),0);p.tickFontSize=number(get(x,"tickFontSize"),0);p.valueFontSize=number(get(x,"valueFontSize"),0);p.energyLabelFontSize=number(get(x,"energyLabelFontSize"),0);
 for(double font:{p.axisFontSize,p.tickFontSize,p.valueFontSize,p.energyLabelFontSize,p.stateFontSize,p.legendFontSize})if(!std::isfinite(font)||(font!=0&&(font<4||font>72)))throw std::runtime_error("Invalid plot font size");
 if(p.yMin&&p.yMax&&*p.yMin>=*p.yMax)throw std::runtime_error("Invalid y-axis range");p.valueGap=number(get(x,"valueGap"),0);p.yAxisWidth=number(get(x,"yAxisWidth"),0);p.yTickStep=number(get(x,"yTickStep"),0);if(!std::isfinite(p.yTickStep)||p.yTickStep<0||(p.yTickStep>0&&p.yTickStep<1e-9)||p.yTickStep>1e9)throw std::runtime_error("Invalid y-axis tick interval");p.mode=integer(get(x,"mode"));p.showValues=integer(get(x,"values"),1)!=0;for(auto& s:x.c){if(s.tag=="crossing"){
     EnergyCrossing crossing{get(s,"label"),integer(get(s,"segment"),-1),integer(get(s,"firstPath"),-1),integer(get(s,"secondPath"),-1),number(get(s,"position"),0),number(get(s,"energy"))};
     if(!get(s,"labelOffset").empty())crossing.labelOffset=pos(s,"labelOffset");
     crossing.leaderWidth=number(get(s,"leaderWidth"),crossing.leaderWidth);
     p.crossings.push_back(std::move(crossing));
 }if(s.tag=="mechanismStage"){MechanismStage stage{get(s,"label"),number(get(s,"start")),number(get(s,"end")),number(get(s,"fontSize"),0)};stage.arrowWidth=number(get(s,"arrowWidth"),0);stage.arrowHeadSize=number(get(s,"arrowHeadSize"),0);stage.captionBelow=integer(get(s,"captionBelow"))!=0;stage.row=integer(get(s,"row"));stage.levelRange=integer(get(s,"levelRange"))!=0;if(!get(s,"offset").empty())stage.offset=pos(s,"offset");if(stage.row<0||stage.row>20||!std::isfinite(stage.offset.x)||!std::isfinite(stage.offset.y)||std::abs(stage.offset.x)>4000||std::abs(stage.offset.y)>4000)throw std::runtime_error("Invalid mechanism stage placement");for(auto value:{std::make_pair(stage.arrowWidth,maxStageArrowWidth),std::make_pair(stage.arrowHeadSize,40.)})if(!std::isfinite(value.first)||value.first<0||value.first>value.second||(value.first>0&&value.first<.1))throw std::runtime_error("Invalid stage arrow style");if(!std::isfinite(stage.fontSize)||(stage.fontSize!=0&&(stage.fontSize<4||stage.fontSize>72)))throw std::runtime_error("Invalid mechanism stage font size");if(stage.label.empty()||!std::isfinite(stage.start)||!std::isfinite(stage.end)||stage.start<0||stage.end>100||stage.end-stage.start<1||p.stages.size()>=100)throw std::runtime_error("Invalid mechanism stage range");p.stages.push_back(stage);}if(s.tag=="state"){
     p.states.push_back({get(s,"label"),number(get(s,"energy")),ids(get(s,"above")),ids(get(s,"below")),integer(get(s,"marker"),-1),readOverride(s,"position")});auto& state=p.states.back();
     for(const auto& frame:s.c)if(frame.tag=="structureBorder"){
         const int above=integer(get(frame,"above"),-1);
         if(above<0||above>1)throw std::runtime_error("Invalid structure border side");
         auto& border=above?state.aboveBorder:state.belowBorder;
         border.enabled=integer(get(frame,"enabled"))!=0;
         border.color=validColor(get(frame,"color","#000000"));
         border.padding=number(get(frame,"padding"),8);border.width=number(get(frame,"width"),1);
     }
     state.labelPlacement=integer(get(s,"labelPlacement"));state.labelPath=integer(get(s,"labelPath"));
     auto readOffset=[&](const char* key,const char* fallback){auto v=nums(get(s,key,fallback));if(v.size()!=2)throw std::runtime_error("Invalid annotation offset");return Vec{v[0],v[1]};};
     state.labelOffset=readOffset("labelOffset","0 0");state.transitionState=integer(get(s,"transitionState"))!=0;
     state.breakAfter=integer(get(s,"breakAfter"))!=0;state.breakPosition=number(get(s,"breakPosition"),.5);state.breakScale=number(get(s,"breakScale"),1);state.breakPath=integer(get(s,"breakPath"),0);state.breakOmit=number(get(s,"breakOmit"),0);state.breakUpperScale=number(get(s,"breakUpperScale"),1);state.breakStyle=integer(get(s,"breakStyle"),0);state.breakLow=readOverride(s,"breakLow");state.breakHigh=readOverride(s,"breakHigh");
     state.gapFrom=integer(get(s,"gapFrom"),-1);state.gapPath=integer(get(s,"gapPath"));state.gapOffset=readOffset("gapOffset","-24 0");state.gapLabel=get(s,"gapLabel");state.gapStyle.fontFamily=get(s,"gapFontFamily");state.gapStyle.fontSize=number(get(s,"gapFontSize"));state.gapStyle.face=integer(get(s,"gapFontFace"),-1);state.gapStyle.color=validColor(get(s,"gapColor","#000000"));state.photoPath=integer(get(s,"photoPath"),-1);
 }if(s.tag=="series"){p.series.push_back({get(s,"name"),validColor(get(s,"color","#167d9a")),nums(get(s,"data")),integer(get(s,"dash")),number(get(s,"width"),1.1),integer(get(s,"marker")),number(get(s,"markerSize"),2.5)});auto& path=p.series.back();path.sharedStart=integer(get(s,"sharedStart"),0)!=0;path.branchSource=integer(get(s,"branchSource"),-1);path.branchState=integer(get(s,"branchState"),-1);for(auto entry:{std::make_pair("levelColors",&path.levelColors),std::make_pair("segmentColors",&path.segmentColors)}){std::istringstream input(get(s,entry.first));std::string color;while(input>>color){if(entry.second->size()>=100)throw std::runtime_error("Too many graph colors");entry.second->push_back(color=="auto"?"":validColor(color));}}for(const auto& label:s.c)if(label.tag=="valueLabel"){
   const int index=integer(get(label,"index"),-1);const auto value=get(label,"text");
   if(index<0||index>=100||size_t(index)>=path.values.size()||value.size()>256||!validEnergyGridValue(value))throw std::runtime_error("Invalid energy value label");
   path.valueLabels.resize(std::max(path.valueLabels.size(),size_t(index)+1));path.valueLabels[index]=value;
 }for(char bit:get(s,"present")){if(bit!='0'&&bit!='1')throw std::runtime_error("Invalid energy presence mask");path.present.push_back(bit=='1');}}}for(auto& path:p.series)if(path.name.rfind("경로 ",0)==0)path.name="Path "+path.name.substr(std::string("경로 ").size());if(p.width<80||p.height<80||p.states.size()>100)throw std::runtime_error("Invalid graph geometry");for(auto& st:p.states)if(st.marker<-1||st.marker>4)throw std::runtime_error("Invalid stage marker");for(auto& s:p.series)if(s.values.size()!=p.states.size()||(!s.present.empty()&&s.present.size()!=s.values.size())||s.marker<0||s.marker>4||s.markerSize<.1||s.markerSize>20)throw std::runtime_error("Invalid pathway data or markers");if(p.mode<0||p.mode>independentEnergyLevels)throw std::runtime_error("Invalid graph mode");double lastPosition=-1;
 for(size_t i=0;i<p.states.size();++i){double at=plotStateFraction(p,i);if(at<0||at>1||at<=lastPosition)throw std::runtime_error("Invalid energy state position");lastPosition=at;}
 validateEnergyCrossings(p);validateEnergyAnnotations(p);d.plots.push_back(p);}
 else if(x.tag=="measurement"){
     const auto kind=get(x,"kind");
     if(kind!="distance"&&kind!="angle")throw std::runtime_error("Invalid measurement type");
     const auto ink=get(x,"color");
     d.measurements.push_back({kind=="distance"?MeasurementKind::Distance:MeasurementKind::Angle,
         ids(get(x,"anchors")),{readOverride(x,"value"),ink.empty()?std::string():validColor(ink)}});
 }
 else if(x.tag=="warning")d.importWarnings.push_back(get(x,"text"));else if(x.tag=="group")d.groups.push_back({id,ids(get(x,"members")),integer(get(x,"figurePanel"))!=0});else if(x.tag=="source"){d.sourceXml=x.text;auto v=ids(get(x,"owned"));d.sourceOwned.insert(v.begin(),v.end());auto gs=ids(get(x,"groups"));d.sourceGroups.insert(gs.begin(),gs.end());}}
 for(const auto& entry:d.measurements)if(!d.validMeasurement(entry))throw std::runtime_error("Invalid measurement");
 validate(d);return d;
}
}
std::string toNative(const Document& d){return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"+xml(nativeTree(d));}
Document fromNative(const std::string& s){return readNative(parse(s));}
Document fromCdxml(const std::string& input){X root=parse(input);if(root.tag=="YoungDraw")return readNative(root);if(root.tag!="CDXML")throw std::runtime_error("Not a CDXML document");std::string own,expected;root.c.erase(std::remove_if(root.c.begin(),root.c.end(),[&](const X& x){if(x.tag=="annotation"&&get(x,"Keyword")=="YoungDraw.State"){own=get(x,"Content");expected=get(x,"Checksum");return true;}return false;}),root.c.end());if(!own.empty()&&hash(root)==expected)return fromNative(own);
 Document d;d.bondGeometryVersion=0;d.style=readStyle(root);d.sourceXml=xml(root);if(!own.empty())d.importWarnings.push_back("External edits detected; imported visible CDXML without stale smart metadata");std::map<int,std::string> colors{{0,"#000000"},{1,"#ffffff"}},fonts{{3,"Arial"}};int ci=2;for(auto& x:root.c){if(x.tag=="colortable")for(auto& c:x.c)colors[ci++]=hexColor(number(get(c,"r")),number(get(c,"g")),number(get(c,"b")));if(x.tag=="fonttable")for(auto& f:x.c)fonts[integer(get(f,"id"))]=get(f,"name","Arial");}if(auto font=fonts.find(integer(get(root,"LabelFont"),3));font!=fonts.end())d.style.labelFont=font->second;auto color=[&](const X& x){int id=integer(get(x,"color"));return colors.count(id)?colors[id]:"#000000";};
 std::set<int> seen;std::function<void(const X&)> scan=[&](const X& x){if(x.a.count("id")&&x.tag!="font"&&x.tag!="objecttag"){int id=integer(get(x,"id"));if(id<=0||!seen.insert(id).second)throw std::runtime_error("Duplicate CDXML id");d.nextId=std::max(d.nextId,id+1);}for(auto& c:x.c)scan(c);};scan(root);
 std::function<void(const X&,const Style&)> visit=[&](const X& x,const Style& parentStyle){
 const bool styleScope=x.tag=="page"||x.tag=="group"||x.tag=="fragment"||x.tag=="n"||x.tag=="b";
 const Style localStyle=styleScope?readStyle(x,parentStyle):parentStyle;int id=integer(get(x,"id"));
 if(x.tag=="objecttag")return; // Retain source metadata without rendering it as canvas content.
 if(x.tag=="n"){if(!x.a.count("p")){d.importWarnings.push_back("Coordinate-less atom retained in source XML");return;}Atom a;a.id=id?id:d.nextId++;a.color=color(x);a.p=pos(x);a.element=integer(get(x,"Element"),6);if(a.element<1||a.element>118)a.element=6;a.charge=integer(get(x,"Charge"));a.isotope=integer(get(x,"Isotope"));a.explicitH=integer(get(x,"NumHydrogens"),-1);a.radical=get(x,"Radical")=="Doublet"?2:get(x,"Radical")=="Singlet"?1:get(x,"Radical")=="Triplet"?3:integer(get(x,"Radical"));a.preserveStyle(localStyle,d.style);for(auto& t:x.c)if(t.tag=="t"){a.label=flatten(t);a.labelOffset=(t.a.count("BoundingBox")?pos(t,"BoundingBox"):pos(t)-Vec{0,localStyle.fontSize*.91})-a.p;for(auto& r:t.c)if(r.tag=="s"){int font=integer(get(r,"font"),3);a.labelRuns.push_back({flatten(r),color(r),fonts.count(font)?fonts[font]:"Arial",number(get(r,"size"),localStyle.fontSize),integer(get(r,"face"))});}}d.atoms.push_back(a);if(id)d.sourceOwned.insert(id);return;}
 if(x.tag=="b"){Bond b;b.id=id?id:d.nextId++;b.color=color(x);b.a=integer(get(x,"B"));b.b=integer(get(x,"E"));auto ord=get(x,"Order","1"),display=get(x,"Display","Solid");b.kind=ord=="2"?BondKind::Double:ord=="3"?BondKind::Triple:ord=="1.5"?BondKind::Aromatic:ord=="2.5"?BondKind::PartialTriple:ord=="dative"?BondKind::Dative:BondKind::Single;if(display=="WedgeBegin"||display=="WedgeEnd")b.kind=BondKind::Wedge;else if(display=="WedgedHashBegin"||display=="WedgedHashEnd")b.kind=BondKind::Hash;else if(display=="Dash")b.kind=BondKind::Dash;else if(display=="Dot")b.kind=BondKind::Dot;else if(display=="Bold"){if(ord=="2"){b.kind=BondKind::Double;b.customDisplay="Bold";}else b.kind=BondKind::Bold;}else if(display=="Wavy")b.kind=BondKind::Wavy;if(ord!="1"&&ord!="2"&&ord!="3"&&ord!="1.5"&&ord!="2.5"&&ord!="dative"){b.customOrder=ord;d.importWarnings.push_back("Bond order "+ord+" retained; preview uses a simple bond");}if(display!="Solid"&&display!="WedgeBegin"&&display!="WedgeEnd"&&display!="WedgedHashBegin"&&display!="WedgedHashEnd"&&display!="Dash"&&display!="Dot"&&display!="Bold"&&display!="Wavy"){b.customDisplay=display;d.importWarnings.push_back("Bond display "+display+" retained; preview is approximate");}if(ord=="dative"&&display=="Solid")b.customDisplay="Solid";if(display=="WedgeEnd"||display=="WedgedHashEnd")std::swap(b.a,b.b);auto side=get(x,"DoublePosition");b.doubleSide=side=="Left"?1:side=="Right"?-1:0;if(x.a.count("Z"))b.zOrder=integer(get(x,"Z"));b.preserveStyle(localStyle,d.style);d.bonds.push_back(b);if(id)d.sourceOwned.insert(id);return;}
 if(x.tag=="t"){Object o;o.centerText=false;o.face=0;o.id=id?id:d.nextId++;o.kind=ObjectKind::Text;o.fontSize=number(get(root,"CaptionSize"),d.style.fontSize);o.text=flatten(x);o.points={x.a.count("BoundingBox")?pos(x,"BoundingBox"):pos(x)-Vec{0,o.fontSize*.91}};o.color=color(x);for(auto& s:x.c)if(s.tag=="s"){double size=number(get(s,"size"),o.fontSize);int f=integer(get(s,"font"),3);o.runs.push_back({flatten(s),color(s),fonts.count(f)?fonts[f]:"Arial",size,integer(get(s,"face"))});o.fontSize=std::max(o.fontSize,size);}d.objects.push_back(o);if(id)d.sourceOwned.insert(id);return;}
 if((x.tag=="graphic"||x.tag=="arrow"||x.tag=="curve"||x.tag=="embeddedobject")&&!x.a.count("SupersededBy")){Object o;o.id=id?id:d.nextId++;o.width=number(get(x,"LineWidth"),d.style.lineWidth);o.color=color(x);o.filled=get(x,"FillType")=="Solid"||get(x,"OvalType").find("Solid")!=std::string::npos||get(x,"RectangleType").find("Solid")!=std::string::npos;bool supported=true;
 if(x.tag=="embeddedobject"){o.kind=ObjectKind::Image;o.points=points(get(x,"BoundingBox"));for(auto pair:std::vector<std::pair<std::string,std::string>>{{"PNG","image/png"},{"JPEG","image/jpeg"},{"GIF","image/gif"},{"BMP","image/bmp"},{"TIFF","image/tiff"}})if(x.a.count(pair.first)){o.imageHex=get(x,pair.first);o.mime=pair.second;break;}supported=!o.imageHex.empty();}
 else if(x.tag=="curve"){o.kind=ObjectKind::Curve;o.points=points(get(x,"CurvePoints"));if(o.points.size()%3==0&&o.points.size()>=6){o.points.erase(o.points.begin());o.points.pop_back();}supported=o.points.size()>=4&&(o.points.size()-1)%3==0;auto head=get(x,"ArrowheadHead",get(x,"ArrowHeadHead"));o.head=head=="Full"?1:head.find("Half")!=std::string::npos?2:0;if(o.head==1&&get(x,"ArrowHeadTail",get(x,"ArrowheadTail"))=="Full")o.head=3;o.dash=get(x,"CurveType").find("Dash")!=std::string::npos?1:0;o.closed=get(x,"Closed")=="yes"||get(x,"CurveType").find("Closed")!=std::string::npos;o.filled=o.filled||get(x,"CurveType").find("Filled")!=std::string::npos;}
 else if(x.tag=="arrow"){Vec a=pos(x,"Tail3D"),b=pos(x,"Head3D");double angle=number(get(x,"AngularSize"));auto head=get(x,"ArrowheadHead",get(x,"ArrowHeadHead"));o.head=head=="Full"?1:head.find("Half")!=std::string::npos?2:0;o.dash=get(x,"LineType").find("Dash")!=std::string::npos?1:0;if(o.head==1&&get(x,"ArrowheadTail",get(x,"ArrowHeadTail"))=="Full" )o.head=3;
 if(std::abs(angle)>.01&&x.a.count("Center3D")){Vec c=pos(x,"Center3D"),u=pos(x,"MajorAxisEnd3D")-c,v=pos(x,"MinorAxisEnd3D")-c;double det=u.x*v.y-u.y*v.x;if(std::abs(det)<1e-8){o.points={a,b};}else{Vec q=a-c;double theta=std::atan2((u.x*q.y-u.y*q.x)/det,(q.x*v.y-q.y*v.x)/det),sweep=angle*pi/180;auto at=[&](double t){return c+u*std::cos(t)+v*std::sin(t);};if((at(theta+sweep)-b).length()>(at(theta-sweep)-b).length())sweep=-sweep;int count=std::max(1,int(std::ceil(std::abs(sweep)/(pi/2))));o.kind=ObjectKind::Curve;o.points={a};for(int i=0;i<count;i++){double t=theta+sweep*i/count,z=theta+sweep*(i+1)/count,k=4./3*std::tan((z-t)/4);Vec da=u*(-std::sin(t))+v*std::cos(t),db=u*(-std::sin(z))+v*std::cos(z);o.points.push_back(at(t)+da*k);o.points.push_back(at(z)-db*k);o.points.push_back(i+1==count?b:at(z));}}}else o.points={a,b};}
 else{auto type=get(x,"GraphicType");o.points=points(get(x,"BoundingBox"));if(type=="Line"){if(o.points.size()>1)std::swap(o.points[0],o.points[1]);o.head=!get(x,"ArrowType").empty()&&get(x,"ArrowType")!="NoHead"?1:0;o.dash=get(x,"LineType").find("Dash")!=std::string::npos?1:0;}
 else if(type=="Oval"){o.kind=ObjectKind::Ellipse;if(x.a.count("Center3D")&&x.a.count("MajorAxisEnd3D")&&x.a.count("MinorAxisEnd3D")){Vec c=pos(x,"Center3D"),u=pos(x,"MajorAxisEnd3D")-c,v=pos(x,"MinorAxisEnd3D")-c;o.points={c-Vec{std::hypot(u.x,v.x),std::hypot(u.y,v.y)},c+Vec{std::hypot(u.x,v.x),std::hypot(u.y,v.y)}};}}else if(type=="Rectangle")o.kind=ObjectKind::Rectangle;else supported=false;}
 // Tail-only ChemDraw arrows point opposite to the stored path. Reverse all
 // Bezier controls as well as endpoints so mechanism recognition sees the tip.
 if((x.tag=="arrow"||x.tag=="curve")&&!o.head){
     auto tail=get(x,"ArrowheadTail",get(x,"ArrowHeadTail"));
     int head=tail=="Full"?1:tail.find("Half")!=std::string::npos?2:0;
     if(head){o.head=head;std::reverse(o.points.begin(),o.points.end());}
 }
 if(supported&&!o.points.empty()){d.objects.push_back(o);if(id)d.sourceOwned.insert(id);}else d.importWarnings.push_back("Unrendered "+x.tag+" #"+num(id)+" preserved in source XML");return;}
 if(x.tag=="group"){Group g;g.id=id?id:d.nextId++;std::set<int> before;for(int n:d.allIds())before.insert(n);for(auto& c:x.c)visit(c,localStyle);for(int n:d.allIds())if(!before.count(n))g.members.push_back(n);if(!g.members.empty()){d.groups.push_back(g);if(id)d.sourceGroups.insert(id);}return;}
 for(auto& c:x.c)visit(c,localStyle);
 };int pages=0;for(auto& p:root.c)if(p.tag=="page"){pages++;if(pages==1)visit(p,d.style);}if(!pages)throw std::runtime_error("CDXML has no page");if(pages>1)d.importWarnings.push_back("Only first page editable; other pages preserved");validate(d);return d;
}
namespace {
X atomXml(const Atom& original,int& next,const Style& baseStyle){Style style=baseStyle;style.fontSize=original.labelSize.value_or(style.fontSize)*original.drawingScale;style.labelFace=original.labelFace.value_or(style.labelFace);Atom a=original;if(a.labelRuns.empty())a.label=chemicalScripts(a.label);X n=node("n",{{"id",num(a.id)},{"p",point(a.p)},{"Element",num(a.element)}});if(a.labelMargin||a.drawingScale!=1)n.a["MarginWidth"]=num(a.labelMargin.value_or(style.margin)*a.drawingScale);if(a.labelSize||a.drawingScale!=1)n.a["LabelSize"]=num(style.fontSize);if(a.labelFace)n.a["LabelFace"]=num(style.labelFace|96);if(a.charge)n.a["Charge"]=num(a.charge);if(a.isotope)n.a["Isotope"]=num(a.isotope);if(a.explicitH>=0)n.a["NumHydrogens"]=num(a.explicitH);if(a.radical)n.a["Radical"]=a.radical==1?"Singlet":a.radical==3?"Triplet":"Doublet";if(!a.label.empty()){X t=node("t",{{"id",num(next++)},{"p",point(a.p+Vec{-3,4})}}),s=node("s",{{"font","3"},{"size",num(style.fontSize)},{"face",num(style.labelFace|96)}});if(a.label.find("_{")==std::string::npos&&a.label.find("^{")==std::string::npos){s.text=a.label;t.c.push_back(s);}
else{size_t at=0;while(at<a.label.size()){size_t mark=a.label.find_first_of("_^",at);if(mark==std::string::npos)mark=a.label.size();if(mark>at){X run=s;run.a["face"]=num(style.labelFace);run.text=a.label.substr(at,mark-at);t.c.push_back(run);}if(mark==a.label.size())break;auto close=a.label.find('}',mark+2);if(mark+1<a.label.size()&&a.label[mark+1]=='{'&&close!=std::string::npos){X run=s;run.a["face"]=num(style.labelFace|(a.label[mark]=='^'?64:32));run.a["size"]=num(style.fontSize*(a.label[mark]=='^'?chemicalScriptScale(a.label.substr(mark+2,close-mark-2)):.7));run.text=a.label.substr(mark+2,close-mark-2);t.c.push_back(run);at=close+1;}else{X run=s;run.text=a.label.substr(mark,1);t.c.push_back(run);at=mark+1;}}}
n.c.push_back(t);}return n;}
X bondXml(const Bond& b,const Style& style){X x=node("b",{{"id",num(b.id)},{"B",num(b.a)},{"E",num(b.b)},{"Order",b.kind==BondKind::Aromatic?"1.5":b.kind==BondKind::PartialTriple?"2.5":b.kind==BondKind::Dative?"dative":num(order(b.kind))}});x.a["Display"]=b.kind==BondKind::Wedge?"WedgeBegin":b.kind==BondKind::Hash?"WedgedHashBegin":b.kind==BondKind::Dash?"Dash":b.kind==BondKind::Dot?"Dot":b.kind==BondKind::Bold?"Bold":b.kind==BondKind::Wavy?"Wavy":"Solid";if(!b.customOrder.empty())x.a["Order"]=b.customOrder;if(!b.customDisplay.empty())x.a["Display"]=b.customDisplay;if(b.doubleSide)x.a["DoublePosition"]=b.doubleSide>0?"Left":"Right";x.a["LineWidth"]=num(b.lineWidth.value_or(style.lineWidth)*b.drawingScale);x.a["BoldWidth"]=num(b.boldWidth.value_or(style.boldWidth)*b.drawingScale);x.a["HashSpacing"]=num(b.hashSpacing.value_or(style.hashSpacing)*b.drawingScale);if(b.doubleGap||b.drawingScale!=1){x.a["BondLength"]=num(style.bondLength);x.a["BondSpacing"]=num(100*b.doubleGap.value_or(style.bondLength*style.bondSpacing)*b.drawingScale/style.bondLength);}return x;}
}
static std::string serializeCdxml(const Document& original,bool editable){
 auto shown=geometry::withFormylHydrogens(original);
 const Document& d=shown?*shown:original;
 X root=d.sourceXml.empty()?node("CDXML",{{"CreationProgram","YoungDraw 0.5"},{"LabelFont","3"},{"LabelFace","96"},{"color","0"},{"bgcolor","1"}}):parse(d.sourceXml);putStyle(root,d.style);root.a["LabelFace"]=num(d.style.labelFace|96);int next=d.nextId+100;
 // Smart metadata from older saves may allocate model IDs over retained
 // reaction-scheme container IDs. Reserve the entire source namespace first.
 std::function<void(const X&)> reserveIds=[&](const X& x){if(x.tag!="font"&&x.tag!="objecttag")next=std::max(next,integer(get(x,"id"))+1);for(auto& child:x.c)reserveIds(child);};reserveIds(root);
 auto modelIds=d.allIds();for(const auto& group:d.groups)modelIds.push_back(group.id);for(int id:modelIds)next=std::max(next,id+1);
 std::function<void(X&)> repairContainers=[&](X& x){
     if((x.tag=="scheme"||x.tag=="step")&&std::find(modelIds.begin(),modelIds.end(),integer(get(x,"id")))!=modelIds.end())x.a["id"]=num(next++);
     for(auto& child:x.c)repairContainers(child);
 };repairContainers(root);
 size_t pageIndex=root.c.size();for(size_t i=0;i<root.c.size();i++)if(root.c[i].tag=="page"){pageIndex=i;break;}if(pageIndex==root.c.size())root.c.push_back(node("page",{{"id",num(next++)}}));
 size_t colorIndex=root.c.size();for(size_t i=0;i<root.c.size();i++)if(root.c[i].tag=="colortable"){colorIndex=i;break;}if(colorIndex==root.c.size()){X colors=node("colortable");colors.c.push_back(node("color",{{"r","1"},{"g","1"},{"b","1"}}));colors.c.push_back(node("color",{{"r","0"},{"g","0"},{"b","0"}}));root.c.push_back(colors);}
 bool font=false;for(auto& x:root.c)if(x.tag=="fonttable")font=true;if(!font){X table=node("fonttable");table.c.push_back(node("font",{{"id","3"},{"charset","iso-8859-1"},{"name","Arial"}}));root.c.push_back(table);}
 size_t fontIndex=0;for(size_t i=0;i<root.c.size();i++)if(root.c[i].tag=="fonttable")fontIndex=i;std::map<std::string,int> fontIds;int nextFont=3;for(auto& f:root.c[fontIndex].c){int id=integer(get(f,"id"));fontIds[get(f,"name")]=id;nextFont=std::max(nextFont,id+1);}auto fontId=[&](std::string name){if(fontIds.count(name))return fontIds[name];int id=nextFont++;root.c[fontIndex].c.push_back(node("font",{{"id",num(id)},{"charset","iso-8859-1"},{"name",name}}));fontIds[name]=id;return id;};
 root.a["LabelFont"]=num(fontId(d.style.labelFont));
 std::map<std::string,int> palette{{"#000000",0},{"#ffffff",1}};int ci=2;for(auto& c:root.c[colorIndex].c)palette[hexColor(number(get(c,"r")),number(get(c,"g")),number(get(c,"b")))]=ci++;
 auto color=[&](std::string s){if(palette.count(s))return palette[s];validColor(s);int r=std::stoi(s.substr(1,2),nullptr,16),g=std::stoi(s.substr(3,2),nullptr,16),b=std::stoi(s.substr(5,2),nullptr,16);root.c[colorIndex].c.push_back(node("color",{{"r",num(r/255.)},{"g",num(g/255.)},{"b",num(b/255.)}}));palette[s]=ci;return ci++;};
 auto primitive=[&](const Primitive& p,int id){X x;Vec a=p.points.front();std::string col=num(color(p.color));if(p.type==Primitive::Text){x=node("t",{{"id",num(id)},{"p",point(a+(p.rotation==-90?Vec{p.fontSize*.91,0}:Vec{0,p.fontSize*.91}))},{"color",col}});x.a["Justification"]="Left";x.a["InterpretChemically"]="no";if(p.rotation)x.a["RotationAngle"]=num(p.rotation*65536);X s=node("s",{{"font",num(fontId(p.font))},{"size",num(p.fontSize)},{"face",num(p.face)},{"color",col}});s.text=p.text;x.c.push_back(s);}
 else if(p.type==Primitive::Bezier){x=node("curve",{{"id",num(id)},{"CurveType",p.dash?"Dashed":"Plain"},{"color",col},{"LineWidth",num(p.width)}});if(p.closed){x.a["Closed"]="yes";x.a["CurveType"]+=" Closed";}if(p.filled){x.a["FillType"]="Solid";x.a["CurveType"]+=" Filled";}auto ps=p.points;ps.insert(ps.begin(),ps.front());ps.push_back(ps.back());x.a["CurvePoints"]=plist(ps);}
 else if(p.type==Primitive::Image){std::string key=p.mime=="image/jpeg"?"JPEG":p.mime=="image/gif"?"GIF":p.mime=="image/bmp"?"BMP":p.mime=="image/tiff"?"TIFF":"PNG";x=node("embeddedobject",{{"id",num(id)},{"BoundingBox",plist(p.points)},{key,p.imageHex}});}
 else if(p.type==Primitive::Polygon){x=node("curve",{{"id",num(id)},{"CurveType","Closed Filled"},{"Closed","yes"},{"FillType","Solid"},{"color",col},{"LineWidth","0"}});std::vector<Vec> ps{a,a};for(size_t i=0;i<p.points.size();i++){Vec b=p.points[(i+1)%p.points.size()];ps.push_back(p.points[i]);ps.push_back(b);ps.push_back(b);}ps.push_back(a);x.a["CurvePoints"]=plist(ps);}
 else{x=node("graphic",{{"id",num(id)},{"GraphicType",p.type==Primitive::Ellipse?"Oval":p.type==Primitive::Box?"Rectangle":"Line"},{"color",col},{"LineWidth",num(p.width)}});auto ps=p.points;if(p.type==Primitive::Line&&ps.size()>1)std::swap(ps[0],ps[1]);x.a["BoundingBox"]=plist(ps);if(p.filled){x.a["FillType"]="Solid";x.a[p.type==Primitive::Ellipse?"OvalType":"RectangleType"]="Solid";}if(p.dash)x.a["LineType"]="Dashed";}return x;};
 auto scene=makeScene(d);std::map<int,std::vector<Primitive>> visuals;for(auto& p:scene.items)visuals[p.owner].push_back(p);std::set<int> written;
 // Standalone arrows must remain actual arrows in external editors too.
 // Keep one editable ChemDraw caption per text object, including styled runs.
 auto captionXml=[&](const Object& o){
     const auto& first=visuals.at(o.id).front();
     Vec baseline{first.points.front().x,o.points.front().y+o.fontSize*.91};
     X t=node("t",{{"id",num(o.id)},{"p",point(baseline)},{"Justification","Left"},
                   {"InterpretChemically","no"},{"color",num(color(o.color))}});
     auto appendRun=[&](const TextRun& run){
         X span=node("s",{{"font",num(fontId(run.font))},{"size",num(run.size)},
                          {"face",num(run.face)},{"color",num(color(run.color))}});
         span.text=run.text;
         t.c.push_back(std::move(span));
     };
     if(!o.runs.empty()){
         for(const auto& run:o.runs)appendRun(run);
     }else{
         for(const auto& part:scriptRuns(o.text)){
             int face=o.face|(part.italic?2:0);
             if(part.script)face=(face&~96)|(part.script>0?64:32);
             appendRun({part.text,o.color,o.font,o.fontSize,face});
         }
     }
     return t;
 };
 auto singleCaption=[&](const Object& o){
     return o.kind==ObjectKind::Text&&!visuals[o.id].empty()&&o.text.find_first_of("\r\n")==std::string::npos
         &&std::none_of(o.runs.begin(),o.runs.end(),[](const TextRun& r){return r.text.find_first_of("\r\n")!=std::string::npos;});
 };
 auto appendObject=[&](X& group,const Object& o){
     if(o.head>=4&&o.head<=6){for(auto& p:visuals[o.id])group.c.push_back(primitive(p,next++));return;}
     if(o.head&&(o.kind==ObjectKind::Line||o.kind==ObjectKind::Curve)&&o.points.size()>=2){
         auto found=scene.arrowPaths.find(o.id);
         auto path=found==scene.arrowPaths.end()?o.points:found->second;
         X arrow;
         if(o.kind==ObjectKind::Curve&&path.size()>=4&&(path.size()-1)%3==0){
             auto controls=path;controls.insert(controls.begin(),controls.front());controls.push_back(controls.back());
             arrow=node("curve",{{"id",num(next++)},{"CurvePoints",plist(controls)},{"CurveType",o.dash?"Dashed":"Plain"},
                 {"ArrowHeadHead",o.head==2?"HalfLeft":"Full"},{"ArrowHeadTail",o.head==3?"Full":"None"},{"ArrowHeadType","Solid"}});
         }else{
             arrow=node("arrow",{{"id",num(next++)},{"Tail3D",point(path.front())+" 0"},{"Head3D",point(path.back())+" 0"},
                 {"ArrowheadHead",o.head==2?"HalfLeft":"Full"},{"ArrowheadTail",o.head==3?"Full":"None"},{"ArrowheadType","Solid"}});
             if(o.dash)arrow.a["LineType"]="Dashed";
         }
         arrow.a["color"]=num(color(o.color));arrow.a["LineWidth"]=num(o.width);arrow.a["FillType"]="None";
         if(!o.cross.enabled)arrow.a["id"]=num(o.id);
         group.c.push_back(std::move(arrow));
         if(o.cross.enabled&&visuals[o.id].size()>=2){auto& pieces=visuals[o.id];for(size_t n=pieces.size()-2;n<pieces.size();++n)group.c.push_back(primitive(pieces[n],next++));}
     }else for(auto& p:visuals[o.id])group.c.push_back(primitive(p,next++));
 };
 std::function<void(X&)> patch=[&](X& parent){std::vector<X> out;for(auto x:parent.c){if(x.tag=="objecttag"){out.push_back(x);continue;}int id=integer(get(x,"id"));if(d.sourceOwned.count(id)){if(auto a=d.atom(id)){Vec old=pos(x);std::string label;for(auto& t:x.c)if(t.tag=="t")label=flatten(t);bool same=a->drawingScale==1&&label==a->label&&integer(get(x,"Element"),6)==a->element&&integer(get(x,"Charge"))==a->charge&&integer(get(x,"Isotope"))==a->isotope&&get(x,"Radical","")== (a->radical==1?"Singlet":a->radical==2?"Doublet":a->radical==3?"Triplet":"");if(!same)x=atomXml(*a,next,d.style);else{Vec delta=a->p-old;x.a["p"]=point(a->p);std::function<void(X&)> shift=[&](X& t){for(auto key:{"p","BoundingBox"})if(t.a.count(key)){auto ps=points(t.a[key]);for(auto& p:ps)p=p+delta;t.a[key]=plist(ps);}for(auto& c:t.c)shift(c);};for(auto& t:x.c)if(t.tag=="t"){shift(t);size_t run=0;for(auto& span:t.c)if(span.tag=="s"&&run<a->labelRuns.size()){const auto& r=a->labelRuns[run++];span.a["font"]=num(fontId(r.font));span.a["face"]=num(r.face);span.a["size"]=num(r.size);span.a["color"]=num(color(r.color));}}}x.a["color"]=num(color(a->color));if(a->explicitH>=0)x.a["NumHydrogens"]=num(a->explicitH);else x.a.erase("NumHydrogens");written.insert(id);out.push_back(x);continue;}
 auto b=std::find_if(d.bonds.begin(),d.bonds.end(),[&](const Bond& b){return b.id==id;});if(b!=d.bonds.end()){auto update=bondXml(*b,d.style);update.a["color"]=num(color(b->color));x.a.erase("DoublePosition");for(auto& a:update.a)x.a[a.first]=a.second;written.insert(id);out.push_back(x);continue;}
 auto o=std::find_if(d.objects.begin(),d.objects.end(),[&](const Object& o){return o.id==id;});if(o!=d.objects.end()){if(singleCaption(*o)){out.push_back(captionXml(*o));written.insert(id);continue;}X group=node("group",{{"id",num(id)}});appendObject(group,*o);if(o->head&&!o->cross.enabled&&group.c.size()==1)out.push_back(group.c.front());else out.push_back(group);written.insert(id);}continue;}
 patch(x);if(x.tag=="group"&&d.sourceGroups.count(id)&&std::none_of(d.groups.begin(),d.groups.end(),[&](const Group& g){return g.id==id;})){out.insert(out.end(),x.c.begin(),x.c.end());continue;}if(x.tag=="group"||x.tag=="fragment")x.a.erase("BoundingBox");out.push_back(x);}parent.c=std::move(out);};patch(root.c[pageIndex]);
 std::map<int,int> atomFragment,fragmentParent;
 std::map<int,X> fragmentStyles;
 std::function<void(X&,int,Style)> findFragments=[&](X& x,int frag,Style style){
     if(x.tag=="n"){
         if(frag)atomFragment[integer(get(x,"id"))]=frag;
         return; // A nested fragment belongs to an abbreviated atom.
     }
     if(x.tag=="page"||x.tag=="group"||x.tag=="fragment")style=readStyle(x,style);
     if(x.tag=="fragment"){
         frag=integer(get(x,"id"));
         if(!frag){frag=next++;x.a["id"]=num(frag);}
         fragmentParent.emplace(frag,frag);
         auto& attributes=fragmentStyles[frag];
         putStyle(attributes,style);
         attributes.a["LabelFace"]=num(style.labelFace|96);
     }
     for(auto& child:x.c)findFragments(child,frag,style);
 };
 findFragments(root.c[pageIndex],0,d.style);
 auto representative=[&](int frag){
     while(fragmentParent.at(frag)!=frag){
         int& parent=fragmentParent.at(frag);
         parent=fragmentParent.at(parent);
         frag=parent;
     }
     return frag;
 };
 std::set<int> visited;
 for(const auto& seed:d.atoms){
     if(visited.count(seed.id))continue;
     auto component=d.component(seed.id);
     visited.insert(component.begin(),component.end());
     std::set<int> fragments;
     for(int id:component){
         auto it=atomFragment.find(id);
         if(it!=atomFragment.end())fragments.insert(representative(it->second));
     }
     int frag=fragments.empty()?next++:*fragments.begin();
     fragmentParent.emplace(frag,frag);
     for(int original:fragments)fragmentParent.at(original)=frag;
     for(int id:component)atomFragment[id]=frag;
 }
 for(auto& entry:atomFragment)entry.second=representative(entry.second);

 std::map<int,int> mergedIds;
 std::set<int> mergedTargets;
 for(const auto& entry:fragmentStyles){
     int id=entry.first,target=representative(id);
     if(id!=target){mergedIds.emplace(id,target);mergedTargets.insert(target);}
 }
 std::map<int,std::vector<X>> additions;
 if(!mergedIds.empty()){
     std::function<void(X&)> collectMerged=[&](X& parent){
         auto& children=parent.c;
         children.erase(std::remove_if(children.begin(),children.end(),[&](X& x){
             if(x.tag=="n")return false;
             collectMerged(x);
             if(x.tag!="fragment")return false;
             int id=integer(get(x,"id"));
             if(mergedTargets.count(id)){x.a.erase("Formula");x.a.erase("Weight");}
             auto it=mergedIds.find(id);
             if(it==mergedIds.end())return false;
             auto& moved=additions[it->second];
             const auto& targetStyle=fragmentStyles.at(it->second).a;
             for(auto& child:x.c){
                 if(child.tag=="n"||child.tag=="b"){
                     for(const auto& attr:fragmentStyles.at(id).a)
                         if(attr.second!=targetStyle.at(attr.first))child.a.insert(attr);
                 }
                 moved.push_back(std::move(child));
             }
             return true;
         }),children.end());
     };
     collectMerged(root.c[pageIndex]);

     auto remapReferences=[&](X& x){
         for(auto key:{"ReactionStepReactants","ReactionStepProducts","ReactionStepObjectsAboveArrow",
                       "ReactionStepObjectsBelowArrow","BracketedObjectIDs","BasisObjects","SupersededBy"}){
             auto attr=x.a.find(key);
             if(attr==x.a.end())continue;
             std::istringstream refs(attr->second);
             std::set<int> seen;
             std::vector<int> updated;
             bool changed=false;
             for(int id;refs>>id;){
                 auto it=mergedIds.find(id);
                 if(it!=mergedIds.end()){id=it->second;changed=true;}
                 if(seen.insert(id).second)updated.push_back(id);
             }
             if(changed&&refs.eof())attr->second=ilist(updated);
         }
     };
     std::function<void(X&)> remapTree=[&](X& x){
         remapReferences(x);
         for(auto& child:x.c)remapTree(child);
     };
     remapTree(root);
     for(auto& entry:additions)for(auto& child:entry.second)remapTree(child);
 }
 for(auto& a:d.atoms)if(!written.count(a.id)){auto x=atomXml(a,next,d.style);x.a["color"]=num(color(a.color));for(auto& t:x.c)for(auto& span:t.c)span.a["color"]=num(color(a.color));additions[atomFragment[a.id]].push_back(x);}for(auto& b:d.bonds)if(!written.count(b.id)){auto x=bondXml(b,d.style);x.a["color"]=num(color(b.color));additions[atomFragment[b.a]].push_back(x);}
 std::function<void(X&)> appendTo=[&](X& x){for(auto& c:x.c)appendTo(c);if(x.tag=="fragment"){int id=integer(get(x,"id"));auto it=additions.find(id);if(it!=additions.end()){x.c.insert(x.c.end(),it->second.begin(),it->second.end());additions.erase(it);}}};appendTo(root.c[pageIndex]);for(auto& a:additions){X frag=node("fragment",{{"id",num(a.first)}});frag.c=a.second;root.c[pageIndex].c.push_back(frag);}
 auto addGroup=[&](int id){
     X g=node("group",{{"id",num(id)}});
     auto object=std::find_if(d.objects.begin(),d.objects.end(),[&](const Object& o){return o.id==id;});
     if(object!=d.objects.end()&&singleCaption(*object)){root.c[pageIndex].c.push_back(captionXml(*object));return;}
     if(object!=d.objects.end()){appendObject(g,*object);if(object->head&&!object->cross.enabled&&g.c.size()==1)root.c[pageIndex].c.push_back(std::move(g.c.front()));else root.c[pageIndex].c.push_back(std::move(g));return;}
     const bool mechanism=std::any_of(d.reactions.begin(),d.reactions.end(),[&](const Reaction& r){return r.id==id;});
     std::vector<Primitive> pending;
     auto flush=[&](){for(auto& p:pending)g.c.push_back(primitive(p,next++));pending.clear();};
     for(const auto& p:visuals[id]){
         if(mechanism&&p.reactionArrow>=0&&(p.type==Primitive::Line||p.type==Primitive::Bezier)){
             if(!pending.empty()&&pending.front().reactionArrow!=p.reactionArrow)flush();pending.push_back(p);continue;
         }
         if(mechanism&&p.reactionArrow>=0&&p.type==Primitive::Polygon&&!pending.empty()){
             // Use actual ChemDraw connectors, rather than a shaft plus a detached
             // filled triangle. Curve property names follow the CambridgeSoft SDK.
             // https://iupac.github.io/IUPAC-FAIRSpec/cdx_sdk/Curve.htm
             const auto& shaft=pending.front();const auto tip=p.points.front();const auto tail=shaft.points.front();
             const bool straight=pending.size()==1&&shaft.type==Primitive::Line&&shaft.points.size()==2;
             X arrow;
             if(straight){arrow=node("arrow",{{"id",num(next++)},{"Tail3D",point(tail)+" 0"},{"Head3D",point(tip)+" 0"},{"ArrowheadHead",p.points.size()==2?"HalfLeft":"Full"},{"ArrowheadTail","None"},{"ArrowheadType","Solid"},{"FillType","None"}});}
             else{
                 std::vector<Vec> path{tail};
                 for(const auto& segment:pending){if(segment.type==Primitive::Bezier)path.insert(path.end(),segment.points.begin()+1,segment.points.end());else for(size_t i=1;i<segment.points.size();++i){auto a=path.back(),b=segment.points[i];path.push_back(a+(b-a)*(1./3));path.push_back(a+(b-a)*(2./3));path.push_back(b);}}
                 path.back()=tip;auto points=path;points.insert(points.begin(),points.front());points.push_back(points.back());
                 arrow=node("curve",{{"id",num(next++)},{"CurveType","Plain"},{"CurvePoints",plist(points)},{"ArrowHeadHead",p.points.size()==2?"HalfLeft":"Full"},{"ArrowHeadTail","None"},{"ArrowHeadType","Solid"},{"FillType","None"}});
             }
             const double headLength=(tip-pending.back().points.back()).length();
             arrow.a["HeadSize"]=num(std::clamp(std::round(100*headLength/std::max(.1,shaft.width)),100.,30000.));
             arrow.a["color"]=num(color(shaft.color));arrow.a["LineWidth"]=num(shaft.width);
             arrow.a["BoundingBox"]=num(std::min(tail.x,tip.x)-headLength)+" "+num(std::min(tail.y,tip.y)-headLength)+" "+num(std::max(tail.x,tip.x)+headLength)+" "+num(std::max(tail.y,tip.y)+headLength);
             g.c.push_back(std::move(arrow));pending.clear();continue;
         }
         flush();g.c.push_back(primitive(p,next++));
     }
     flush();root.c[pageIndex].c.push_back(std::move(g));
 };
 for(auto& o:d.objects)if(!written.count(o.id))addGroup(o.id);
 for(const auto& mark:scene.items)if(isMolecularAnnotation(mark.textRole))
     root.c[pageIndex].c.push_back(primitive(mark,next++));
 for(auto& r:d.reactions)addGroup(r.id);
 for(auto& p:d.plots)addGroup(p.id);
 for(auto& g:d.groups){bool exists=false;std::function<void(const X&)> find=[&](const X& x){if(x.tag=="group"&&integer(get(x,"id"))==g.id)exists=true;for(auto& c:x.c)find(c);};find(root.c[pageIndex]);if(exists)continue;std::set<int> members(g.members.begin(),g.members.end());X group=node("group",{{"id",num(g.id)}});std::vector<X> remain;for(auto& x:root.c[pageIndex].c){bool take=members.count(integer(get(x,"id")))>0;if(x.tag=="fragment"){bool any=false,all=true;for(auto& n:x.c)if(n.tag=="n"){any=true;all=all&&members.count(integer(get(n,"id")))>0;}take=any&&all;}if(take)group.c.push_back(x);else remain.push_back(x);}if(!group.c.empty())remain.push_back(group);root.c[pageIndex].c=std::move(remain);}
 // ChemDraw synthesizes implicit N/O/H labels from the fragment style.
 // A node-only LabelSize does not consistently control those generated labels.
 // Mirror the effective drawing style at both scopes, including scaled slots.
 std::function<void(X&)> fitChemicalStyle=[&](X& x){
     if(x.tag=="fragment"){
         const Atom* first=nullptr;const Bond* firstBond=nullptr;
         for(auto& child:x.c){int id=integer(get(child,"id"));if(child.tag=="n"&&!first)first=d.atom(id);if(child.tag=="b"&&!firstBond)firstBond=d.bond(id);}
         if(first){x.a["LabelSize"]=num(first->labelSize.value_or(d.style.fontSize)*first->drawingScale);x.a["LabelFace"]=num(first->labelFace.value_or(d.style.labelFace)|96);x.a["LabelFont"]=num(fontId(first->labelRuns.empty()?(first->labelFont.empty()?d.style.labelFont:first->labelFont):first->labelRuns.front().font));}
         if(firstBond){x.a["LineWidth"]=num(firstBond->lineWidth.value_or(d.style.lineWidth)*firstBond->drawingScale);x.a["BoldWidth"]=num(firstBond->boldWidth.value_or(d.style.boldWidth)*firstBond->drawingScale);}
     }
     if(x.tag=="n")if(auto* atom=d.atom(integer(get(x,"id")))){x.a["LabelSize"]=num(atom->labelSize.value_or(d.style.fontSize)*atom->drawingScale);x.a["LabelFace"]=num(atom->labelFace.value_or(d.style.labelFace)|96);}
     if(x.tag=="n")if(auto* atom=d.atom(integer(get(x,"id")));atom&&atom->labelRuns.empty()){
         for(auto& text:x.c)if(text.tag=="t")for(auto& run:text.c)if(run.tag=="s")run.a["font"]=num(fontId(atom->labelFont.empty()?d.style.labelFont:atom->labelFont));
     }
     // Publish the adjusted text coordinates as ordinary CDXML too, so external
     // readers see the same label placement without YoungDraw's embedded state.
     if(x.tag=="n")if(auto* atom=d.atom(integer(get(x,"id")));atom&&!atom->label.empty()&&(atom->labelAlignment||atom->labelAdjustment.length()!=0)){
         std::vector<const Primitive*> spans;
         for(const auto& p:visuals[atom->id])if(p.type==Primitive::Text&&p.textRole==0)spans.push_back(&p);
         if(!spans.empty()){
             for(auto& t:x.c)if(t.tag=="t"){
                 t.a["p"]=point(spans.front()->points[0]+Vec{0,spans.front()->fontSize*.91});
                 t.a.erase("BoundingBox");t.a["Justification"]="Left";
             }
         }
     }
     for(auto& child:x.c)fitChemicalStyle(child);
 };
 fitChemicalStyle(root.c[pageIndex]);
 const auto crossings=spatialCrossings(d);if(!crossings.empty()){
     std::map<int,std::vector<int>> crossed;for(const auto& c:crossings){crossed[c.front].push_back(c.back);crossed[c.back].push_back(c.front);}
     std::map<int,int> ranks;int rank=1;for(int id:spatialBondOrder(d))ranks[id]=rank++;
     std::set<int> fronts;for(const auto& c:crossings)fronts.insert(c.front);
     std::function<void(X&)> orderBonds=[&](X& node){if(node.tag=="b"){int id=integer(get(node,"id"));const auto* original=d.bond(id);if(original&&!original->depthColor.empty())node.a["color"]=num(color(original->depthColor));if(crossed.count(id)){node.a["CrossingBonds"]=ilist(crossed[id]);node.a["Z"]=num(ranks[id]);if(fronts.count(id)){const auto* b=d.bond(id);if(b&&!b->depthColor.empty())node.a["color"]=num(color(b->depthColor));}}}for(auto& c:node.c)orderBonds(c);};orderBonds(root.c[pageIndex]);
 }
 auto b=scene.bounds;root.c[pageIndex].a["BoundingBox"]="0 0 "+num(std::max(540.,b.x+b.w+24))+" "+num(std::max(720.,b.y+b.h+24));if(editable){auto fingerprint=hash(root);root.c.push_back(node("annotation",{{"Keyword","YoungDraw.State"},{"Checksum",fingerprint},{"Content",toNative(original)}}));}return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE CDXML SYSTEM \"http://www.cambridgesoft.com/xml/cdxml.dtd\">\n"+xml(root);
}
}


std::string yd::toCdxml(const Document& d){return serializeCdxml(d,true);}

std::string yd::toSharedCdxml(const Document& original){
    // Rebuild visible content without the imported XML tree or private editor state.
    Document copy=original;
    copy.sourceXml.clear();
    copy.sourceOwned.clear();
    copy.sourceGroups.clear();
    copy.importWarnings.clear();
    for(auto& plot:copy.plots)plot.source.reset();
    return serializeCdxml(copy,false);
}
