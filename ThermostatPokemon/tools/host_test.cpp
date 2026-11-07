#include <cassert>
#include <fstream>
#include <iostream>
#include "../PokemonDisplay.cpp"
#include "../ThermostatApp.cpp"
#include "../ThermostatPokemon.ino"

void runFor(uint32_t ms) {
  for(uint32_t n=0;n<ms;n+=10) {fakeMillis+=10;loop();}
}
void snapshot(const char *path) {
  std::ofstream f(path,std::ios::binary);f<<"P6\n360 360\n255\n";
  for(auto c:framebuffer) {
    unsigned char b[]={static_cast<unsigned char>((c>>11)*255/31),static_cast<unsigned char>(((c>>5)&63)*255/63),static_cast<unsigned char>((c&31)*255/31)};
    f.write((char*)b,3);
  }
}
void finishDisplay() {
  for(int i=0;i<60;++i) PokemonDisplay::service(Thermostat::control,Thermostat::moving,fakeMillis);
}
int main() {
  using namespace Thermostat;
  Dial endpointTest;endpointTest.seed(2000);
  float detectedTarget=20;
  for(int i=0;i<100;++i) if(endpointTest.update(4095)) detectedTarget=endpointTest.target();
  assert(detectedTarget==30.0f);
  for(int i=0;i<100;++i) if(endpointTest.update(0)) detectedTarget=endpointTest.target();
  assert(detectedTarget==10.0f);
  setup();
  assert(!control.enabled && !control.commandedOn);
  assert(servo.lastAngle==180 && moving);
  assert(fabsf(control.temperature-25.0f)<0.01f);
  assert(fabsf(control.target-26.3f)<0.01f);
  assert(pinLevels[15]==LOW);
  runFor(400);assert(pinLevels[15]==HIGH);
  runFor(300);assert(!moving && !servo.attached());
  runFor(4200);assert(PokemonDisplay::awake());
  runFor(100);assert(!PokemonDisplay::awake() && pinLevels[15]==LOW);
  unsigned beforeTiles=tileWrites,beforeSamples=thermReads,beforePolls=server.polls;
  runFor(1000);
  assert(tileWrites==beforeTiles && thermReads>beforeSamples && server.polls>beforePolls);
  assert(!control.enabled && fabsf(control.target-26.3f)<0.01f);

  // Real motion wakes promptly and enables only through Control::enable().
  fakePot=3500;runFor(60);
  assert(PokemonDisplay::awake() && pinLevels[15]==HIGH && control.enabled);
  assert(!control.commandedOn); // 30-second boot/restart lockout.
  assert(prefs.floatWrites==0); // Not writing flash on every ADC change.
  runFor(600);finishDisplay();snapshot("dial_wait.ppm");
  assert(control.target>=27.0f && control.target<=27.2f);
  runFor(1500);assert(prefs.floatWrites==1);
  assert(fabsf(prefs.storedTarget-control.target)<0.01f);
  runFor(5000);assert(!PokemonDisplay::awake());
  beforeTiles=tileWrites;
  while(fakeMillis<30100) runFor(10);
  assert(control.commandedOn && servo.lastAngle==30);
  runFor(800);assert(!moving && !servo.attached());
  assert(tileWrites==beforeTiles); // Heating continues with dark LCD.

  // A web change must survive stationary physical dial readings.
  server.password=key;server.args={{"target","22.0"},{"mode","auto"}};
  server.request("/api/settings",HTTP_POST);
  assert(server.responseCode==200 && !control.commandedOn && servo.lastAngle==180);
  runFor(1000);assert(control.target==22.0f);
  assert(!PokemonDisplay::awake());
  // Authentication and validation.
  server.password="wrong";server.request("/api/settings",HTTP_POST);assert(server.responseCode==401);
  server.password=key;
  for(const char *bad:{"nan","inf","31","9","20oops",""}) {
    server.args={{"target",bad},{"mode","auto"}};server.request("/api/settings",HTTP_POST);
    assert(server.responseCode==400 && control.target==22.0f);
  }
  server.args={{"target","27.0"},{"mode","auto"}};server.request("/api/settings",HTTP_POST);
  runFor(31000);assert(control.commandedOn);

  // Sensor fault while asleep must command OFF; rotation cannot clear it.
  fakeMv=0;runFor(250);
  assert(control.fault==Control::SENSOR && !control.enabled && !control.commandedOn && servo.lastAngle==180);
  fakePot=3000;runFor(80);assert(PokemonDisplay::awake() && !control.enabled);
  finishDisplay();snapshot("sensor_fault.ppm");
  server.args={{"target","25.0"},{"mode","auto"}};server.request("/api/settings",HTTP_POST);
  assert(server.responseCode==409);
  server.request("/api/reset",HTTP_POST);assert(server.responseCode==409);
  fakeMv=2475;runFor(300);assert(control.fault==Control::SENSOR);
  server.request("/api/reset",HTTP_POST);
  assert(server.responseCode==200 && control.fault==Control::NONE && !control.enabled);

  // Resting ADC noise neither wakes nor enables, including after an API OFF.
  runFor(6000);server.request("/api/off",HTTP_POST);assert(server.responseCode==200);
  dial.seed(2000);fakePot=2000;
  for(int i=0;i<1200;++i) {fakePot=2000+(i%2 ? 6 : -6);runFor(10);}
  assert(!control.enabled && !PokemonDisplay::awake());

  // Timeout comparison remains correct across millis rollover.
  fakePot=2000;dial.seed(fakePot);fakeMillis=0xFFFFFF00u;
  lastDialActivity=lastPotSample=fakeMillis;lastSample=fakeMillis;
  PokemonDisplay::wake();
  fakeMillis=lastDialActivity+4999;loop();assert(PokemonDisplay::awake());
  fakeMillis=lastDialActivity+5000;loop();assert(!PokemonDisplay::awake());

  // Persistence failure is reported; active target remains applied.
  prefs.failWrite=true;server.args={{"target","28.0"},{"mode","off"}};
  server.request("/api/settings",HTTP_POST);
  assert(server.responseCode==500 && control.target==28.0f && savePending);
  prefs.failWrite=false;runFor(1100);assert(!savePending && prefs.storedTarget==28.0f);

  // Fault latching and immediate overtemperature shutdown in the original controller.
  control.sample(36);regulate();assert(control.fault==Control::OVERHEAT && !control.enabled);
  control.sample(33);assert(!control.clearFault());
  control.sample(25);assert(control.clearFault() && !control.enabled);
  servo.detach();servo.failAttach=true;moveSwitch(true);
  assert(control.fault==Control::ACTUATOR && !control.enabled && !control.clearFault());

  // All six character states use the actual renderer, one tile per service call.
  control=Control{};control.sample(23.4f);control.setTarget(24.5f);
  moving=false;PokemonDisplay::wake();
  for(int p=0;p<6;++p) {
    PokemonDisplay::carousel=p;PokemonDisplay::lastCharacter=fakeMillis;
    for(int i=0;i<60;++i) {
      unsigned old=tileWrites;
      PokemonDisplay::service(control,false,fakeMillis);
      assert(tileWrites-old<=1);
    }
    char path[40];snprintf(path,sizeof(path),"pokemon_%d.ppm",p);snapshot(path);
  }
  assert(sizeof(PokemonDisplay::pixels)==8640);
  std::cout<<"PASS: boot OFF, preserved target/calibration, exact 5-second sleep, prompt wake, noise rejection, servo angles/travel, regulation while asleep, restart lockout, faults/reset, API auth/validation, deferred save/retry, millis rollover, all six rendered characters, one tile per loop.\n";
}
