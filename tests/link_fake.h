#pragma once
// The wireless link in memory, for test_remote.
#include <string>
#include <vector>
struct FakeLink {
  std::string rx,tx,joined;bool listening=false,open=false,waiting=false,failSend=false,closed=false;unsigned begins=0,nonce=0,reads=0,accepts=0;
};
static FakeLink fakeLink;
class LinkRadio final : public uno::LinkNet {
public:
  bool begin(const char* n,const char* p) override {fakeLink.begins++;fakeLink.joined=std::string(n)+"|"+p;WiFi.up=true;return true;}
  void address(uint8_t ip[4]) override {ip[0]=192;ip[1]=168;ip[2]=1;ip[3]=50;}
  bool listen(uint16_t port) override {return fakeLink.listening=port==2222;}
  bool accept() override {fakeLink.accepts++;if(!fakeLink.waiting)return false;fakeLink.waiting=false;fakeLink.open=true;return true;}
  int read(uint8_t* p,size_t n) override {
    fakeLink.reads++;if(!fakeLink.open)return -1;
    if(fakeLink.rx.empty())return fakeLink.closed?0:-2;
    if(n>fakeLink.rx.size())n=fakeLink.rx.size();
    memcpy(p,fakeLink.rx.data(),n);fakeLink.rx.erase(0,n);return int(n);
  }
  bool send(const uint8_t* p,size_t n) override {if(!fakeLink.open||fakeLink.failSend)return false;fakeLink.tx.append((const char*)p,n);return true;}
  void hangUp() override {fakeLink.open=false;fakeLink.rx.clear();}
  void unlisten() override {fakeLink.listening=false;}
  void random(uint8_t* p,size_t n) override {fakeLink.nonce++;for(size_t i=0;i<n;i++)p[i]=uint8_t(fakeLink.nonce*31+i);}
};
