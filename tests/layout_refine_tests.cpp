#include "layout_refine.h"
#include "scene.h"
#include "cdxml.h"
#include <fstream>
#include <filesystem>
#include <iostream>
#include <stdexcept>
using namespace yd;
static void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
static Document foldedChain(){
    Document d;std::vector<Vec> points={{0,0},{30,0},{45,25.9807621135},{30,51.961524227},{0,51.961524227},{-15,25.9807621135},{0,0},{30,0}};
    int previous=0;for(Vec p:points){int id=d.addAtom(p);if(previous)d.addBond(previous,id);previous=id;}
    d.atoms.back().element=7;d.atoms.back().label="NMe_{2}";d.atoms.back().color="#123456";
    return d;
}
static bool lengths(const Document& d){for(const auto& b:d.bonds)if(std::abs((d.atom(b.a)->p-d.atom(b.b)->p).length()-30)>.00001)return false;return true;}
static Document branchedImport(){
    Document d;const std::vector<Vec> points={{23,106},{17,132},{235,14},{37,8},{47,146},{201,132},{211,150},{237,160},{71,82},{177,108},{155,46},{5,176},{239,138},{25,20},{3,110},{237,120},{231,122},{65,76}};
    for(size_t i=0;i<points.size();++i){int id=d.addAtom(points[i],(i==9||i==14||i==17)?7:6);if(i)d.addBond(d.atoms[i<10?i-1:i-9].id,id);}
    d.atoms.back().label="NMe_{2}";return d;
}
static Vec centroid(const Document& d){Vec p;for(const auto& a:d.atoms)p=p+a.p;return p*(1./d.atoms.size());}
static bool samePositions(const Document& a,const Document& b){if(a.atoms.size()!=b.atoms.size())return false;for(size_t i=0;i<a.atoms.size();++i)if(a.atoms[i].p.x!=b.atoms[i].p.x||a.atoms[i].p.y!=b.atoms[i].p.y)return false;return true;}
static double angle(Vec a,Vec b){
    return std::acos(std::clamp((a.x*b.x+a.y*b.y)/(a.length()*b.length()),-1.,1.))*180/pi;
}
static void geometryExamples(bool exportFigures){
    Document gallery;
    int slot=0;
    auto add=[&](const Document& d,std::string caption){
        const Vec at{110.+220*(slot%3),74.+153*(slot/3)};
        const auto bounds=makeScene(d).bounds;
        gallery.append(d,at-Vec{bounds.x+bounds.w/2,bounds.y+bounds.h/2});
        Object label;
        label.id=gallery.nextId++;
        label.kind=ObjectKind::Text;
        label.color="#244766";
        label.fontSize=12;
        label.points={at+Vec{0,58}};
        label.text=caption;
        gallery.objects.push_back(label);
        ++slot;
    };
    for(bool side:{true,false}){
        Document d;
        int m=d.addAtom({0,0},26),a=d.addAtom({38,-21},8),b=d.addAtom({52,11},8);
        d.atom(a)->explicitH=d.atom(b)->explicitH=0;
        d.addBond(m,a);d.addBond(a,b);
        if(side)d.addBond(m,b);
        cleanStructure(d,{},false,true);
        auto u=d.atom(m)->p-d.atom(a)->p,v=d.atom(b)->p-d.atom(a)->p;
        check(std::abs(angle(u,v)-(side?60:104.5))<.001,"metal peroxide angle");
        if(side)check(std::abs(u.length()-v.length())<.001,"side-on equilateral");
        add(d,side?"Side-on / 60°":"End-on / 104.5°");
    }
    Document p;
    std::vector<int> r;
    for(Vec v:std::vector<Vec>{{-34,0},{-15,-33},{29,-17},{28,16},{-16,28}})r.push_back(p.addAtom(v));
    p.atom(r[0])->element=27;
    for(int i:{1,2,4}){p.atom(r[i])->element=8;p.atom(r[i])->explicitH=0;}
    for(int i=0;i<5;++i)p.addBond(r[i],r[(i+1)%5],i==3?BondKind::Double:BondKind::Single);
    p.addBond(r[3],p.addAtom({72,24}));
    cleanStructure(p,{},false,true);
    check(p.bonds[3].kind==BondKind::Double,"retained carbonyl bond order");
    auto scene=makeScene(p);
    for(int i=0;i<5;++i){
        auto center=p.atom(r[i])->p;
        check(std::abs(angle(p.atom(r[(i+4)%5])->p-center,p.atom(r[(i+1)%5])->p-center)-108)<.001,"pentagon angle");
        double ink=0;
        for(const auto& primitive:scene.items)if(primitive.owner==p.bonds[i].id&&primitive.type==Primitive::Line)
            ink=std::max(ink,(primitive.points[1]-primitive.points[0]).length());
        check(ink>=7,"visible peroxide ring edge");
    }
    check(detail::layoutCollisions(p).empty(),"pentagon clearance");
    add(p,"Five-membered / C=O");
    for(int arms:{2,3,4}){
        Document d;
        int c=d.addAtom({0,0},arms==2?8:arms==3?5:6);
        if(arms==4)d.atom(c)->label="C";
        for(int i=0;i<arms;++i){
            Vec v{std::cos(i*2*pi/arms),std::sin(i*2*pi/arms)};
            d.addBond(c,d.addAtom(v*(20.+6*i),arms==2?1:9));
        }
        cleanStructure(d);
        int matches=0;
        for(int i=1;i<=arms;++i)for(int j=1;j<i;++j){
            double degrees=angle(d.atoms[i].p-d.atom(c)->p,d.atoms[j].p-d.atom(c)->p);
            if(std::abs(degrees-(arms==2?104.5:arms==3?120:109.5))<.001)++matches;
        }
        check(matches==(arms==2?1:arms==3?3:2),"coordination angle projection");
        if(arms==3){
            auto rendered=makeScene(d);
            std::vector<double> lengths;
            for(auto& item:rendered.items)if(item.type==Primitive::Line&&d.bond(item.owner))
                lengths.push_back((item.points[1]-item.points[0]).length());
            check(lengths.size()==3&&std::abs(lengths[0]-lengths[1])<.001&&std::abs(lengths[1]-lengths[2])<.001,"visible BF3 lengths");
        }
        add(d,arms==2?"Bent / 104.5°":arms==3?"Trigonal / 120°":"Projected / 109.5°");
    }
    Document linear;
    int c=linear.addAtom({0,0});
    linear.addBond(c,linear.addAtom({-34,4},8),BondKind::Double);
    linear.addBond(c,linear.addAtom({35,17},8),BondKind::Double);
    cleanStructure(linear);
    check(angle(linear.atoms[1].p-linear.atom(c)->p,linear.atoms[2].p-linear.atom(c)->p)>179.99,"linear CO2");
    auto linearScene=makeScene(linear);
    check(std::any_of(linearScene.items.begin(),linearScene.items.end(),[&](const auto& item){
        return item.owner==c&&item.text=="C";}),"CO2 central carbon remains visible");
    add(linear,"CO2 / 180°");
    Document aldehyde;
    aldehyde.ring({0,0},6,true);
    auto phenyl=aldehyde.atoms.front();
    Vec u=phenyl.p*(1/phenyl.p.length()),v{-u.y,u.x};
    int alpha=aldehyde.addAtom(u*55);
    aldehyde.addBond(phenyl.id,alpha);
    aldehyde.addBond(alpha,aldehyde.addAtom(u*72-v*29));
    int carbon=aldehyde.addAtom(u*72+v*20),oxygen=aldehyde.addAtom(u*105+v*24,8);
    aldehyde.addBond(alpha,carbon);aldehyde.addBond(carbon,oxygen,BondKind::Double);
    cleanStructure(aldehyde);
    check(std::abs((aldehyde.atom(carbon)->p-aldehyde.atom(oxygen)->p).length()-24.8)<.001,"aldehyde C=O length");
    auto drawing=makeScene(aldehyde);
    check(std::count_if(drawing.items.begin(),drawing.items.end(),[](const auto& item){return item.text=="H";})==1,"one visible formyl H");
    add(aldehyde,"2-PPA / CHO");
    Document radical;
    int a=radical.addAtom({0,0});
    radical.atom(a)->label="C";radical.atom(a)->radical=2;
    radical.addBond(a,radical.addAtom({-24,16}));
    radical.addBond(a,radical.addAtom({25,16}));
    cleanStructure(radical);
    Vec vacant=radical.atom(a)->p*2-radical.atoms[1].p-radical.atoms[2].p;
    bool found=false;
    auto radicalScene=makeScene(radical);
    for(auto& item:radicalScene.items)if(item.textRole==13){
        Vec dot=item.points[0]+Vec{item.fontSize*.25,item.fontSize*.5}-radical.atom(a)->p;
        found=angle(dot,vacant)<18&&dot.length()>7&&dot.length()<18;
    }
    check(found,"radical follows vacant arm");
    add(radical,"Radical / vacant arm");
    Document pair;
    for(int i:{0,1}){
        int first=pair.addAtom({120.*i,0}),last=pair.addAtom({120.*i+20+32*i,0});
        pair.addBond(first,last);
        pair.atom(first)->drawingScale=pair.atom(last)->drawingScale=pair.bonds.back().drawingScale=i?2:.5;
    }
    cleanStructure(pair);
    for(const auto& b:pair.bonds)check(std::abs((pair.atom(b.a)->p-pair.atom(b.b)->p).length()-30)<.001&&b.drawingScale==1&&pair.atom(b.a)->drawingScale==1,"common scale");
    Document attached;
    int metal=attached.addAtom({0,0},26),nearO=attached.addAtom({40,1},8);
    int farO=attached.addAtom({90,14},8),tail=attached.addAtom({110,30}),end=attached.addAtom({130,30});
    attached.addBond(metal,nearO);attached.addBond(nearO,farO);attached.addBond(farO,tail);attached.addBond(tail,end);
    cleanStructure(attached);
    check(std::abs(angle(attached.atom(metal)->p-attached.atom(nearO)->p,
        attached.atom(farO)->p-attached.atom(nearO)->p)-104.5)<.001,"substituted end-on peroxide");
    check(std::abs((attached.atom(tail)->p-attached.atom(end)->p).length()-20)<.001,"rigid peroxide tail");
    Document crowded=p;
    int extra=crowded.addAtom(crowded.atoms.back().p,9);
    crowded.addBond(r[3],extra);
    check(!detail::layoutCollisions(crowded).empty(),"overlapping branches reproduced");
    cleanStructure(crowded);
    check(detail::layoutCollisions(crowded).empty(),"crowded pentagon clears locally");
    Document cyclic=p;
    cyclic.bonds[3].kind=BondKind::Single;
    cyclic.atom(r[2])->p=cyclic.atom(r[1])->p+Vec{3,1};
    cleanStructure(cyclic);
    check(cyclic.bonds[3].kind==BondKind::Single&&detail::layoutCollisions(cyclic).empty(),"single bond peroxide geometry");
#ifdef YD_EXAMPLE_EXPORT
    if(exportFigures){
        for(auto name:{"DrawingExamples.ydraw","DrawingExamples.svg","DrawingExamples.cdxml"})
            check(!std::filesystem::exists(name),"example output already exists");
        std::ofstream("DrawingExamples.ydraw")<<toNative(gallery);
        std::ofstream("DrawingExamples.svg")<<toSvg(makeScene(gallery));
        std::ofstream("DrawingExamples.cdxml")<<toCdxml(gallery);
    }
#else
    (void)exportFigures;
#endif
}
int main(int argc,char** argv){try{
    geometryExamples(argc==2&&std::string(argv[1])=="--examples");
    {
        Document d;
        int m=d.addAtom({0,0},26),a=d.addAtom({0,-34},8),b=d.addAtom({26,-49},8),h=d.addAtom({47,-34},1);
        d.addBond(m,a);d.addBond(a,b);d.addBond(b,h);
        cleanStructure(d);
        Vec oh=d.atom(h)->p-d.atom(b)->p;
        check(oh.x>0&&oh.y>0&&std::abs(oh.length()-d.style.bondLength)<.001,"hydroperoxo zigzag");
    }
    auto d=foldedChain(),original=d;const auto collisions=detail::layoutCollisions(d);
    check(!collisions.empty(),"folded chain reproduces rendered collisions");
    detail::refineLayoutCollisions(d,d.component(d.atoms[0].id),collisions);
    check(detail::layoutCollisions(d).size()<collisions.size(),"bond-flip search reduces collisions");
    check(lengths(d),"reflection preserves every native bond length");
    check((centroid(d)-centroid(original)).length()<1e-8,"refinement preserves molecule position");
    check(d.atoms.back().label==original.atoms.back().label&&d.atoms.back().color==original.atoms.back().color,"rendered labels stay upright with unchanged text and color");
    for(auto kind:{BondKind::Wedge,BondKind::Hash,BondKind::Dative}){
        auto fixed=original;fixed.bonds[1].kind=kind;auto before=fixed;
        detail::refineLayoutCollisions(fixed,fixed.component(fixed.atoms[0].id),collisions);
        check(samePositions(fixed,before),"projection-bearing bond excludes reflection");
    }
    for(bool metal:{false,true}){
        auto fixed=original;if(metal)fixed.atoms[2].element=27;else fixed.atoms[2].protect=true;
        auto before=fixed;detail::refineLayoutCollisions(fixed,fixed.component(fixed.atoms[0].id),collisions);
        check(samePositions(fixed,before),"metal and explicitly protected components remain byte-identical");
    }
    Document ring;ring.ring({0,0},6);ring.atoms[0].label="LongLabel";auto ringBefore=ring;
    detail::refineLayoutCollisions(ring,ring.component(ring.atoms[0].id),{});
    check(samePositions(ring,ringBefore),"ring edges are never used as reflection axes");
    Document alkene;for(Vec p:std::vector<Vec>{{0,0},{30,0},{0,0},{30,0}})alkene.addAtom(p);
    for(size_t i=1;i<alkene.atoms.size();++i)alkene.addBond(alkene.atoms[i-1].id,alkene.atoms[i].id,i==2?BondKind::Double:BondKind::Single);
    const auto alkeneBefore=alkene;detail::refineLayoutCollisions(alkene,alkene.component(alkene.atoms[0].id),{});
    check(samePositions(alkene,alkeneBefore),"double bond and adjacent single bonds never reverse alkene geometry");
    auto settled=d;detail::refineLayoutCollisions(d,d.component(d.atoms[0].id),detail::layoutCollisions(d));
    check(detail::layoutCollisions(d).size()<=detail::layoutCollisions(settled).size(),"repeated refinement never increases collision count");
    auto imported=branchedImport(),beforeImport=imported;const auto beforeCollisions=detail::layoutCollisions(imported);
    auto report=cleanStructure(imported);
    check(report.protectedComponents==0,"public cleanup rescues branched import previously rejected for collisions");
    check(!samePositions(imported,beforeImport),"public cleanup applies the improved coordinates");
    for(const auto& b:imported.bonds){const double expected=30*bondLengthScale(imported.atom(b.a)->element,imported.atom(b.b)->element,b.kind);
        check(std::abs((imported.atom(b.a)->p-imported.atom(b.b)->p).length()-expected)<1e-6,"public cleanup uses YoungDraw bond-specific target lengths");}
    for(const auto& collision:detail::layoutCollisions(imported))check(beforeCollisions.count(collision)>0,"public cleanup introduces no new rendered collisions");
    const auto once=imported;cleanStructure(imported);for(size_t i=0;i<imported.atoms.size();++i)
        check((imported.atoms[i].p-once.atoms[i].p).length()<1e-5,"public cleanup is stable after the first refinement");
    auto unrelated=beforeImport;int freeA=unrelated.addAtom({900,900}),freeB=unrelated.addAtom({940,913});unrelated.addBond(freeA,freeB);
    const Vec freeAPosition=unrelated.atom(freeA)->p,freeBPosition=unrelated.atom(freeB)->p;
    cleanStructure(unrelated,{unrelated.bonds[0].id});
    check((unrelated.atom(freeA)->p-freeAPosition).length()==0&&(unrelated.atom(freeB)->p-freeBPosition).length()==0,"unselected molecules retain exact positions");
    std::cout<<"Layout refinement regression checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
