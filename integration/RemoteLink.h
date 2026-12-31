#pragma once
// The board's screen and keyboard over Wi-Fi, for the unossh command and the
// editor. One connection at a time, encrypted with a key that was registered
// over USB; the board never sees the passphrase the key is made from.
//
//   board: "UnoSSH1\n", salt[16], nonce[16]
//   PC:    nonce[16], then messages
//   message: length (2 bytes, little endian), text, tag[16]
//
// Both sides number their messages from 0. The PC starts with an empty message,
// which proves that it has the key; every empty message is answered by one.
#include "Cipher.h"

namespace uno {
struct LinkNet {
  virtual bool begin(const char* name,const char* password)=0; // start joining, do not wait
  virtual void address(uint8_t ip[4])=0;
  virtual bool listen(uint16_t port)=0;
  virtual bool accept()=0;
  virtual int read(uint8_t*,size_t)=0; // 0: closed, -1: failed, -2: nothing yet
  virtual bool send(const uint8_t*,size_t)=0;
  virtual void hangUp()=0;
  virtual void unlisten()=0;
  virtual void random(uint8_t*,size_t)=0;
protected:
  ~LinkNet()=default;
};

class RemoteLink {
public:
  static constexpr uint16_t Port=2222;
  static constexpr size_t Text=128,Head=2,Tag=16;
  struct Key {uint8_t salt[16],key[32];};
  // Two lines of hexadecimal digits: salt and key.
  static bool parse(const char* p,Key& k){
    return hex(p,k.salt,sizeof k.salt)&&newline(p)&&hex(p,k.key,sizeof k.key)&&(!*p||(newline(p)&&!*p));
  }
private:
  enum State:uint8_t {Off,Waiting,Greeting,Open};
  LinkNet& net;
  State state=Off;
  bool answer=false,keyed=false;
  uint8_t in[Head+Text+Tag],out[Head+Text+Tag],key[32];
  uint8_t readAt=0,readEnd=0; // typed text inside in[]
  size_t got=0,used=0;
  uint32_t looked=0,heard=0,written=0,quietUntil=0;
  uint64_t received=0,sent=0;
  static bool hex(const char*& p,uint8_t* to,size_t n){
    for(size_t i=0;i<2*n;i++,p++){
      int v=*p>='0'&&*p<='9'?*p-'0':*p>='a'&&*p<='f'?*p-'a'+10:-1;
      if(v<0)return false;
      to[i/2]=uint8_t(to[i/2]<<4|v);
    }
    return true;
  }
  static bool newline(const char*& p){if(*p=='\r')p++;if(*p!='\n')return false;p++;return true;}
  void drop(){
    if(state<Greeting)return;
    net.hangUp();state=Waiting;memset(key,0,sizeof key);
    got=used=readAt=readEnd=0;answer=keyed=false;
  }
  void take(size_t n){got-=n;memmove(in,in+n,got);}
  void sendMessage(){
    out[0]=uint8_t(used);out[1]=uint8_t(used>>8);
    Cipher::seal(key,1,sent++,out,Head,out+Head,used,out+Head+used);
    const size_t n=Head+used+Tag;used=0;answer=false;
    if(!net.send(out,n))drop();
  }
  void greet(uint32_t now,const Key& k){
    uint8_t hello[40];memcpy(hello,"UnoSSH1\n",8);memcpy(hello+8,k.salt,16);net.random(hello+24,16);
    Cipher::derive(key,k.key,hello+24);
    state=Greeting;received=sent=0;heard=now;
    if(!net.send(hello,sizeof hello))drop();
  }
  // Use the bytes in in[]; false if more are needed.
  bool message(uint32_t now){
    if(!keyed){
      if(got<16)return false;
      Cipher::derive(key,key,in);take(16);keyed=true;
    }
    if(got<Head)return false;
    const size_t n=in[0]|size_t(in[1])<<8;
    if(n>Text){fail(now);return false;}
    if(got<Head+n+Tag)return false;
    if(!Cipher::open(key,0,received,in,Head,in+Head,n,in+Head+n)){fail(now);return false;}
    received++;heard=now;state=Open;
    if(n){readAt=Head;readEnd=uint8_t(Head+n);}
    else{answer=true;take(Head+Tag);}
    return true;
  }
  // Slow down whoever tries out keys.
  void fail(uint32_t now){drop();quietUntil=now+1000;}
  void consumed(){size_t n=readEnd-Head;readAt=readEnd=0;take(Head+n+Tag);}
public:
  explicit RemoteLink(LinkNet& n):net(n){}
  bool listening()const{return state!=Off;}
  bool connected()const{return state==Open;}
  bool start(){if(state==Off&&net.listen(Port))state=Waiting;return state!=Off;}
  void stop(){if(state==Off)return;drop();net.unlisten();state=Off;}
  // The same, but first send what the other side is still waiting for.
  void finish(){if(state==Open&&(used||answer))sendMessage();stop();}
  // Call often. While a program runs the radio is asked less, as each question
  // takes some milliseconds. load(Key&) is asked for the key at each connection.
  template<class Load> void poll(uint32_t now,bool running,Load load){
    if(state==Off)return;
    if((used&&(!running||now-written>=40))||answer)sendMessage();
    if(readEnd)return; // typed text is waiting
    const uint32_t pause=state==Waiting?(running?500:200):running?60:4;
    if(now-looked<pause)return;
    looked=now;
    if(state==Waiting){
      if(int32_t(now-quietUntil)<0||!net.accept())return;
      Key k;state=Greeting;
      if(load(k))greet(now,k);else drop();
      memset(&k,0,sizeof k);return;
    }
    if(got&&message(now))return;
    if(state<Greeting)return;
    int n=net.read(in+got,sizeof in-got);
    if(n>0){got+=size_t(n);message(now);}
    else if(n!=-2||now-heard>(state==Open?45000u:5000u))drop();
  }
  // Received bytes that may hold another message.
  bool waiting()const{return got>=Head+Tag;}
  // Something came in, so ask the radio at the next poll, however soon that is.
  void arrived(uint32_t now){looked=now-1000;}
  // The next typed character.
  bool next(char& c){
    if(!readEnd)return false;
    c=char(in[readAt++]);if(readAt==readEnd)consumed();
    return true;
  }
  void write(const char* s,size_t n,uint32_t now){
    while(n&&state==Open){
      if(!used)written=now;
      size_t part=Text-used<n?Text-used:n;
      memcpy(out+Head+used,s,part);used+=part;s+=part;n-=part;
      if(used==Text)sendMessage();
    }
  }
};
}
