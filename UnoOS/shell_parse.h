#pragma once
#include <ctype.h>
#include <string.h>

namespace uno { namespace shell {
// Tokens borrow the mutable input. The caller owns the redirect path so
// parsing never allocates or touches the filesystem, HAL or script state.
struct ParsedLine {
 static constexpr int MaxArgs=16;
 char* argv[MaxArgs];
 int argc=0;
 bool red=false,append=false;

 const char* parse(char* s,char* pathBuf,size_t capacity){
  argc=0;red=append=false;
  if(!capacity)return "invalid redirect";
  pathBuf[0]=0;
  char* w=s;
  auto redirect=[&](){
   if(red)return false;
   red=true;
   if(*s=='>'){append=true;s++;}
   return true;
  };
  while(*s){
   while(isspace((unsigned char)*s))s++;
   if(!*s)break;
   if(*s=='>'){s++;if(!redirect())return "multiple redirects";continue;}
   if(strchr("<|&;",*s)){return "operator not supported";}
   if((red&&pathBuf[0])||(!red&&argc>=MaxArgs)){return "too many arguments";}
   char* start=w;char quote=0;
   while(*s){char c=*s;if(!quote&&(isspace((unsigned char)c)||strchr("><|&;",c)))break;s++;
    if(c=='\\'&&quote!='\''){if(!*s){return "trailing escape";}*w++=*s++;}
    else if(c=='\''||c=='"'){if(!quote)quote=c;else if(quote==c)quote=0;else *w++=c;}
    else *w++=c;
   }
   if(quote){return "unterminated quote";}
   char delim=*s;if(delim)s++;*w++=0; // consume separator before writing the NUL
   if(red){if(!*start||strlen(start)>=capacity){return "invalid redirect";}strcpy(pathBuf,start);}
   else argv[argc++]=start;
   if(!delim)break;
   if(delim=='>'){if(!redirect())return "multiple redirects";}
   else if(strchr("<|&;",delim)){return "operator not supported";}
  }
  if(!argc&&red)return "missing command";
  if(red&&!pathBuf[0]){return "missing redirect target";}
  return nullptr;
 }
};
}} // namespace uno::shell
