#include <assert.h>
#include <stdio.h>
#include <limits.h>
#include "Arduino.h"
#include "SPI.h"
#include "tft_display.h"
#include "config.h"
#include "display_logic.h"
uint32_t simulatedMillis = 0;
int simulatedDc = 1;
SPIClass SPI;
struct Sample { float soc; uint16_t delta; int16_t temp; int32_t power; };
static void render(TftDisplay &display, Sample sample) {
  for (unsigned frame=0;frame<18;++frame) {
    simulatedMillis += 40;
    assert(display.readings(sample.soc,sample.delta,sample.temp,sample.power,simulatedMillis));
    assert(SPI.depth==0);
  }
}
static void save(const char *path) {
  FILE *f=fopen(path,"wb"); assert(f);
  fprintf(f,"P6\n240 240\n255\n");
  for(uint16_t c:SPI.pixels) {
    const unsigned char rgb[]={static_cast<unsigned char>(((c>>11)&31)*255/31),
      static_cast<unsigned char>(((c>>5)&63)*255/63),static_cast<unsigned char>((c&31)*255/31)};
    assert(fwrite(rgb,1,3,f)==3);
  }
  fclose(f);
}
int main(int argc,char **argv) {
  TftDisplay display;
  assert(display.begin()); assert(SPI.depth==0);
  const Sample samples[]={
    {72,15,32,1250},{72,15,32,-1250},{100,999,-15,-9999},
    {4,21,11,400},{2,30,30,401},{0,31,31,1500},
    {5,50,50,1501},{50,51,51,2000},{90,1000,200,INT32_MIN}};
  // Simulate 100 complete cycles plus millis() rollover using the real renderer.
  for(unsigned cycle=0;cycle<100;++cycle) for(Sample sample:samples) render(display,sample);
  simulatedMillis=UINT32_MAX-200U;
  render(display,{50,15,32,1250});
  render(display,{72,15,32,-1250});
  // At full SOC the shell, black gap and fill have the same center. Check
  // two black pixels between fill and shell at all four cardinal directions.
  render(display,{100,15,32,1250});
  const auto at=[](int x,int y){return SPI.pixels[y*240+x];};
  const uint16_t fullColor=DisplayLogic::batteryColor(100);
  for(int x=6;x<=10;++x) assert(at(x,46)==Config::Display::Green);
  for(int x=11;x<=12;++x) assert(at(x,46)==Config::Display::Panel);
  assert(at(13,46)==fullColor);
  assert(at(142,46)==fullColor);
  for(int x=143;x<=144;++x) assert(at(x,46)==Config::Display::Panel);
  for(int x=145;x<=149;++x) assert(at(x,46)==Config::Display::Green);
  for(int y=8;y<=12;++y) assert(at(78,y)==Config::Display::Green);
  for(int y=13;y<=14;++y) assert(at(78,y)==Config::Display::Panel);
  assert(at(78,15)==fullColor); assert(at(78,76)==fullColor);
  for(int y=77;y<=78;++y) assert(at(78,y)==Config::Display::Panel);
  for(int y=79;y<=83;++y) assert(at(78,y)==Config::Display::Green);
  // Shrinking from a full battery must match a fresh frame, with no stale corners.
  render(display,{100,15,32,1250}); render(display,{25,15,32,1250});
  const auto shrunk=SPI.pixels;
  assert(display.dashes()); render(display,{25,15,32,1250});
  for(int y=8;y<84;++y)for(int x=5;x<155;++x) assert(shrunk[y*240+x]==SPI.pixels[y*240+x]);
  render(display,{72,15,32,1250});
  if(argc>1) save(argv[1]);
  const auto positive=SPI.pixels;
  render(display,{72,15,32,-1250});
  if(argc>2) save(argv[2]);
  unsigned changed=0;
  for(int y=0;y<240;++y)for(int x=0;x<240;++x) if(positive[y*240+x]!=SPI.pixels[y*240+x]) {
    assert(x>=143 && x<231 && y>=96 && y<153); ++changed;
  }
  assert(changed>0);
  const uint64_t writes=SPI.written;
  render(display,{72,15,32,-1250}); assert(SPI.written==writes);

  // A changing number must arrive as a finished card: each pixel is written
  // once, with no transient erase followed by separate digits on the panel.
  TftDisplay buffered;
  assert(buffered.begin());
  simulatedMillis += Config::Display::FrameIntervalMs;
  assert(buffered.readings(72,15,32,1250,simulatedMillis));
  SPI.trackWrites=true;
  SPI.writesPerPixel.fill(0);
  const uint32_t previousWindows=SPI.windows;
  simulatedMillis += Config::Display::FrameIntervalMs;
  assert(buffered.readings(72,15,32,-1250,simulatedMillis));
  assert(SPI.windows-previousWindows==1);
  for(int y=0;y<240;++y)for(int x=0;x<240;++x) {
    const bool inPower=x>=139 && x<235 && y>=92 && y<157;
    assert(SPI.writesPerPixel[y*240+x]==(inPower?1:0));
  }

  // Stable readings must not trigger periodic initialization/redraw, even
  // across hours of uptime; repeated begin() on this display is also inert.
  const auto expectedFrame=SPI.pixels;
  const auto expectedCommands=SPI.commands;
  const uint64_t expectedWrites=SPI.written;
  for(unsigned hour=0;hour<48;++hour) {
    simulatedMillis += 3600000U;
    assert(buffered.readings(72,15,32,-1250,simulatedMillis));
  }
  assert(buffered.begin());
  assert(SPI.commands==expectedCommands && SPI.written==expectedWrites);
  assert(SPI.pixels==expectedFrame);
  assert(SPI.commands[0x01]==2 && SPI.commands[0x11]==2);
  SPI.trackWrites=false;
  puts("Actual TFT renderer: 100 cycles, signed power, capsule shrink, dirty regions, SPI balance and rollover: PASS");
  puts("Buffered cards: no intermediate erase, one pixel pass and startup-only initialization, no timed redraw: PASS");
}
