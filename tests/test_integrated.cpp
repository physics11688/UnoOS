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
  // Transfer from a PC editor: runs without a flash write, reports by token.
  send("python\r");has(send(":help\r"),"UnoOS Python 1 |");has(send(":mem\r"),"VM pools (last run; not total RAM)");
  auto paste=[&](const std::string& text,const std::string& close){has(send(":paste\n"),"... ");send(text);return send(close+"\n");};
  auto writes=[]{int n=0;for(int k:DataFlashBlockDevice::getInstance().programs)n+=k;return n;};const int before=writes();
  for(int i=0;i<3;i++)has(paste("def f(x):\n    return x*2\n\nprint(f(21),'\xe3\x81\x82')\n",":end 0123abcd"),"42 \xe3\x81\x82\r\n[RESULT 0123abcd OK]\r\n>>> ");
  lacks(Serial.tx,":end");
  has(paste("print('x')\nprint(nope)\n",":end 0123abcd"),"line 2");has(Serial.tx,"\r\n  > print(nope)\r\n");has(Serial.tx,"[RESULT 0123abcd ERROR]\r\n>>> ");
  has(paste("print(1)\n:end 0123\n:endx\n",":end 0123abcd"),"ERROR]");
  has(paste("print('"+std::string(200,'a')+"')\n",":end 0123abcd"),"Paste rejected");
  // An oversized line must not wrap into a valid :end command.
  has(paste(":end"+std::string(65536,'x')+"\n",":end 0123abcd"),"Paste rejected");
  {std::string full;while(full.size()+64<2040)full+="#"+std::string(62,'c')+"\n";full+="print(7)\n";
   std::string exact=full+"#"+std::string(2047-full.size()-2,'d')+"\n";assert(exact.size()==2047);
   has(paste(exact,":end 0123abcd"),"7\r\n[RESULT 0123abcd OK]");
   has(paste("#"+exact,":end 0123abcd"),"7\r\n[RESULT 0123abcd OK]"); // from the Flash
   ProgramFlash::start=uno::AreaBlocks; // a board without room for long programs
   lacks(send(":help\r"),"[LONG");has(paste(exact+exact,":end 0123abcd"),"Paste rejected");
   ProgramFlash::start=16;has(send(":help\r"),"[LONG 16383 500]");}
  has(paste("print(5)\n",":end"),"5\r\n[OK]\r\n>>> ");
  has(paste("print('\xff')\n",":end 0123abcd"),"ERROR]");
  assert(writes()==before);
  send(":paste\n");send("while True: pass\n");has(interruptWhile(":end 0123abcd\n"),"KeyboardInterrupt");has(Serial.tx,"ERROR]\r\n>>> ");
  has(paste("print('saved')\n",":save 0123abcd"),"[RESULT 0123abcd SAVED]\r\n>>> ");
  has(send("6*7\r"),"42");send(":paste\n");send("print(1)\n");has(send("\x03"),"中断しました");
  has(send("cat /home/main.py\r"),"print('saved')");send("rm /home/main.py\r");
  // Wi-Fi registered from the PC: connect() needs no name or password in the program.
  {const std::string join="import network\nw=network.WLAN(network.STA_IF)\nw.active(True)\nw.connect()\n";
   send("python\r");has(paste(join,":end 0123abcd"),"no saved Wi-Fi settings");
   has(paste("\xe6\x95\x99\xe5\xae\xa4 5\npass word#1\n",":wifi 0123abcd"),"SAVED]");lacks(Serial.tx,"pass word");
   has(paste(join,":end 0123abcd"),"OK]");assert(WiFi.joined=="\xe6\x95\x99\xe5\xae\xa4 5|pass word#1");
   paste("open\n",":wifi 0123abcd");paste(join,":end 0123abcd");assert(WiFi.joined=="open");
   for(const std::string& bad:{std::string("\nx\n"),std::string(33,'n')+"\nx\n",std::string("n\n")+std::string(64,'p')+"\n",std::string(200/2+10,'q')+"\n"}){
    paste(bad,":wifi 0123abcd");has(paste(join,":end 0123abcd"),"no saved Wi-Fi settings");}
   paste(std::string(32,'n')+"\n"+std::string(63,'p')+"\n",":wifi 0123abcd");has(paste(join,":end 0123abcd"),"OK]");
   assert(WiFi.joined==std::string(32,'n')+"|"+std::string(63,'p'));
   send(":quit\r");send("rm /home/wifi.txt\r");}
  has(send("\x03"),"^C\r\n");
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
  // Exercise every shared region, including a full undo record, across REPL resets.
  for(int turn=0;turn<3;turn++){
    send("micro /tmp/reuse\r");
    send("\x1b[200~"+std::string(uno::UndoBytes,'x')+"\x1b[201~");
    lacks(send("\x1a"),"xxxxxxxx");
    has(send("\x19"),"xxxxxxxx");
    send("\x13\x11");
    has(send("cat /tmp/reuse\r"),std::string(uno::UndoBytes,'x'));
    send("rm /tmp/reuse\r");
    send("python\r");
    has(send("from neopixel import NeoPixel\r"),">>> ");
    has(send("a=NeoPixel(6,150)\r"),">>> ");has(send("b=NeoPixel(5,150)\r"),">>> ");has(send("b[149]=(1,2,3)\r"),">>> ");has(send("print(b[149])\r"),"[1, 2, 3]");
    has(send("exit()\r"),"終了しました");
    send("echo reusable > /tmp/reuse\r");
    has(send("cat /tmp/reuse\r"),"reusable\r\n");
    send("rm /tmp/reuse\r");
  }
  assert(!DataFlashBlockDevice::getInstance().misuse);
  std::cout<<tests<<" integrated sketch checks passed\n";
}
