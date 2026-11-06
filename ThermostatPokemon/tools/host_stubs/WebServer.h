#pragma once
#include "Arduino.h"
#include <functional>
#include <map>
#define HTTP_GET 0
#define HTTP_POST 1
struct WebServer {
 std::map<std::string,std::function<void()>> routes;
 std::map<std::string,String> args;
 String password;
 int responseCode=0;
 String responseBody;
 unsigned polls=0;
 explicit WebServer(int) {}
 void collectHeaders(const char**,int) {}
 void on(const char *path,int method,std::function<void()> f) {routes[std::to_string(method)+path]=f;}
 void onNotFound(std::function<void()> f) {routes["404"]=f;}
 void begin() {}
 void handleClient() {++polls;}
 String header(const char*) {return password;}
 bool hasArg(const char *name) {return args.count(name)>0;}
 String arg(const char *name) {return args[name];}
 void sendHeader(const char*,const char*) {}
 void send(int code,const char*,const String &body) {responseCode=code;responseBody=body;}
 void request(const char *path,int method) {
   auto r=routes.find(std::to_string(method)+path);
   (r==routes.end() ? routes["404"] : r->second)();
 }
};
