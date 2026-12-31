#include "kernel.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

struct Disk : uno::HAL {
 uint8_t mem[8192]; std::string outputText; uint32_t clock=0;
 int pins[14]{},budget=-1;unsigned programs=0;
 Disk(){memset(mem,255,sizeof(mem));}
 uint32_t now()override{return clock;}
 void output(const char* s)override{outputText+=s;}
 void mode(int,int)override{} int digital(int p)override{return pins[p];}
 void digital(int p,int v)override{pins[p]=v;} int analog(int p)override{return 100+p;}
 void pwm(int p,int v)override{pins[p]=v;} void reboot()override{}
 int storeSize()override{return sizeof(mem);}
 uint8_t loadByte(int p)override{assert(p>=0&&p<storeSize());return mem[p];}
 bool eraseBlock(int p)override{assert(p>=0&&p%1024==0&&p+1024<=storeSize());
  for(int i=0;i<1024;i++){if(!budget)return false;if(budget>0)--budget;mem[p+i]=255;}return true;}
 bool programBlock(int p,const uint8_t* b)override{assert(p>=0&&p%1024==0&&p+1024<=storeSize());programs++;
  for(int i=0;i<1024;i++){if(!budget)return false;if(budget>0)--budget;if(mem[p+i]!=255)return false;mem[p+i]=b[i];}return true;}
};
struct MockRuntime:uno::LanguageRuntime {
 uno::RuntimeHost* host=nullptr; char* workspace=nullptr; size_t capacity=0,length=0;
 unsigned starts=0,ends=0,ticks=0;bool interactive=false,finishOnCR=false;
 uno::RuntimeStop last=uno::RuntimeStop::Reset;
 uno::RuntimeState nextBegin=uno::RuntimeState::Running,nextTick=uno::RuntimeState::Running;
 std::string source,received;
 uno::RuntimeState begin(uno::RuntimeHost& h,char* w,size_t c,size_t n,bool repl)override{
  host=&h;workspace=w;capacity=c;length=n;interactive=repl;starts++;source.assign(w,n);received.clear();
  assert(n<c&&w[n]==0);h.print(repl?">>> ":"[mock source]\r\n");return nextBegin;
 }
 uno::RuntimeState input(char c)override{received+=c;return c=='\r'&&finishOnCR?uno::RuntimeState::Finished:uno::RuntimeState::Running;}
 uno::RuntimeState tick()override{ticks++;return nextTick;}
 void end(uno::RuntimeStop why)override{ends++;last=why;workspace=nullptr;}
};
int main(){
 using uno::FileResult; using uno::RuntimeState; using uno::RuntimeStop;
 // A stock sketch honestly reports that the runtime is not present.
 Disk bare;uno::Kernel standalone(bare);standalone.boot();
 assert(bare.outputText.find("9  Python")==std::string::npos);
 bare.outputText.clear();standalone.run("python");assert(bare.outputText.find("not installed")!=std::string::npos&&bare.programs==0);
 // Runtime mode owns all input; shell commands cannot run concurrently.
 Disk d;MockRuntime py;uno::Kernel k(d,&py);k.boot();
 auto keys=[&](const std::string& s){for(char c:s)k.input(c);};
 auto cmd=[&](const std::string& s){d.outputText.clear();k.run(s.c_str());return d.outputText;};
 assert(d.outputText.find("9  Python")!=std::string::npos);
 keys("9\r\n");assert(py.starts==1&&py.interactive&&py.capacity==2048&&py.length==0&&py.received.empty());
 keys("print(1)\r\n");assert(py.received=="print(1)\r\n");
 assert(cmd("echo no > /tmp/no").find("runtime active")!=std::string::npos);
 // Shared filesystem API: length-aware writes, Japanese paths, exact source,
 // no raw device or virtual-file writes, clear errors, failure rollback.
 auto& fs=*py.host;char raw[]={'a','b','c'};
 assert(fs.writeText(u8"/home/実験.py",raw,sizeof(raw))==FileResult::Ok);
 char dst[32]="prior";size_t n=99;
 assert(fs.readText(u8"/home/実験.py",dst,sizeof(dst),n)==FileResult::Ok&&n==3&&!strcmp(dst,"abc"));
 n=99;strcpy(dst,"prior");
 assert(fs.readText("/tmp/absent",dst,sizeof(dst),n)==FileResult::Missing&&n==99&&!strcmp(dst,"prior"));
 assert(fs.readText(u8"/home/実験.py",dst,3,n)==FileResult::TooLarge&&n==99&&!strcmp(dst,"prior"));
 assert(fs.readText("/home",dst,sizeof(dst),n)==FileResult::Directory);
 assert(fs.writeText("/dev/gpio13","1",1)==FileResult::ReadOnly&&!d.pins[13]);
 assert(fs.writeText("/proc/version","a",1)==FileResult::ReadOnly);
 assert(fs.writeText("/bin/python","a",1)==FileResult::ReadOnly);
 assert(fs.writeText("/home","a",1)==FileResult::Directory);
 assert(fs.writeText("/missing/a","a",1)==FileResult::InvalidPath);
 assert(fs.writeText("/tmp/nul","a\0b",3)==FileResult::InvalidText);
 assert(fs.writeText("/tmp/bad","\xed\xa0\x80",3)==FileResult::InvalidText);
 assert(fs.writeText("/tmp/huge",raw,2048)==FileResult::TooLarge);
 d.budget=0;assert(fs.writeText(u8"/home/実験.py","new",3)==FileResult::IoError);
 assert(fs.writeText("/tmp/failed","new",3)==FileResult::IoError);
 d.budget=-1;assert(fs.readText(u8"/home/実験.py",dst,sizeof(dst),n)==FileResult::Ok&&!strcmp(dst,"abc"));
 assert(fs.readText("/tmp/failed",dst,sizeof(dst),n)==FileResult::Missing);
 assert(fs.writeText("/tmp/empty","",0)==FileResult::Ok&&fs.readText("/tmp/empty",dst,sizeof(dst),n)==FileResult::Ok&&n==0&&dst[0]==0);
 // Full-size source occupies the same 2 KiB buffer used by the editor.
 std::string large="print('hello')\n#"+std::string(2031,'x');assert(large.size()==2047);
 assert(fs.writeText("/home/large.py",large.data(),large.size())==FileResult::Ok);
 assert(fs.writeText("/tmp/too",large.data(),large.size())==FileResult::NoSpace);
 keys("\x03");assert(py.ends==1&&py.last==RuntimeStop::Interrupted&&d.outputText.find("はじめよう")!=std::string::npos);
 assert(fs.readText("/home/large.py",dst,sizeof(dst),n)==FileResult::Busy);
 assert(fs.writeText("/tmp/denied","x",1)==FileResult::Busy);
 assert(cmd("cat /tmp/no").find("not a regular")!=std::string::npos);
 const unsigned before=d.programs;
 keys("python /home/large.py\r\n");assert(py.starts==2&&!py.interactive&&py.source==large&&py.received.empty());
 py.nextTick=RuntimeState::Finished;k.tick();assert(py.ends==2&&py.last==RuntimeStop::Finished&&d.programs==before);
 assert(cmd("python /tmp/absent").find("file not found")!=std::string::npos&&py.starts==2);
 assert(cmd("python /home").find("is a directory")!=std::string::npos&&py.starts==2);
 py.nextBegin=RuntimeState::Failed;d.outputText.clear();keys("python\n");
 assert(py.ends==3&&py.last==RuntimeStop::Failed&&d.outputText.find("root@uno:/# ")==d.outputText.rfind("root@uno:/# "));
 py.nextBegin=RuntimeState::Finished;keys("python\n");assert(py.ends==4&&py.last==RuntimeStop::Finished);
 py.nextBegin=RuntimeState::Running;py.nextTick=RuntimeState::Running;py.finishOnCR=true;
 keys("python\r\n");keys("exit()\r\n");assert(py.ends==5&&py.received=="exit()\r");
 py.finishOnCR=false;keys("python\n");k.boot();assert(py.ends==6&&py.last==RuntimeStop::Reset);
 // No old GPIO jobs contend with Python. Counters pause and resume without
 // counting overdue intervals.
 assert(cmd("spawn blink 13 20").find("[2]")!=std::string::npos);
 assert(cmd("python").find("stop GPIO blink jobs")!=std::string::npos&&py.starts==6);
 cmd("kill 2");cmd("spawn counter 10");cmd("python");d.clock+=1000;k.tick();keys("\x03");
 assert(cmd("ps").find("counter")!=std::string::npos);
 auto count=[&](){std::string s=cmd("ps");size_t p=s.find("counter");assert(p!=std::string::npos);return std::stoul(s.substr(p+7));};
 assert(count()==0);k.tick();assert(count()==0);d.clock+=10;k.tick();assert(count()==1);
 // Reopen 2047 bytes with micro, full cut + consume-on-paste, persist/reboot.
 assert(cmd("micro /home/large.py").find("2047/2047")!=std::string::npos);
 keys("\x01\x18");keys("\x16");assert(d.outputText.find("Pasted; clipboard cleared")!=std::string::npos);
 keys("\x13\x11");assert(d.programs==before);
 uno::Kernel reboot(d);reboot.boot();d.outputText.clear();reboot.run("cat /home/large.py");
 std::string shown=large;shown.insert(shown.find('\n'),"\r");assert(d.outputText==shown);
 std::puts("PASS: optional runtime lifecycle, CRLF routing/cancellation/reset, protected transactional text APIs, shared 2047-byte source, task ownership and persistence");
 // Dynamic editor clipboard: full-size UTF-8 cut/paste, refused copy that
 // would overlap text, middle rotation with suffix, growth limit/clear-key.
 Disk f;uno::Kernel e(f);e.boot();
 auto ek=[&](const std::string& s){for(char c:s)e.input(c);};
 auto fill=[&](const std::string& s){for(size_t i=0;i<s.size();i+=32){e.beginInputBatch();ek(s.substr(i,32));e.endInputBatch();}};
 auto content=[&](const char* p,const std::string& want){f.outputText.clear();e.run(p);assert(f.outputText==want);};
 e.run("micro /tmp/utf.py");std::string japanese;for(int i=0;i<500;i++)japanese+=u8"日";
 fill(japanese);ek("\x01\x03");assert(f.outputText.find("Clipboard full")!=std::string::npos);
 ek("\x18\x16\x13\x11");content("cat /tmp/utf.py",japanese);
 e.run("cp /tmp/utf.py /tmp/copy");content("cat /tmp/copy",japanese);e.run("rm /tmp/copy");
 e.run("cat /tmp/utf.py > /tmp/copy");content("cat /tmp/copy",japanese);e.run("rm /tmp/copy");e.run("rm /tmp/utf.py");
 e.run("micro /tmp/middle");std::string middle="before\n"+std::string(1200,'y')+"\nafter";fill(middle);
 ek("\x07" "2\n\x1b[1;2F\x18\x16\x13\x11");std::string screen=middle;screen.insert(screen.rfind('\n'),"\r");screen.insert(screen.find('\n'),"\r");
 content("cat /tmp/middle",screen);e.run("rm /tmp/middle");
 e.run("micro /tmp/grow");fill(std::string(1000,'a'));ek("\x01\x03\x1b[1;5F");fill(std::string(47,'b'));ek("z");
 assert(f.outputText.find("Clipboard takes space")!=std::string::npos);ek("\x0bz\x13\x11");
 content("cat /tmp/grow",std::string(1000,'a')+std::string(47,'b')+"z");
 e.run("rm /tmp/grow");e.run("nano /tmp/long");fill(std::string(2047,'c'));ek("\x0b\x15\x0f\x18");content("cat /tmp/long",std::string(2047,'c'));
 std::puts("PASS: adaptive clipboard, UTF-8 and middle-range cut/paste, full-capacity nano, 1500-byte cp/redirect, non-destructive overflow");

 // Bracketed paste preserves indentation, CRLF and UTF-8, ignores editor
 // shortcuts in the payload, and stops cleanly when the buffer fills.
 Disk paste;uno::Kernel pk(paste);pk.boot();
 auto pkeys=[&](const std::string& s){for(char c:s)pk.input(c);};
 pk.run("micro /tmp/paste.py");assert(paste.outputText.find("\x1b[?2004h")!=std::string::npos);
 pkeys("\x1b[200~");pkeys(u8"if True:\r\n    print('日本語')\r\n");pkeys("\x13");
 assert(paste.programs==0);
 pkeys("print('done')\r\n\x1b[201~\x13\x11");
 assert(paste.outputText.find("\x1b[?2004l")!=std::string::npos);
 paste.outputText.clear();pk.run("cat /tmp/paste.py");
 assert(paste.outputText==u8"if True:\r\n    print('日本語')\r\nprint('done')\r\n");
 pk.run("micro /tmp/overflow");pkeys("\x1b[200~");pkeys(std::string(2047,'z'));pkeys(u8"日");pkeys("ignored\x1b[201~");
 assert(paste.outputText.find("Paste stopped")!=std::string::npos);pkeys("\x13\x11");
 paste.outputText.clear();pk.run("cat /tmp/overflow");assert(paste.outputText==std::string(2047,'z'));
 pk.run("rm /tmp/overflow");pk.run("micro /tmp/manual");pkeys("\x05indent\nif True:\n    pass\nprint(1)\x13\x11");
 paste.outputText.clear();pk.run("cat /tmp/manual");assert(paste.outputText=="if True:\r\n    pass\r\nprint(1)");
 std::puts("PASS: Python-safe bracketed paste, CRLF and UTF-8, no embedded shortcuts, overflow, manual autoindent toggle");
 // /home/main.py starts by itself after a cancellable delay, only when it can run.
 {Disk e;MockRuntime rt;uno::Kernel m(e,&rt);m.boot();e.clock+=5000;m.tick();assert(!rt.starts);
  m.run("echo 'print(1)' > /home/main.py");
  auto boot=[&]{rt.starts=0;e.outputText.clear();m.boot();return e.outputText.find(u8"自動実行します")!=std::string::npos;};
  assert(boot());e.clock+=1999;m.tick();assert(!rt.starts);e.clock+=1;m.tick();
  assert(rt.starts==1&&!rt.interactive&&rt.source=="print(1)\n");
  m.input(3);assert(rt.last==RuntimeStop::Interrupted);e.clock+=9000;m.tick();assert(rt.starts==1);
  // The cancelling key is swallowed (here it would open the Python REPL) ...
  assert(boot());m.input('9');assert(e.outputText.find(u8"中止しました")!=std::string::npos);
  e.clock+=9000;m.tick();m.input('\r');m.input('\n');assert(!rt.starts);
  // ... Enter does not answer twice, and an arrow key arrives complete.
  assert(boot());m.input('\r');e.outputText.clear();m.input('\n');assert(e.outputText.empty());
  assert(boot());for(char c:std::string("\x1b[A"))m.input(c);e.outputText.clear();m.run("pwd");assert(e.outputText=="/\r\n");
  // Nothing is announced for an empty file, a directory or without a runtime.
  m.run("rm /home/main.py");m.run("touch /home/main.py");assert(!boot());
  m.run("rm /home/main.py");m.run("mkdir /home/main.py");assert(!boot());
  m.run("rm /home/main.py");m.run("echo 'print(1)' > /home/main.py");
  uno::Kernel none(e);e.outputText.clear();none.boot();e.clock+=9000;none.tick();assert(e.outputText.find("main.py")==std::string::npos);
  // The clock may wrap during the delay.
  e.clock=0xfffffff0u;assert(boot());m.tick();assert(!rt.starts);e.clock+=2000;m.tick();assert(rt.starts==1);m.input(3);
  // An interrupted run is reported as such, not as an error.
  rt.nextTick=RuntimeState::Interrupted;m.run("python /home/main.py");e.outputText.clear();m.tick();
  assert(rt.last==RuntimeStop::Interrupted&&e.outputText.find(u8"中断しました")!=std::string::npos);}
 std::printf("Host sizeof(Kernel): %zu B\n",sizeof(k));
}
