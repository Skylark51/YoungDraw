// Bond-flip collision search adapted from RDKit EmbeddedFrag.cpp.
// Copyright (C) 2004-2025 Greg Landrum and other RDKit contributors.
// All Rights Reserved. BSD-3-Clause; see resources/rdkit-license.txt.
// YoungDraw adaptation: rendered-label collisions, native bond lengths,
// deterministic bounded search, and conservative projection protection.
#include "layout_refine.h"
#include <map>

namespace yd::detail {
namespace {
bool metal(int e){return (e>=21&&e<=30)||(e>=39&&e<=48)||(e>=57&&e<=80)||e>=89;}
struct Flip {int a,b;std::vector<int> side;};
struct Score {size_t added=0,collisions=0;double density=0;};
bool better(const Score& a,const Score& b){
    if(a.added!=b.added)return a.added<b.added;
    if(a.collisions!=b.collisions)return a.collisions<b.collisions;
    return a.density<b.density-1e-7*std::max(1.,b.density);
}
}
// Rigid local alternatives for crowded coordination drawings and adjacent molecules.
void clearNearbyOverlaps(Document& d,const std::vector<int>& comp){
    std::set<int> ids(comp.begin(),comp.end()),owners=ids;
    std::map<int,std::vector<int>> adj;
    for(int id:comp)if(d.atom(id)->protect||d.isLocked(id))return;
    bool stereo=false;
    for(const auto& b:d.bonds)if(ids.count(b.a)){
        owners.insert(b.id);
        adj[b.a].push_back(b.b);
        adj[b.b].push_back(b.a);
        if(b.kind==BondKind::Wedge||b.kind==BondKind::Hash)stereo=true;
    }
    auto contacts=[&](){
        LayoutCollisions result;
        for(auto pair:layoutCollisions(d))
            if(owners.count(pair.first)||owners.count(pair.second))result.insert(pair);
        return result;
    };
    auto current=contacts();
    int budget=160;
    while(!current.empty()&&budget>0){
        std::map<int,Vec> saved,best;
        for(int id:comp)saved[id]=d.atom(id)->p;
        auto score=current.size();
        double cost=1e100;
        auto consider=[&](const std::vector<int>& moving){
            --budget;
            double movement=0;
            for(int id:moving)movement+=(d.atom(id)->p-saved.at(id)).length();
            auto trial=contacts();
            if(trial.size()<current.size()&&std::includes(current.begin(),current.end(),trial.begin(),trial.end())&&
               (trial.size()<score||(trial.size()==score&&movement<cost))){
                best.clear();
                for(int id:moving)best[id]=d.atom(id)->p;
                cost=movement;
                score=trial.size();
            }
            for(int id:moving)d.atom(id)->p=saved.at(id);
        };
        bool external=false;
        for(auto pair:current)if(!owners.count(pair.first)||!owners.count(pair.second))external=true;
        if(external){
            for(int step=1;step<=8&&score&&budget>0;++step)for(int i=0;i<12;++i){
                double angle=i*pi/6;
                Vec delta=Vec{std::cos(angle),std::sin(angle)}*(step*d.style.bondLength*.125);
                for(int id:comp)d.atom(id)->p=saved.at(id)+delta;
                consider(comp);
            }
        }
        if(!stereo&&score){
            for(int root:comp){
                if(!budget||!score)break;
                if(adj[root].size()<2)continue;
                if(d.atom(root)->element==8&&std::any_of(adj[root].begin(),adj[root].end(),
                    [&](int n){return metal(d.atom(n)->element);}))continue;
                for(int first:adj[root]){
                    if(budget<=0||!score)break;
                    std::vector<int> branch{first};
                    std::set<int> seen{first,root};
                    bool closure=false;
                    for(size_t i=0;i<branch.size();++i)for(int next:adj[branch[i]]){
                        if(next==root&&i)closure=true;
                        if(seen.insert(next).second)branch.push_back(next);
                    }
                    if(closure||(!metal(d.atom(root)->element)&&branch.size()>comp.size()/2))continue;
                    // Rotate the whole substituent, keeping every internal bond and ring intact.
                    for(int n=1;n<=8&&score&&budget>0;++n)for(int sign:{1,-1}){
                        double angle=sign*n*pi/24,c=std::cos(angle),s=std::sin(angle);
                        for(int id:branch){
                            Vec v=saved.at(id)-saved.at(root);
                            d.atom(id)->p=saved.at(root)+Vec{c*v.x-s*v.y,s*v.x+c*v.y};
                        }
                        consider(branch);
                    }
                }
            }
        }
        if(best.empty())break;
        for(auto p:best)d.atom(p.first)->p=p.second;
        current=contacts();
    }
}
void refineLayoutCollisions(Document& d,const std::vector<int>& comp,
                            const LayoutCollisions& originalCollisions){
    // Never reinterpret stereochemical, coordination, or explicitly fixed drawings.
    // The size/evaluation bounds keep cleanup interactive on large imports.
    if(comp.size()<4||comp.size()>100)return;
    std::set<int> ids(comp.begin(),comp.end()),owners=ids;
    std::map<int,std::vector<int>> neighbors;
    std::set<std::pair<int,int>> bonded;
    for(int id:comp)if(d.atom(id)->protect||d.isLocked(id)||metal(d.atom(id)->element))return;
    for(const auto& b:d.bonds)if(ids.count(b.a)){
        if(d.isLocked(b.id)||!b.customOrder.empty()||!b.customDisplay.empty()||
           (b.kind!=BondKind::Single&&b.kind!=BondKind::Double&&
            b.kind!=BondKind::Triple&&b.kind!=BondKind::Aromatic))return;
        neighbors[b.a].push_back(b.b);neighbors[b.b].push_back(b.a);
        owners.insert(b.id);bonded.insert(std::minmax(b.a,b.b));
    }
    auto score=[&](){
        Score result;
        for(const auto& pair:layoutCollisions(d))if(owners.count(pair.first)||owners.count(pair.second)){
            ++result.collisions;if(!originalCollisions.count(pair))++result.added;
        }
        // RDKit's inverse-square density, limited to nonbonded atoms in this molecule.
        const double length2=d.style.bondLength*d.style.bondLength;
        for(size_t i=0;i<comp.size();++i)for(size_t j=0;j<i;++j){
            if(bonded.count(std::minmax(comp[i],comp[j])))continue;
            Vec v=d.atom(comp[i])->p-d.atom(comp[j])->p;
            result.density+=length2/std::max(.001*length2,v.x*v.x+v.y*v.y);
        }
        return result;
    };
    Score current=score();if(!current.collisions)return;
    std::vector<Flip> flips;
    for(const auto& b:d.bonds){
        if(!ids.count(b.a)||b.kind!=BondKind::Single||neighbors[b.a].size()<2||neighbors[b.b].size()<2)continue;
        // A reflection adjacent to a double bond can reverse its drawn E/Z geometry.
        if(std::any_of(d.bonds.begin(),d.bonds.end(),[&](const Bond& other){
            return (other.a==b.a||other.b==b.a||other.a==b.b||other.b==b.b)&&
                   (other.kind==BondKind::Double||other.kind==BondKind::Triple);
        }))continue;
        std::set<int> seen{b.b};std::vector<int> side{b.b};
        for(size_t i=0;i<side.size();++i)for(int next:neighbors[side[i]]){
            if((side[i]==b.a&&next==b.b)||(side[i]==b.b&&next==b.a))continue;
            if(seen.insert(next).second)side.push_back(next);
        }
        if(seen.count(b.a))continue; // A bridge check excludes rings of every size.
        std::vector<int> other;for(int id:comp)if(!seen.count(id))other.push_back(id);
        if(other.size()<side.size())std::swap(side,other);
        flips.push_back({b.a,b.b,side});flips.push_back({b.a,b.b,other});
    }
    std::stable_sort(flips.begin(),flips.end(),[](const Flip& a,const Flip& b){return a.side.size()<b.side.size();});
    int evaluations=0;
    for(int pass=0;pass<8&&current.collisions&&evaluations<96;++pass){
        Score best=current;std::map<int,Vec> bestPoints;
        for(const auto& flip:flips){
            if(evaluations++>=96)break;
            Vec origin=d.atom(flip.a)->p,axis=d.atom(flip.b)->p-origin;
            double length=axis.length();if(length<.001)continue;axis=axis*(1./length);
            std::map<int,Vec> saved;Vec beforeCenter,afterCenter;
            for(int id:comp){saved[id]=d.atom(id)->p;beforeCenter=beforeCenter+saved[id];}
            for(int id:flip.side){
                // Leave both endpoints exactly fixed, avoiding floating point drift.
                if(id==flip.a||id==flip.b)continue;
                auto* atom=d.atom(id);Vec v=atom->p-origin;
                atom->p=origin+axis*(2*(v.x*axis.x+v.y*axis.y))-v;
            }
            // Preserve the molecule's document position on repeated cleanup.
            // Score this translation too, including collisions with nearby molecules.
            for(int id:comp)afterCenter=afterCenter+d.atom(id)->p;
            const Vec shift=(beforeCenter-afterCenter)*(1./comp.size());
            for(int id:comp)d.atom(id)->p=d.atom(id)->p+shift;
            const auto trial=score();
            if(better(trial,best)){best=trial;bestPoints.clear();for(const auto& p:saved)bestPoints[p.first]=d.atom(p.first)->p;}
            for(const auto& p:saved)d.atom(p.first)->p=p.second;
        }
        if(bestPoints.empty())break;
        for(const auto& p:bestPoints)d.atom(p.first)->p=p.second;
        current=best;
    }
}
}
