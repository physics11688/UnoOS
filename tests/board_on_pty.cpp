// The real integrated sketch behind a pseudo terminal (Linux/macOS), to try PC
// tools such as Kakisute or UnoPython's upload.py without a board:
//   make board_on_pty && ./board_on_pty   # prints the port name
#include "../integration/UnoOSPython.ino"
#include <chrono>
#include <fcntl.h>
#include <iostream>
#include <stdlib.h>
#include <termios.h>
#include <thread>
#include <unistd.h>
FakeSerial Serial,Serial1;FakeWifi WiFi;FakeWire Wire;FakeSPI SPI;
extern "C" void* _sbrk(int){return nullptr;}
static int port=-1;
static void transfer(unsigned long wait){
  // Time also passes while a program computes.
  static const auto start=std::chrono::steady_clock::now();
  unsigned long now=(unsigned long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();
  if(now>fakeMillis())fakeMillis()=now;
  if(wait)std::this_thread::sleep_for(std::chrono::milliseconds(wait));
  char b[256];ssize_t n;while((n=read(port,b,sizeof(b)))>0)Serial.rx.append(b,size_t(n));
  // Like the board's own USB, do not wait for a port that nobody reads.
  static bool unread=false;int tries=unread?1:300;
  size_t at=0;while(at<Serial.tx.size()&&tries){n=write(port,Serial.tx.data()+at,Serial.tx.size()-at);if(n>0){at+=size_t(n);tries=300;}else if(--tries)std::this_thread::sleep_for(std::chrono::milliseconds(1));}
  unread=at<Serial.tx.size();
  Serial.tx.clear();
}
int main(){
  port=posix_openpt(O_RDWR|O_NOCTTY);if(port<0||grantpt(port)||unlockpt(port))return 1;
  const char* name=ptsname(port);int keep=open(name,O_RDWR|O_NOCTTY);if(keep<0)return 1;
  termios t{};tcgetattr(keep,&t);cfmakeraw(&t);tcsetattr(keep,TCSANOW,&t);fcntl(port,F_SETFL,O_NONBLOCK);
  std::cout<<name<<std::endl;
  fakeBoardHook()=transfer;setup();for(;;)loop();
}
