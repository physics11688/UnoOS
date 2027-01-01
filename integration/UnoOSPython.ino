// UnoOS and UnoPython in one firmware. tools/build_integrated.py puts this file
// and the sources of both projects into one sketch directory.
#include <DataFlashBlockDevice.h>
#include "BoardHAL.h"
#include "UnoBoardIO.h"
#include "UnoPythonRuntime.h"
#include "RemoteLink.h"
#ifdef UNOOS_PROGRAM_FLASH
#include UNOOS_PROGRAM_FLASH // tests on a PC
#else
#include "ProgramFlash.h"
#endif

// The radio's side of the wireless link. Its sockets are separate from those of
// the Python program.
#ifdef UNOOS_LINK_NET
#include UNOOS_LINK_NET // tests on a PC
#elif UNO_WIFI && UNOPYTHON_DIRECT_WIFI
class LinkRadio final : public uno::LinkNet {
  UnoDirectWifi radio;
public:
  explicit LinkRadio(UnoRadioPort& port):radio(port){}
  bool begin(const char* name,const char* password) override {return radio.wifiBegin(name,password);}
  void address(uint8_t ip[4]) override {uint8_t all[4][4];radio.wifiConfig(all);memcpy(ip,all[0],4);}
  bool listen(uint16_t port) override {return radio.netListen(0,port);}
  bool accept() override {uint8_t ip[4];uint16_t port;return radio.netAccept(0,1,ip,port)==1;}
  int read(uint8_t* p,size_t n) override {return radio.netRead(1,p,n);}
  bool send(const uint8_t* p,size_t n) override {return radio.netSend(1,p,n)==(int)n;}
  void hangUp() override {radio.netClose(1);}
  void unlisten() override {radio.netClose(0);}
  // The core reads the hardware's random number generator.
  void random(uint8_t* p,size_t n) override {while(n--)*p++=(uint8_t)(::random(0x10000)>>4);}
};
#else
#define UNOOS_NO_LINK 1 // BLE only, or the official radio library
#endif

// Python shares the station connection with the link. Whatever else a program
// does with the radio comes first: the link steps aside and returns afterwards.
class PythonIO final : public BoardIO {
#ifndef UNOOS_NO_LINK
#ifdef UNOOS_LINK_NET
  LinkRadio net;
#else
  LinkRadio net{radioPort};
#endif
  uno::RemoteLink link{net};
  uint32_t due=0,begun=0,policyEpoch=0;
  uint8_t policyFingerprint[32]{};bool policyKnown=false,policyAllowed=false;
  bool refreshPolicy();
  bool tried=false,aside=false,joinedByProgram=false;
  void stepAside(){link.stop();aside=true;}
  void linkTick(bool running);
public:
  void echo(const char* s,size_t n){link.write(s,n,millis());}
  void number(double v,bool floating) override {
    BoardIO::number(v,floating);
    if(!link.connected())return;
    struct Copy : Print {
      PythonIO& io;explicit Copy(PythonIO& p):io(p){}
      size_t write(uint8_t c) override {char s=(char)c;io.echo(&s,1);return 1;}
    } copy(*this);
    if(floating)copy.print(v,6);else copy.print((long)v);
  }
  bool interrupted() override {
    BoardIO::interrupted();linkTick(true);
    char c;while(link.next(c))if(c==3)stopped=true;
    return stopped;
  }
  void idle(uno::Kernel&);
  bool wifiConnect(const char* name,const char* password) override {
    char own[33],pass[64];const bool registered=wifiSaved(own,pass)&&!strcmp(own,name);
    joinedByProgram=true;
    if(registered&&link.listening()&&wifiConnected())return true;
    link.stop();aside=!registered;tried=false;
    return BoardIO::wifiConnect(name,password);
  }
  void wifiDisconnect() override {stepAside();joinedByProgram=false;BoardIO::wifiDisconnect();}
  bool wifiStartAP(const char* name,const char* password) override {stepAside();joinedByProgram=true;return BoardIO::wifiStartAP(name,password);}
  bool wifiBlocksBLE() override {return joinedByProgram&&wifiReady();}
  bool bleBegin() override {if(wifiReady())wifiDisconnect();stepAside();return BoardIO::bleBegin();}
#else
public:
  void echo(const char*,size_t){}
  void idle(uno::Kernel&){}
#endif
  void remote(char (&)[24]);
  // UnoOS runs on raw terminals, where a bare LF would not return to column 0.
  void text(const char* s) override {
    uno::crlf(s,[this](const char* p,size_t n){Serial.write((const uint8_t*)p,n);echo(p,n);});
  }
  bool wifiSaved(char (&name)[33],char (&password)[64]) override;
};

static PythonIO pythonIO;
struct ConsoleHAL final : BoardHAL {
  void output(const char* s) override {BoardHAL::output(s);pythonIO.echo(s,strlen(s));}
  int areaFirst() override {return ProgramFlash::first();}
  const char* area(int at) override {return ProgramFlash::at(at);}
  bool areaErase(int at) override {return ProgramFlash::erase(at);}
  bool areaWrite(int at,const char* p,size_t n) override {return ProgramFlash::write(at,p,n);}
};
static ConsoleHAL board;
static UnoVM vm(pythonIO);
static uno::UnoPythonRuntime python(vm);
#ifdef UNOOS_VM_SCRATCH
static uno::Kernel kernel(board,&python,vm.idleScratch<uno::Kernel::ScratchBytes>());
#else
static uno::Kernel kernel(board,&python);
#endif

bool PythonIO::wifiSaved(char (&name)[33],char (&password)[64]) {
  char text[104];size_t n=0;
  return kernel.settings(python.WifiFile,text,sizeof(text),n)==uno::FileResult::Ok&&python.wifi(text,name,password);
}
#ifdef UNOOS_NO_LINK
void PythonIO::remote(char (&out)[24]) {strcpy(out,"NONE");}
#else
static bool linkKey(uno::RemoteLink::Key& key) {
  char text[104];size_t n=0;
  bool ok=kernel.settings(python.KeyFile,text,sizeof(text),n)==uno::FileResult::Ok&&uno::RemoteLink::parse(text,key);
  memset(text,0,sizeof(text));return ok;
}
// Read settings only when the filesystem revision changes. An unrelated
// save keeps an authenticated connection alive; removing/replacing the key
// revokes it before accepting any more remote input. No per-statement Flash read.
bool PythonIO::refreshPolicy() {
  const uint32_t rev=kernel.settingsRevision();
  if(policyKnown&&rev==policyEpoch)return policyAllowed;
  policyKnown=true;policyEpoch=rev;
  uno::RemoteLink::Key key{};uint8_t fingerprint[32]{};
  const bool allowed=linkKey(key);
  if(allowed)uno::Cipher::derive(fingerprint,key.key,key.salt);
  if(policyAllowed&&(!allowed||memcmp(fingerprint,policyFingerprint,sizeof fingerprint))){
    link.finish();tried=false;due=millis();
  }
  policyAllowed=allowed;memcpy(policyFingerprint,fingerprint,sizeof fingerprint);
  memset(&key,0,sizeof key);memset(fingerprint,0,sizeof fingerprint);
  return allowed;
}
// The radio stays off until a key is registered.
void PythonIO::linkTick(bool running) {
  if(!refreshPolicy())return;
  const uint32_t now=millis();
  if(link.listening()){link.poll(now,running,linkKey);return;}
  if((int32_t)(now-due)<0)return;
  due=now+1000;
  if(aside||radioBusy())return;
  if(wifiConnected()){link.start();return;}
  if(tried&&now-begun<20000)return;
  char name[33],password[64];
  if(wifiSaved(name,password)){tried=true;begun=now;net.begin(name,password);}
}
void PythonIO::idle(uno::Kernel& k) {
  if(!k.busy())aside=joinedByProgram=false;
  linkTick(false);
  k.beginInputBatch();
  char c;for(int i=0;i<32&&link.next(c);i++)k.input(c);
  k.endInputBatch();
}
void PythonIO::remote(char (&out)[24]) {
  if(!refreshPolicy()){strcpy(out,"OFF");return;}
  if(!link.listening()){strcpy(out,"WAIT");return;}
  uint8_t ip[4];net.address(ip);snprintf(out,sizeof(out),"%u.%u.%u.%u",ip[0],ip[1],ip[2],ip[3]);
}
#endif

void setup() {
  python.remote=[](char (&s)[24]){pythonIO.remote(s);};
  board.begin(); kernel.boot();
}
void loop() { pythonIO.radioTick(); board.poll(kernel); pythonIO.idle(kernel); }
