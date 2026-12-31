// UnoOS on MicroPython: the board services come from modules/unoos_board.py.
#include "bridge.h"
#include "kernel.h"
#include "PythonRuntime.h"
#include "RemoteLink.h"
#include <new>
#include <stdio.h>
#include <string.h>

namespace {
struct Board final : uno::HAL {
  uint32_t now() override {return up_now();}
  void output(const char* s) override {up_output(s,strlen(s));}
  void mode(int pin,int m) override {up_number(UP_MODE,pin,m);}
  int digital(int pin) override {int v=up_number(UP_READ_PIN,pin,0);return v<0?0:v;}
  void digital(int pin,int v) override {up_number(UP_WRITE_PIN,pin,v);}
  int analog(int channel) override {int v=up_number(UP_ANALOG,channel,0);return v<0?0:v;}
  void pwm(int pin,int v) override {up_number(UP_PWM,pin,v);}
  void reboot() override {up_number(UP_REBOOT,0,0);}
  bool list(Listing& to) override {
    return up_list([](void* p,const char* path,bool dir,uint32_t n){static_cast<Listing*>(p)->add(path,dir,n);},&to);
  }
  int read(const char* path,uint32_t at,char* dst,size_t n) override {return up_read(path,at,dst,n);}
  bool write(const char* path,const char* src,size_t n,bool append) override {return up_write(path,src,n,append);}
  bool makeDir(const char* path) override {return up_file(UP_MKDIR,path,nullptr);}
  bool remove(const char* path) override {return up_file(UP_REMOVE,path,nullptr);}
  bool rename(const char* a,const char* b) override {return up_file(UP_RENAME,a,b);}
  bool copy(const char* a,const char* b) override {return up_file(UP_COPY,a,b);}
  bool format() override {return up_number(UP_FORMAT,0,0)==1;}
  static uint32_t amount(int what){int32_t v=up_number(what,0,0);return v<0?0:uint32_t(v);}
  void space(uint32_t& all,uint32_t& left) override {all=amount(UP_SPACE);left=amount(UP_FREE_SPACE);}
  void memory(uint32_t& all,uint32_t& left) override {all=amount(UP_MEMORY);left=amount(UP_FREE_MEMORY);}
  const char* board() override {
    static char name[72];
    if(!*name&&!up_text(0,name,sizeof(name)))strcpy(name,"MicroPython");
    return name;
  }
  bool pinOk(int pin) override {return up_number(UP_PIN_OK,pin,0)==1;}
  int analogPin(int channel) override {return up_number(UP_ANALOG_PIN,channel,0);}
  int led() override {int v=up_number(UP_LED,0,0);return v<0?0:v;}
};

class MicroPythonVM {
  char block[2048]; size_t used=0;
  char message[256]; int line=0;
public:
  static constexpr int SOURCE=uno::FileBytes, MAXLINE=512;
  void reset(){used=0;up_reset();}
  void reportMemory(){
    char text[80];snprintf(text,sizeof(text),"Python heap: %lu B, free %lu B\r\n",(unsigned long)Board::amount(UP_MEMORY),(unsigned long)Board::amount(UP_FREE_MEMORY));
    up_output(text,strlen(text));
  }
  const char* error()const{return message;}
  int errorLine()const{return line;}
  const char* prompt()const{return used?"... ":">>> ";}
  bool execute(const char* source,bool interactive){
    message[0]=0;line=0;
    if(!interactive)return up_execute(source,strlen(source),false,message,sizeof(message),&line);
    size_t n=strlen(source);
    if(used+n+2>sizeof(block)){used=0;strcpy(message,"MemoryError: block too long");return false;}
    if(used)block[used++]='\n';
    memcpy(block+used,source,n+1);used+=n;
    if(up_more(block))return true;
    n=used;used=0;
    return up_execute(block,n,true,message,sizeof(message),&line);
  }
};

struct Net final : uno::LinkNet {
  bool begin(const char*,const char*) override {return false;} // modules/unoos_link.py joins
  void address(uint8_t ip[4]) override {memset(ip,0,4);}
  bool listen(uint16_t) override {return true;}
  bool accept() override {return up_accept();}
  int read(uint8_t* p,size_t n) override {return up_receive(p,n);}
  bool send(const uint8_t* p,size_t n) override {return up_send(p,n);}
  void hangUp() override {up_hang_up(false);}
  void unlisten() override {up_hang_up(true);}
  void random(uint8_t* p,size_t n) override {up_random(p,n);}
};

// Built in place at every start: MicroPython restarts without a reset.
struct System {
  Board board; MicroPythonVM vm; uno::PythonRuntime<MicroPythonVM> python{vm}; uno::Kernel kernel{board,&python};
  Net net; uno::RemoteLink link{net};
  bool busy=false; // sending may wait, and new text may arrive meanwhile
  char typed[128]; uint8_t typedAt=0,typedEnd=0;
  bool key(uno::RemoteLink::Key& k){
    char text[104];size_t n=0;
    bool ok=kernel.settings(python.KeyFile,text,sizeof(text),n)==uno::FileResult::Ok&&uno::RemoteLink::parse(text,k);
    memset(text,0,sizeof(text));return ok;
  }
  void pump(){
    if(busy)return;
    busy=true;
    const bool running=up_running();
    for(int i=0;i<16;i++){
      const uint32_t now=up_now();link.arrived(now);
      link.poll(now,running,[this](uno::RemoteLink::Key& k){return key(k);});
      if(!running)break; // the shell's own characters: see shell_step()
      char c;bool any=false;
      while(link.next(c)){
        any=true;
        if(c==3){typedAt=typedEnd=0;up_stop();}
        else if(typedEnd<sizeof(typed))typed[typedEnd++]=c;
      }
      if(!any&&!link.waiting())break;
    }
    busy=false;
  }
};
alignas(System) unsigned char memory[sizeof(System)];
System* os=nullptr;
}

extern "C" {
void shell_boot(void){
  os=new(memory) System();
  os->python.remote=[](char (&s)[24]){if(!up_text(1,s,sizeof(s)))strcpy(s,"NONE");};
  os->python.board=os->board.board();
  os->kernel.boot();
}
void shell_step(void){
  if(!os)return;
  os->kernel.tick();
  os->kernel.beginInputBatch();
  for(int i=0;i<512;i++){int c=up_key();if(c<0)break;os->kernel.input(char(c));}
  os->pump();
  char c;for(int i=0;i<128&&os->link.next(c);i++)os->kernel.input(c);
  os->kernel.endInputBatch();
}
void shell_listen(bool on){if(!os)return;if(on)os->link.start();else os->link.stop();}
void shell_arrived(void){if(os)os->pump();}
void shell_screen(const char* s,size_t n){
  if(!os||os->busy)return;
  os->busy=true;os->link.write(s,n,up_now());os->busy=false;
}
int shell_typed(void){
  if(!os||os->typedAt==os->typedEnd)return -1;
  int c=(unsigned char)os->typed[os->typedAt++];
  if(os->typedAt==os->typedEnd)os->typedAt=os->typedEnd=0;
  return c;
}
}
