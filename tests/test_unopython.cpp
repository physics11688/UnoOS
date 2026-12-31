#include "kernel.h"
#include "UnoPythonRuntime.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
struct Hardware:uno::HAL,UnoIO {
 uint8_t mem[8192];std::string log;uint32_t clock=0;
 int pins[20]{};unsigned programs=0;int checks=0,interruptAfter=-1;
 Hardware(){memset(mem,255,sizeof(mem));}
 uint32_t now()override{return clock;}void output(const char* s)override{log+=s;}
 void mode(int,int)override{}int digital(int p)override{return pins[p];}
 void digital(int p,int v)override{pins[p]=v;}int analog(int p)override{return 100+p;}
 void pwm(int p,int v)override{pins[p]=v;}void reboot()override{}
 int storeSize()override{return sizeof(mem);}uint8_t loadByte(int p)override{assert(p>=0&&p<storeSize());return mem[p];}
 bool eraseBlock(int p)override{memset(mem+p,255,1024);return true;}
 bool programBlock(int p,const uint8_t* bytes)override{programs++;for(int i=0;i<1024;i++){if(mem[p+i]!=255)return false;mem[p+i]=bytes[i];}return true;}
 void text(const char* s)override{output(s);}void number(double n,bool floating)override{
  char b[48];snprintf(b,sizeof(b),floating?"%.6f":"%.0f",n);output(b);}
 bool interrupted()override{return interruptAfter>=0&&++checks>=interruptAfter;}
 void pause(uint32_t ms)override{clock+=ms;}uint32_t ticks()override{return clock;}
 int read(int p)override{return pins[p];}void write(int p,int v)override{pins[p]=v;}
 int adc(int p)override{return 8192+p;}
 bool wifiConnect(const char*,const char*)override{return false;}void wifiDisconnect()override{}
 bool wifiConnected()override{return false;}void wifiConfig(uint8_t out[4][4])override{memset(out,0,16);}
};
int main(){
 Hardware h;UnoVM vm(h);uno::UnoPythonRuntime app(vm);uno::Kernel k(h,&app);k.boot();
 auto keys=[&](const std::string& s){for(char c:s)k.input(c);};
 auto run=[&](const char* s){h.log.clear();k.run(s);};
 // The actual VM executes a Python file saved by the editor (not a mock).
 run("micro /home/hello.py");
 std::string program=u8"from machine import Pin\nled = Pin(13, Pin.OUT)\ntotal = 0\nfor i in range(5):\n    total += i\nled.on()\nprint(total)\nprint('こんにちは')\n";
 keys("\x1b[200~");keys(program);keys("\x1b[201~\x13\x11");
 run("cat /home/hello.py");std::string screen;for(char c:program){if(c=='\n')screen+='\r';screen+=c;}assert(h.log==screen);
 unsigned before=h.programs;run("python /home/hello.py");k.tick();
 if(h.log.find("10\n")==std::string::npos&&h.log.find("10\r\n")==std::string::npos)std::fprintf(stderr,"VM output: %s\n",h.log.c_str());
 assert(h.log.find("10\n")!=std::string::npos||h.log.find("10\r\n")!=std::string::npos);
 assert(h.log.find(u8"こんにちは")!=std::string::npos&&h.pins[13]==1&&h.programs==before);
 assert(h.log.find(u8"終了しました")!=std::string::npos);
 // VM globals survive REPL lines only, then return to shell on exit().
 keys("python\r\n");keys("a=7\r\n");h.log.clear();keys("a*6\r\n");
 assert(h.log.find("42")!=std::string::npos);keys("exit()\r\n");run("pwd");assert(h.log=="/\r\n");
 // A script with a real VM exception reports an error and returns to shell.
 run("echo 'print(1/0)' > /tmp/error.py");run("python /tmp/error.py");k.tick();
 assert(h.log.find("Python error (line 1)")!=std::string::npos&&h.log.find(u8"エラーで終了")!=std::string::npos);
 // Interrupt inside the synchronous VM via UnoIO::interrupted (simulated).
 run("micro /tmp/loop.py");keys("\x1b[200~while True:\n    pass\n\x1b[201~\x13\x11");
 h.interruptAfter=20;h.checks=0;run("python /tmp/loop.py");k.tick();
 assert(h.log.find("KeyboardInterrupt")!=std::string::npos&&h.log.find(u8"中断しました")!=std::string::npos&&h.checks>=20);h.interruptAfter=-1;
 run("pwd");assert(h.log=="/\r\n");
 // Edit a valid near-2 KiB source; use short comment lines within VM MAXLINE.
 run("micro /home/big.py");std::string big="print(12345)\n";while(big.size()+81<uno::FileBytes)big+="#"+std::string(79,'x')+"\n";
 assert(big.size()>1900&&big.size()<2048);keys("\x1b[200~");keys(big);keys("\x1b[201~\x13\x11");
 before=h.programs;run("python /home/big.py");k.tick();
 assert(h.log.find("12345")!=std::string::npos&&h.log.find(u8"終了しました")!=std::string::npos&&h.programs==before);
 std::printf("PASS: real UnoPython VM file/REPL, Python indentation and Japanese, GPIO, error, interrupt and %zu-byte file; VM=%zu B, adapter=%zu B, Kernel=%zu B\n",big.size(),sizeof(vm),sizeof(app),sizeof(k));
}
