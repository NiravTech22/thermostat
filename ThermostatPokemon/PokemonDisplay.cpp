#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <Arduino_GC9B72.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "BoardConfig.h"
#include "PokemonDisplay.h"
#include "ui_assets.h"

namespace PokemonDisplay {
namespace {
Arduino_DataBus *bus = new Arduino_ESP32SPI(Board::displayDC, Board::displayCS, Board::displaySCK, Board::displayMOSI, GFX_NOT_DEFINED);
Arduino_GFX *gfx = new Arduino_GC9B72(bus, Board::displayReset, 0, false, 360, 360);
constexpr int SCREEN = 360, TILE_H = 12, POKEMON_COUNT = 6;
constexpr float PI_F = 3.14159265358979323846f;
constexpr uint16_t INK = 0xF7BE, MUTED = 0x7CD3, COLOR_FAULT = 0xFBCD;
static const float BOUND[] = {5.0f, 15.0f, 25.0f};
static const uint16_t ACCENT[] = {0x8EFF, 0xADBF, 0x86F9, 0xFD8E};
static uint16_t pixels[SCREEN*TILE_H];
static int clipX=0, clipY=0, clipW=SCREEN, clipH=TILE_H;
static int theme=2, character=0, litTicks=0, carousel=0;
static char reading[16]="24.5";
static bool ready=false, isAwake=false, drawing=false, validFrame=false, bootFrame=true;
static int nextRow=0;
static uint32_t lastCharacter=0;
struct Frame {
  int targetDeci=245, currentDeci=0, characterIndex=0;
  bool currentValid=false, enabled=false, on=false, moving=false;
  Control::Fault fault=Control::NONE;
  uint32_t waitSeconds=0;
  bool operator==(const Frame &b) const {
    return targetDeci==b.targetDeci && currentDeci==b.currentDeci && characterIndex==b.characterIndex &&
      currentValid==b.currentValid && enabled==b.enabled && on==b.on && moving==b.moving &&
      fault==b.fault && waitSeconds==b.waitSeconds;
  }
};
static Frame active, finished;

int themeFor(float t, int cur) {
  int raw = t < BOUND[0] ? 0 : t < BOUND[1] ? 1 : t < BOUND[2] ? 2 : 3;
  if (cur >= 0 && raw != cur && abs(raw - cur) == 1) {
    float b = raw > cur ? BOUND[cur] : BOUND[cur - 1];
    if (fabsf(t - b) < 0.5f) return cur;
  }
  return raw;
}

// Alpha compositing in native RGB565; assets already have smooth raster edges.
uint16_t blend565(uint16_t bg, uint16_t fg, uint8_t alpha) {
  if (alpha == 255) return fg;
  if (alpha == 0) return bg;
  const unsigned inv = 255 - alpha;
  unsigned r = (((bg >> 11) * inv + (fg >> 11) * alpha + 127) / 255);
  unsigned g = ((((bg >> 5) & 63) * inv + ((fg >> 5) & 63) * alpha + 127) / 255);
  unsigned b = (((bg & 31) * inv + (fg & 31) * alpha + 127) / 255);
  return (r << 11) | (g << 5) | b;
}

void pixel(int x, int y, uint16_t color, uint8_t alpha = 255) {
  if (x < clipX || x >= clipX + clipW || y < clipY || y >= clipY + clipH) return;
  int p = (y - clipY) * clipW + x - clipX;
  pixels[p] = blend565(pixels[p], color, alpha);
}

// Anti-aliased capsule: used for fine ticks, dots and the degree symbol.
void stroke(float ax, float ay, float bx, float by, float width, uint16_t color, uint8_t opacity = 255) {
  const float rad = width * 0.5f;
  int x0 = (int)floorf(fminf(ax,bx)-rad-1), x1 = (int)ceilf(fmaxf(ax,bx)+rad+1);
  int y0 = (int)floorf(fminf(ay,by)-rad-1), y1 = (int)ceilf(fmaxf(ay,by)+rad+1);
  if (x0 < clipX) x0 = clipX;
  if (y0 < clipY) y0 = clipY;
  if (x1 >= clipX + clipW) x1 = clipX + clipW - 1;
  if (y1 >= clipY + clipH) y1 = clipY + clipH - 1;
  float dx = bx-ax, dy = by-ay, len2 = dx*dx+dy*dy;
  for (int y=y0; y<=y1; ++y) for (int x=x0; x<=x1; ++x) {
    float t = len2 > 0 ? ((x-ax)*dx+(y-ay)*dy)/len2 : 0;
    t = fmaxf(0, fminf(1,t));
    float distance = hypotf(x-ax-t*dx, y-ay-t*dy);
    float coverage = fmaxf(0, fminf(1,rad+0.5f-distance));
    pixel(x,y,color,(uint8_t)(coverage * opacity + 0.5f));
  }
}

void glyph(const Glyph &g, int x, int y, uint16_t color) {
  int y0 = clipY > y ? clipY-y : 0;
  int y1 = clipY+clipH-y < g.height ? clipY+clipH-y : g.height;
  for (int gy=y0; gy<y1; ++gy) for (int gx=0; gx<g.width; ++gx) {
    uint8_t a = pgm_read_byte(g.alpha + gy*g.width + gx);
    if (a) pixel(x+gx,y+gy,color,a);
  }
}

int textWidth(const char *s, int spacing = 1) {
  int w=0;
  for (const char *p=s; *p; ++p) {
    if (*p >= 32 && *p <= 90) w += SMALL[*p-32].width + spacing;
  }
  return w ? w-spacing : 0;
}

void text(const char *s, int cx, int y, uint16_t color, int spacing = 1) {
  int x = cx - textWidth(s,spacing)/2;
  for (; *s; ++s) if (*s >= 32 && *s <= 90) {
    const Glyph &g = SMALL[*s-32];
    glyph(g,x,y,color);
    x += g.width + spacing;
  }
}

int numberIndex(char c) { return c == '.' ? 10 : c == '-' ? 11 : c-'0'; }

void drawNumber() {
  int w=0;
  for (const char *p=reading; *p; ++p) w += DIGITS[numberIndex(*p)].width;
  int x=(SCREEN-w-30)/2;
  for (const char *p=reading; *p; ++p) {
    const Glyph &g=DIGITS[numberIndex(*p)];
    glyph(g,x,105,INK);
    x += g.width;
  }
  // Smooth degree ring; smaller, optically aligned unit.
  for (int i=0; i<20; ++i) {
    float a=i*2*PI_F/20, b=(i+1)*2*PI_F/20;
    stroke(x+7+cosf(a)*3,114+sinf(a)*3,
           x+7+cosf(b)*3,114+sinf(b)*3,1.5f,INK);
  }
  glyph(UNIT[0],x+15,109,INK);
}

void drawRing() {
  uint16_t accent = active.fault != Control::NONE ? COLOR_FAULT : ACCENT[theme];
  for (int i=0; i<64; ++i) {
    float a=(135.0f+i*(270.0f/63))*PI_F/180.0f;
    float inner = i%8 == 0 ? 155 : 158;
    bool lit = active.fault == Control::NONE && i < litTicks;
    stroke(180+cosf(a)*inner,180+sinf(a)*inner,
           180+cosf(a)*163,180+sinf(a)*163,lit ? 1.8f : 1.2f,
           lit ? accent : 0x4AAB, lit ? 210 : 110);
  }
}

void drawCharacter() {
  const Sprite &s=POKEMON[character];
  const int left=116, top=207, w=128, h=114;
  int y0=clipY > top ? clipY-top : 0;
  int y1=clipY+clipH-top < h ? clipY+clipH-top : h;
  for (int y=y0; y<y1; ++y) for (int x=0; x<w; ++x) {
    int i=y*w+x;
    uint8_t a=pgm_read_byte(s.alpha+i);
    if (a) pixel(left+x,top+y,pgm_read_word(s.rgb+i),a);
  }
  text(s.name,180,323,MUTED,1);
  for (int i=0; i<POKEMON_COUNT; ++i) {
    float x=155+i*10;
    stroke(x,342,x,342,i==character ? 3.5f : 2.0f,i==character ? INK : 0x4AAB);
  }
}

void composeTile() {
  drawRing();
  char room[32];
  if (active.currentValid) snprintf(room,sizeof(room),"ROOM %.1f C",active.currentDeci / 10.0f);
  else strcpy(room,"ROOM --.- C");
  text(room,180,48,MUTED,2);
  text("TARGET TEMPERATURE",180,79,MUTED,1);
  drawNumber();
  uint16_t accent=active.fault != Control::NONE ? COLOR_FAULT : ACCENT[theme];
  char label[32];
  if (active.fault == Control::SENSOR) strcpy(label,"SENSOR FAULT");
  else if (active.fault == Control::OVERHEAT) strcpy(label,"OVERHEAT");
  else if (active.fault == Control::ACTUATOR) strcpy(label,"ACTUATOR FAULT");
  else if (active.moving) strcpy(label, active.on ? "MOVING / ON" : "MOVING / OFF");
  else if (!active.enabled) strcpy(label,"OFF");
  else if (active.on) strcpy(label,"AUTO / ON CMD");
  else if (active.waitSeconds) snprintf(label,sizeof(label),"AUTO / WAIT %luS",(unsigned long)active.waitSeconds);
  else strcpy(label,"AUTO / IDLE");
  int w=textWidth(label,1)+30;
  stroke(180-w/2+10,187,180+w/2-10,187,23,accent,20);
  stroke(180-w/2+11,187,180-w/2+11,187,3,accent);
  text(label,186,182,accent,1);
  drawCharacter();
}

void renderTile(int row) {
  clipX=0; clipY=row; clipW=SCREEN;
  clipH=SCREEN-row < TILE_H ? SCREEN-row : TILE_H;
  memcpy_P(pixels,BACKGROUND+row*SCREEN,SCREEN*clipH*sizeof(uint16_t));
  composeTile();
  gfx->draw16bitRGBBitmap(0,row,pixels,SCREEN,clipH);
}
} // private renderer

bool begin(uint32_t now) {
  pinMode(Board::backlight,OUTPUT);
  digitalWrite(Board::backlight,LOW);
  ready=gfx->begin(20000000);
  isAwake=ready; drawing=false; validFrame=false; bootFrame=true;
  lastCharacter=now;
  return ready;
}

void wake() {
  if (!ready || isAwake) return;
  isAwake=true; drawing=false; validFrame=false;
  // The panel kept its pixels. Light it immediately, then refresh in small tiles.
  if (!bootFrame) digitalWrite(Board::backlight,HIGH);
}

void sleep() {
  digitalWrite(Board::backlight,LOW);
  isAwake=false; drawing=false; validFrame=false;
  // No ESP32 deep sleep: sensor, servo and API must continue operating.
}

bool awake() { return isAwake; }

void service(const Control &control, bool moving, uint32_t now) {
  uint32_t steps=uint32_t(now-lastCharacter)/Board::pokemonMs;
  if (steps) {
    carousel=(carousel + steps%POKEMON_COUNT)%POKEMON_COUNT;
    lastCharacter += steps*Board::pokemonMs;
  }
  if (!ready || !isAwake) return;
  if (!drawing) {
    Frame next;
    next.targetDeci=(int)lroundf(control.target*10);
    next.currentValid=std::isfinite(control.temperature);
    next.currentDeci=next.currentValid ? (int)lroundf(control.temperature*10) : 0;
    next.characterIndex=carousel;
    next.enabled=control.enabled; next.on=control.commandedOn;
    next.moving=moving; next.fault=control.fault;
    next.waitSeconds=control.enabled && control.fault==Control::NONE && !control.commandedOn
      ? (control.remaining(now)+999)/1000 : 0;
    if (validFrame && next==finished) return;
    active=next; character=active.characterIndex;
    theme=themeFor(control.target,theme);
    litTicks=(int)lroundf(fmaxf(0,fminf(1,(control.target-10)/20))*64);
    snprintf(reading,sizeof(reading),"%.1f",active.targetDeci/10.0f);
    drawing=true; nextRow=0;
  }
  renderTile(nextRow);
  nextRow += TILE_H;
  if (nextRow>=SCREEN) {
    finished=active; validFrame=true; drawing=false;
    if (bootFrame) { bootFrame=false; digitalWrite(Board::backlight,HIGH); }
  }
}
} // namespace PokemonDisplay
