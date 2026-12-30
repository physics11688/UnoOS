#include "kernel.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <ctype.h>
#include <errno.h>
namespace uno {
static bool number(const char* s,long lo,long hi,long& n) {
  if(!s||!*s) return false;
  char* e; errno=0; n=strtol(s,&e,10); return !errno&&!*e&&n>=lo&&n<=hi;
}
static bool eq(const char*a,const char*b){return strcmp(a,b)==0;}
static bool validName(const char*s){return *s&&strlen(s)<NameBytes&&!eq(s,".")&&!eq(s,"..")&&!strchr(s,'/')&&utf8::valid(s,strlen(s));}
static int pinName(const char* p,const char* prefix,int max){ size_t n=strlen(prefix); long v; return !strncmp(p,prefix,n)&&number(p+n,0,max,v)?int(v):-1; }
static bool pwmPin(int p){return p==3||p==5||p==6||p==9||p==10||p==11;}
void Kernel::out(const char*s){if(!captureOn){h.output(s);return;}size_t n=strlen(s); if(n>=sizeof(ed.data)-captured){captureFull=true;return;}memcpy(ed.data+captured,s,n+1);captured+=n;}
void Kernel::fmt(const char*f,...){char b[256];va_list a;va_start(a,f);vsnprintf(b,sizeof(b),f,a);va_end(a);out(b);}
void Kernel::error(const char*s){commandError=true;h.output("error: ");h.output(s);h.output("\r\n");}
int Kernel::child(int p,const char*s) const {for(int i=1;i<Nodes;i++)if(nodes[i].used&&nodes[i].parent==p&&eq(nodes[i].name,s))return i;return -1;}
int Kernel::resolve(const char*s) const {if(!s||!*s)return -1;int i=*s=='/'?0:cwd;while(*s){while(*s=='/')s++;if(!*s)break;char b[NameBytes];size_t n=0;while(*s&&*s!='/'){if(n+1>=sizeof(b))return -1;b[n++]=*s++;}b[n]=0;if(!nodes[i].dir)return -1;if(eq(b,"."))continue;if(eq(b,"..")){i=nodes[i].parent;continue;}i=child(i,b);if(i<0)return -1;}if(s[-1]=='/'&&!nodes[i].dir)return -1;return i;}
bool Kernel::parentOf(const char*s,int&p,char*b) const {if(!s||!*s||strlen(s)>=96)return false;char tmp[96];strcpy(tmp,s);size_t n=strlen(tmp);if(tmp[n-1]=='/')return false;char* slash=strrchr(tmp,'/');if(!slash){p=cwd; if(!validName(tmp))return false;strcpy(b,tmp);}else{if(!validName(slash+1))return false;strcpy(b,slash+1);if(slash==tmp)p=0;else{*slash=0;p=resolve(tmp);}}return p>=0&&nodes[p].dir;}
int Kernel::create(int p,const char*s,bool d){if(!validName(s)||child(p,s)>=0)return -1;for(int i=1;i<Nodes;i++)if(!nodes[i].used){nodes[i]=Node{};nodes[i].used=1;nodes[i].dir=d;nodes[i].parent=p;strcpy(nodes[i].name,s);return i;}return -1;}
// Flash-backed nodes retain only offsets and lengths. Two compiled-in defaults
// are used before the first commit (no write on boot).
char Kernel::fileByte(int i,size_t j) const {const auto& n=nodes[i];if(j>=n.length)return 0;if(n.offset==0xffff)return "uno\n"[j];if(n.offset==0xfffe)return "Welcome to UnoOS\n"[j];return char(h.loadByte(n.offset+j));}
bool Kernel::setFile(int i,const char* data,bool append){return commit(i,data,append);}
void Kernel::initFS(){memset(nodes,0,sizeof(nodes));nodes[0].used=nodes[0].dir=1;int etc=create(0,"etc",true);create(0,"bin",true);create(0,"dev",true);create(0,"proc",true);create(0,"tmp",true);create(0,"home",true);int f=create(etc,"hostname",false);nodes[f].offset=0xffff;nodes[f].length=4;f=create(etc,"motd",false);nodes[f].offset=0xfffe;nodes[f].length=17;cwd=0;}
void Kernel::path(int i,char*b,size_t cap) const {int stack[Nodes],n=0;while(i&&n<Nodes){stack[n++]=i;i=nodes[i].parent;}size_t pos=0;b[pos++]='/';while(n){const char*s=nodes[stack[--n]].name;size_t k=strlen(s);if(pos+k+(n?1:0)>=cap){snprintf(b,cap,"(path too long)");return;}memcpy(b+pos,s,k);pos+=k;if(n)b[pos++]='/';}b[pos]=0;}
bool Kernel::deviceWrite(const char* p,const char*s){long v;char b[24];size_t n=strlen(s);while(n&&isspace((unsigned char)s[n-1]))--n;if(n>=sizeof(b)){error("value too long");return false;}memcpy(b,s,n);b[n]=0;int pin=pinName(p,"gpio",13);if(pin>=0){if(!number(b,0,1,v)){error("GPIO expects 0 or 1");return false;}h.mode(pin,1);h.digital(pin,v);return true;}pin=pinName(p,"pwm",13);if(pin>=0&&pwmPin(pin)){if(!number(b,0,255,v)){error("PWM expects 0..255");return false;}h.mode(pin,1);h.pwm(pin,v);return true;}error("unknown or read-only device");return false;}
bool Kernel::writeFile(const char*s,const char*data,bool append){int p;char b[NameBytes];if(!parentOf(s,p,b)){error("invalid path");return false;}if(p==child(0,"dev")){if(append){error("cannot append to device");return false;}return deviceWrite(b,data);}if(p==child(0,"proc")||p==child(0,"bin")){error("read-only directory");return false;}int i=child(p,b);if(i>=0&&nodes[i].dir){error("is a directory");return false;}size_t old=(append&&i>=0)?nodes[i].length:0;if(old+strlen(data)>=FileBytes){error("file capacity exceeded");return false;}bool fresh=i<0;if(fresh)i=create(p,b,false);if(i<0){error("filesystem full");return false;}if(!setFile(i,data,append)){if(fresh)nodes[i]=Node{};error("flash full, locked or write failed");return false;}return true;}
bool Kernel::readFile(const char*s){int p;char b[NameBytes];if(parentOf(s,p,b)){if(p==child(0,"dev")){int pin=pinName(b,"gpio",13);if(pin>=0){fmt("%d\r\n",h.digital(pin));return true;}pin=pinName(b,"adc",5);if(pin>=0){fmt("%d\r\n",h.analog(pin));return true;}error("unknown or write-only device");return false;}if(p==child(0,"proc")){if(eq(b,"uptime")){fmt("%lu\r\n",(unsigned long)(h.now()-started)/1000);return true;}if(eq(b,"meminfo")){fmt("Physical RAM: 32768 B\r\nKernel object: %u B\r\nFile data RAM pool: 0 B\r\nCommit page stack: %u B\r\n",(unsigned)sizeof(Kernel),(unsigned)BlockBytes);fmt("Undo pool: %u B\r\nProfile: %s\r\n",(unsigned)UndoBytes,UNOOS_ROOMY?"roomy":"compact");return true;}if(eq(b,"version")){out("UnoOS 0.1.6 armv7e-m\r\n");return true;}error("unknown proc entry");return false;}}
 int i=resolve(s);if(i<0||nodes[i].dir){error("not a regular file");return false;}for(size_t j=0;j<nodes[i].length;j++){char c=fileByte(i,j);if(!captureOn&&c=='\n'&&(!j||fileByte(i,j-1)!='\r'))out("\r");char b[]={c,0};out(b);}return true;}
// v3: two independently erasable 4 KiB banks. A bank's first page is
// programmed LAST; the previous bank is never touched during a commit.
// CRC covers generation, length and serialized payload. All integers LE.
static uint32_t crcByte(uint32_t c,uint8_t x){c^=x;for(int i=0;i<8;i++)c=(c>>1)^((0u-(c&1u))&0xedb88320u);return c;}
namespace { constexpr int Meta=3+NameBytes, Header=16, OldBytes=256;
constexpr int Fixed=Header+Nodes*(Meta+2), DataCapacity=BankBytes-Fixed;
}
bool Kernel::blankStorage(){if(h.storeSize()!=2*BankBytes)return false;for(int i=0;i<2*BankBytes;i++)if(h.loadByte(i)!=255)return false;return true;}
bool Kernel::mount(int base,bool apply){
 int cap=h.storeSize();if(base<0||base+11>cap||h.loadByte(base)!=0xa5||h.loadByte(base+1)!='U'||h.loadByte(base+2)!='O')return false;
 int ver=h.loadByte(base+4);bool modern=ver==3&&h.loadByte(base+3)=='F';if(!modern&&(base||h.loadByte(3)!='S'||(ver!=1&&ver!=2)))return false;
 int start=ver==1?9:modern?Header:11;
 int total=ver==1?9+Nodes*(Meta+OldBytes):int(h.loadByte(base+9))+(int(h.loadByte(base+10))<<8);
 if(total<start||total>cap-base||(modern&&total>BankBytes))return false;
 uint32_t c=~0u,stored=0,seq=0;for(int i=0;i<4;i++){stored|=uint32_t(h.loadByte(base+5+i))<<(8*i);if(modern)seq|=uint32_t(h.loadByte(base+11+i))<<(8*i);}
 if(modern)for(int i=9;i<15;i++)c=crcByte(c,h.loadByte(base+i));
 for(int i=start;i<total;i++)c=crcByte(c,h.loadByte(base+i));
 if(~c!=stored||h.storeSize()!=cap)return false;
 Node m[Nodes]{};int pos=base+start,end=base+total;
 for(auto& n:m){if(end-pos<Meta+(ver==1?OldBytes:2))return false;n.used=h.loadByte(pos++);n.dir=h.loadByte(pos++);n.parent=h.loadByte(pos++);for(char& x:n.name)x=char(h.loadByte(pos++));
  if(ver==1){n.offset=pos;while(n.length<OldBytes&&h.loadByte(pos+n.length))++n.length;if(n.used&&n.length==OldBytes)return false;pos+=OldBytes;}
  else{n.length=h.loadByte(pos++);n.length|=uint16_t(h.loadByte(pos++))<<8;n.offset=pos;if(n.length>=FileBytes||n.length>end-pos||(!n.used&&n.length))return false;for(int i=0;i<n.length;i++)if(!h.loadByte(pos+i))return false;pos+=n.length;}
  if(n.used>1||n.dir>1||(n.used&&!memchr(n.name,0,NameBytes))||(n.used&&n.dir&&n.length))return false;
 }
 if(pos!=end||m[0].used!=1||m[0].dir!=1||m[0].parent!=0)return false;
 for(int i=1;i<Nodes;i++){auto& n=m[i];if(!n.used)continue;if(!validName(n.name)||n.parent>=Nodes||!m[n.parent].used||!m[n.parent].dir)return false;for(int j=1;j<i;j++)if(m[j].used&&m[j].parent==n.parent&&eq(m[j].name,n.name))return false;int p=i,k=0;while(p&&k++<Nodes){if(p>=Nodes||!m[p].used||m[p].parent>=Nodes)return false;p=m[p].parent;}if(p)return false;}
 const char* roots[]={"dev","proc","bin"};for(auto s:roots){bool found=false;for(int i=1;i<Nodes;i++)if(m[i].used&&m[i].parent==0&&eq(m[i].name,s)&&m[i].dir){found=true;for(int j=1;j<Nodes;j++)if(m[j].used&&m[j].parent==i)return false;}if(!found)return false;}
 if(apply){memcpy(nodes,m,sizeof(nodes));bank=modern?base/BankBytes:0;generation=seq;writeLocked=!modern&&total>BankBytes;if(cwd>=Nodes||!nodes[cwd].used||!nodes[cwd].dir)cwd=0;}
 return true;
}
bool Kernel::load(){
 bool a=mount(0,false),b=mount(BankBytes,false);if(!a&&!b)return false;
 // Legacy at bank 0 has no generation. A modern bank always supersedes it.
 int choice=0;if(b){if(!a||h.loadByte(4)!=3)choice=BankBytes;else{uint32_t x=0,y=0;for(int i=0;i<4;i++){x|=uint32_t(h.loadByte(11+i))<<(8*i);y|=uint32_t(h.loadByte(BankBytes+11+i))<<(8*i);}if(y!=x&&uint32_t(y-x)<0x80000000u)choice=BankBytes;}}
 return mount(choice,true);
}
bool Kernel::commit(int changed,const char* data,bool append){
 if(writeLocked||h.storeSize()!=2*BankBytes)return false;
 size_t added=strlen(data),old=changed>=0&&append?nodes[changed].length:0;
 if(old+added>=FileBytes)return false;
 size_t total=Fixed;for(int i=0;i<Nodes;i++)if(nodes[i].used)total+=i==changed?old+added:nodes[i].length;
 if(total>BankBytes)return false;
 // Avoid flash wear on unchanged editor saves.
 if(changed>=0&&!append&&nodes[changed].length==added&&bank>=0&&nodes[changed].offset>=Header&&nodes[changed].offset<2*BankBytes){bool same=true;for(size_t j=0;j<added;j++)if(fileByte(changed,j)!=data[j]){same=false;break;}if(same)return true;}
 int target=bank==0?BankBytes:0;uint32_t next=generation+1;
 uint8_t head[Header]={0xa5,'U','O','F',3,0,0,0,0,uint8_t(total),uint8_t(total>>8),uint8_t(next),uint8_t(next>>8),uint8_t(next>>16),uint8_t(next>>24),0};
 // Stream the serialized data. No file data array or snapshot array in RAM.
 auto emit=[&](auto put){for(int i=0;i<Nodes;i++){auto& n=nodes[i];put(n.used);put(n.dir);put(n.parent);for(char x:n.name)put(uint8_t(x));size_t len=n.used?(i==changed?old+added:n.length):0;put(uint8_t(len));put(uint8_t(len>>8));for(size_t j=0;j<len;j++)put(uint8_t(i==changed&&j>=old?data[j-old]:fileByte(i,j)));}};
 uint32_t crc=~0u;for(int i=9;i<15;i++)crc=crcByte(crc,head[i]);emit([&](uint8_t v){crc=crcByte(crc,v);});crc=~crc;for(int i=0;i<4;i++)head[5+i]=uint8_t(crc>>(8*i));
 // Erase the target header first; program it only after all payload pages.
 if(!h.eraseBlock(target))return false;
 for(int page=1;page<=4;page++){
  int index=page==4?0:page;int offset=index*BlockBytes;if(size_t(offset)>=total)continue;
  alignas(4) uint8_t buf[BlockBytes];memset(buf,255,sizeof(buf));if(index==0)memcpy(buf,head,Header);
  int pos=Header;emit([&](uint8_t v){if(pos>=offset&&pos<offset+BlockBytes)buf[pos-offset]=v;pos++;});
  if(index&&!h.eraseBlock(target+offset))return false;
  if(!h.programBlock(target+offset,buf))return false;
 }
 return mount(target,true);
}
bool Kernel::save(){return !writeLocked&&(bank>=0||commit());}
void Kernel::boot(){started=h.now();bank=-1;generation=0;writeLocked=false;initFS();memset(tasks,0,sizeof(tasks));nextPid=2;len=0;overflow=sawCR=false;captureOn=false;shellUtf.reset();editReset();h.output("\r\nUnoOS 0.1.6 | RA4M1 / Cortex-M4\r\n[ OK ] Cooperative scheduler\r\n[ OK ] Flash filesystem + virtual devices\r\n");if(load())h.output(writeLocked?"[ !! ] Legacy snapshot read-only; export before format\r\n":"[ OK ] Flash snapshot restored\r\n");else{writeLocked=!blankStorage();h.output(writeLocked?"[ !! ] Unknown or damaged storage; read-only (format YES erases data)\r\n":"[ -- ] Fresh filesystem\r\n");}h.output("Type help.\r\n");prompt();}
void Kernel::prompt(){char b[96];path(cwd,b,sizeof(b));fmt("root@uno:%s# ",b);}
void Kernel::tick(){uint32_t n=h.now();for(auto&t:tasks)if(t.used&&int32_t(n-t.due)>=0){t.due=n+t.interval;t.count++;if(t.kind==1){t.state=!t.state;h.digital(t.pin,t.state);}}}
void Kernel::input(char c){if(ed.active){if(c=='\n'&&sawCR){sawCR=false;return;}sawCR=false;editInput(c);return;}unsigned char u=c;if(u<32||u==127)shellUtf.reset();if(c=='\n'&&sawCR){sawCR=false;return;}sawCR=(c=='\r');if(c=='\n'||c=='\r'){h.output("\r\n");if(overflow)error("line too long");else{line[len]=0;execute(line);}len=0;overflow=false;if(!ed.active)prompt();return;}if(c==3){len=0;overflow=false;h.output("^C\r\n");prompt();return;}if(c==8||c==127){if(!overflow&&len){size_t p=utf8::prev(line,len,len),w=utf8::cells(line,p,len);len=p;line[len]=0;while(w--)h.output("\b \b");}return;}if(u<32)return;int r=shellUtf.feed(c);if(r!=1)return;size_t n=strlen(shellUtf.buf);if(len+n>=sizeof(line)){overflow=true;return;}if(overflow)return;memcpy(line+len,shellUtf.buf,n+1);len+=n;h.output(shellUtf.buf);}
void Kernel::run(const char*s){if(ed.active){error("editor active; use terminal input");return;}if(!utf8::valid(s,strlen(s))){error("invalid UTF-8 command");return;}if(strlen(s)>=LineBytes){error("line too long");return;}char b[LineBytes];strcpy(b,s);execute(b);}
// Lexer with quote/escape support and one output redirection.
void Kernel::execute(char*s){char tok[LineBytes+1];char*argv[16];int argc=0;size_t w=0;bool red=false,append=false;pathBuf[0]=0;commandError=false;while(*s){while(isspace((unsigned char)*s))s++;if(!*s)break;if(*s=='>'){if(red){error("multiple redirects");return;}red=true;s++;if(*s=='>'){append=true;s++;}continue;}if(*s=='|'||*s=='<'||*s=='&'||*s==';'){error("operator not supported");return;}if((red&&pathBuf[0])||(!red&&argc>=16)){error("too many arguments");return;}size_t start=w;char quote=0;while(*s){char c=*s;if(!quote&&(isspace((unsigned char)c)||strchr("><|&;",c)))break;s++;if(c=='\\'&&quote!='\''){if(!*s){error("trailing escape");return;}tok[w++]=*s++;}else if(c=='\''||c=='"'){if(!quote)quote=c;else if(quote==c)quote=0;else tok[w++]=c;}else tok[w++]=c;}if(quote){error("unterminated quote");return;}tok[w++]=0;if(red){if(!tok[start]||strlen(tok+start)>=sizeof(pathBuf)){error("invalid redirect");return;}strcpy(pathBuf,tok+start);}else argv[argc++]=tok+start;}
 if(!argc){if(red)error("missing command");return;}if(red&&!pathBuf[0]){error("missing redirect target");return;}if(red){ // Only read-only output commands may be redirected.
 const char* allowed[]={"echo","cat","ls","pwd","uname","uptime","ps","free","df","help","adc","gpio"};bool ok=false;for(auto x:allowed)if(eq(argv[0],x))ok=true;if(eq(argv[0],"gpio")&&argc!=2)ok=false;if(!ok){error("command cannot be redirected");return;}captureOn=true;captured=0;ed.data[0]=0;captureFull=false;}
 command(argc,argv);captureOn=false;if(red&&!commandError){if(captureFull)error("redirect output exceeds file capacity");else writeFile(pathBuf,ed.data,append);}}
void Kernel::command(int ac,char**av){const char*c=av[0];auto is=[&](const char*s){return eq(c,s);};auto args=[&](int lo,int hi){if(ac<lo||ac>hi){error("wrong number of arguments (see help)");return false;}return true;};
 if(is("help")){if(!args(1,1))return;out("help uname uptime pwd ls cd cat echo mkdir touch rm micro nano\r\nps spawn kill free df gpio adc pwm save load format reboot clear\r\nspawn blink PIN MS | spawn counter MS | kill PID\r\ngpio PIN [0|1|in|out|pullup] | adc CHANNEL | pwm PIN VALUE\r\necho TEXT > FILE | echo TEXT >> FILE\r\n");}
 else if(is("uname")){if(!args(1,2))return;if(ac==2&&!eq(av[1],"-a")){error("usage: uname [-a]");return;}out("UnoOS 0.1.6 armv7e-m RA4M1\r\n");}
 else if(is("uptime")){if(args(1,1))fmt("%lu s\r\n",(unsigned long)(h.now()-started)/1000);}
 else if(is("pwd")){if(!args(1,1))return;char b[96];path(cwd,b,sizeof(b));fmt("%s\r\n",b);}
 else if(is("cd")){if(!args(1,2))return;int i=resolve(ac==2?av[1]:"/home");if(i<0||!nodes[i].dir)error("directory not found");else cwd=i;}
 else if(is("ls")){if(!args(1,2))return;int i=ac==2?resolve(av[1]):cwd;if(i<0){error("path not found");return;}if(!nodes[i].dir){fmt("%s\r\n",nodes[i].name);return;}if(i==child(0,"dev")){for(int p=0;p<14;p++)fmt("gpio%d\r\n",p);for(int p=0;p<6;p++)fmt("adc%d\r\n",p);for(int p=0;p<14;p++)if(pwmPin(p))fmt("pwm%d\r\n",p);return;}if(i==child(0,"proc")){out("version\r\nmeminfo\r\nuptime\r\n");return;}if(i==child(0,"bin")){out("help uname uptime pwd ls cd cat echo mkdir touch rm micro nano ps spawn kill free df gpio adc pwm save load format reboot clear\r\n");return;}for(int j=1;j<Nodes;j++)if(nodes[j].used&&nodes[j].parent==i)fmt("%s%s\r\n",nodes[j].name,nodes[j].dir?"/":"");}
 else if(is("micro")||is("nano")){if(args(2,2))editOpen(av[1],is("nano"));}
 else if(is("cat")){if(args(2,2))readFile(av[1]);}
 else if(is("echo")){for(int i=1;i<ac;i++){if(i>1)out(" ");out(av[i]);}out(captureOn?"\n":"\r\n");}
 else if(is("mkdir")||is("touch")){if(!args(2,2))return;int p;char b[NameBytes];if(!parentOf(av[1],p,b)||p==child(0,"dev")||p==child(0,"proc")||p==child(0,"bin")){error("invalid or read-only path");return;}int i=child(p,b);if(is("touch")&&i>=0&&!nodes[i].dir)return;int created=create(p,b,is("mkdir"));if(created<0)error("already exists or filesystem full");else if(!commit()){nodes[created]=Node{};error("flash full, locked or write failed");}}
 else if(is("rm")){if(!args(2,2))return;int i=resolve(av[1]);if(i<=0||i==child(0,"dev")||i==child(0,"proc")||i==child(0,"bin")){error("missing or protected path");return;}for(int p=cwd;;p=nodes[p].parent){if(p==i){error("current directory or ancestor");return;}if(!p)break;}for(int j=1;j<Nodes;j++)if(nodes[j].used&&nodes[j].parent==i){error("directory not empty");return;}Node previous=nodes[i];nodes[i]=Node{};if(!commit()){nodes[i]=previous;error("flash full, locked or write failed");}}
 else if(is("ps")){if(!args(1,1))return;out("PID  STATE     JOB       TICKS\r\n1    RUNNING   shell     -\r\n");for(auto&t:tasks)if(t.used)fmt("%-4u WAITING   %-9s %lu\r\n",(unsigned)t.pid,t.kind==1?"blink":"counter",(unsigned long)t.count);}
 else if(is("spawn")){if(ac<2){error("usage: spawn blink PIN MS | spawn counter MS");return;}long p=0,ms=0;bool blink=eq(av[1],"blink");if(blink){if(ac!=4||!number(av[2],0,13,p)||!number(av[3],10,86400000,ms)){error("usage: spawn blink PIN MS (10..86400000)");return;}for(auto&t:tasks)if(t.used&&t.kind==1&&t.pin==p){error("pin already used by blink job");return;}}else if(!eq(av[1],"counter")||ac!=3||!number(av[2],10,86400000,ms)){error("usage: spawn counter MS (10..86400000)");return;}for(auto&t:tasks)if(!t.used){bool unique;do{if(nextPid<2)nextPid=2;unique=true;for(auto&x:tasks)if(x.used&&x.pid==nextPid)unique=false;if(!unique)nextPid++;}while(!unique);t=Task{};t.used=1;t.pid=nextPid++;t.kind=blink?1:2;t.pin=p;t.interval=ms;t.due=h.now()+ms;if(blink){h.mode(p,1);h.digital(p,0);}fmt("[%u]\r\n",(unsigned)t.pid);return;}error("task table full");}
 else if(is("kill")){long pid;if(!args(2,2))return;if(!number(av[1],2,255,pid)){error("invalid PID");return;}for(auto&t:tasks)if(t.used&&t.pid==pid){if(t.kind==1)h.digital(t.pin,0);t=Task{};return;}error("PID not found");}
 else if(is("free")){if(!args(1,1))return;readFile("/proc/meminfo");out("Free RAM not measured; includes neither core nor stack usage.\r\n");}
 else if(is("df")){if(!args(1,1))return;int n=0;size_t bytes=0;for(auto&x:nodes){n+=x.used!=0;if(x.used)bytes+=x.length;}fmt("FlashFS: %d/%d nodes; %d bytes max per text file\r\nData: %u/%u bytes; RAM file pool: 0 B\r\nStorage: %d B; bank: %d; %s\r\n",n,Nodes,FileBytes-1,(unsigned)bytes,(unsigned)DataCapacity,h.storeSize(),int(bank),writeLocked?"read-only":"writable");}
 else if(is("gpio")){if(!args(2,3))return;long p,v;if(!number(av[1],0,13,p)){error("digital pin must be 0..13");return;}if(ac==2){fmt("%d\r\n",h.digital(p));return;}if(eq(av[2],"in"))h.mode(p,0);else if(eq(av[2],"out"))h.mode(p,1);else if(eq(av[2],"pullup"))h.mode(p,2);else if(number(av[2],0,1,v)){h.mode(p,1);h.digital(p,v);}else error("GPIO expects 0|1|in|out|pullup");}
 else if(is("adc")){if(!args(2,2))return;long p;if(number(av[1],0,5,p))fmt("%d\r\n",h.analog(p));else error("ADC channel must be 0..5");}
 else if(is("pwm")){if(!args(3,3))return;long p,v;if(!number(av[1],0,13,p)||!pwmPin(p)||!number(av[2],0,255,v)){error("PWM pin: 3,5,6,9,10,11; value: 0..255");return;}h.mode(p,1);h.pwm(p,v);}
 else if(is("save")){if(!args(1,1))return;if(save())out("Snapshot saved (already persistent)\r\n");else error("flash locked or write failed; previous snapshot kept");}
 else if(is("load")){if(!args(1,1))return;if(load()){cwd=0;out("Snapshot restored\r\n");}else error("no valid snapshot");}
 else if(is("format")){if(ac!=2||!eq(av[1],"YES")){error("format YES erases all files");return;}if(h.storeSize()!=2*BankBytes){error("unsupported storage size");return;}for(int i=0;i<2*BankBytes;i+=BlockBytes)if(!h.eraseBlock(i)){bank=-1;initFS();writeLocked=true;error("format failed; reboot required");return;}bank=-1;generation=0;writeLocked=false;initFS();if(commit())out("Formatted\r\n");else{writeLocked=true;error("format failed; reboot required");}}
 else if(is("reboot")){if(args(1,1)){out("Rebooting...\r\n");h.reboot();}}
 else if(is("clear")){if(args(1,1))out("\x1b[2J\x1b[H");}
 else error("command not found");
}
}
