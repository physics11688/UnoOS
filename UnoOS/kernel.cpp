#include "kernel.h"
#include "UiReader.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <ctype.h>
#include <errno.h>
#ifdef UNOOS_PACKED_ERRORS
extern const signed char unoMessages[];
const char* unoExplain(const char*,char (&)[80]);
void uno::Kernel::packedError(uint16_t offset){
 char text[80];
 error(unoExplain(reinterpret_cast<const char*>(unoMessages)+offset,text));
}
#endif
namespace uno {
static bool number(const char* s,long lo,long hi,long& n) {
  if(!s||!*s) return false;
  char* e; errno=0; n=strtol(s,&e,10); return !errno&&!*e&&n>=lo&&n<=hi;
}
static bool eq(const char*a,const char*b){return strcmp(a,b)==0;}
// Keep completion order, argument bounds and permissions together.
// Zero bounds leave validation to commands with their own usage messages.
enum { Redirect=1, ScriptOK=2, Both=Redirect|ScriptOK };
#define SHELL_COMMANDS(X) \
 X(menu,1,1,0) X(guide,1,1,0) X(sh,2,2,0) X(python,1,2,0) \
 X(help,1,2,Redirect) X(uname,1,2,Redirect) X(uptime,1,1,Both) X(pwd,1,1,Both) \
 X(ls,1,2,Both) X(cd,1,2,0) X(cat,2,2,Both) X(echo,0,0,Both) \
 X(mkdir,2,2,0) X(touch,2,2,0) X(rm,2,2,0) X(cp,3,3,0) \
 X(mv,3,3,0) X(grep,0,0,Both) X(wc,2,2,Both) X(head,0,0,Both) \
 X(tail,0,0,Both) X(history,1,1,Redirect) X(micro,2,2,0) X(nano,2,2,0) \
 X(ps,1,1,Both) X(spawn,0,0,0) X(kill,2,2,0) X(free,1,1,Both) \
 X(df,1,1,Both) X(gpio,2,3,Both) X(adc,2,2,Both) X(pwm,3,3,ScriptOK) \
 X(save,1,1,0) X(load,1,1,0) X(format,0,0,0) X(reboot,1,1,0) \
 X(clear,1,1,0) X(sleep,0,0,ScriptOK) X(repeat,0,0,0) X(end,0,0,0) \
 X(let,0,0,0) X(if,0,0,0) X(else,0,0,0) X(endif,0,0,0)
#define COMMAND_ID(name,lo,hi,flags) cmd_##name,
enum CommandId : uint8_t { SHELL_COMMANDS(COMMAND_ID) cmd_unknown };
#undef COMMAND_ID
#define COMMAND_NAME(name,lo,hi,flags) #name "\0"
static const char commands[]=SHELL_COMMANDS(COMMAND_NAME);
#undef COMMAND_NAME
struct CommandSpec { uint8_t length,lo:2,hi:2,flags:2; };
#define COMMAND_SPEC(name,lo,hi,flags) {sizeof(#name)-1,lo,hi,flags},
static const CommandSpec specs[]={ SHELL_COMMANDS(COMMAND_SPEC) {0,0,0,0} };
#undef COMMAND_SPEC
#undef SHELL_COMMANDS
static CommandId findCommand(const char* word){
 const size_t len=strlen(word);
 const char* p=commands;
 for(unsigned i=0;i<cmd_unknown;i++){
  if(specs[i].length==len&&*p==*word&&!memcmp(p,word,len))return CommandId(i);
  p+=specs[i].length+1;
 }
 return cmd_unknown;
}
static bool validName(const char*s){return *s&&strlen(s)<NameBytes&&!eq(s,".")&&!eq(s,"..")&&!strchr(s,'/')&&utf8::valid(s,strlen(s));}
static int pinName(const char* p,const char* prefix,int max){ size_t n=strlen(prefix); long v; return !strncmp(p,prefix,n)&&number(p+n,0,max,v)?int(v):-1; }
void Kernel::message(const uint8_t* text,bool capture){
 MessageReader reader(text);
 char part[64];bool more;
 do{
  more=reader.read(part,sizeof(part));
  if(*part){if(capture)out(part);else h.output(part);}
 }while(more);
}
void Kernel::editStatus(const char* status){
 char translated[ui::StatusBytes+4];
 if(menuPage||ed.simple){
  for(const auto& entry:ui::translations)if(eq(status,entry.key)){
   MessageReader reader(reinterpret_cast<const uint8_t*>(entry.text));
   reader.read(translated,sizeof(translated));
   status=translated;break;
  }
 }
 if(ed.simple)fmt("%s\r\n",status);
 else fmt("%.*s",int(utf8::atCell(status,0,strlen(status),68)),status);
}
void Kernel::out(const char*s){if(!captureOn){h.output(s);return;}size_t n=strlen(s); if(n>=sizeof(work)-captured){captureFull=true;return;}memcpy(work+captured,s,n+1);captured+=n;}
void Kernel::fmt(const char*f,...){char b[256];va_list a;va_start(a,f);vsnprintf(b,sizeof(b),f,a);va_end(a);out(b);}
void Kernel::error(const char*s){commandError=true;h.output("error: ");h.output(s);h.output("\r\n");if(menuPage&&eq(s,"file read failed"))h.output("保存データを読み込めません。電源を切る前に先生に相談してください。\r\n");}
int Kernel::child(int p,const char*s) const {for(int i=1;i<Nodes;i++)if(nodes[i].used&&nodes[i].parent==p&&eq(nodes[i].name,s))return i;return -1;}
int Kernel::resolve(const char*s) const {if(!s||!*s)return -1;int i=*s=='/'?0:cwd;while(*s){while(*s=='/')s++;if(!*s)break;char b[NameBytes];size_t n=0;while(*s&&*s!='/'){if(n+1>=sizeof(b))return -1;b[n++]=*s++;}b[n]=0;if(!nodes[i].dir)return -1;if(eq(b,"."))continue;if(eq(b,"..")){i=nodes[i].parent;continue;}i=child(i,b);if(i<0)return -1;}if(s[-1]=='/'&&!nodes[i].dir)return -1;return i;}
bool Kernel::parentOf(const char*s,int&p,char*b) const {if(!s||!*s||strlen(s)>=96)return false;char tmp[96];strcpy(tmp,s);size_t n=strlen(tmp);if(tmp[n-1]=='/')return false;char* slash=strrchr(tmp,'/');if(!slash){p=cwd; if(!validName(tmp))return false;strcpy(b,tmp);}else{if(!validName(slash+1))return false;strcpy(b,slash+1);if(slash==tmp)p=0;else{*slash=0;p=resolve(tmp);}}return p>=0&&nodes[p].dir;}
int Kernel::create(int p,const char*s,bool d){if(!validName(s)||child(p,s)>=0)return -1;for(int i=1;i<Nodes;i++)if(!nodes[i].used){nodes[i]=Node{};nodes[i].used=1;nodes[i].dir=d;nodes[i].parent=p;strcpy(nodes[i].name,s);return i;}return -1;}
// Flash-backed nodes retain only offsets and lengths. Two compiled-in defaults
// are used before the first commit (no write on boot).
#if !UNOOS_FILES
char Kernel::fileByte(int i,size_t j) const {const auto& n=nodes[i];if(j>=n.length)return 0;if(n.offset==0xffff)return "uno\n"[j];if(n.offset==0xfffe)return "Welcome to UnoOS\n"[j];if(n.offset>=LongMark)return longText(i)[j];return char(h.loadByte(n.offset+j));}
bool Kernel::setFile(int i,const char* data,bool append){return commit(i,data,append);}
#endif
void Kernel::initFS(){++settingsEpoch;memset(nodes,0,sizeof(nodes));nodes[0].used=nodes[0].dir=1;int etc=create(0,"etc",true);create(0,"bin",true);create(0,"dev",true);create(0,"proc",true);create(0,"tmp",true);create(0,"home",true);int f=create(etc,"hostname",false);defaultText(f,0xffff,4);f=create(etc,"motd",false);defaultText(f,0xfffe,17);cwd=0;}
void Kernel::path(int i,char*b,size_t cap) const {uint8_t stack[Nodes];int n=0;while(i&&n<Nodes){stack[n++]=i;i=nodes[i].parent;}size_t pos=0;b[pos++]='/';while(n){const char*s=nodes[stack[--n]].name;size_t k=strlen(s);if(pos+k+(n?1:0)>=cap){snprintf(b,cap,"(path too long)");return;}memcpy(b+pos,s,k);pos+=k;if(n)b[pos++]='/';}b[pos]=0;}
bool Kernel::deviceWrite(const char* p,const char*s){long v;char b[24];size_t n=strlen(s);while(n&&isspace((unsigned char)s[n-1]))--n;if(n>=sizeof(b)){error("value too long");return false;}memcpy(b,s,n);b[n]=0;int pin=pinName(p,"gpio",MaxPin);if(pin>=0&&pinOk(pin)){if(!number(b,0,1,v)){error("GPIO expects 0 or 1");return false;}h.mode(pin,1);h.digital(pin,v);return true;}pin=pinName(p,"pwm",MaxPin);if(pin>=0&&pwmPin(pin)){if(!number(b,0,255,v)){error("PWM expects 0..255");return false;}h.mode(pin,1);h.pwm(pin,v);return true;}error("unknown or read-only device");return false;}
bool Kernel::writeFile(const char*s,const char*data,bool append){
 int p;char b[NameBytes];if(!parentOf(s,p,b)){error("invalid path");return false;}
 if(p==child(0,"dev")){if(append){error("cannot append to device");return false;}return deviceWrite(b,data);}
 FileResult r=storeAt(p,b,data,strlen(data),append);
 switch(r){
  case FileResult::Ok:return true;case FileResult::InvalidPath:error("invalid path");break;
  case FileResult::Directory:error("is a directory");break;
  case FileResult::ReadOnly:error("read-only directory or flash locked");break;
  case FileResult::TooLarge:error("file capacity exceeded");break;
  case FileResult::NoNodes:error("filesystem full");break;
  default:error("flash full, locked or write failed");break;
 }return false;
}
#if !UNOOS_FILES
void Kernel::memoryInfo(){fmt("Physical RAM: 32768 B\r\nKernel object: %u B\r\nFile data RAM pool: 0 B\r\nCommit page stack: %u B\r\n",(unsigned)sizeof(Kernel),(unsigned)BlockBytes);fmt("Undo pool: %u B\r\nProfile: %s\r\n",(unsigned)UndoBytes,UNOOS_ROOMY?"roomy":"compact");fmt("Shared workspace: %u B\r\nPython runtime: %s\r\n",(unsigned)sizeof(work),runtime?"attached":"not installed");}
#endif
bool Kernel::readFile(const char*s){int p;char b[NameBytes];if(parentOf(s,p,b)){if(p==child(0,"dev")){int pin=pinName(b,"gpio",MaxPin);if(pin>=0&&pinOk(pin)){fmt("%d\r\n",h.digital(pin));return true;}pin=pinName(b,"adc",255);if(pin>=0&&analogOk(pin)){fmt("%d\r\n",h.analog(pin));return true;}error("unknown or write-only device");return false;}if(p==child(0,"proc")){if(eq(b,"uptime")){fmt("%lu\r\n",(unsigned long)(h.now()-started)/1000);return true;}if(eq(b,"meminfo")){memoryInfo();return true;}if(eq(b,"version")){out(version());return true;}error("unknown proc entry");return false;}}
 int i=regularFile(s);if(i<0)return false;return readRange(i,0,nodes[i].length);}
int Kernel::regularFile(const char* s){int i=resolve(s);if(i<=0||nodes[i].dir){error("not a regular file");return -1;}if(storageFault(i)){error("file read failed");return -1;}return i;}
bool Kernel::readRange(int i,size_t a,size_t b){
 char chunk[64];size_t n=0;char prev=a?fileByte(i,a-1):0;
 if(a&&!prev){error("file read failed");return false;}
 auto flush=[&]{if(n){chunk[n]=0;out(chunk);n=0;}};
 auto put=[&](char c){chunk[n++]=c;if(n==sizeof(chunk)-1)flush();};
 for(size_t j=a;j<b;j++){char c=fileByte(i,j);if(!c){error("file read failed");return false;}if(!captureOn&&c=='\n'&&prev!='\r')put('\r');put(c);prev=c;}
 flush();return true;
}
void Kernel::transfer(const char* src,const char* dst,bool move){
 int i=resolve(src);
 if(i<=0||i==child(0,"dev")||i==child(0,"proc")||i==child(0,"bin")||(!move&&nodes[i].dir)){error("missing or unsupported source");return;}
 int p,d=resolve(dst);char name[NameBytes];
 if(d>=0&&nodes[d].dir){p=d;strcpy(name,nodes[i].name);}
 else if(!parentOf(dst,p,name)){error("invalid destination");return;}
 if(p==child(0,"dev")||p==child(0,"proc")||p==child(0,"bin")){error("read-only destination");return;}
 d=child(p,name);if(d==i){if(move)return;error("same file");return;}if(d>=0){error("destination already exists");return;}
 if(move){
  for(int parent=p;;parent=nodes[parent].parent){if(parent==i){error("cannot move directory into itself");return;}if(!parent)break;}
#if UNOOS_FILES
  char from[96],to[96];path(i,from,sizeof(from));path(p,to,sizeof(to));size_t end=strlen(to);if(end>1)to[end++]='/';
  if(end+strlen(name)>=sizeof(to)){error("path too long");return;}strcpy(to+end,name);
  if(!h.rename(from,to))error("flash full, locked or write failed");
  refresh();
#else
  Node old=nodes[i];nodes[i].parent=p;memset(nodes[i].name,0,NameBytes);strcpy(nodes[i].name,name);
  if(!commit()){nodes[i]=old;error("flash full, locked or write failed");}
#endif
 }else{
#if UNOOS_FILES
  if(!nodes[i].stored){error("built-in file; nothing to copy yet");return;}
  int made=create(p,name,false);if(made<0){error("filesystem full");return;}
  char from[96],to[96];path(i,from,sizeof(from));path(made,to,sizeof(to));
  if(*to!='/'||!h.copy(from,to))error("flash full, locked or write failed");
  refresh();
#else
  if(isLong(i)){ // both files share the text
   int made=create(p,name,false);if(made<0){error("filesystem full");return;}
   nodes[made].offset=nodes[i].offset;nodes[made].length=nodes[i].length;
   if(!commit()){nodes[made]=Node{};error("flash full, locked or write failed");}
   return;
  }
  size_t n=nodes[i].length;for(size_t j=0;j<n;j++){work[j]=fileByte(i,j);if(!work[j]){error("file read failed");return;}}if(storageFault(i)){error("file read failed");return;}work[n]=0;
  int created=create(p,name,false);if(created<0){error("filesystem full");return;}
  if(!setFile(created,work,false)){nodes[created]=Node{};error("flash full, locked or write failed");}
#endif
 }
}
#if !UNOOS_FILES
// v3: two independently erasable 4 KiB banks. A bank's first page is
// programmed LAST; the previous bank is never touched during a commit.
// CRC covers generation, length and serialized payload. All integers LE.
// Reflected CRC32, same on-disk polynomial; a 64-byte ROM table replaces eight bit steps.
static uint32_t crcByte(uint32_t c,uint8_t x){
 static constexpr uint32_t table[]={0x00000000u,0x1db71064u,0x3b6e20c8u,0x26d930acu,0x76dc4190u,0x6b6b51f4u,0x4db26158u,0x5005713cu,0xedb88320u,0xf00f9344u,0xd6d6a3e8u,0xcb61b38cu,0x9b64c2b0u,0x86d3d2d4u,0xa00ae278u,0xbdbdf21cu};
 c^=x;c=(c>>4)^table[c&15];return (c>>4)^table[c&15];
}
namespace { constexpr int Meta=3+NameBytes, Header=16, OldBytes=256;
constexpr int Fixed=Header+Nodes*(Meta+2), DataCapacity=BankBytes-Fixed;
}
#endif
FileResult Kernel::loadText(const char* path,char* dst,size_t capacity,size_t& length){
 if(!path||!*path||!dst||!capacity||strlen(path)>=PathBytes)return FileResult::InvalidPath;
 int i=resolve(path);if(i<0)return FileResult::Missing;if(nodes[i].dir)return FileResult::Directory;
 size_t n=nodes[i].length;if(n>=capacity)return FileResult::TooLarge;
 if(storageFault(i)){dst[0]=0;length=0;return FileResult::IoError;}
 for(size_t j=0;j<n;j++){dst[j]=fileByte(i,j);}dst[n]=0;
 if(storageFault(i)){dst[0]=0;length=0;return FileResult::IoError;}
 if(!utf8::valid(dst,n,true)){dst[0]=0;length=0;return FileResult::InvalidText;}
 length=n;return FileResult::Ok;
}
FileResult Kernel::storeText(const char* path,const char* src,size_t length,bool append){
 if(!src||!path||!*path)return FileResult::InvalidPath;
 int p;char b[NameBytes];if(!parentOf(path,p,b))return FileResult::InvalidPath;
 return storeAt(p,b,src,length,append);
}
FileResult Kernel::storeAt(int p,const char* b,const char* src,size_t length,bool append){
 if(length>=FileBytes)return FileResult::TooLarge;
 if(p==child(0,"dev")||p==child(0,"proc")||p==child(0,"bin")||writeLocked)return FileResult::ReadOnly;
 int i=child(p,b);if(i>=0&&nodes[i].dir)return FileResult::Directory;
 size_t old=append&&i>=0?nodes[i].length:0;
 if(old+length>=FileBytes)return FileResult::TooLarge;
#if !UNOOS_FILES
 size_t total=old+length;for(int j=0;j<Nodes;j++)if(nodes[j].used&&j!=i)total+=storedBytes(j);
 if(total>DataCapacity)return FileResult::NoSpace;
#endif
 bool fresh=i<0;if(fresh)i=create(p,b,false);if(i<0)return FileResult::NoNodes;
 if(!commitBytes(i,src,length,append)){if(fresh)nodes[i]=Node{};return FileResult::IoError;}
 return FileResult::Ok;
}
#if !UNOOS_FILES
const char* Kernel::version(){return "UnoOS 0.2.1 armv7e-m RA4M1\r\n";}
void Kernel::mountAll(){h.output("\r\nUnoOS 0.2.1 | RA4M1 / Cortex-M4\r\n[ OK ] Cooperative scheduler\r\n[ OK ] Flash filesystem + virtual devices\r\n");if(load())h.output(writeLocked?"[ !! ] Legacy snapshot read-only; export before format\r\n":"[ OK ] Flash snapshot restored\r\n");else{writeLocked=!blankStorage();h.output(writeLocked?"[ !! ] Unknown or damaged storage; read-only (format YES erases data)\r\n":"[ -- ] Fresh filesystem\r\n");}if(damaged)message(ui::lostProgram);if(writeLocked)message(ui::storageIssue);}
void Kernel::defaultText(int i,uint16_t at,uint16_t n){nodes[i].offset=at;nodes[i].length=n;}
bool Kernel::added(int){return commit();}
bool Kernel::erased(int i){Node previous=nodes[i];nodes[i]=Node{};if(commit())return true;nodes[i]=previous;return false;}
void Kernel::storageInfo(){int n=0;size_t bytes=0;for(auto&x:nodes){n+=x.used!=0;if(x.used)bytes+=storedBytes(int(&x-nodes));}fmt("FlashFS: %d/%d nodes; %d bytes max per text file\r\nData: %u/%u bytes; RAM file pool: 0 B\r\nStorage: %d B; bank: %d; %s\r\n",n,Nodes,FileBytes-1,(unsigned)bytes,(unsigned)DataCapacity,h.storeSize(),int(bank),writeLocked?"read-only":"writable");
 if(longCapacity()){int full=0;for(uint32_t m=blocksInUse();m;m&=m-1)full++;fmt("Long programs: %d/%d KiB used\r\n",full*2,(AreaBlocks-h.areaFirst())*2);}
}
void Kernel::formatAll(){if(h.storeSize()!=2*BankBytes){error("unsupported storage size");return;}for(int i=0;i<2*BankBytes;i+=BlockBytes)if(!h.eraseBlock(i)){bank=-1;initFS();writeLocked=true;error("format failed; reboot required");return;}bank=-1;generation=0;writeLocked=false;initFS();if(commit())out("Formatted\r\n");else{writeLocked=true;error("format failed; reboot required");}}
bool Kernel::blankStorage(){if(h.storeSize()!=2*BankBytes)return false;for(int i=0;i<2*BankBytes;i++)if(h.loadByte(i)!=255)return false;return h.storeSize()==2*BankBytes;}
uint32_t Kernel::areaSum(size_t first,size_t length) const {
 uint32_t c=~0u;for(const char* p=h.area(int(first)*AreaBlock);length--;)c=crcByte(c,uint8_t(*p++));return ~c;
}
bool Kernel::mount(int base,bool apply){
 int cap=h.storeSize();if(base<0||base+11>cap||h.loadByte(base)!=0xa5||h.loadByte(base+1)!='U'||h.loadByte(base+2)!='O')return false;
 int ver=h.loadByte(base+4);bool modern=ver==3&&h.loadByte(base+3)=='F';if(!modern&&(base||h.loadByte(3)!='S'||(ver!=1&&ver!=2)))return false;
 int start=ver==1?9:modern?Header:11;
 int total=ver==1?9+Nodes*(Meta+OldBytes):int(h.loadByte(base+9))+(int(h.loadByte(base+10))<<8);
 if(total<start||total>cap-base||(modern&&total>BankBytes))return false;
 uint32_t c=~0u,stored=0,seq=0;for(int i=0;i<4;i++){stored|=uint32_t(h.loadByte(base+5+i))<<(8*i);if(modern)seq|=uint32_t(h.loadByte(base+11+i))<<(8*i);}
 if(modern)for(int i=9;i<15;i++)c=crcByte(c,h.loadByte(base+i));
 // Checksum and decode in a single sequential pass. Publish only after both succeed.
 Node m[Nodes]{};bool lost=false;int pos=base+start,end=base+total;
 auto get=[&](){uint8_t v=h.loadByte(pos++);c=crcByte(c,v);return v;};
 for(auto& n:m){if(end-pos<Meta+(ver==1?OldBytes:2))return false;uint8_t used=get(),dir=get(),parent=get();
  if(used>(modern?2:1)||dir>1||(used&&parent>=Nodes))return false;
  n.used=used!=0;n.dir=dir;n.parent=used?parent:0;for(char& x:n.name)x=char(get());
  if(ver==1){n.offset=pos;for(int i=0;i<OldBytes;i++){uint8_t v=get();if(v&&n.length==i)++n.length;}if(n.used&&n.length==OldBytes)return false;}
  else if(used==2){ // a long program: first block and checksum
   n.length=get();n.length|=uint16_t(get())<<8;if(end-pos<LongNote||dir)return false;
   const size_t first=get();uint32_t sum=0;for(int i=0;i<4;i++)sum|=uint32_t(get())<<(8*i);
   n.offset=uint16_t(LongMark|(first&(AreaBlocks-1)));
   if(first>=size_t(AreaBlocks)||!longFits(first,n.length)||areaSum(first,n.length)!=sum){n=Node{};lost=true;}
  }
  else{n.length=get();n.length|=uint16_t(get())<<8;n.offset=pos;if(n.length>=FileBytes||n.length>end-pos||(!n.used&&n.length))return false;for(int i=0;i<n.length;i++)if(!get())return false;}
  if((n.used&&!memchr(n.name,0,NameBytes))||(n.used&&n.dir&&n.length))return false;
 }
 if(pos!=end||~c!=stored||h.storeSize()!=cap||m[0].used!=1||m[0].dir!=1||m[0].parent!=0)return false;
 for(int i=1;i<Nodes;i++){auto& n=m[i];if(!n.used)continue;if(!validName(n.name)||n.parent>=Nodes||!m[n.parent].used||!m[n.parent].dir)return false;for(int j=1;j<i;j++)if(m[j].used&&m[j].parent==n.parent&&eq(m[j].name,n.name))return false;int p=i,k=0;while(p&&k++<Nodes){if(p>=Nodes||!m[p].used||m[p].parent>=Nodes)return false;p=m[p].parent;}if(p)return false;}
 const char* roots[]={"dev","proc","bin"};for(auto s:roots){bool found=false;for(int i=1;i<Nodes;i++)if(m[i].used&&m[i].parent==0&&eq(m[i].name,s)&&m[i].dir){found=true;for(int j=1;j<Nodes;j++)if(m[j].used&&m[j].parent==i)return false;}if(!found)return false;}
 if(apply){damaged=lost;++settingsEpoch;memcpy(nodes,m,sizeof(nodes));bank=modern?base/BankBytes:0;generation=seq;writeLocked=!modern&&total>BankBytes;if(cwd>=Nodes||!nodes[cwd].used||!nodes[cwd].dir)cwd=0;}
 return true;
}
bool Kernel::load(){
 // Rank candidates by small headers, then fully validate only the chosen
 // bank. A corrupt/newer header never bypasses mount's CRC/structure checks.
 auto modern=[&](int base){return h.storeSize()>=base+Header&&h.loadByte(base)==0xa5&&h.loadByte(base+1)=='U'&&h.loadByte(base+2)=='O'&&h.loadByte(base+3)=='F'&&h.loadByte(base+4)==3;};
 bool a=modern(0),b=modern(BankBytes);int choice=b&&!a?BankBytes:0;
 if(a&&b){uint32_t x=0,y=0;for(int i=0;i<4;i++){x|=uint32_t(h.loadByte(11+i))<<(8*i);y|=uint32_t(h.loadByte(BankBytes+11+i))<<(8*i);}if(y!=x&&uint32_t(y-x)<0x80000000u)choice=BankBytes;}
 return mount(choice,true)||mount(BankBytes-choice,true);
}
bool Kernel::commit(int changed,const char* data,bool append){return commitBytes(changed,data,strlen(data),append);}
bool Kernel::commitBytes(int changed,const char* data,size_t added,bool append){
 if(writeLocked||h.storeSize()!=2*BankBytes)return false;
 size_t old=changed>=0&&append?nodes[changed].length:0;
 if(old+added>=FileBytes)return false;
 size_t total=Fixed;for(int i=0;i<Nodes;i++)if(nodes[i].used)total+=i==changed?old+added:storedBytes(i);
 if(total>BankBytes)return false;
 // Avoid flash wear on unchanged editor saves.
 if(changed>=0&&!append&&nodes[changed].length==added&&bank>=0&&nodes[changed].offset>=Header&&nodes[changed].offset<2*BankBytes){bool same=true;for(size_t j=0;j<added;j++)if(fileByte(changed,j)!=data[j]){same=false;break;}if(same)return h.storeSize()==2*BankBytes;}
 int target=bank==0?BankBytes:0;uint32_t next=generation+1;
 uint8_t head[Header]={0xa5,'U','O','F',3,0,0,0,0,uint8_t(total),uint8_t(total>>8),uint8_t(next),uint8_t(next>>8),uint8_t(next>>16),uint8_t(next>>24),0};
 // First pass computes CRC while writing payload pages. Re-read only the
 // first-page prefix when needed. Just one 1 KiB page buffer is used.
 bool sourceOk=true;
 auto emit=[&](size_t limit,auto onByte){
  size_t pos=Header;
  auto put=[&](uint8_t v){return onByte(pos++,v)&&pos<limit;};
  for(int i=0;i<Nodes;i++){auto& n=nodes[i];const bool far=isLong(i)&&i!=changed;if(!put(far?2:n.used)||!put(n.dir)||!put(n.parent))return;
   for(char x:n.name)if(!put(uint8_t(x)))return;
   size_t length=n.used?(i==changed?old+added:n.length):0;
   if(!put(uint8_t(length))||!put(uint8_t(length>>8)))return;
   if(far){const uint8_t first=n.offset&(AreaBlocks-1);const uint32_t sum=areaSum(first,n.length);
    if(!put(first))return;
    for(int b=0;b<4;b++)if(!put(uint8_t(sum>>(8*b))))return;
    continue;
   }
   for(size_t j=0;j<length;j++){uint8_t v=uint8_t(i==changed&&j>=old?data[j-old]:fileByte(i,j));if(!v){sourceOk=false;return;}if(!put(v))return;}
  }
 };
 if(!h.eraseBlock(target))return false; // invalidate target header before payload updates
 alignas(4) uint8_t buf[BlockBytes];memset(buf,255,sizeof(buf));
 uint32_t crc=~0u;for(int i=9;i<15;i++)crc=crcByte(crc,head[i]);
 bool ok=true,multi=total>BlockBytes;
 emit(total,[&](size_t pos,uint8_t v){
  crc=crcByte(crc,v);
  if(!multi){buf[pos]=v;return true;}
  if(pos<BlockBytes)return true;
  buf[pos%BlockBytes]=v;
  if(pos%BlockBytes==BlockBytes-1||pos+1==total){
   int offset=int(pos/BlockBytes)*BlockBytes;
   if(!h.eraseBlock(target+offset)||!h.programBlock(target+offset,buf)){ok=false;return false;}
   memset(buf,255,sizeof(buf));
  }
  return true;
 });
 if(!ok||!sourceOk||h.storeSize()!=2*BankBytes)return false;
 if(multi)emit(BlockBytes,[&](size_t pos,uint8_t v){buf[pos]=v;return true;});
 if(!sourceOk||h.storeSize()!=2*BankBytes)return false;
 crc=~crc;for(int i=0;i<4;i++)head[5+i]=uint8_t(crc>>(8*i));
 memcpy(buf,head,Header);
 if(!h.programBlock(target,buf))return false; // header page is always programmed LAST
 return mount(target,true);
}
bool Kernel::save(){return !writeLocked&&(bank>=0||commit());}
#endif
void Kernel::boot(){if(ed.active&&!ed.simple)h.output("\x1b[?2004l\x1b[?25h");if(runtimeActive)finishRuntime(RuntimeStop::Reset,false);started=h.now();autorunPending=false;bank=-1;generation=0;writeLocked=false;initFS();memset(tasks,0,sizeof(tasks));nextPid=2;len=cursor=historyUsed=0;line[0]=0;historyAt=HistoryBytes;shellEsc=shellSeqLen=0;overflow=sawCR=batching=drawPending=false;captureOn=false;shellUtf.reset();script=Script{};menuPage=1;
#if !UNOOS_FILES
 upload=Upload{};damaged=false;
#endif
 browserDir=0;simpleUI=true;editReset();mountAll();showMenu();offerAutorun();prompt();}
void Kernel::prompt(){
 if(menuPage){h.output(menuPage==4?"ファイル名 > ":"選択 > ");shellCols=menuPage==4?66:72;return;}
 char b[96];path(cwd,b,sizeof(b));size_t n=strlen(b),cells=utf8::cells(b,0,n);
 // Keep a predictable one-line viewport on ordinary 80-column terminals.
 if(cells>30){size_t a=0;while(a<n&&utf8::cells(b,a,n)>27)a=utf8::next(b,n,a);fmt("root@uno:...%s# ",b+a);cells=3+utf8::cells(b,a,n);}
 else fmt("root@uno:%s# ",b);
 shellCols=uint8_t(79-11-cells);
}
void Kernel::shellDraw(){
 h.output("\r\x1b[2K");prompt();
 size_t first=0;while(first<cursor&&utf8::cells(line,first,cursor)>shellCols-2u)first=utf8::next(line,len,first);
 size_t last=utf8::atCell(line,first,len,shellCols-2u);
 if(first)h.output("<");
 char saved=line[last];line[last]=0;h.output(line+first);line[last]=saved;
 if(last<len)h.output(">");
 size_t back=utf8::cells(line,cursor,last)+(last<len?1:0);
 if(back)fmt("\x1b[%uD",(unsigned)back);
}
void Kernel::remember(){
 const char* q=line;while(isspace((unsigned char)*q))q++;if(!*q)return;
 size_t n=len+1;if(historyUsed&&eq(history,line))return;
 // Newest first, drop only complete oldest commands.
 while(historyUsed+n>HistoryBytes){size_t a=0,last=0;while(a<historyUsed){last=a;a+=strlen(history+a)+1;}historyUsed=last;}
 memmove(history+n,history,historyUsed);memcpy(history,line,n);historyUsed+=n;
}
void Kernel::recall(bool older){
 if(!historyUsed||overflow)return;
 if(menuPage==4)return;
 if(older){size_t next=historyAt==HistoryBytes?0:historyAt+strlen(history+historyAt)+1;if(next>=historyUsed)return;historyAt=next;}
 else {if(historyAt==HistoryBytes)return;if(!historyAt){historyAt=HistoryBytes;line[0]=0;len=cursor=0;shellDraw();return;}size_t p=0;while(p+strlen(history+p)+1<historyAt)p+=strlen(history+p)+1;historyAt=p;}
 strcpy(line,history+historyAt);len=cursor=strlen(line);shellDraw();
}
void Kernel::complete(){
 if(overflow||cursor!=len)return;
 // Simple unquoted path arguments; do not guess at shell quoting or escapes.
 char* token=line;for(char* p=line;*p;p++){if(*p==' '||*p=='\t')token=p+1;else if(strchr(R"(\"'<>|&;)",*p))return;}
 if(token!=line){
  char* slash=strrchr(token,'/');int parent=cwd;
  if(slash){if(slash==token)parent=0;else{*slash=0;parent=resolve(token);*slash='/';}token=slash+1;}
  if(parent<0||!nodes[parent].dir)return;
  size_t prefix=strlen(token),common=0;int first=-1;unsigned count=0;
  auto matches=[&](const Node& n){return n.used&&n.parent==parent&&*n.name&&!strpbrk(n.name," \t" R"(\"'<>|&;)")&&!strncmp(n.name,token,prefix);};
  for(int i=1;i<Nodes;i++)if(matches(nodes[i])){const char* name=nodes[i].name;size_t n=strlen(name);if(first<0){first=i;common=n;}else{size_t j=0;while(j<common&&j<n&&nodes[first].name[j]==name[j])j++;common=j;}count++;}
  if(!count)return;
  const char* name=nodes[first].name;common=utf8::floorBoundary(name,strlen(name),common);if(common<prefix)common=prefix;size_t extra=common-prefix+(count==1?1:0);
  if(extra){if(len+extra>=LineBytes){h.output("\a");return;}memcpy(line+len,name+prefix,common-prefix);len+=common-prefix;if(count==1)line[len++]=nodes[first].dir?'/':' ';line[len]=0;cursor=len;shellDraw();}
  else {h.output("\r\n");for(int i=1;i<Nodes;i++)if(matches(nodes[i]))fmt("%s%s ",nodes[i].name,nodes[i].dir?"/":"");h.output("\r\n");shellDraw();}
  return;
 }
 size_t common=0;const char* first=nullptr;unsigned count=0;
 const char* p=commands;for(unsigned i=0;i<cmd_sleep;i++){size_t n=specs[i].length;if(n>=len&&!strncmp(p,line,len)){if(!first){first=p;common=n;}else{size_t j=0;while(j<common&&j<n&&first[j]==p[j])j++;common=j;}count++;}p+=n+1;}
 if(!count)return;
 if(common>len||count==1){memcpy(line+len,first+len,common-len);len=common;if(count==1&&len+1<LineBytes)line[len++]=' ';line[len]=0;cursor=len;shellDraw();}
 else{h.output("\r\n");const char* p=commands;for(unsigned i=0;i<cmd_sleep;i++){size_t n=specs[i].length;if(n>=len&&!strncmp(p,line,len))fmt("%.*s ",(int)n,p);p+=n+1;}h.output("\r\n");shellDraw();}
}
void Kernel::tick(){if(autorunPending)autorunTick();if(runtimeActive){runtimeState(runtime->tick(),true);return;}uint32_t n=h.now();for(auto&t:tasks)if(t.used&&int32_t(n-t.due)>=0){t.due=n+t.interval;t.count++;if(t.kind==1){t.state=!t.state;h.digital(t.pin,t.state);}}if(script.active)scriptTick();}
void Kernel::input(char c){
 if(autorunPending&&cancelAutorun(c))return;
 if(runtimeActive){
  if(c=='\n'&&sawCR){sawCR=false;return;}sawCR=false;
  if(c==3)finishRuntime(RuntimeStop::Interrupted,true);
  else {runtimeState(runtime->input(c),true);if(!runtimeActive&&c=='\r')sawCR=true;}
  return;
 }
 if(script.active){
  if(c==3){sawCR=false;stopScript("中断しました");return;}
  if(c=='\r'||c=='\n'){bool stop=script.stopKey==1;script.stopKey=0;if(stop){stopScript("中断しました");sawCR=c=='\r';}return;}
  script.stopKey=c=='0'&&script.stopKey==0?1:2;return;
 }
 if(ed.active){if(c=='\n'&&sawCR){sawCR=false;return;}sawCR=false;if(ed.simple)editLineInput(c);else editInput(c);
  // A CR that closes either editor still owns its following LF.
  sawCR=c=='\r'&&!ed.active;return;}
 unsigned char u=c;if(u<32||u==127)shellUtf.reset();
 if(c=='\n'&&sawCR){sawCR=false;return;}sawCR=c=='\r';
 if(c=='\n'||c=='\r'){shellEsc=0;h.output("\r\n");if(overflow)error("line too long");else {line[len]=0;if(menuPage==4)menuName(line);else {if(!menuSelect(line)){remember();execute(line);}}}
  len=cursor=0;
  // The running VM owns the shared line buffer until finishRuntime().
  if(!runtimeActive)line[0]=0;
  overflow=false;historyAt=HistoryBytes;if(!ed.active&&!script.active&&!runtimeActive)prompt();return;}
 if(c==3||c==21){shellEsc=0;len=cursor=0;line[0]=0;overflow=false;historyAt=HistoryBytes;if(c==3){h.output("^C\r\n");if(menuPage==4){menuPage=3;showMenu();}prompt();}else shellDraw();return;}
 if(c==27){shellEsc=1;shellSeqLen=0;return;}
 auto erase=[&](size_t a,size_t b){if(a==b)return;memmove(line+a,line+b,len-b+1);len-=b-a;cursor=utf8::ceilBoundary(line,len,a);shellDraw();};
 if(shellEsc==1){shellEsc=(c=='['||c=='O')?2:0;return;}
 if(shellEsc==2){if(u>=0x40&&u<=0x7e){shellEsc=0;shellSeq[shellSeqLen]=0;if(overflow)return;
  bool plain=!shellSeqLen||eq(shellSeq,"1");
  if(plain&&c=='A'){recall(true);return;}if(plain&&c=='B'){recall(false);return;}
  if(plain&&c=='C')cursor=utf8::next(line,len,cursor);
  else if(plain&&c=='D')cursor=utf8::prev(line,len,cursor);
  else if((plain&&c=='H')||(c=='~'&&(eq(shellSeq,"1")||eq(shellSeq,"7"))))cursor=0;
  else if((plain&&c=='F')||(c=='~'&&(eq(shellSeq,"4")||eq(shellSeq,"8"))))cursor=len;
  else if(c=='~'&&eq(shellSeq,"3")){erase(cursor,utf8::next(line,len,cursor));return;}
  else return;
  shellDraw();return;}
  if(u>=0x20&&u<=0x3f&&size_t(shellSeqLen)+1<sizeof(shellSeq)){shellSeq[shellSeqLen++]=c;return;}
  shellEsc=0;return;
 }
 if(overflow)return;
 if(c==16||c==14){recall(c==16);return;}
 if(c==9){if(menuPage!=4)complete();return;}
 if(c==1||c==5||c==2||c==6){cursor=c==1?0:c==5?len:c==2?utf8::prev(line,len,cursor):utf8::next(line,len,cursor);shellDraw();return;}
 if(c==11){erase(cursor,len);return;}
 if(c==4){erase(cursor,utf8::next(line,len,cursor));return;}
 if(c==8||c==127){if(cursor)erase(utf8::prev(line,len,cursor),cursor);return;}
 if(u<32)return;
 int r=shellUtf.feed(c);if(r!=1)return;size_t n=strlen(shellUtf.buf);if(len+n>=LineBytes){overflow=true;h.output("\a");return;}
 bool atEnd=cursor==len;memmove(line+cursor+n,line+cursor,len-cursor+1);memcpy(line+cursor,shellUtf.buf,n);len+=n;cursor=utf8::ceilBoundary(line,len,cursor+n);
 if(atEnd&&utf8::cells(line,0,len)<=shellCols-2u)h.output(shellUtf.buf);else shellDraw();
}
void Kernel::run(const char*s){autorunPending=false;if(runtimeActive){error("runtime active; use Ctrl+C to stop");return;}if(script.active){error("script running; Ctrl+C to stop");return;}if(ed.active){error("editor active; use terminal input");return;}if(!utf8::valid(s,strlen(s))){error("invalid UTF-8 command");return;}if(strlen(s)>=LineBytes){error("line too long");return;}char b[LineBytes];strcpy(b,s);execute(b);}
// Lexer with quote/escape support and one output redirection.
void Kernel::execute(char*s){
 char* argv[16];int argc=0;char* w=s;bool red=false,append=false;pathBuf[0]=0;commandError=false;
 auto redirect=[&](){if(red){error("multiple redirects");return false;}red=true;if(*s=='>'){append=true;s++;}return true;};
 while(*s){
  while(isspace((unsigned char)*s))s++;
  if(!*s)break;
  if(*s=='>'){s++;if(!redirect())return;continue;}
  if(strchr("<|&;",*s)){error("operator not supported");return;}
  if((red&&pathBuf[0])||(!red&&argc>=16)){error("too many arguments");return;}
  char* start=w;char quote=0;
  while(*s){char c=*s;if(!quote&&(isspace((unsigned char)c)||strchr("><|&;",c)))break;s++;
   if(c=='\\'&&quote!='\''){if(!*s){error("trailing escape");return;}*w++=*s++;}
   else if(c=='\''||c=='"'){if(!quote)quote=c;else if(quote==c)quote=0;else *w++=c;}
   else *w++=c;
  }
  if(quote){error("unterminated quote");return;}
  char delim=*s;if(delim)s++;*w++=0; // consume separator before writing the NUL
  if(red){if(!*start||strlen(start)>=PathBytes){error("invalid redirect");return;}strcpy(pathBuf,start);}
  else argv[argc++]=start;
  if(!delim)break;
  if(delim=='>'){if(!redirect())return;}
  else if(strchr("<|&;",delim)){error("operator not supported");return;}
 }
 if(!argc){if(red)error("missing command");return;}if(red&&!pathBuf[0]){error("missing redirect target");return;}
 const auto id=findCommand(argv[0]);
 const auto flags=specs[id].flags;
 if(script.active){
  if(red||!(flags&ScriptOK)){error("script: unsupported command or redirection");return;}
  if(!scriptExpand(argc,argv))return;
 }else menuPage=0;
 if(red){
 if(!(flags&Redirect)||(id==cmd_gpio&&argc!=2)){error("command cannot be redirected");return;}captureOn=true;captured=0;work[0]=0;captureFull=false;}
 command(argc,argv,id);captureOn=false;if(red&&!commandError){if(captureFull)error("redirect output exceeds file capacity");else writeFile(pathBuf,work,append);}}
void Kernel::command(int ac,char**av,int commandId){
 const auto id=commandId<0?findCommand(av[0]):CommandId(commandId);
 const auto& spec=specs[id];
 if(spec.lo&&(ac<spec.lo||ac>spec.hi)){error("wrong number of arguments (see help)");return;}
 switch(id){
 case cmd_menu:{menuPage=1;showMenu();} break;
 case cmd_guide:{guide();} break;
 case cmd_sh:{startScript(av[1]);} break;
 case cmd_python:{startRuntime(ac==2?av[1]:nullptr);} break;
 case cmd_sleep:case cmd_repeat:case cmd_end:case cmd_let:case cmd_if:case cmd_else:case cmd_endif:{scriptControl(ac,av);} break;
 case cmd_help:{if(ac==1){message(ui::helpIntro,true);return;}
 if(!eq(av[1],"all")){error("usage: help [all]");return;}message(ui::helpAll,true);
 out(runtime?"python [FILE]: run FILE or start the REPL; /home/main.py runs at boot\r\n":"python: not included in this firmware\r\n");} break;
 case cmd_uname:{if(ac==2&&!eq(av[1],"-a")){error("usage: uname [-a]");return;}out(version());} break;
 case cmd_uptime:{fmt("%lu s\r\n",(unsigned long)(h.now()-started)/1000);} break;
 case cmd_pwd:{char b[96];path(cwd,b,sizeof(b));fmt("%s\r\n",b);} break;
 case cmd_cd:{int i=resolve(ac==2?av[1]:"/home");if(i<0||!nodes[i].dir)error("directory not found");else cwd=i;} break;
 case cmd_ls:{int i=ac==2?resolve(av[1]):cwd;if(i<0){error("path not found");return;}if(!nodes[i].dir){fmt("%s\r\n",nodes[i].name);return;}if(i==child(0,"dev")){for(int p=0;p<=MaxPin;p++)if(pinOk(p))fmt("gpio%d\r\n",p);for(int p=0;analogOk(p);p++)fmt("adc%d\r\n",p);for(int p=0;p<=MaxPin;p++)if(pwmPin(p))fmt("pwm%d\r\n",p);return;}if(i==child(0,"proc")){out("version\r\nmeminfo\r\nuptime\r\n");return;}if(i==child(0,"bin")){out(commands);out("\r\n");return;}for(int j=1;j<Nodes;j++)if(nodes[j].used&&nodes[j].parent==i)fmt("%s%s\r\n",nodes[j].name,nodes[j].dir?"/":"");} break;
 case cmd_micro:case cmd_nano:{editOpen(av[1],id==cmd_nano);} break;
 case cmd_cat:{readFile(av[1]);} break;
 case cmd_cp:case cmd_mv:{transfer(av[1],av[2],id==cmd_mv);} break;
 case cmd_history:{unsigned index=1;for(size_t p=0;p<historyUsed;p+=strlen(history+p)+1)fmt("%u %s\r\n",index++,history+p);} break;
 case cmd_wc:{int i=regularFile(av[1]);if(i<0)return;unsigned lines=0,words=0;bool inWord=false;for(size_t j=0;j<nodes[i].length;j++){unsigned char ch=fileByte(i,j);if(!ch){error("file read failed");return;}lines+=ch=='\n';bool space=isspace(ch);if(!space&&!inWord)words++;inWord=!space;}fmt("%u %u %u %s\r\n",lines,words,(unsigned)nodes[i].length,av[1]);} break;
 case cmd_grep:{
  bool numbered=ac==4&&eq(av[1],"-n");if(!(ac==3||numbered)){error("usage: grep [-n] TEXT FILE");return;}
  const char* pattern=av[numbered?2:1];size_t n=strlen(pattern);int i=regularFile(av[numbered?3:2]);if(i<0)return;
  // KMP prefix table: each source byte is read once, even for long repeated patterns.
  // Re-read only matching lines for output, so no file-sized RAM allocation.
  if(n>=LineBytes){error("pattern too long");return;}
  static_assert(LineBytes<=256,"8-bit KMP prefix lengths");uint8_t prefix[LineBytes]={};
  for(size_t j=1,k=0;j<n;j++){while(k&&pattern[j]!=pattern[k])k=prefix[k-1];if(pattern[j]==pattern[k])++k;prefix[j]=uint8_t(k);}
  unsigned lineNo=1;size_t start=0,length=nodes[i].length,k=0;bool match=!n;
  for(size_t j=0;j<length;j++){
   char ch=fileByte(i,j);if(!ch){error("file read failed");return;}
   if(ch!='\n'&&!match){while(k&&ch!=pattern[k])k=prefix[k-1];if(ch==pattern[k])++k;match=k==n;}
   if(ch=='\n'||j+1==length){
    if(match){if(numbered)fmt("%u:",lineNo);if(!readRange(i,start,j+1))return;if(ch!='\n')out(captureOn?"\n":"\r\n");}
    start=j+1;lineNo++;k=0;match=!n;
   }
  }
 } break;
 case cmd_head:case cmd_tail:{
  long n=10;if(ac!=2&&(ac!=4||!eq(av[1],"-n")||!number(av[2],0,FileBytes,n))){error("usage: head/tail [-n N] FILE");return;}
  int i=regularFile(av[ac-1]);if(i<0||!n)return;size_t length=nodes[i].length;
  if(id==cmd_head){size_t end=0;while(end<length&&n){char c=fileByte(i,end++);if(!c){error("file read failed");return;}if(c=='\n')n--;}readRange(i,0,end);}
  else{size_t start=length;if(start){char c=fileByte(i,start-1);if(!c){error("file read failed");return;}if(c=='\n')start--;}while(start&&n){char c=fileByte(i,--start);if(!c){error("file read failed");return;}if(c=='\n'&&!--n){start++;break;}}readRange(i,start,length);}
 } break;
 case cmd_echo:{for(int i=1;i<ac;i++){if(i>1)out(" ");out(av[i]);}out(captureOn?"\n":"\r\n");} break;
 case cmd_mkdir:case cmd_touch:{int p;char b[NameBytes];if(!parentOf(av[1],p,b)||p==child(0,"dev")||p==child(0,"proc")||p==child(0,"bin")){error("invalid or read-only path");return;}int i=child(p,b);if(id==cmd_touch&&i>=0&&!nodes[i].dir)return;int created=create(p,b,id==cmd_mkdir);if(created<0)error("already exists or filesystem full");else if(!added(created)){nodes[created]=Node{};error("flash full, locked or write failed");}} break;
 case cmd_rm:{int i=resolve(av[1]);if(i<=0||i==child(0,"dev")||i==child(0,"proc")||i==child(0,"bin")){error("missing or protected path");return;}for(int p=cwd;;p=nodes[p].parent){if(p==i){error("current directory or ancestor");return;}if(!p)break;}for(int j=1;j<Nodes;j++)if(nodes[j].used&&nodes[j].parent==i){error("directory not empty");return;}if(!erased(i))error("flash full, locked or write failed");} break;
 case cmd_ps:{out("PID  STATE     JOB       TICKS\r\n1    RUNNING   shell     -\r\n");for(auto&t:tasks)if(t.used)fmt("%-4u WAITING   %-9s %lu\r\n",(unsigned)t.pid,t.kind==1?"blink":"counter",(unsigned long)t.count);} break;
 case cmd_spawn:{if(ac<2){error("usage: spawn blink PIN MS | spawn counter MS");return;}long p=0,ms=0;bool blink=eq(av[1],"blink");if(blink){if(ac!=4||!number(av[2],0,MaxPin,p)||!pinOk(p)||!number(av[3],10,86400000,ms)){error("usage: spawn blink PIN MS (10..86400000)");return;}for(auto&t:tasks)if(t.used&&t.kind==1&&t.pin==p){error("pin already used by blink job");return;}}else if(!eq(av[1],"counter")||ac!=3||!number(av[2],10,86400000,ms)){error("usage: spawn counter MS (10..86400000)");return;}for(auto&t:tasks)if(!t.used){bool unique;do{if(nextPid<2)nextPid=2;unique=true;for(auto&x:tasks)if(x.used&&x.pid==nextPid)unique=false;if(!unique)nextPid++;}while(!unique);t=Task{};t.used=1;t.pid=nextPid++;t.kind=blink?1:2;t.pin=p;t.interval=ms;t.due=h.now()+ms;if(blink){h.mode(p,1);h.digital(p,0);}fmt("[%u]\r\n",(unsigned)t.pid);return;}error("task table full");} break;
 case cmd_kill:{long pid;if(!number(av[1],2,255,pid)){error("invalid PID");return;}for(auto&t:tasks)if(t.used&&t.pid==pid){if(t.kind==1)h.digital(t.pin,0);t=Task{};return;}error("PID not found");} break;
 case cmd_free:{readFile("/proc/meminfo");out("Free RAM not measured; includes neither core nor stack usage.\r\n");} break;
 case cmd_df:{storageInfo();} break;
 case cmd_gpio:{long p,v;if(!number(av[1],0,MaxPin,p)||!pinOk(p)){error(pinError);return;}if(ac==2){fmt("%d\r\n",h.digital(p));return;}if(eq(av[2],"in"))h.mode(p,0);else if(eq(av[2],"out"))h.mode(p,1);else if(eq(av[2],"pullup"))h.mode(p,2);else if(number(av[2],0,1,v)){h.mode(p,1);h.digital(p,v);}else error("GPIO expects 0|1|in|out|pullup");} break;
 case cmd_adc:{long p;if(number(av[1],0,255,p)&&analogOk(p))fmt("%d\r\n",h.analog(p));else error(adcError);} break;
 case cmd_pwm:{long p,v;if(!number(av[1],0,MaxPin,p)||!pwmPin(p)||!number(av[2],0,255,v)){error(pwmError);return;}h.mode(p,1);h.pwm(p,v);} break;
 case cmd_save:{if(save())out("Snapshot saved (already persistent)\r\n");else error("flash locked or write failed; previous snapshot kept");} break;
 case cmd_load:{if(load()){cwd=0;out("Snapshot restored\r\n");}else error("no valid snapshot");} break;
 case cmd_format:{if(ac!=2||!eq(av[1],"YES")){error("format YES erases all files");return;}formatAll();} break;
 case cmd_reboot:{out("Rebooting...\r\n");h.reboot();} break;
 case cmd_clear:{out("\x1b[2J\x1b[H");} break;
 case cmd_unknown:{error("command not found");if(!script.active)message(ui::helpHint,true);}
 }
}
}
