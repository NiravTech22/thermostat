#pragma once
#include <cassert>
struct Servo {
 bool attachedFlag=false, failAttach=false;
 int lastAngle=-1;
 unsigned writes=0;
 void setPeriodHertz(int hz) {assert(hz==50);}
 int attach(int pin,int lo,int hi) {assert(pin==18 && lo==500 && hi==2500);attachedFlag=!failAttach;return attachedFlag;}
 bool attached() {return attachedFlag;}
 void detach() {attachedFlag=false;}
 void write(int angle) {assert(angle==30 || angle==180);lastAngle=angle;++writes;}
};
