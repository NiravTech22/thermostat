#pragma once
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <string>
#include <array>
#define PROGMEM
#define OUTPUT 1
#define INPUT 0
#define LOW 0
#define HIGH 1
#define ADC_11db 3
class String {
 public:
  std::string value;
  String()=default;
  String(const char *s):value(s) {}
  String(const std::string &s):value(s) {}
  String(uint32_t n):value(std::to_string(n)) {}
  String(float n,int digits) { char b[64]; snprintf(b,sizeof(b),"%.*f",digits,n); value=b; }
  const char *c_str() const {return value.c_str();}
  size_t length() const {return value.size();}
  String substring(size_t pos) const {return value.substr(pos);}
  void replace(const char *a,const char *b) {
    size_t p=0;
    while((p=value.find(a,p))!=std::string::npos) {value.replace(p,strlen(a),b);p+=strlen(b);}
  }
  String &operator+=(const String &s) {value+=s.value;return *this;}
  friend String operator+(const String &a,const String &b) {return a.value+b.value;}
  friend bool operator==(const String &a,const String &b) {return a.value==b.value;}
  friend bool operator!=(const String &a,const String &b) {return !(a==b);}
};
inline uint32_t fakeMillis=0,fakeMv=2475;
inline int fakePot=0;
inline unsigned thermReads=0,potReads=0;
inline std::array<int,40> pinLevels{};
inline uint32_t analogReadMilliVolts(int p) {if(p!=34) abort();++thermReads;return fakeMv;}
inline int analogRead(int p) {if(p!=32) abort();++potReads;return fakePot;}
inline uint32_t millis() {return fakeMillis;}
inline void delayMicroseconds(int) {}
inline void delay(int) {}
inline void pinMode(int,int) {}
inline void digitalWrite(int p,int v) {pinLevels.at(p)=v;}
inline void analogReadResolution(int) {}
inline void analogSetPinAttenuation(int,int) {}
inline void yield() {}
struct SerialStub {
 void begin(int) {}
 template<class T> void print(T) {}
 template<class T> void println(T) {}
 template<class... Args> void printf(const char*,Args...) {}
};
inline SerialStub Serial;
