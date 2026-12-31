// Drive the real integrated sketch (kernel, bridge, VM, BoardIO and BoardHAL)
// through setup() and loop() with UnoPython's fake Arduino headers.
#include "../integration/UnoOSPython.ino"
#include <cassert>
#include <iostream>
#include <string>
FakeSerial Serial,Serial1;FakeWifi WiFi;FakeWire Wire;FakeSPI SPI;
static char* heapEnd=nullptr;
extern "C" void* _sbrk(int){return heapEnd;}

static unsigned tests=0;
static std::string send(const std::string& text){Serial.tx.clear();Serial.rx+=text;do loop();while(!Serial.rx.empty());loop();return Serial.tx;}
static void has(const std::string& got,const std::string& want){if(got.find(want)==std::string::npos){std::cerr<<"Missing "<<want<<" in "<<got<<"\n";abort();}++tests;}
static void lacks(const std::string& got,const std::string& no){if(got.find(no)!=std::string::npos){std::cerr<<"Unexpected "<<no<<" in "<<got<<"\n";abort();}++tests;}
static void file(const char* path,const std::string& text){send(std::string("rm ")+path+"\r");send(std::string("micro ")+path+"\r");send("\x1b[200~"+text+"\x1b[201~\x13\x11");has(send(std::string("wc ")+path+"\r"),path);}
static std::string reboot(){Serial.tx.clear();kernel.boot();return Serial.tx;}
// Ctrl+C typed while a program runs: loop() must not see it first.
static std::string interruptWhile(const std::string& command){send(command.substr(0,command.size()-1));Serial.tx.clear();Serial.rx=command.substr(command.size()-1)+"\x03";kernel.input(Serial.read());kernel.tick();return Serial.tx;}
int main(){
  setup();has(Serial.tx,"9  Python");lacks(Serial.tx,"main.py");send("0\r");
  // Files written on the board run, and output suits a raw terminal.
  file("/home/a.py","print('a\\nb')\nprint(6*7,1.5)\n");
  std::string out=send("python /home/a.py\r");
  has(out,"a\r\nb\r\n42 1.5");for(size_t i=0;i<out.size();i++)assert(out[i]!='\n'||(i&&out[i-1]=='\r'));
  // One Ctrl+C stops one run. Files and the REPL keep working afterwards.
  file("/home/loop.py","while True:\n    pass\n");
  for(int i=0;i<3;i++){has(interruptWhile("python /home/loop.py\r"),"KeyboardInterrupt");has(Serial.tx,"中断しました");has(send("python /home/a.py\r"),"42");}
  send("python\r");has(send("1+1\r"),"\r\n2\r\n");
  has(interruptWhile("while True: pass\r"),"Python error");has(send("1+1\r"),"\r\n2\r\n");
  has(interruptWhile("x=3\r"),">>> ");has(send("4+4\r"),"8");
  // REPL echo, erasing narrow and wide characters.
  has(send("prinx\x7ft('\xe3\x81\x82')\r"),"prinx\b \bt('\xe3\x81\x82')\r\n\xe3\x81\x82\r\n");
  has(send("'\xe3\x81\x82\x7f"),"\b \b\b \b");has(send("z'\r"),"'z'");
  has(send("exit()\r"),"終了しました");
  // Both sides scale the same 14-bit reading correctly.
  fakeAnalog()=16383;has(send("adc 0\r"),"1023");
  file("/home/adc.py","from machine import ADC\nprint(ADC(14).read_u16())\n");has(send("python /home/adc.py\r"),"65535\r\n");
  fakeAnalog()=8192;has(send("adc 0\r"),"512");has(send("python /home/adc.py\r"),"32770\r\n");
  // main.py at power-on, cancelled and not.
  file("/home/main.py","print('started')\n");
  has(reboot(),"自動実行");for(int i=0;i<2100&&Serial.tx.find("started\r\n")==std::string::npos;i++)loop();has(Serial.tx,"started\r\n");has(Serial.tx,"終了しました");
  has(reboot(),"自動実行");Serial.tx.clear();has(send("x"),"中止");for(int i=0;i<2100;i++)loop();lacks(Serial.tx,"started");
  // A shortage of stack is an ordinary Python error, and nothing sticks.
  send("0\r");heapEnd=(char*)__builtin_frame_address(0)-UnoVM::STACK_RESERVE/2;has(send("python /home/a.py\r"),"not enough memory");
  heapEnd=nullptr;has(send("python /home/a.py\r"),"42");
  // Switching back and forth leaves no residue in the shared workspace.
  for(int i=0;i<100;i++){send("python /home/a.py\r");lacks(Serial.tx,"error");send("micro /home/a.py\r\x11");}
  has(send("cat /home/a.py\r"),"print(6*7,1.5)");
  assert(!DataFlashBlockDevice::getInstance().misuse);
  std::cout<<tests<<" integrated sketch checks passed\n";
}
