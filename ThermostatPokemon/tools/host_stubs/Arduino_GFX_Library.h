#pragma once
#include "Arduino.h"
#include <cassert>
#define GFX_NOT_DEFINED -1
inline std::array<uint16_t,360*360> framebuffer;
inline unsigned tileWrites=0;
class Arduino_DataBus {};
class Arduino_ESP32SPI:public Arduino_DataBus {
 public: Arduino_ESP32SPI(int,int,int,int,int) {}
};
class Arduino_GFX {
 public:
 bool begin(int speed) {assert(speed==20000000);return true;}
 void draw16bitRGBBitmap(int x,int y,uint16_t *data,int w,int h) {
   assert(x>=0 && y>=0 && x+w<=360 && y+h<=360 && w*h<=4320);
   ++tileWrites;
   for(int row=0;row<h;++row) for(int col=0;col<w;++col)
     framebuffer[(y+row)*360+x+col]=data[row*w+col];
 }
};
