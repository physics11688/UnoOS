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

// UnoVM also runs programs that stay in Flash. It has no room for the text, only
// for a table of its lines. MicroPython takes long programs as they come.
template<class V> auto runsWith(V& vm,const char* text,char* table,int entries,int)->decltype(vm.executeLong(text,(uint32_t*)table,0)){return vm.executeLong(text,(uint32_t*)table,entries);}
template<class V> bool runsWith(V& vm,const char* text,char*,int,long){return vm.execute(text,false);}
template<class V> auto linesFit(V&,const char* text,int entries,int)->decltype(V::codeLines(text,0)>0){return V::codeLines(text,entries)<=entries;}
template<class V> bool linesFit(V&,const char*,int,long){return true;}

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
  // A program that outgrows the workspace moves on to the Flash, piece by piece.
  bool spilled=false; FileResult spillResult=FileResult::Ok;
  const char* text=nullptr; // where it can be read when it is complete
  // Show the program line too; a terminal has no other place to look it up.
  void report(bool program=true){
    char where[40];snprintf(where,sizeof(where),"Python error (line %d): ",vm.errorLine());
    host->print(where);host->print(vm.error()?vm.error():"unknown error");host->print("\r\n");
    if(!program)return;
    const char* line=text?text:source;for(int n=vm.errorLine();n>1&&line;n--){line=strchr(line,'\n');if(line)line++;}
    if(!line||vm.errorLine()<1)return;
    size_t rest=strcspn(line,"\r\n");if(!rest)return;
    host->print("  > ");
    while(rest){char part[33];size_t n=rest<32?rest:32;memcpy(part,line,n);part[n]=0;host->print(part);line+=n;rest-=n;}
    host->print("\r\n");
  }
  void prompt(){host->print(promptOf(vm,0));}
  // UnoOS terminals do not echo locally.
  void echo(char c){const char s[2]={c,0};host->print(s);}
  void startPaste(){
    paste=true;rejected=overflow=spilled=false;text=nullptr;used=lineLen=0;headLen=0;source[0]=0;
    host->print("Paste Python source, then :end or :save\r\n... ");
  }
  bool closing(const char* name,const char*& token){
    size_t n=strlen(name);if(strncmp(head,name,n))return false;
    if(lineLen==n){token="";return true;}
    if(lineLen!=n+9||head[n]!=' ')return false;
    for(const char* p=head+n+1;*p;p++)if(!((*p>='0'&&*p<='9')||(*p>='a'&&*p<='f')))return false;
    token=head+n+1;return true;
  }
  void spill(){
    if(!spilled){host->longBegin();spilled=true;spillResult=FileResult::Ok;}
    const size_t n=used/64*64;
    if(n)spillResult=host->longAdd(source,n);
    if(spillResult==FileResult::Ok){memmove(source,source+n,used-n);used-=n;return;}
    if(spillResult==FileResult::TooLarge)host->print("Program too large\r\n");
    rejected=true;
  }
  // Make the program in the workspace, or its last part, readable in the Flash.
  FileResult settle(){
    if(!spilled)host->longBegin();
    spilled=true;size_t length;
    FileResult r=host->longEnd(source,used,text,length);
    if(r==FileResult::Ok){used=length;if(!utf8::valid(text,length,true))r=FileResult::InvalidText;}
    return r;
  }
  bool run(){
    // Behind a short program there is mostly room for the table of its lines.
    const size_t at=(used+4)&~size_t(3);
    const int room=at<size_t(VM::SOURCE)?int((size_t(VM::SOURCE)-at)/4):0;
    bool ok;
    if(!text&&linesFit(vm,source,room,0))ok=runsWith(vm,source,source+at,room,0);
    else if(!text&&!host->longCapacity())ok=vm.execute(source,false);
    else{
      if(!text){FileResult r=settle();if(r!=FileResult::Ok){text=nullptr;failed(r);return false;}}
      ok=runsWith(vm,text,source,VM::SOURCE/4,0);
    }
    if(!ok)report();
    return ok;
  }
  void failed(FileResult r){
    host->print(r==FileResult::ReadOnly?"保存できません。初期化されていないボードでは、UnoOSで format YES を実行してください（保存データは消えます）。\r\n":
                r==FileResult::NoSpace||r==FileResult::NoNodes?"保存できません。空き容量が足りません。\r\n":
                r==FileResult::InvalidText?"無効なUTF-8入力です。\r\n":
                r==FileResult::TooLarge?"プログラムが大きすぎます。\r\n":"保存できません。\r\n");
  }
  void pasteChar(char c){
    if(c!='\n'&&c!='\r'){
      if((unsigned char)c<32&&c!='\t')return;
      if(headLen+1u<sizeof(head))head[headLen++]=c;
      if(++lineLen>=size_t(VM::MAXLINE)||used+2>size_t(VM::SOURCE)){overflow=true;return;}
      source[used++]=c;return;
    }
    head[headLen]=0;const char* token;
    bool execute=closing(":end",token);
    const char* file=execute?nullptr:closing(":save",token)?"/home/main.py":closing(":wifi",token)?WifiFile:closing(":key",token)?KeyFile:nullptr;
    if(execute||file){
      // The command itself was collected too, as far as it fitted.
      if(!rejected&&!overflow)used-=lineLen;
      else while(used&&source[used-1]!='\n')used--;
      source[used]=0;finishPaste(file,token);return;
    }
    if(overflow||used+2>size_t(VM::SOURCE)){if(!rejected)host->print("Program too large or line too long\r\n");rejected=true;}
    else source[used++]='\n';
    // Between two lines, as the board cannot receive while it writes.
    if(!rejected&&used+VM::MAXLINE+2>size_t(VM::SOURCE)&&host->longCapacity())spill();
    if(rejected)used=0;
    lineLen=0;headLen=0;overflow=false;host->print("... ");
  }
  void finishPaste(const char* file,const char* token){
    const char* status="ERROR";
    FileResult r=FileResult::Ok;
    if(rejected){
      if(spilled&&spillResult!=FileResult::Ok)failed(spillResult);
      host->print("[ERROR] Paste rejected; upload again.\r\n");
    }else{
      if(spilled)r=settle();
      else if(!utf8::valid(source,used,true))r=FileResult::InvalidText;
      if(r==FileResult::Ok&&file)r=!spilled?host->writeText(file,source,used):file==WifiFile||file==KeyFile?FileResult::TooLarge:host->longSave(file);
      if(r!=FileResult::Ok)failed(r);
      else if(file)status="SAVED";
      else if(run())status="OK";
    }
    text=nullptr;paste=rejected=overflow=spilled=false;used=lineLen=0;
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
    vm.reset();host=&h;source=work;used=length;repl=interactive;pending=!interactive;overflow=cr=paste=spilled=false;text=nullptr;
    if(repl){used=0;source[0]=0;host->print("exit() または :quit でUnoOSへ戻ります。\r\n");prompt();}
    return RuntimeState::Running;
  }
  void longProgram(const char* program)override{text=program;}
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
      // Limits for the editor: bytes and lines that hold code.
      if(!overflow&&!strcmp(source,":help")&&host->longCapacity()){char b[32];snprintf(b,sizeof(b),"[LONG %u 500]\r\n",unsigned(host->longCapacity()-1));host->print(b);}
     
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
    pending=false;if(run())return RuntimeState::Finished;
    return !vm.error()||strcmp(vm.error(),"KeyboardInterrupt")?RuntimeState::Failed:RuntimeState::Interrupted;
  }
  void end(RuntimeStop)override{
    if(host)vm.reset();
    host=nullptr;source=nullptr;text=nullptr;used=0;pending=repl=overflow=cr=paste=false;
  }
};
}
