// Long programs: from the editor into the Flash, run there, saved, started at
// power-on, copied and removed; with wear, damage and failures of the Flash.
#include "../integration/UnoOSPython.ino"
#include <cassert>
#include <iostream>
#include <map>
#include <random>
#include <string>
FakeSerial Serial,Serial1;FakeWifi WiFi;FakeWire Wire;FakeSPI SPI;
extern "C" void* _sbrk(int){return nullptr;}
using std::string;
using std::to_string;
static unsigned tests=0;
static string send(const string& text){Serial.tx.clear();Serial.rx+=text;do loop();while(!Serial.rx.empty());loop();return Serial.tx;}
static void has(const string& got,const string& want){if(got.find(want)==string::npos){std::cerr<<"Missing "<<want<<" in "<<got.substr(got.size()>3000?got.size()-3000:0)<<"\n";abort();}++tests;}
static void lacks(const string& got,const string& no){if(got.find(no)!=string::npos){std::cerr<<"Unexpected "<<no<<" in "<<got<<"\n";abort();}++tests;}
static string reboot(){Serial.tx.clear();kernel.boot();return Serial.tx;}
static string start(){string t=reboot();for(int i=0;i<2100;i++)loop();return Serial.tx;}
static string paste(const string& text,const string& close){has(send(":paste\n"),"... ");send(text);return send(close+" 0123abcd\n");}
static int erasures(){int n=0;for(int k:ProgramFlash::erased)n+=k;return n;}
static string cat(const string& path){string t=send("cat "+path+"\r"),out;t=t.substr(t.find("\r\n")+2);t=t.substr(0,t.rfind("root@uno"));for(char c:t)if(c!='\r')out+=c;return out;}
// Lines that count up, with a comment, a function now and then and a total.
static string program(int lines,const string& name="total"){
  string s="# "+name+"\ntotal = 0\n";
  for(int i=2;i<lines-1;i++)
    if(i%50==10)s+="def f"+to_string(i)+"(x):\n",i++,s+="    for k in range(2):\n",i++,s+="        x += k  # 足す\n",i++,s+="    return x\n";
    else s+="total += "+to_string(i%7)+"  # step "+to_string(i)+"\n";
  return s+"print('"+name+"', total)\n";
}
static int total(int lines){int n=0;for(int i=2;i<lines-1;i++)if(i%50==10)i+=3;else n+=i%7;return n;}
int main(){
  setup();send("0\r");has(send("format YES\r"),"Formatted");
  send("python\r");
  // 300 lines, about 6 KB: runs, and again without wearing the Flash.
  const string p300=program(300);assert(p300.size()>5000);
  has(paste(p300,":end"),"total "+to_string(total(300))+"\r\n[RESULT 0123abcd OK]\r\n>>> ");
  int before=erasures();for(int i=0;i<5;i++)has(paste(p300,":end"),"total "+to_string(total(300))+"\r\n");assert(erasures()==before);
  has(send("6*7\r"),"42");
  // The real line number and text of an error, also in a function and after a comment.
  has(paste(p300+"\n# 注\nprint(nope)  # x\n",":end"),"(line 303): unknown name");has(Serial.tx,"  > print(nope)  # x\r\n");has(Serial.tx,"ERROR]");
  has(paste("def bad():\n    return 1//0\n"+p300+"bad()\n",":end"),"(line 2): division by zero");
  has(send(":paste\n"),"...");send(p300+"while True:\n    pass\n");Serial.rx=":end 0123abcd\n";{string all=Serial.rx+"\x03";Serial.rx.clear();for(size_t i=0;i+2<all.size();i++)kernel.input(all[i]);Serial.tx.clear();Serial.rx="\x03";kernel.input('\n');}
  has(Serial.tx,"KeyboardInterrupt");send("");
  // Limits: 16383 bytes, 500 lines of code, 191 bytes per line.
  {string s;while(s.size()+192<=16383-9)s+="#"+string(190,'a')+"\n";s+="#"+string(16383-9-s.size()-2,'b')+"\nprint(7)\n";assert(s.size()==16383);
   has(paste(s,":end"),"7\r\n[RESULT 0123abcd OK]");has(paste("\n"+s,":end"),"ERROR]");lacks(Serial.tx,"7\r\n[");has(paste(s+s,":end"),"rejected");
   string many;for(int i=0;i<499;i++)many+="a=1\n";has(paste(many+"print(a)\n",":end"),"1\r\n[RESULT 0123abcd OK]");
   has(paste(many+"a=2\nprint(a)\n",":end"),"(line 501): maximum 500 nonempty lines");
   // Text and line table share 2048 bytes: 4 n + 8 of text, then 4 (n + 1) of table
   // still fit for n = 254, with the final zero. Only the next line needs the Flash.
   for(int n:{95,150,253,254,255,256}){string few;for(int i=0;i<n;i++)few+="a=1\n";before=erasures();
    has(paste(few+"print(a)\n",":end"),"1\r\n[RESULT 0123abcd OK]");assert((erasures()>before)==(((4*n+9+4)&~3)+4*(n+1)>2048));
    has(paste(few+"\nprint(b)\n",":end"),"(line "+to_string(n+2)+"): unknown name");}
   // Few long lines, up to the end of the workspace.
   for(int size=1800;size<=2047;size++){string s="a=5\n";while(size-9-s.size()>190)s+="#"+string(98,'x')+"\n";s+="#"+string(size-9-s.size()-2,'y')+"\nprint(a)\n";assert(int(s.size())==size);
    has(paste(s,":end"),"5\r\n[RESULT 0123abcd OK]");}
   has(paste(p300+"#"+string(191,'c')+"\n",":end"),"rejected");has(paste(p300+"print('\xff')\n",":end"),"無効なUTF-8");}
  // Forty functions' worth of names do not fit; a sensible program does.
  {string s;for(int i=0;i<16;i++)s+="def f"+to_string(i)+"(x):\n    y = x + "+to_string(i)+"\n    return y\n";for(int i=0;i<40;i++)s+="v"+to_string(i)+" = f"+to_string(i%16)+"("+to_string(i)+")\n";
   send(":quit\rpython\r");has(paste(s+"print(v39)\n",":end"),"46\r\n[RESULT 0123abcd OK]");has(paste(s+"w = 1\n",":end"),"variable table full");}
  // Settings stay small, and a refused one changes nothing.
  has(paste("room\nsecret\n",":wifi"),"SAVED]");has(paste(p300,":wifi"),"ERROR]");has(paste("print(1)\n",":end"),"1\r\n");
  // Saved, listed, started at power-on.
  has(paste(p300,":save"),"SAVED]");send(":quit\r");
  assert(cat("/home/main.py")==p300);assert(cat("/home/wifi.txt")=="room\nsecret\n");
  has(start(),"total "+to_string(total(300)));has(Serial.tx,"終了しました");send("0\r");
  has(send("wc /home/main.py\r"),to_string(p300.size()));has(send("tail -n 1 /home/main.py\r"),"print('total', total)");has(send("grep print /home/main.py\r"),"print(");
  has(send("micro /home/main.py\r"),"KakisuteApp");has(send("nano /home/main.py\r"),"too long");has(send("df\r"),"Long programs: 8/32 KiB used");
  // cp shares the text, mv and rm keep the other name intact.
  before=erasures();send("cp /home/main.py /home/b.py\r");send("mv /home/main.py /home/c.py\r");assert(erasures()==before);
  assert(cat("/home/b.py")==p300&&cat("/home/c.py")==p300);send("rm /home/c.py\r");reboot();send("0\r");assert(cat("/home/b.py")==p300);
  has(send("python /home/b.py\r"),"total "+to_string(total(300)));
  has(send("echo x >> /home/b.py\r"),"capacity");assert(cat("/home/b.py")==p300);
  // Many changed versions spread over the free blocks and leave the saved one alone.
  memset(ProgramFlash::erased,0,sizeof(ProgramFlash::erased));send("python\r");
  for(int i=0;i<120;i++)has(paste(program(300,"n"+to_string(i)),":end"),"n"+to_string(i)+" "+to_string(total(300)));
  int most=0,used=0;for(int k:ProgramFlash::erased){if(k>most)most=k;used+=k>0;}
  std::cout<<"120 changed programs of "<<p300.size()<<" bytes: at most "<<most<<" erasures of a block, "<<used<<" blocks\n";assert(used>=8&&most<=60); // a saved program may split the free blocks into two places
  send(":quit\r");assert(cat("/home/b.py")==p300);
  // The Flash fails at any step: an error, and the saved program survives.
  send("rm /home/b.py\r");send("python\r");has(paste(p300,":save"),"SAVED]");
  for(int step=0;step<9;step++){
    ProgramFlash::failAfter=step;has(paste(program(280,"x"+to_string(step)),":save"),"0123abcd ERROR]");ProgramFlash::failAfter=-1;
    if(step%4==0){send(":quit\r");assert(cat("/home/main.py")==p300);reboot();send("0\r");assert(cat("/home/main.py")==p300);send("python\r");}
  }
  // Power fails while the list of files is written: the old or the new program.
  auto& data=DataFlashBlockDevice::getInstance();
  for(int step=0;step<10;step++){
    const string next=program(200+step,"y"+to_string(step));send(":quit\r");const string old=cat("/home/main.py");send("python\r");
    data.operationsLeft=step;paste(next,":save");data.operationsLeft=-1;reboot();send("0\r");
    const string now=cat("/home/main.py");assert(now==old||now==next);send("python\r");++tests;
  }
  has(paste(p300,":save"),"SAVED]");send(":quit\r");send("echo hi > /home/small\r");
  // A larger firmware overwrote the text: only that file goes, with a message.
  for(int b=16;b<32;b++)ProgramFlash::memory[b*2048+100]^=1;
  has(reboot(),"長いプログラムが読めなくなった");lacks(Serial.tx,"main.py");send("0\r");has(send("cat /home/main.py\r"),"not a regular file");assert(cat("/home/small")=="hi\n");
  // Random use against a model.
  std::mt19937 rnd(7);std::map<string,string> model;const char* names[]={"/home/main.py","/home/b.py","/home/c.py","/tmp/d.py"};int full=0,kept=0;
  for(int step=0;step<700;step++){
    const string a=names[rnd()%4],b=names[rnd()%4];
    switch(rnd()%7){
      case 0:case 1:case 2:{string text=program(20+rnd()%(rnd()%3?250:560),"z"+to_string(rnd()%5));send("python\r");const string out=paste(text,rnd()%4?":save":":end");send(":quit\r");
        if(out.find("SAVED]")!=string::npos)model[names[0]]=text,++kept;else if(out.find("ERROR]")!=string::npos)++full;break;}
      case 3:send("rm "+a+"\r");model.erase(a);break;
      case 4:if(model.count(a)&&a!=b&&!model.count(b)){if(send("cp "+a+" "+b+"\r").find("full")==string::npos)model[b]=model[a];}break;
      case 5:if(model.count(a)&&a!=b&&!model.count(b)){send("mv "+a+" "+b+"\r");model[b]=model[a];model.erase(a);}break;
      case 6:reboot();send("0\r");break;
    }
    for(const char* n:names)if(model.count(n)){if(cat(n)!=model[n]){std::cerr<<"step "<<step<<" "<<n<<"\n";abort();}++tests;}else{has(send(string("cat ")+n+"\r"),"not a regular file");}
  }
  assert(kept>100&&full>0);assert(!data.misuse);
  // A firmware without room for programs drops them; short files stay.
  send("rm /home/main.py\r");send("python\r");has(paste(p300,":save"),"SAVED]");send(":quit\r");ProgramFlash::start=30;has(reboot(),"長いプログラムが読めなくなった");send("0\r");assert(cat("/home/small")=="hi\n");
  std::cout<<tests<<" checks of long programs passed ("<<kept<<" saved, "<<full<<" refused)\n";
}
