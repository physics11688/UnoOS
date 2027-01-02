#pragma once
#include "UiText.h"
#include "utf8.h"

namespace uno {
// Streams start on a byte boundary and include a nine-bit zero terminator.
// Read two bytes explicitly, including when the token crosses a word boundary.
inline unsigned token9(const uint8_t* p,unsigned i){
 const unsigned bit=i*9;
 p+=bit/8;
 return ((unsigned(p[0]) | (unsigned(p[1])<<8))>>(bit%8))&511;
}

struct MessageReader {
 const uint8_t* p;
 uint16_t pending[8];
 uint16_t index=0, depth=0;
 explicit MessageReader(const uint8_t* text):p(text){}
 bool read(char* dst,size_t cap){
  size_t n=0;
  while(n+4<cap){
   unsigned bytes=1;
   do{
    unsigned token=depth?pending[--depth]:token9(p,index++);
    if(!token){dst[n]=0;return false;}
    while(token>sizeof(ui::literal)){
     const unsigned i=2*(token-sizeof(ui::literal)-1);
     pending[depth++]=token9(ui::pairs,i+1);
     token=token9(ui::pairs,i);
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
