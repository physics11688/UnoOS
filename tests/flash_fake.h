#pragma once
// The program area of a board on a PC. Like the real one it can only clear bits
// between two erasures, and it can break down after a number of operations.
#include <assert.h>
#include <string.h>
#include "kernel.h"
struct ProgramFlash {
  static constexpr int Size=uno::AreaBlocks*uno::AreaBlock;
  static inline unsigned eraseCount=0,programCount=0,programBytes=0;
  static inline char memory[Size];
  static inline int start=16,erased[uno::AreaBlocks],failAfter=-1;
  static int first(){return start;}
  static const char* at(int offset){return memory+offset;}
  static bool works(){return failAfter<0||(failAfter&&failAfter--);}
  static bool erase(int offset){
    assert(offset%uno::AreaBlock==0&&offset>=start*uno::AreaBlock&&offset<Size);
    if(!works())return false;
    ++eraseCount;
    erased[offset/uno::AreaBlock]++;memset(memory+offset,0xff,uno::AreaBlock);return true;
  }
  static bool write(int offset,const char* text,size_t n){
    assert(offset%uno::LongUnit==0&&n%uno::LongUnit==0&&offset>=start*uno::AreaBlock&&offset+n<=size_t(Size));
    assert(offset/uno::AreaBlock==int(offset+n-1)/uno::AreaBlock);
    if(!works())return false;
    ++programCount;programBytes+=n;
    for(size_t i=0;i<n;i++){assert((unsigned char)memory[offset+i]==0xff);memory[offset+i]=text[i];}
    return true;
  }
};
