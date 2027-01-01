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
// The same for a program in parts, see Draft below.
template<class V> auto runsText(V& vm,const char* flash,const char* ram,const uint32_t* parts,int count,uint32_t* table,int entries,int)->decltype(vm.executeText({flash,ram,parts,count},table,entries)){return vm.executeText({flash,ram,parts,count},table,entries);}
template<class V> bool runsText(V&,const char*,const char*,const uint32_t*,int,uint32_t*,int,long){return false;}
template<class V> auto textFits(V&,const char* flash,const char* ram,const uint32_t* parts,int count,int entries,int)->decltype(V::codeLines(typename V::Text{flash,ram,parts,count},entries)<=entries){return V::codeLines(typename V::Text{flash,ram,parts,count},entries)<=entries;}
template<class V> bool textFits(V&,const char*,const char*,const uint32_t*,int,int,long){return false;}
template<class V> auto linesFit(V&,const char* text,int entries,int)->decltype(V::codeLines(text,0)>0){return V::codeLines(text,entries)<=entries;}
template<class V> bool linesFit(V&,const char*,int,long){return true;}

// A program as it differs from the newest one in the Flash: which lines to take
// from there, and the text of the others. So a changed line does not wear the
// Flash. The text grows from the start of the workspace, the list of parts
// (place, and RAM or Flash, in 15 bits; length above) from its end.
class Draft {
  static const uint32_t Ram=0x4000,Place=0x7fff;
  const char* base=nullptr; size_t length=0,next=0; // next: behind the last line found
  char* work=nullptr; uint32_t* top=nullptr;
  uint32_t& last(){return top[-count];}
  static size_t size(uint32_t part){return part>>15;}
  bool inRam(){return count&&(last()&Ram);}
  void add(size_t at,size_t n){
    if(count&&(last()&Place)+size(last())==at&&(at&Ram)==(last()&Ram))last()+=uint32_t(n)<<15;
    else{count++;last()=uint32_t(at)|uint32_t(n)<<15;}
  }
  size_t lineBefore(size_t at,size_t from){at--;while(at>from&&work[at-1]!='\n')at--;return at;}
  // The lines from t on stand at `at` in the Flash. So may some before them.
  void found(size_t t,size_t at){
    const size_t from=(last()&Place)-Ram,end=at+(used-t);
    while(t>from){
      const size_t u=lineBefore(t,from),n=t-u;
      if(at<n||memcmp(base+at-n,work+u,n)||(at>n&&base[at-n-1]!='\n'))break;
      t=u;at-=n;
    }
    if(t==used)return;
    used=t;if(t==from)count--;else last()=uint32_t(from)|Ram|uint32_t(t-from)<<15;
    add(at,end-at);next=end;
  }
  // Look for the newest lines, if they say enough to be told from others.
  void search(){
    const size_t from=(last()&Place)-Ram;size_t t=used;int letters=0;
    while(t>from&&letters<12){const size_t u=lineBefore(t,from);for(size_t i=u;i<t;i++)letters+=work[i]>' ';t=u;}
    if(letters<12)return;
    const size_t n=used-t;
    // On from the last place, then from the start.
    for(int round=0;round<2;round++)
      for(size_t at=round?0:next,stop=round?next:length;at<stop&&at+n<=length;){
        if(!memcmp(base+at,work+t,n)&&(work[used-1]=='\n'||at+n==length)){found(t,at);return;}
        const void* eol=memchr(base+at,'\n',length-at);if(!eol)break;
        at=size_t(static_cast<const char*>(eol)-base)+1;
      }
  }
public:
  int count=0; size_t used=0,total=0;
  bool active() const{return work;}
  void stop(){work=nullptr;}
  void line(const char* text,size_t n){
    total+=n;
    if(!inRam()&&next+n<=length&&!memcmp(base+next,text,n)&&(text[n-1]=='\n'||next+n==length)){add(next,n);next+=n;return;}
    memmove(work+used,text,n);add(used|Ram,n);used+=n;search();
  }
  // Take over the lines collected so far; 16 bytes must be free behind them.
  void start(const char* flash,size_t bytes,char* workspace,size_t capacity,size_t filled){
    base=flash;length=bytes;next=0;work=workspace;top=reinterpret_cast<uint32_t*>(workspace+capacity);
    count=0;used=total=0;
    for(size_t at=0;at<filled;){
      // The list grows less than the text shrinks, so there is always room.
      if(filled+8>capacity-4*size_t(count)){memmove(work+used,work+at,filled-at);filled-=at-used;at=used;}
      const void* eol=memchr(work+at,'\n',filled-at);
      const size_t n=eol?size_t(static_cast<const char*>(eol)-(work+at))+1:filled-at;
      line(work+at,n);at+=n;
    }
  }
  void finish(){if(inRam())found(used,length);} // the end may be the same
  bool unchanged(){return count==1&&!inRam()&&!(last()&Place)&&size(last())==length;}
  size_t room(size_t capacity) const{const size_t full=used+4*size_t(count);return full<capacity?capacity-full:0;}
  // In the order of the program. Afterwards only run, each() and read.
  const uint32_t* parts(){for(uint32_t *a=top-count,*b=top-1;a<b;a++,b--){uint32_t t=*a;*a=*b;*b=t;}return top-count;}
  const char* flash() const{return base;}
  template<class F> bool each(F f){
    for(int i=1;i<=count;i++){const uint32_t p=top[-i];if(!f((p&Ram?work:base)+(p&(Ram-1)),size(p)))return false;}
    return true;
  }
};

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
  // Once the line limit is reached, pasteChar discards the rest.
  static_assert(VM::MAXLINE<=65535,"line counter range");
  uint16_t lineLen=0;
  // A program that outgrows the workspace moves on to the Flash, piece by piece.
  bool spilled=false; FileResult spillResult=FileResult::Ok;
  bool again=false;
  const char* text=nullptr; // where it can be read when it is complete
  Draft draft; const uint32_t* ordered=nullptr;
  // Show the program line too; a terminal has no other place to look it up.
  void report(bool program=true){
    char where[40];snprintf(where,sizeof(where),"Python error (line %d): ",vm.errorLine());
    host->print(where);
#ifdef UNOPYTHON_PACKED_ERRORS
    char description[80];const char* reason=vm.error(description);
#else
    const char* reason=vm.error();
#endif
    host->print(reason?reason:"unknown error");host->print("\r\n");
    if(!program)return;
    const char* line=text?text:source;
    if(draft.active()){
      int n=vm.errorLine();line=nullptr;const uint32_t* p=ordered;
      for(int i=0;i<draft.count&&!line;i++){
        const char* at=(p[i]&0x4000?source:draft.flash())+(p[i]&0x3fff);
        for(const char* end=at+(p[i]>>15);at<end;at++){if(n==1){line=at;break;}if(*at=='\n')n--;}
      }
    }else for(int n=vm.errorLine();n>1&&line;n--){line=strchr(line,'\n');if(line)line++;}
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
    paste=true;rejected=overflow=spilled=again=false;text=nullptr;draft.stop();used=lineLen=0;headLen=0;source[0]=0;
    host->print("Paste Python source, then :end or :save\r\n... ");
  }
  bool closing(const char* name,const char*& token){
    size_t n=strlen(name);if(strncmp(head,name,n))return false;
    if(lineLen==n){token="";return true;}
    if(lineLen!=n+9||head[n]!=' ')return false;
    for(const char* p=head+n+1;*p;p++)if(!((*p>='0'&&*p<='9')||(*p>='a'&&*p<='f')))return false;
    token=head+n+1;return true;
  }
  // Between two lines, as the board cannot receive while it writes.
  void makeRoom(){
    if(!spilled&&!draft.active())compare();
    if(!draft.active())spill();
    else if(draft.total>=host->longCapacity()){spillResult=FileResult::TooLarge;reject();}
    else if(draft.room(VM::SOURCE)<size_t(VM::MAXLINE)+10){spillResult=merge();if(spillResult!=FileResult::Ok)reject();}
  }
  void reject(){
    if(spillResult==FileResult::TooLarge)host->print("Program too large\r\n");
    rejected=true;draft.stop();
  }
  // Describe the text so far by its differences from the program in the Flash.
  void compare(){
    const char* base;size_t length;
    if(used+16>size_t(VM::SOURCE)||!host->longBase(base,length))return;
    draft.start(base,length,source,VM::SOURCE,used);used=draft.used;
  }
  // Write a new program from the old one and the differences.
  FileResult merge(){
    FileResult r=FileResult::Ok;char part[64];size_t n=0;
    host->longKeep(true);host->longBegin();spilled=true;
    draft.each([&](const char* p,size_t left){
      while(left){
        const size_t k=left<sizeof(part)-n?left:sizeof(part)-n;memcpy(part+n,p,k);p+=k;left-=k;n+=k;
        if(n==sizeof(part)){n=0;if((r=host->longAdd(part,sizeof(part)))!=FileResult::Ok)return false;}
      }
      return true;
    });
    draft.stop();memcpy(source,part,n);used=n;
    if(r==FileResult::NoSpace)again=host->longForget();else host->longKeep(false);
    return r;
  }
  void spill(){
    if(!spilled){host->longBegin();spilled=true;spillResult=FileResult::Ok;}
    const size_t n=used/64*64;
    if(n)spillResult=host->longAdd(source,n);
    if(spillResult==FileResult::Ok){memmove(source,source+n,used-n);used-=n;return;}
    reject();
  }
  // The table of lines lies between the text and the list of parts.
  int tableRoom() const{const int n=int(VM::SOURCE)-4*draft.count-int(used+4)/4*4;return n/4;}
  // Make the program in the workspace, or its last part, readable in the Flash.
  // To run it, the lines that differ may stay in RAM.
  FileResult settle(bool toRun){
    if(!spilled&&!draft.active())compare();
    if(draft.active()){
      draft.finish();used=draft.used;
      if(draft.total>=host->longCapacity()){draft.stop();return FileResult::TooLarge;}
      if(draft.unchanged()){text=draft.flash();used=draft.total;draft.stop();return FileResult::Ok;}
      if(!utf8::valid(source,used,true)){draft.stop();return FileResult::InvalidText;}
      if(toRun&&tableRoom()>0){
        source[used]=0;ordered=draft.parts();
        if(textFits(vm,draft.flash(),source,ordered,draft.count,tableRoom(),0))return FileResult::Ok;
        draft.parts();
      }
      const FileResult r=merge();if(r!=FileResult::Ok)return r;
    }
    if(!spilled)host->longBegin();
    spilled=true;size_t length;
    FileResult r=host->longEnd(source,used,text,length);
    if(r==FileResult::Ok){used=length;if(!utf8::valid(text,length,true)){host->longForget();r=FileResult::InvalidText;}}
    return r;
  }
  bool run(){
    // Behind a short program there is mostly room for the table of its lines.
    const size_t at=(used+4)&~size_t(3);
    const int room=at<size_t(VM::SOURCE)?int((size_t(VM::SOURCE)-at)/4):0;
    bool ok;
    if(draft.active())ok=runsText(vm,draft.flash(),source,ordered,draft.count,reinterpret_cast<uint32_t*>(source+at),tableRoom(),0);
    else if(!text&&linesFit(vm,source,room,0))ok=runsWith(vm,source,source+at,room,0);
    else if(!text&&!host->longCapacity())ok=vm.execute(source,false);
    else{
      if(!text){
        FileResult r=settle(true);if(r!=FileResult::Ok){text=nullptr;if(!again)failed(r);return false;}
        if(draft.active())return run();
      }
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
      if(lineLen>=size_t(VM::MAXLINE))return;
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
    if(!rejected&&!overflow&&draft.active()){
      used-=lineLen;source[used+lineLen]='\n';draft.line(source+used,lineLen+1);used=draft.used;
    }else if(overflow||used+2>size_t(VM::SOURCE)){if(!rejected)host->print("Program too large or line too long\r\n");rejected=true;}
    else source[used++]='\n';
    if(!rejected&&host->longCapacity()&&(draft.active()||used+VM::MAXLINE+18>size_t(VM::SOURCE)))makeRoom();
    if(rejected)used=0;
    lineLen=0;headLen=0;overflow=false;host->print("... ");
  }
  void finishPaste(const char* file,const char* token){
    const char* status="ERROR";
    FileResult r=FileResult::Ok;
    if(rejected){
      if(spilled&&spillResult!=FileResult::Ok&&!again)failed(spillResult);
      host->print("[ERROR] Paste rejected; upload again.\r\n");
    }else{
      if(spilled||draft.active())r=settle(!file);
      else if(!utf8::valid(source,used,true))r=FileResult::InvalidText;
      if(r==FileResult::Ok&&file)r=!spilled&&!text?host->writeText(file,source,used):file==WifiFile||file==KeyFile?FileResult::TooLarge:host->longSave(file);
      if(r!=FileResult::Ok){if(!again)failed(r);}
      else if(file)status="SAVED";
      else if(run())status="OK";
    }
    if(again){status="AGAIN";if(!*token)host->print("もう一度送ってください。\r\n");}
    text=nullptr;paste=rejected=overflow=spilled=again=false;draft.stop();used=lineLen=0;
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
    vm.reset();host=&h;source=work;used=length;repl=interactive;pending=!interactive;overflow=cr=paste=spilled=false;text=nullptr;draft.stop();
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
#ifdef UNOPYTHON_PACKED_ERRORS
    return vm.interruptedError()?RuntimeState::Interrupted:RuntimeState::Failed;
#else
    return !vm.error()||strcmp(vm.error(),"KeyboardInterrupt")?RuntimeState::Failed:RuntimeState::Interrupted;
#endif
  }
  void end(RuntimeStop)override{
    if(host)vm.reset();
    host=nullptr;source=nullptr;text=nullptr;draft.stop();used=0;pending=repl=overflow=cr=paste=false;
  }
};
}
