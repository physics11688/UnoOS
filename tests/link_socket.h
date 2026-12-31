#pragma once
// The wireless link on this PC's own network, for board_on_pty.
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <random>
class LinkRadio final : public uno::LinkNet {
  int server=-1,peer=-1;
public:
  bool begin(const char*,const char*) override {return true;}
  void address(uint8_t ip[4]) override {ip[0]=127;ip[1]=ip[2]=0;ip[3]=1;}
  bool listen(uint16_t port) override {
    server=socket(AF_INET,SOCK_STREAM,0);int on=1;setsockopt(server,SOL_SOCKET,SO_REUSEADDR,&on,sizeof on);
    sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(port);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    if(bind(server,(sockaddr*)&a,sizeof a)||::listen(server,2)){close(server);server=-1;return false;}
    fcntl(server,F_SETFL,O_NONBLOCK);return true;
  }
  bool accept() override {
    peer=::accept(server,nullptr,nullptr);if(peer<0)return false;
    int on=1;setsockopt(peer,IPPROTO_TCP,TCP_NODELAY,&on,sizeof on);fcntl(peer,F_SETFL,O_NONBLOCK);return true;
  }
  int read(uint8_t* p,size_t n) override {ssize_t r=recv(peer,p,n,0);return r>=0?int(r):errno==EAGAIN?-2:-1;}
  bool send(const uint8_t* p,size_t n) override {
    while(n){ssize_t w=::send(peer,p,n,MSG_NOSIGNAL);
      if(w<0){pollfd f{peer,POLLOUT,0};if(errno!=EAGAIN||::poll(&f,1,5000)<1)return false;continue;}
      p+=w;n-=size_t(w);}
    return true;
  }
  void hangUp() override {if(peer>=0)close(peer);peer=-1;}
  void unlisten() override {if(server>=0)close(server);server=-1;}
  void random(uint8_t* p,size_t n) override {static std::random_device source;while(n--)*p++=uint8_t(source());}
};
