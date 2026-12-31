#pragma once
// Bridge to UnoPython, used by UnoOSPython.ino and outside the standalone sketch.
// Include UnoPython's UnoVM sources when building.
// File execution is synchronous inside tick(); the UnoIO implementation MUST
// support interruption inside execute(), as UnoPython's BoardIO does.
#include "runtime.h"
#include "utf8.h"
#include "UnoVM.h"
#include <stdio.h>
#include <string.h>

namespace uno {
// Send text with CRLF line ends, in as few writes as possible.
template<class Write> void crlf(const char* s,Write write){
  const char* from=s;
  for(const char* p=s;*p;p++)if(*p=='\n'&&(p==s||p[-1]!='\r')){
    if(p>from)write(from,size_t(p-from));
    write("\r\n",2);from=p+1;
  }
  if(*from)write(from,strlen(from));
}
class UnoPythonRuntime final : public LanguageRuntime {
  UnoVM& vm;
  RuntimeHost* host=nullptr;
  char* source=nullptr;
  size_t used=0;
  bool repl=false, pending=false, overflow=false, cr=false;
  void report(){
    char where[40];snprintf(where,sizeof(where),"Python error (line %d): ",vm.errorLine());
    host->print(where);host->print(vm.error()?vm.error():"unknown error");host->print("\r\n");
  }
  void prompt(){host->print(">>> ");}
  // UnoOS terminals do not echo locally.
  void echo(char c){const char s[2]={c,0};host->print(s);}
public:
  explicit UnoPythonRuntime(UnoVM& v):vm(v){}
  RuntimeState begin(RuntimeHost& h,char* work,size_t capacity,size_t length,bool interactive)override{
    if(capacity<size_t(UnoVM::SOURCE)||length>=size_t(UnoVM::SOURCE))return RuntimeState::Failed;
    vm.reset();host=&h;source=work;used=length;repl=interactive;pending=!interactive;overflow=cr=false;
    if(repl){used=0;source[0]=0;host->print("exit() または :quit でUnoOSへ戻ります。\r\n");prompt();}
    return RuntimeState::Running;
  }
  RuntimeState input(char c)override{
    if(!repl)return RuntimeState::Running; // Kernel owns Ctrl+C between VM calls.
    if(c==4&&!used)return RuntimeState::Finished;
    if(c=='\n'&&cr){cr=false;return RuntimeState::Running;}cr=c=='\r';
    if(c=='\n'||c=='\r'){
      source[used]=0;host->print("\r\n");
      if(!overflow&&(!strcmp(source,"exit()")||!strcmp(source,":quit")))return RuntimeState::Finished;
      if(overflow)host->print("入力が長すぎます (191 Bまで)。\r\n");
      else if(!utf8::valid(source,used,true))host->print("無効なUTF-8入力です。\r\n");
      else if(used&&!vm.execute(source,true))report();
      used=0;source[0]=0;overflow=false;prompt();return RuntimeState::Running;
    }
    if(c==8||c==127){if(!overflow&&used){size_t at=utf8::prev(source,used,used);for(size_t n=utf8::cells(source,at,used);n--;)host->print("\b \b");used=at;source[used]=0;}return RuntimeState::Running;}
    if((unsigned char)c<32&&c!='\t')return RuntimeState::Running;
    if(used+1>=size_t(UnoVM::MAXLINE)){if(!overflow)host->print("\a");overflow=true;return RuntimeState::Running;}
    if(!overflow){source[used++]=c;source[used]=0;echo(c);}
    return RuntimeState::Running;
  }
  RuntimeState tick()override{
    if(!pending)return RuntimeState::Running;
    pending=false;bool ok=vm.execute(source,false);if(ok)return RuntimeState::Finished;
    report();return strcmp(vm.error(),"KeyboardInterrupt")?RuntimeState::Failed:RuntimeState::Interrupted;
  }
  void end(RuntimeStop)override{
    if(host)vm.reset();
    host=nullptr;source=nullptr;used=0;pending=repl=overflow=cr=false;
  }
};
}
