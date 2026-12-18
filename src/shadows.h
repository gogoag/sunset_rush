#pragma once
#include "roadside.h"

namespace rush {
// Separate RGB565 codes keep bumper, headlamp and sign colours out of the mask.
constexpr Color coastWhite=rgb(0xfff1da), coastYellow=rgb(0xffd853), coastRed=rgb(0xff3a5d);
constexpr Color coastInland=rgb(0xfca868), coastShore=rgb(0xf1a36a);
constexpr Color coastShoulderA=rgb(0xe7916f), coastShoulderB=rgb(0xffad78);
void beginShadows(V sun,const RoadEdge* edges,int count,int base,bool enabled);
void palmShadow(V foot,V top,V up,V across,float size);
void villaShadow(V origin,V right,V up,V front,float height);
void lighthouseShadow(V origin,V up);
void vehicleShadow(const Frame& chassis);
void maskShadows();
void applyShadows(int strength=32);
}
