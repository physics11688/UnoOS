#pragma once
// Python sessions inside UnoOS: files, the prompt and transfers from the editor.
// VM is the interpreter, UnoPython's UnoVM or MicroPython. File execution is
// synchronous inside tick(); execute() MUST be interruptible by Ctrl+C.
#include "runtime.h"
#include "utf8.h"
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
// An interpreter may ask for more lines of a block at the prompt.
template<class V> auto promptOf(V& vm,int)->decltype(vm.prompt()){return vm.prompt();}
template<class V> const char* promptOf(V&,long){return ">>> ";}

template<class VM> class PythonRuntime final : public LanguageRuntime {
  VM& vm;
  RuntimeHost* host=nullptr;
  char* source=nullptr;
  size_t used=0;
  bool repl=false, pending=false, overflow=false, cr=false;
  // Transfer from a PC editor, compatible with UnoPython's own :paste. The
  // program collects in the workspace; its start of line is kept separately, as
  // the closing command must be readable even when the workspace is full.
  bool paste=false, rejected=false;
  uint8_t headLen=0; char head[16]{};
  size_t lineLen=0;
  // Show the program line too; a terminal has no other place to look it up.
  void report(bool program=true){
    char where[40];snprintf(where,sizeof(where),"Python error (line %d): ",vm.errorLine());
    host->print(where);host->print(vm.error()?vm.error():"unknown error");host->print("\r\n");
    if(!program)return;
    char* line=source;for(int n=vm.errorLine();n>1&&line;n--){line=strchr(line,'\n');if(line)line++;}
    if(!line||vm.errorLine()<1)return;
    char* end=line+strcspn(line,"\r\n");char kept=*end;*end=0;
    if(*line){host->print("  > ");host->print(line);host->print("\r\n");}
    *end=kept;
  }
  void prompt(){host->print(promptOf(vm,0));}
  // UnoOS terminals do not echo locally.
  void echo(char c){const char s[2]={c,0};host->print(s);}
  void startPaste(){
    paste=true;rejected=overflow=false;used=lineLen=0;headLen=0;source[0]=0;
    host->print("Paste Python source, then :end or :save\r\n... ");
  }
  bool closing(const char* name,const char*& token){
    size_t n=strlen(name);if(strncmp(head,name,n))return false;
    if(lineLen==n){token="";return true;}
    if(lineLen!=n+9||head[n]!=' ')return false;
    for(const char* p=head+n+1;*p;p++)if(!((*p>='0'&&*p<='9')||(*p>='a'&&*p<='f')))return false;
    token=head+n+1;return true;
  }
  void pasteChar(char c){
    if(c!='\n'&&c!='\r'){
      if((unsigned char)c<32&&c!='\t')return;
      if(headLen+1u<sizeof(head))head[headLen++]=c;
      if(++lineLen>=size_t(VM::MAXLINE)||used+2>size_t(VM::SOURCE)){overflow=true;return;}
      source[used++]=c;return;
    }
    head[headLen]=0;const char* token;
    bool run=closing(":end",token);
    const char* file=run?nullptr:closing(":save",token)?"/home/main.py":closing(":wifi",token)?WifiFile:closing(":key",token)?KeyFile:nullptr;
    if(run||file){
      // The command itself was collected too, as far as it fitted.
      if(!rejected&&!overflow)used-=lineLen;
      else while(used&&source[used-1]!='\n')used--;
      source[used]=0;finishPaste(file,token);return;
    }
    if(overflow||used+2>size_t(VM::SOURCE)){if(!rejected)host->print("Program too large or line too long\r\n");rejected=true;}
    else source[used++]='\n';
    if(rejected)used=0;
    lineLen=0;headLen=0;overflow=false;host->print("... ");
  }
  void finishPaste(const char* file,const char* token){
    const char* status="ERROR";
    if(rejected)host->print("[ERROR] Paste rejected; upload again.\r\n");
    else if(!utf8::valid(source,used,true))host->print("無効なUTF-8入力です。\r\n");
    else if(file){
      FileResult result=host->writeText(file,source,used);
      if(result==FileResult::Ok)status="SAVED";
      else host->print(result==FileResult::ReadOnly?"保存できません。初期化されていないボードでは、UnoOSで format YES を実行してください（保存データは消えます）。\r\n":
                       result==FileResult::NoSpace||result==FileResult::NoNodes?"保存できません。空き容量が足りません。\r\n":"保存できません。\r\n");
    }else if(vm.execute(source,false))status="OK";
    else report();
    paste=rejected=overflow=false;used=lineLen=0;
    if(*token){host->print("[RESULT ");host->print(token);host->print(" ");}else host->print("[");
    host->print(status);host->print("]\r\n");source[0]=0;prompt();
  }
public:
  explicit PythonRuntime(VM& v):vm(v){}
  static constexpr const char* WifiFile="/home/wifi.txt";
  static constexpr const char* KeyFile="/home/remote.txt"; // see RemoteLink.h
  void (*remote)(char (&)[24])=nullptr; // state of the wireless link, for :remote
  const char* board=nullptr; // named in :help, if this is not an Arduino UNO
  // Registered Wi-Fi: the first line is the name, the second the password.
  static bool wifi(const char* p,char (&name)[33],char (&password)[64]){
    size_t a=strcspn(p,"\r\n");if(!a||a>=sizeof(name))return false;
    memcpy(name,p,a);name[a]=0;p+=a;if(*p=='\r')p++;if(*p=='\n')p++;
    size_t b=strcspn(p,"\r\n");if(b>=sizeof(password))return false;
    memcpy(password,p,b);password[b]=0;return true;
  }
  RuntimeState begin(RuntimeHost& h,char* work,size_t capacity,size_t length,bool interactive)override{
    if(capacity<size_t(VM::SOURCE)||length>=size_t(VM::SOURCE))return RuntimeState::Failed;
    vm.reset();host=&h;source=work;used=length;repl=interactive;pending=!interactive;overflow=cr=paste=false;
    if(repl){used=0;source[0]=0;host->print("exit() または :quit でUnoOSへ戻ります。\r\n");prompt();}
    return RuntimeState::Running;
  }
  RuntimeState input(char c)override{
    if(!repl)return RuntimeState::Running; // Kernel owns Ctrl+C between VM calls.
    if(c==4&&!used)return RuntimeState::Finished;
    if(c=='\n'&&cr){cr=false;return RuntimeState::Running;}cr=c=='\r';
    if(paste){pasteChar(c);return RuntimeState::Running;}
    if(c=='\n'||c=='\r'){
      source[used]=0;host->print("\r\n");
      if(!overflow&&(!strcmp(source,"exit()")||!strcmp(source,":quit")))return RuntimeState::Finished;
      if(!overflow&&!strcmp(source,":paste")){startPaste();return RuntimeState::Running;}
      if(!overflow&&!strcmp(source,":help")&&board){host->print("[BOARD ");host->print(board);host->print("]\r\n");}
      if(!overflow&&!strcmp(source,":help"))host->print("UnoOS Python 1 | :paste :end :save :wifi :key :remote :mem :quit\r\n");
      else if(!overflow&&!strcmp(source,":mem"))vm.reportMemory();
      else if(!overflow&&!strcmp(source,":remote")){char s[24]="OFF";if(remote)remote(s);host->print("[REMOTE ");host->print(s);host->print("]\r\n");}
      else if(overflow){char b[64];snprintf(b,sizeof(b),"入力が長すぎます (%d Bまで)。\r\n",int(VM::MAXLINE)-1);host->print(b);}
      else if(!utf8::valid(source,used,true))host->print("無効なUTF-8入力です。\r\n");
      // An empty line ends a block.
      else if((used||*promptOf(vm,0)=='.')&&!vm.execute(source,true))report(false);
      used=0;source[0]=0;overflow=false;prompt();return RuntimeState::Running;
    }
    if(c==8||c==127){if(!overflow&&used){size_t at=utf8::prev(source,used,used);for(size_t n=utf8::cells(source,at,used);n--;)host->print("\b \b");used=at;source[used]=0;}return RuntimeState::Running;}
    if((unsigned char)c<32&&c!='\t')return RuntimeState::Running;
    if(used+1>=size_t(VM::MAXLINE)){if(!overflow)host->print("\a");overflow=true;return RuntimeState::Running;}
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
    host=nullptr;source=nullptr;used=0;pending=repl=overflow=cr=paste=false;
  }
};
}
