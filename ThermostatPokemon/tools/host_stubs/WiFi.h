#pragma once
#include "Arduino.h"
#define WIFI_AP 2
struct WiFiStub {
 void mode(int) {}
 String macAddress() {return "AA:BB:CC:DD:EE:FF";}
 bool softAP(const char*,const char*,int,bool,int) {return true;}
 String softAPIP() {return "192.168.4.1";}
};
inline WiFiStub WiFi;
