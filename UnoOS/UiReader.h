#pragma once
#include "UiText.h"
#include "utf8.h"

namespace uno {
// Only generated messages enter this decoder. Finish a UTF-8 scalar before
// flushing a chunk, even when a dictionary pair crosses a character boundary.
struct MessageReader {
 const uint8_t* p;
 uint8_t pending[16];
 unsigned depth=0;
 explicit MessageReader(const uint8_t* text):p(text){}
 bool read(char* dst,size_t cap){
  size_t n=0;
  while(n+4<cap){
   unsigned bytes=1;
   do{
    unsigned token=depth?pending[--depth]:*p++;
    if(!token){dst[n]=0;return false;}
    while(token>sizeof(ui::literal)){
     const unsigned i=2*(token-sizeof(ui::literal)-1);
     pending[depth++]=ui::pairs[i+1];
     token=ui::pairs[i];
    }
    uint8_t c=ui::literal[token-1];
    if(c>=0xc0)bytes=utf8::length(c);
    dst[n++]=char(c);
   }while(--bytes);
  }
  dst[n]=0;return true;
 }
};
}
