#pragma once
#include <algorithm>
#include <array>
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include "Arduino.h"
#define MSBFIRST 1
#define SPI_MODE3 3
struct SPISettings { SPISettings(uint32_t,int,int) {} };
struct SPIClass {
  std::array<uint16_t, 240 * 240> pixels{};
  std::array<uint16_t, 240 * 240> writesPerPixel{};
  bool trackWrites = false;
  uint32_t windows = 0;
  std::array<uint32_t, 256> commands{};
  int x0=0, x1=0, y0=0, y1=0, pos=0, arg=0, high=-1, depth=0;
  uint8_t command=0;
  uint64_t written=0;
  void begin(int,int,int,int) {}
  void beginTransaction(SPISettings) { assert(depth == 0); ++depth; }
  void endTransaction() { assert(depth == 1); --depth; }
  void pixel(uint16_t color) {
    assert(x0 >= 0 && x1 < 240 && y0 >= 0 && y1 < 240 && x1 >= x0 && y1 >= y0);
    assert(pos < (x1-x0+1)*(y1-y0+1));
    const int x=x0+pos%(x1-x0+1), y=y0+pos/(x1-x0+1);
    pixels[y*240+x]=color;
    if (trackWrites) ++writesPerPixel[y*240+x];
    ++pos; ++written;
  }
  uint8_t transfer(uint8_t v) {
    assert(depth == 1);
    if (!simulatedDc) { command=v; ++commands[v]; arg=0; high=-1; if(v==0x2c) {pos=0; ++windows;} return v; }
    if(command==0x2a || command==0x2b) {
      assert(arg < 4);
      if (!(arg&1)) high=v;
      else {
        const int n=(high<<8)|v;
        if(command==0x2a) { if(arg==1)x0=n;else x1=n; }
        else { if(arg==1)y0=n;else y1=n; }
      }
      ++arg;
    } else if(command==0x2c) {
      if(high<0) high=v; else {pixel(static_cast<uint16_t>((high<<8)|v)); high=-1;}
    }
    return v;
  }
  void writePattern(const uint8_t *data, uint8_t size, uint32_t repeat) {
    assert(depth==1 && simulatedDc && command==0x2c && size==2);
    const uint16_t color=static_cast<uint16_t>((data[0]<<8)|data[1]);
    for(uint32_t i=0;i<repeat;++i) pixel(color);
  }
  void writeBytes(const uint8_t *data, uint32_t size) {
    assert(depth==1 && simulatedDc && command==0x2c && !(size&1U));
    for(uint32_t i=0;i<size;i+=2) pixel(static_cast<uint16_t>((data[i]<<8)|data[i+1]));
  }
};
extern SPIClass SPI;
