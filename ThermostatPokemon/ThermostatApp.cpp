#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <ESP32Servo.h>
#include <esp_system.h>
#include <cmath>
#include <cstdlib>
#include "ThermostatApp.h"
#include "BoardConfig.h"
#include "Control.h"
#include "Dial.h"
#include "PokemonDisplay.h"
#include "ThermalLearning.h"

namespace Thermostat {
constexpr float VCC_MV=3300.0f, FIXED_R=10000.0f, NOMINAL_R=30000.0f;
constexpr float BETA=3950.0f, NOMINAL_K=298.15f;
Servo servo;
WebServer server(80);
Preferences prefs;
ThermalLearning thermal;
bool thermalEverSaved=false;
uint32_t thermalSavedUpdates=0,lastThermalSave=0,lastThermalSaveAttempt=0;
Control control;
Dial dial;
String key;
bool moving=false, savePending=false;
uint32_t motionStart=0, lastSample=0, lastPotSample=0, lastDialActivity=0, lastTargetChange=0;
float savedTarget=24.5f;

void learnThermal() {
  const uint32_t now=millis();
  const bool valid=control.fault==Control::NONE && uint32_t(now-lastSample)<=2000;
  if (thermal.observe(now,control.temperature,control.commandedOn,valid)) {
    const auto s=thermal.adaptive.status(now);
    const auto b=thermal.baseline.status();
    Serial.printf("THERMAL t=%.2f duty=%.2f residual=%.3f rls_ready=%d change=%d baseline_ready=%d baseline_hours=%.2f\n",
      s.temperatureC,s.duty,s.residualC,s.ready,(int)s.change,b.ready,b.acceptedHours);
  }
}

void loadThermal() {
  ThermalBaseline::Snapshot saved{};
  if (prefs.getBytesLength("thermal_v1")==sizeof(saved) &&
      prefs.getBytes("thermal_v1",&saved,sizeof(saved))==sizeof(saved) && thermal.restore(saved)) {
    thermalEverSaved=true;
    thermalSavedUpdates=thermal.baseline.status().updates;
    Serial.println("Thermal defaults restored. Adaptive model will verify against fresh readings.");
  }
  lastThermalSave=millis();
}

void saveThermalIfDue() {
  const uint32_t now=millis();
  const auto b=thermal.baseline.status();
  // First checkpoint after 120 accepted intervals, then at most once per six hours.
  // Never write during servo travel; failed writes retry no faster than once/minute.
  if (moving || b.updates==thermalSavedUpdates || b.updates<120 ||
      (thermalEverSaved && uint32_t(now-lastThermalSave)<21600000U) ||
      uint32_t(now-lastThermalSaveAttempt)<60000U) return;
  lastThermalSaveAttempt=now;
  const auto saved=thermal.baseline.snapshot();
  if (prefs.putBytes("thermal_v1",&saved,sizeof(saved))!=sizeof(saved)) {
    Serial.println("Thermal defaults could not be saved; learning continues in RAM."); return;
  }
  thermalSavedUpdates=b.updates; thermalEverSaved=true; lastThermalSave=now;
}

float readTemperatureC() {
  uint32_t sum=0;
  for (int i=0; i<32; ++i) {
    uint32_t mv=analogReadMilliVolts(Board::thermistor);
    if (mv<150 || mv>3050) return NAN;
    sum+=mv;
    delayMicroseconds(200);
  }
  float mv=sum/32.0f;
  float resistance=FIXED_R*mv/(VCC_MV-mv);
  return 1.0f/(1.0f/NOMINAL_K+logf(resistance/NOMINAL_R)/BETA)-273.15f;
}

int readPot() {
  uint32_t sum=0;
  for (int i=0; i<8; ++i) sum+=analogRead(Board::potentiometer);
  return (int)((sum+4)/8);
}

void moveSwitch(bool on) {
  if (!servo.attached()) servo.attach(Board::servo,500,2500);
  if (!servo.attached()) {
    control.fault=Control::ACTUATOR;
    control.enabled=false;
    moving=false;
    learnThermal();
    Serial.println("Servo attach failed. Physically turn heater OFF.");
    return;
  }
  servo.write(on ? Board::angleOn : Board::angleOff);
  motionStart=millis(); moving=true;
  control.committed(on,motionStart);
  learnThermal(); // Integrate previous command up to this timestamp, then record new command.
  Serial.printf("Switch command: %s (physical position unverified)\n",on ? "ON" : "OFF");
}

void regulate() {
  bool desired=control.desired(millis());
  if (desired!=control.commandedOn && control.fault!=Control::ACTUATOR) moveSwitch(desired);
}

void serviceServoAndSensor() {
  uint32_t now=millis();
  if (moving && uint32_t(now-motionStart)>=Board::travelMs) {
    servo.detach(); moving=false;
  }
  if (uint32_t(now-lastSample)>=Board::sampleMs) {
    control.sample(readTemperatureC()); lastSample=millis();
    learnThermal();
  }
  regulate();
}

const char *faultName() {
  switch (control.fault) {
    case Control::SENSOR: return "sensor";
    case Control::OVERHEAT: return "overtemperature";
    case Control::ACTUATOR: return "servo_attach";
    default: return "none";
  }
}

String thermalJson() {
  const uint32_t now=millis();
  const auto r=thermal.adaptive.status(now);
  const auto b=thermal.baseline.status();
  const bool valid=control.fault==Control::NONE && uint32_t(now-lastSample)<=2000 && std::isfinite(control.temperature);
  auto number=[](double value,int digits=4) -> String {
    return std::isfinite(value) ? String((float)value,digits) : String("null");
  };
  const char *change=r.change==ThermalRLS::Change::UnexpectedCooling ? "unexpected_cooling" :
    r.change==ThermalRLS::Change::UnexpectedWarming ? "unexpected_warming" : "none";
  String json="{\"advisoryOnly\":true,\"heaterInput\":\"commanded_unverified\",\"rls\":{\"ready\":";
  json+=String(r.ready && valid ? "true":"false");
  json+=",\"fresh\":"+String(r.fresh && valid ? "true":"false");
  json+=",\"updates\":"+String(r.updates);
  json+=",\"adapting\":"+String(r.adapting ? "true":"false");
  json+=",\"change\":\""+String(change)+"\"";
  json+=",\"lossPerMinute\":"+number(r.lossPerMinute);
  json+=",\"heatCPerMinute\":"+number(r.heatCPerMinute);
  json+=",\"driftCPerMinuteAt22C\":"+number(r.driftCPerMinute);
  json+=",\"residualC\":"+number(r.residualC);
  json+=",\"lastIntervalDuty\":"+number(r.duty);
  json+=",\"lambda\":"+number(r.lambda);
  json+=",\"forecast5MinHeaterOffC\":"+number(valid ? thermal.adaptive.predictC(now,control.temperature,false):NAN);
  json+=",\"forecast5MinHeaterOnC\":"+number(valid ? thermal.adaptive.predictC(now,control.temperature,true):NAN)+"}";
  json+=",\"baseline\":{\"ready\":"+String(b.ready ? "true":"false");
  json+=",\"updates\":"+String(b.updates);
  json+=",\"acceptedHours\":"+number(b.acceptedHours,2);
  json+=",\"halfLifeDays\":3,\"lossPerMinute\":"+number(b.lossPerMinute);
  json+=",\"heatCPerMinute\":"+number(b.heatCPerMinute);
  json+=",\"driftCPerMinuteAt22C\":"+number(b.driftCPerMinute);
  json+=",\"forecast5MinHeaterOffC\":"+number(valid ? thermal.baseline.predictC(control.temperature,false):NAN);
  json+=",\"forecast5MinHeaterOnC\":"+number(valid ? thermal.baseline.predictC(control.temperature,true):NAN);
  json+=",\"skippedIntervalsThisBoot\":"+String(thermal.baselineSkipped);
  json+=",\"quarantineSecondsRemaining\":"+String((uint32_t)thermal.baselineQuarantineLeft*30U);
  json+=",\"savedUpdates\":"+String(thermalSavedUpdates)+"}}";
  return json;
}

void status() {
  String json="{\"temperature\":";
  json+=std::isfinite(control.temperature) ? String(control.temperature,2) : "null";
  json+=",\"target\":"+String(control.target,1);
  json+=",\"mode\":\""+String(control.enabled ? "auto" : "off")+"\"";
  json+=",\"commandedOn\":"+String(control.commandedOn ? "true" : "false");
  json+=",\"moving\":"+String(moving ? "true" : "false");
  json+=",\"fault\":\""+String(faultName())+"\"";
  json+=",\"lockoutSeconds\":"+String((control.remaining(millis())+999)/1000);
  json+=",\"sampleAgeMs\":"+String(uint32_t(millis()-lastSample));
  json+=",\"displayAwake\":"+String(PokemonDisplay::awake() ? "true" : "false");
  json+=",\"thermal\":"+thermalJson()+"}";
  server.sendHeader("Cache-Control","no-store");
  server.send(200,"application/json",json);
}

bool authenticated() {
  if (key.length()>=16 && server.header("X-Control-Key")==key) return true;
  server.send(401,"application/json","{\"error\":\"Incorrect controller password\"}");
  return false;
}

bool saveTarget() {
  if (fabsf(savedTarget-control.target)<0.01f) { savePending=false; return true; }
  if (prefs.putFloat("target",control.target)!=sizeof(float)) {
    Serial.println("Target could not be saved; live target remains active.");
    lastTargetChange=millis(); // Retry no faster than once a second.
    savePending=true;
    return false;
  }
  savedTarget=control.target; savePending=false;
  return true;
}

void settings() {
  if (!authenticated()) return;
  if (!server.hasArg("target") || !server.hasArg("mode")) {
    server.send(400,"application/json","{\"error\":\"target and mode are required\"}"); return;
  }
  String raw=server.arg("target"), mode=server.arg("mode");
  char *end=nullptr;
  float target=strtof(raw.c_str(),&end);
  if (raw.length()==0 || end==raw.c_str() || *end!='\0' || !std::isfinite(target) || target<10 || target>30 || (mode!="off" && mode!="auto")) {
    server.send(400,"application/json","{\"error\":\"Use target 10-30 C and auto/off mode\"}"); return;
  }
  if (mode=="auto" && !control.enable()) {
    server.send(409,"application/json","{\"error\":\"Resolve and reset the fault before enabling\"}"); return;
  }
  if (mode=="off") control.enabled=false;
  control.setTarget(target);
  regulate();
  if (!saveTarget()) {
    server.send(500,"application/json","{\"error\":\"Target applied but not saved; retrying\"}"); return;
  }
  status();
}

void handleDial() {
  uint32_t now=millis();
  if (uint32_t(now-lastPotSample)>=10) {
    lastPotSample=now;
    if (dial.update(readPot())) {
      lastDialActivity=now;
      PokemonDisplay::wake();
      float target=dial.target();
      if (fabsf(control.target-target)>0.01f) {
        control.setTarget(target);
        savePending=true;
        lastTargetChange=now;
      }
      // Never clears a fault. Seeded boot readings cannot reach this branch.
      if (Board::enableOnDial) control.enable();
      regulate();
    }
  }
  if (PokemonDisplay::awake() && uint32_t(now-lastDialActivity)>=Board::screenTimeoutMs) {
    PokemonDisplay::sleep();
  }
  if (savePending && uint32_t(now-lastDialActivity)>=Board::saveQuietMs &&
      uint32_t(now-lastTargetChange)>=Board::saveQuietMs) saveTarget();
}

void setupApi() {
  const char *headers[]={"X-Control-Key"};
  server.collectHeaders(headers,1);
  server.on("/api/status",HTTP_GET,[] { if (authenticated()) status(); });
  server.on("/api/thermal",HTTP_GET,[] {
    if (!authenticated()) return;
    server.sendHeader("Cache-Control","no-store");
    server.send(200,"application/json",thermalJson());
  });
  server.on("/api/settings",HTTP_POST,settings);
  server.on("/api/off",HTTP_POST,[] {
    if (!authenticated()) return;
    control.enabled=false;
    if (control.fault!=Control::ACTUATOR) moveSwitch(false);
    status();
  });
  server.on("/api/reset",HTTP_POST,[] {
    if (!authenticated()) return;
    control.sample(readTemperatureC()); lastSample=millis();
    learnThermal();
    if (!control.clearFault()) {
      server.send(409,"application/json","{\"error\":\"Fault still present\"}"); return;
    }
    regulate(); status();
  });
  server.onNotFound([] { server.send(404,"application/json","{\"error\":\"Not found\"}"); });
  server.begin();
}
} // namespace Thermostat

void thermostatSetup() {
  using namespace Thermostat;
  Serial.begin(115200);
  pinMode(Board::backlight,OUTPUT);
  digitalWrite(Board::backlight,LOW);
  analogReadResolution(12);
  analogSetPinAttenuation(Board::thermistor,ADC_11db);
  analogSetPinAttenuation(Board::potentiometer,ADC_11db);
  pinMode(Board::potentiometer,INPUT);
  servo.setPeriodHertz(50);
  control.enabled=false;
  moveSwitch(false);

  if (!prefs.begin("thermostat",false)) Serial.println("Preferences unavailable; settings may not persist.");
  loadThermal();
  control.setTarget(prefs.getFloat("target",24.5f));
  savedTarget=control.target;
  key=prefs.getString("key","");
  if (key.length()<16) {
    char generated[25];
    snprintf(generated,sizeof(generated),"%08lx%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random(),(unsigned long)esp_random());
    key=generated;
    prefs.putString("key",key);
    Serial.print("New controller password (local USB): "); Serial.println(key);
  }

  WiFi.mode(WIFI_AP);
  String ssid="ServoThermostat-"+WiFi.macAddress().substring(12);
  ssid.replace(":","");
  bool apStarted=WiFi.softAP(ssid.c_str(),key.c_str(),1,false,2);
  Serial.printf("Wi-Fi AP started: %s\n",apStarted ? "YES" : "NO");
  Serial.print("SSID: "); Serial.println(ssid);
  Serial.print("Actual AP address: "); Serial.println(WiFi.softAPIP());

  control.sample(readTemperatureC()); lastSample=millis();
  // Read the physical position without changing target or enabling AUTO.
  dial.seed(readPot());
  if (!PokemonDisplay::begin(millis())) {
    Serial.println("LCD initialization failed. Sensor, OFF command and API remain operational.");
  }
  lastDialActivity=lastPotSample=millis();
  setupApi();
  serviceServoAndSensor();
}

void thermostatLoop() {
  using namespace Thermostat;
  serviceServoAndSensor();
  handleDial();
  server.handleClient();
  // A request may change the desired output. Service before each short LCD tile.
  serviceServoAndSensor();
  PokemonDisplay::service(control,moving,millis());
  saveThermalIfDue();
  delay(1);
}
