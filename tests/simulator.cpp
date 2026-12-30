#include "kernel.h"
#include <chrono>
#include <iostream>
#include <string>
#include <cstring>
#include <thread>
#include <mutex>
#ifndef _WIN32
#include <termios.h>
#include <unistd.h>
#endif
struct Sim:uno::HAL {
  std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();
  uint8_t mem[8192]; int pins[14]{}; bool reset=false;
  Sim(){memset(mem,255,sizeof(mem));}
  uint32_t now()override{return (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();}
  void output(const char*s)override{std::cout<<s<<std::flush;}
  void mode(int,int)override{} int digital(int p)override{return pins[p];} void digital(int p,int v)override{pins[p]=v;}
  int analog(int)override{return 512;} void pwm(int p,int v)override{pins[p]=v;} void reboot()override{reset=true;}
  int storeSize()override{return sizeof(mem);} uint8_t loadByte(int p)override{return mem[p];} bool eraseBlock(int p)override{if(p<0||p%1024||p+1024>storeSize())return false;memset(mem+p,255,1024);return true;} bool programBlock(int p,const uint8_t* b)override{if(p<0||p%1024||p+1024>storeSize())return false;for(int i=0;i<1024;i++){if(mem[p+i]!=255)return false;mem[p+i]=b[i];}return true;}
};
int main(){Sim h;uno::Kernel k(h);std::mutex m;bool done=false;
#ifndef _WIN32
 struct Terminal {termios old{};bool raw=false;Terminal(){if(isatty(STDIN_FILENO)&&tcgetattr(STDIN_FILENO,&old)==0){termios t=old;t.c_lflag&=~(ICANON|ECHO|ISIG|IEXTEN);t.c_iflag&=~(ICRNL|IXON);t.c_cc[VMIN]=1;t.c_cc[VTIME]=0;raw=tcsetattr(STDIN_FILENO,TCSANOW,&t)==0;}}~Terminal(){if(raw)tcsetattr(STDIN_FILENO,TCSANOW,&old);}} terminal;
#endif
 k.boot();std::thread timer([&]{while(true){{std::lock_guard<std::mutex> guard(m);if(done)return;k.tick();}std::this_thread::sleep_for(std::chrono::milliseconds(1));}});
 auto reset=[&]{if(h.reset){h.reset=false;k.boot();}};
#ifndef _WIN32
 if(terminal.raw){char c;while(read(STDIN_FILENO,&c,1)==1&&c!=29){std::lock_guard<std::mutex> guard(m);k.input(c);reset();}}
 else
#endif
 {std::string s;while(std::getline(std::cin,s)){std::lock_guard<std::mutex> guard(m);if(s=="exit")break;for(char c:s)k.input(c);k.input('\n');reset();}}
 {std::lock_guard<std::mutex> guard(m);done=true;}timer.join();}
