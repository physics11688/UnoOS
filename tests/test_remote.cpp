// The wireless link: the cipher against known results, then the whole
// integrated sketch used over it.
#include "../integration/UnoOSPython.ino"
#include <cassert>
#include <iostream>
#include <string>
FakeSerial Serial,Serial1;FakeWifi WiFi;FakeWire Wire;FakeSPI SPI;
extern "C" void* _sbrk(int){return nullptr;}
using uno::Cipher;
static unsigned tests=0;
static void check(bool ok,const char* what){if(!ok){std::cerr<<"Failed: "<<what<<"\n";abort();}++tests;}
static std::string bytes(const char* h){std::string s;for(;*h;h+=2)s+=char(std::stoi(std::string(h,2),nullptr,16));return s;}
static std::string digits(const std::string& s){std::string r;for(unsigned char c:s){r+="0123456789abcdef"[c>>4];r+="0123456789abcdef"[c&15];}return r;}
static uint8_t* u(std::string& s){return (uint8_t*)&s[0];}

struct Client {
  std::string key=std::string(32,0);uint64_t sent=0,received=0;
  std::string seal(std::string text){
    std::string m;m+=char(text.size());m+=char(text.size()>>8);std::string tag(16,0);
    Cipher::seal(u(key),0,sent++,u(m),2,u(text),text.size(),u(tag));return m+text+tag;
  }
  // Everything the board has sent since the last call; counts empty messages.
  unsigned empty=0;
  std::string take(){
    std::string all;auto& tx=fakeLink.tx;
    while(tx.size()>=2){
      size_t n=(uint8_t)tx[0]|(uint8_t)tx[1]<<8;check(n<=128&&tx.size()>=n+18,"whole messages");
      std::string head=tx.substr(0,2),text=tx.substr(2,n),tag=tx.substr(2+n,16);
      check(Cipher::open(u(key),1,received++,u(head),2,u(text),n,u(tag)),"board message is authentic");
      if(!n)empty++;
      all+=text;tx.erase(0,n+18);
    }
    check(tx.empty(),"nothing left over");return all;
  }
};
static void run(int n=1){while(n--)loop();}
static std::string salt(16,'s'),secret(32,'k');
static std::string hello(){fakeLink.closed=false;fakeLink.waiting=true;run(1300);std::string h=fakeLink.tx;fakeLink.tx.clear();return h;}
static Client dial(const std::string& key=secret,bool start=true){
  std::string h=hello();check(h.size()==40&&h.substr(0,8)=="UnoSSH1\n"&&h.substr(8,16)==salt,"greeting");
  Client c;std::string own(16,'p'),k=key,step(32,0);
  Cipher::derive(u(step),u(k),u(h)+24);Cipher::derive(u(c.key),u(step),u(own));
  if(start){fakeLink.rx=own+c.seal("");run(20);}else fakeLink.rx=own;
  return c;
}
static std::string type(Client& c,const std::string& text){for(size_t i=0;i<text.size();i+=128)fakeLink.rx+=c.seal(text.substr(i,128));run(60);return c.take();}
static bool has(const std::string& s,const std::string& w){if(s.find(w)==std::string::npos){std::cerr<<"Missing "<<w<<" in "<<s<<"\n";return false;}return true;}
static std::string usb(const std::string& s){Serial.tx.clear();Serial.rx=s;run(40);return Serial.tx;}

int main(){
  // The example of the XChaCha20 draft, then messages sealed by another program.
  {std::string key=bytes("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"),from=bytes("000000090000004a0000000031415927"),out(32,0);
   Cipher::derive(u(out),u(key),u(from));
   check(digits(out)=="82413b4227b27bfed30e42508a877d73a0f9e4d58a74a853c12ec41326d3ecdc","HChaCha20");}
#include "remote_vectors.h"
  for(const auto& v:vectors){
    std::string key=bytes(v.key),text=bytes(v.text),head,tag(16,0);head+=char(text.size());head+=char(0);std::string plain=text;
    Cipher::seal(u(key),v.direction,v.message,u(head),2,u(text),text.size(),u(tag));
    check(digits(text+tag)==v.sealed,"ChaCha20-Poly1305");
    std::string bad=text;if(!bad.empty()){bad[bad.size()/2]^=1;check(!Cipher::open(u(key),v.direction,v.message,u(head),2,u(bad),bad.size(),u(tag)),"changed text");}
    check(!Cipher::open(u(key),v.direction^1,v.message,u(head),2,u(text),text.size(),u(tag)),"other direction");
    check(Cipher::open(u(key),v.direction,v.message,u(head),2,u(text),text.size(),u(tag))&&text==plain,"open");
  }
  // Time passes while a program computes, too.
  fakeBoardHook()=[](unsigned long wait){static unsigned calls=0;if(!wait&&++calls%16==0)fakeMillis()++;};
  // Off until a key is registered: the radio is left alone.
  setup();WiFi.up=false;run(3000);check(!fakeLink.begins&&!fakeLink.listening,"off without a key");
  usb("0\r");usb("python\r");check(has(usb(":remote\r"),"[REMOTE OFF]"),"off");
  usb(":paste\n");usb("home\npassword\n");check(has(usb(":wifi 0123abcd\n"),"SAVED"),"wifi saved");
  usb(":paste\n");usb(digits(salt)+"\n"+digits(secret)+"\n");std::string reply=usb(":key 0123abcd\n");
  check(has(reply,"SAVED")&&reply.find(digits(secret))==std::string::npos,"key saved, not shown");
  run(2500);check(fakeLink.begins==1&&fakeLink.joined=="home|password"&&fakeLink.listening,"joins by itself");
  check(has(usb(":remote\r"),"[REMOTE 192.168.1.50]"),"address");usb(":quit\r");
  // The wrong key gets nothing, and the next caller has to wait.
  {Client bad=dial(std::string(32,'x'));check(fakeLink.tx.empty()&&!fakeLink.open,"wrong key");
   fakeLink.waiting=true;run(500);check(!fakeLink.open,"pause after a wrong key");fakeLink.waiting=false;run(1000);}
  // Typing and seeing the same as over USB.
  Client c=dial();check(c.take().empty()&&c.empty==1,"accepted");
  check(has(type(c,"echo hello\r"),"hello"),"shell");check(has(Serial.tx,"hello"),"USB sees it too");
  usb("echo both\r");run(10);check(has(c.take(),"both"),"typed on USB");
  usb("echo note > /tmp/note\r");run(30);c.take();check(fakeLink.open&&fakeLink.listening,"unrelated save keeps the connection");check(has(type(c,"cat /tmp/note\r"),"note"),"read after save");
  type(c,"python\r");check(has(type(c,"print(6*7,1.5,'\xe3\x81\x82')\r"),"42 1.500000 \xe3\x81\x82\r\n"),"numbers");
  {std::string r=type(c,"print(7*8)\r");check(has(r,"56\r\n"),"python");}
  {std::string text;for(int i=0;i<40;i++)text+="print("+std::to_string(i)+")\n";
   type(c,":paste\n");type(c,text);std::string r=type(c,":end 0123abcd\n");
   check(has(r,"0\r\n1\r\n2")&&has(r,"39\r\n[RESULT 0123abcd OK]\r\n>>> "),"program from the editor");}
  // Ctrl+C stops a program that is running.
  type(c,":paste\n");type(c,"while True:\n    pass\n");fakeLink.rx+=c.seal(":end 0123abcd\n");fakeLink.rx+=c.seal("\x03");run(200);
  check(has(c.take(),"KeyboardInterrupt\r\n  >"),"stop");
  check(has(type(c,"1+1\r"),"2\r\n"),"alive after stop");
  // A program that uses the registered network keeps the connection.
  {std::string join="import network\nw=network.WLAN(network.STA_IF)\nw.connect()\nprint(w.isconnected())\n";WiFi.joined="";
   type(c,":paste\n");type(c,join);check(has(type(c,":end 0123abcd\n"),"True"),"connect in a program");check(WiFi.joined.empty()&&fakeLink.open,"same connection");}
  // Questions to the radio are rare while a program runs.
  {unsigned before=fakeLink.reads;type(c,"import time\r");type(c,"time.sleep(6)\r");run(5);check(fakeLink.reads-before<400,"few questions");c.take();}
  // Keeping alive, silence, a closed connection, a lost send.
  c.empty=0;type(c,"");fakeLink.rx+=c.seal("");run(20);c.take();check(c.empty==1,"answers an empty message");
  run(30000);check(fakeLink.open,"quiet is fine");run(46000);check(!fakeLink.open,"silence ends it");
  c=dial();c.take();fakeLink.closed=true;run(20);check(!fakeLink.open,"closed");
  c=dial();c.take();fakeLink.failSend=true;usb("1\r");run(5);check(!fakeLink.open,"lost while sending");fakeLink.failSend=false;
  // Replaying a recorded connection or a message, and damaged messages.
  {std::string own(16,'p');c=dial();c.take();std::string m=c.seal("9");fakeLink.rx+=m;run(20);c.take();fakeLink.rx+=m;run(20);check(!fakeLink.open,"message twice");run(1100);}
  {Client old=dial(secret,false);std::string first=old.seal("");fakeLink.rx+=first;run(20);check(fakeLink.open,"recorded");fakeLink.closed=true;run(20);fakeLink.tx.clear();
   hello();fakeLink.rx=std::string(16,'p')+first;run(20);check(!fakeLink.open&&fakeLink.tx.empty(),"replayed connection");run(1100);}
  for(int i=0;i<300;i++){
    c=dial(secret,i%3!=0);if(i%3)c.take();fakeLink.rx+=c.seal(std::string(size_t(i%129),'z'));
    unsigned at=unsigned(i*7)%unsigned(fakeLink.rx.size());if(i%3==0&&at<16)at=16;
    fakeLink.rx[at]=char(fakeLink.rx[at]^(1<<(i%8)));run(30);
    bool longer=fakeLink.open; // a changed length only waits for more
    if(longer){fakeLink.rx+=std::string(300,'q');run(30);}
    check(!fakeLink.open,"damaged");fakeLink.tx.clear();run(1100);
  }
  // Split at every place, also one byte at a time.
  c=dial();c.take();{std::string m=c.seal("(5)\r");usb("\r");c.take();for(char b:m){fakeLink.rx+=b;run(6);}run(20);check(has(c.take(),"(5)"),"byte by byte");}
  // An access point and BLE take the radio; the link returns afterwards.
  type(c,":quit\r");type(c,"python\r");
  {std::string ap="import network\nw=network.WLAN(network.AP_IF)\nw.active(True)\nw.start_ap('board','password')\n";
   type(c,":paste\n");type(c,ap);fakeLink.rx+=c.seal(":end 0123abcd\n");run(100);check(!fakeLink.listening,"steps aside for an access point");fakeLink.tx.clear();
   run(3000);check(!fakeLink.listening,"stays aside while Python is open");usb(":quit\r");run(3000);check(fakeLink.listening,"returns");}
  // The answer to a new key still arrives, then the old session ends.
  c=dial();c.take();type(c,"python\r");type(c,":paste\n");type(c,digits(salt)+"\n"+digits(std::string(32,'n'))+"\n");
  check(has(type(c,":key 0123abcd\n"),"[RESULT 0123abcd SAVED]")&&!fakeLink.open,"answer before the old key ends");
  usb(":quit\r");secret=std::string(32,'n');run(1500);
  // Removing the key revokes an already authenticated session and stops the listener.
  c=dial();c.take();check(fakeLink.open,"connected before revoke");
  usb("rm /home/remote.txt\r");run(30);check(!fakeLink.open&&!fakeLink.listening,"key removed revokes current session");
  fakeLink.tx.clear();fakeLink.waiting=true;run(1500);check(fakeLink.tx.empty()&&!fakeLink.open,"no key, no greeting");
  std::cout<<tests<<" wireless link checks passed\n";
}
