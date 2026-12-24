#pragma once
#include "model.h"

namespace yd::geometry {
constexpr double bent=104.5*pi/180;
constexpr double tetrahedral=109.5*pi/180;
constexpr double trigonal=2*pi/3;

// Angles for a drawing, with implicit aldehyde H counted at carbonyl C.
inline double twoArms(bool linear,int doubles,int element){
    if(linear||doubles==2)return pi;
    return doubles==1&&element==6?trigonal:bent;
}
inline std::vector<double> projectedFour(double base){
    return {base+tetrahedral,base-tetrahedral,base+pi,base+pi-tetrahedral,base-pi+tetrahedral};
}
inline bool metal(int z){
    return (z>=21&&z<=30)||(z>=39&&z<=48)||(z>=57&&z<=80)||z>=89;
}

// Only reorient complete, isolated stars. Never rotate a substituent in a larger molecule.
inline bool alignTerminalGroup(Document& d,int touched,bool apply=true){
    const auto* atom=d.atom(touched);
    if(!atom)return false;
    auto ids=d.component(touched);
    if(ids.size()!=3&&ids.size()!=4)return false;
    int center=0;
    std::vector<int> ends;
    for(int id:ids){
        auto* a=d.atom(id);
        if(a->protect||d.isLocked(id))return false;
        int degree=0;
        for(const auto& bond:d.bonds)if(bond.a==id||bond.b==id)++degree;
        if(degree==int(ids.size())-1&&!metal(a->element))center=id;
        else ends.push_back(id);
    }
    if(!center||ends.size()+1!=ids.size())return false;
    const bool linear=ends.size()==2;
    const int terminal=d.atom(ends.front())->element;
    if(linear&&(d.atom(center)->element!=6||terminal!=8))return false;
    Vec origin=d.atom(center)->p;
    for(int id:ends){
        if(d.atom(id)->element!=terminal)return false;
        int degree=0;
        for(const auto& b:d.bonds)if(b.a==id||b.b==id){
            if((b.a!=center&&b.b!=center)||b.kind!=(linear?BondKind::Double:BondKind::Single))return false;
            ++degree;
        }
        if(degree!=1)return false;
    }
    if(!apply)return true;
    auto azimuth=[&](int id){auto v=d.atom(id)->p-origin;return std::atan2(v.y,v.x);};
    std::sort(ends.begin(),ends.end(),[&](int a,int b){return linear?d.atom(a)->p.x<d.atom(b)->p.x:azimuth(a)<azimuth(b);});
    double length=defaultBondLength(d,center,linear?BondKind::Double:BondKind::Single,terminal);
    for(size_t i=0;i<ends.size();++i){
        double angle=(int(i)-1)*trigonal;
        Vec u=linear?Vec{i?1.:-1.,0}:Vec{std::cos(angle),std::sin(angle)};
        d.atom(ends[i])->p=origin+u*length;
    }
    return true;
}

// Display an implicit formyl hydrogen without changing the editable atom list.
inline std::optional<Document> withFormylHydrogens(const Document& source){
    std::optional<Document> result;
    for(const auto& carbon:source.atoms){
        if(carbon.element!=6||carbon.charge||carbon.radical||carbon.explicitH==0||
           (!carbon.label.empty()&&carbon.label!="C"))continue;
        int oxygen=0,substituent=0,degree=0;
        for(const auto& b:source.bonds)if(b.a==carbon.id||b.b==carbon.id){
            ++degree;
            int other=b.a==carbon.id?b.b:b.a;
            int z=source.atom(other)->element;
            if(z==8&&b.kind==BondKind::Double)oxygen=other;
            if(z==6&&b.kind==BondKind::Single)substituent=other;
        }
        if(degree!=2||!oxygen||!substituent||source.hydrogens(carbon.id)!=1)continue;
        Vec vacant;
        for(int id:{oxygen,substituent}){
            Vec v=carbon.p-source.atom(id)->p;
            vacant=vacant+v*(1/std::max(.001,v.length()));
        }
        if(vacant.length()<.01){
            Vec axis=source.atom(oxygen)->p-carbon.p;
            vacant={axis.y,-axis.x};
            if(vacant.length()<.01)vacant={0,1};
        }
        if(!result)result=source;
        double length=source.style.bondLength*carbon.drawingScale;
        int h=result->addAtom(carbon.p+vacant*(length/vacant.length()),1);
        auto* label=result->atom(h);
        label->drawingScale=carbon.drawingScale;
        label->labelFont=carbon.labelFont;
        label->labelSize=carbon.labelSize;
        label->labelFace=carbon.labelFace;
        label->color=carbon.color;
        result->atom(carbon.id)->explicitH=0;
        result->addBond(carbon.id,h);
    }
    return result;
}
}
