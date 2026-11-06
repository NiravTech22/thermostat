#pragma once
#include "Arduino.h"
struct Preferences {
 float storedTarget=26.3f;
 unsigned floatWrites=0;
 bool failWrite=false;
 bool begin(const char*,bool) {return true;}
 float getFloat(const char*,float) {return storedTarget;}
 String getString(const char*,const char*) {return "0123456789ABCDEF01234567";}
 size_t putString(const char*,const String &s) {return s.length();}
 size_t putFloat(const char*,float v) {
   if(failWrite) return 0;
   storedTarget=v;++floatWrites;return sizeof(float);
 }
};
