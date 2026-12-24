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
}
