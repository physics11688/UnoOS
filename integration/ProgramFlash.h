#pragma once
// Programs in the code Flash behind the firmware (RA4M1, 256 KiB). UnoOS sees the
// last 64 KiB as a window of 2 KiB blocks and may use those from first() on. The
// boot loader erases only what it writes, so programs outlive a firmware update.
#include <Arduino.h>
#include <string.h>
#include "kernel.h"
#ifndef UNOOS_PROGRAM_KB
#if UNO_WIFI && !UNOPYTHON_DIRECT_WIFI
#define UNOOS_PROGRAM_KB 16 // the official radio library needs more room
#else
#define UNOOS_PROGRAM_KB 32
#endif
#endif

extern "C" {
extern const char __etext[],__data_start__[],__data_end__[];
}

// The mode register takes a value only in this order.
extern "C" __attribute__((section(".code_in_ram"),used,noinline,noclone)) void unoosFlashMode(uint8_t value){
  R_FACI_LP->FPR=0xA5;R_FACI_LP->FPMCR=value;R_FACI_LP->FPMCR=uint8_t(~value);R_FACI_LP->FPMCR=value;
}
// At least this many microseconds at 48 MHz: a turn takes three cycles or more.
__attribute__((always_inline)) static inline void unoosFlashWait(uint32_t us){
  uint32_t n=us*16;__asm volatile("1: subs %0,%0,#1\n bne 1b":"+r"(n)::"cc");
}
extern "C" bool unoosFlashJob(uint32_t address,const uint32_t* from,uint32_t count);
// Erase one block (from is null) or program units of eight bytes. The Flash
// cannot be read meanwhile: this and
// the function above run in RAM, call nothing else and use no table.
// A plain function on purpose: the compiler ignores the section for a class member.
__attribute__((section(".code_in_ram"),used,noinline,noclone,optimize("no-jump-tables,no-tree-loop-distribute-patterns")))
bool unoosFlashJob(uint32_t address,const uint32_t* from,uint32_t count){
  R_FCACHE->FCACHEE=0;
  R_FACI_LP->FENTRYR=0xAA01;                      // code Flash, programming
  unoosFlashMode(0x12);unoosFlashWait(4);
  const uint8_t low=R_SYSTEM->OPCCR_b.OPCM?0x40:0; // slower clock modes need a flag
  unoosFlashMode(uint8_t(0x92|low));unoosFlashMode(uint8_t(0x82|low));unoosFlashWait(8);
  R_FACI_LP->FISR_b.PCKA=23;                      // 24 MHz Flash clock
  R_FACI_LP->FASR_b.EXS=0;                        // the user area
  bool ok=true;
  for(;count&&ok;count--){
    R_FACI_LP->FSARH=uint16_t(address>>16);R_FACI_LP->FSARL=uint16_t(address);
    if(from){
      R_FACI_LP->FWBL0=uint16_t(from[0]);R_FACI_LP->FWBH0=uint16_t(from[0]>>16);
      R_FACI_LP->FWBL1=uint16_t(from[1]);R_FACI_LP->FWBH1=uint16_t(from[1]>>16);
      R_FACI_LP->FCR=0x81;from+=2;address+=8;
    }else{
      const uint32_t last=address+uno::AreaBlock-1;
      R_FACI_LP->FEARH=uint16_t(last>>16);R_FACI_LP->FEARL=uint16_t(last);
      R_FACI_LP->FCR=0x84;
    }
    // An erase may take 355 ms; the limit is well above that.
    uint32_t limit=6000000;
    while(!R_FACI_LP->FSTATR1_b.FRDY&&--limit){}
    R_FACI_LP->FCR=0;
    uint32_t again=100000;
    while(R_FACI_LP->FSTATR1_b.FRDY&&--again){}
    if(!limit||!again||(R_FACI_LP->FSTATR2&(from?0x12:0x11))){
      R_FACI_LP->FRESETR_b.FRESET=1;R_FACI_LP->FRESETR_b.FRESET=0;ok=false;
    }
  }
  unoosFlashMode(0x92);unoosFlashWait(4);unoosFlashMode(0x12);unoosFlashMode(0x08);unoosFlashWait(8);
  R_FACI_LP->FENTRYR=0xAA00;                      // back to reading
  while(R_FACI_LP->FENTRYR){}
  R_FCACHE->FCACHEIV=1;while(R_FCACHE->FCACHEIV){}
  R_FCACHE->FCACHEE=1;
  return ok;
}

struct ProgramFlash {
  static constexpr uint32_t End=0x40000,Window=End-uno::AreaBlocks*uno::AreaBlock;
  static constexpr int First=uno::AreaBlocks-UNOOS_PROGRAM_KB*1024/uno::AreaBlock;
  static_assert(First>0,"program area");
  // None if the firmware reaches it, or if the function above is not in RAM. One block stays free, as the boot loader
  // erases two at a time.
  static int first(){
    if(uint32_t(&unoosFlashJob)<0x20000000u)return uno::AreaBlocks;
    const uint32_t image=uint32_t(__etext)+uint32_t(__data_end__-__data_start__);
    return image+uno::AreaBlock<=Window+First*uno::AreaBlock?First:uno::AreaBlocks;
  }
  static const char* at(int offset){return reinterpret_cast<const char*>(Window+offset);}
  static bool erase(int offset){
    return offset%uno::AreaBlock==0&&allowed(offset,uno::AreaBlock)&&locked(Window+offset,nullptr,1);
  }
  static bool write(int offset,const char* text,size_t n){
    if(offset%uno::LongUnit||n%uno::LongUnit||!allowed(offset,n))return false;
    // Short pieces: interrupts wait for less than a millisecond each time.
    uint32_t words[uno::LongUnit/4];
    for(;n;n-=sizeof(words),offset+=sizeof(words),text+=sizeof(words)){
      memcpy(words,text,sizeof(words));
      if(!locked(Window+offset,words,sizeof(words)/8))return false;
    }
    return true;
  }
private:
  static bool allowed(int offset,size_t n){return first()<uno::AreaBlocks&&offset>=first()*uno::AreaBlock&&size_t(offset)+n<=size_t(End-Window);}
  static bool locked(uint32_t address,const uint32_t* from,uint32_t count){
    const uint32_t mask=__get_PRIMASK();__disable_irq();
    const bool ok=unoosFlashJob(address,from,count);
    __set_PRIMASK(mask);return ok;
  }
  static_assert(BSP_CFG_ICLK_DIV==BSP_CLOCKS_SYS_CLOCK_DIV_1&&BSP_CFG_FCLK_DIV==BSP_CLOCKS_SYS_CLOCK_DIV_2,"48 MHz core and 24 MHz Flash clock");
};
