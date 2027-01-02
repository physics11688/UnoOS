#include "commands.h"
#include "shell_parse.h"
#include "kernel.h"
#include <cassert>
#include <iostream>
#include <string>
#include <cstring>
#include <cstdio>
#include <array>
#include <random>
struct Fake:uno::HAL{
 uint32_t clock=0; std::string text; uint8_t mem[8192]; int pins[14]{}; unsigned writes[14]{}; bool reset=false; int capacity=8192; int budget=-1; int readBudget=-1; int analogBase=100; unsigned erases=0,programs=0;
 Fake(){memset(mem,255,sizeof(mem));}
 uint32_t now()override{return clock;} void output(const char*s)override{text+=s;}
 void mode(int,int)override{} int digital(int p)override{return pins[p];} void digital(int p,int v)override{pins[p]=v;writes[p]++;}
 int analog(int p)override{return analogBase+p;} void pwm(int p,int v)override{pins[p]=v;} void reboot()override{reset=true;}
 int storeSize()override{return capacity;} uint8_t loadByte(int p)override{assert(p>=0&&p<int(sizeof(mem)));if(!capacity||readBudget==0){capacity=0;return 0;}if(readBudget>0)--readBudget;return mem[p];} bool eraseBlock(int p)override{if(p<0||p%1024||p+1024>storeSize())return false;++erases;for(int i=0;i<1024;i++){if(budget==0)return false;if(budget>0)--budget;mem[p+i]=255;}return true;} bool programBlock(int p,const uint8_t* b)override{if(p<0||p%1024||p+1024>storeSize())return false;++programs;for(int i=0;i<1024;i++){if(budget==0)return false;if(budget>0)--budget;if(mem[p+i]!=255)return false;mem[p+i]=b[i];}return true;}
};
// Small ANSI terminal reference for the sequences emitted by editDraw.
// Compare text, syntax/selection style and cursor, not temporary status text.
struct Screen {
 struct Cell {std::string ch;int style=0;bool operator==(const Cell& o)const{return ch==o.ch&&style==o.style;}};
 std::array<std::array<Cell,100>,24> rows{};size_t row=0,col=0;int style=0;
 void feed(const std::string& s){
  for(size_t i=0;i<s.size();){
   if(s[i]=='\x1b'){
    assert(i+1<s.size()&&s[i+1]=='[');size_t a=i+2,e=a;
    while(e<s.size()&&(s[e]<'@'||s[e]>'~'))++e;
    assert(e<s.size());std::string args=s.substr(a,e-a);int x=0,y=0;std::sscanf(args.c_str(),"%d;%d",&x,&y);
    switch(s[e]){
     case 'H':row=x?size_t(x-1):0;col=y?size_t(y-1):0;break;
     case 'K':assert(x==2&&row<rows.size());rows[row]={};break;
     case 'J':assert(x==2);rows={};break;
     case 'm':if(x==0)style=0;else if(x==7)style|=256;else style=(style&256)|x;break;
     case 'h':case 'l':break;
     default:assert(false);
    }
    i=e+1;continue;
   }
   if(s[i]=='\r'){col=0;++i;continue;}
   if(s[i]=='\n'){row++;++i;continue;}
   uint32_t cp;unsigned n;assert(uno::utf8::decode(s.data()+i,s.size()-i,cp,n));
   unsigned w=uno::utf8::width(cp);assert(row<rows.size()&&col+w<=rows[row].size());
   if(w){rows[row][col]={s.substr(i,n),style};if(w==2)rows[row][col+1]={"~",style};col+=w;}
   else if(col){size_t pos=col-1;if(pos&&rows[row][pos].ch=="~")--pos;rows[row][pos].ch+=s.substr(i,n);}
   i+=n;
  }
 }
 void sameEditor(const Screen& other)const{for(size_t i=0;i<13;i++)assert(rows[i]==other.rows[i]);assert(row==other.row&&col==other.col);}
};
static void shellTests(){
 using namespace uno::shell;
 bool seen[unsigned(uno::CommandId::Unknown)]{};
 for(const auto& entry : commands){
  unsigned index=unsigned(entry.id);
  assert(index<sizeof(seen)/sizeof(*seen) && !seen[index]);
  seen[index]=true;
  assert(lookup(entry.name)==&entry);
 }
 assert(lookup("cp")->accepts(3)&&!lookup("cp")->accepts(2));
 assert(lookup("gpio")->accepts(2)&&lookup("gpio")->accepts(3)&&!lookup("gpio")->accepts(4));
 assert(!lookup("reboot")->accepts(2));
 assert(!lookup("ech") && !lookup("Echo") && !lookup("echo1"));
 assert(lookup("sleep")->flags==Script);
 assert(!lookup("repeat")->flags);
 assert(!(lookup("rm")->flags & Script));
 assert(!lookup("pwm")->canRedirect(3));
 ParsedLine parsed;
 char target[8];
 char quoted[]="echo 'a>b' c\\ d>>'a b'";
 assert(!parsed.parse(quoted,target,sizeof(target)));
 assert(parsed.argc==3 && parsed.append && parsed.red && !strcmp(target,"a b"));
 assert(!strcmp(parsed.argv[1],"a>b") && !strcmp(parsed.argv[2],"c d"));
 char full[]="echo 1 2 3 4 5 6 7 8 9 a b c d e f";
 assert(!parsed.parse(full,target,sizeof(target)) && parsed.argc==16);
 assert(!parsed.red && !parsed.append && !target[0]);
 char extra[]="echo 1 2 3 4 5 6 7 8 9 a b c d e f g";
 assert(!strcmp(parsed.parse(extra,target,sizeof(target)),"too many arguments"));
 char longPath[]="ls >12345678";
 assert(!strcmp(parsed.parse(longPath,target,sizeof(target)),"invalid redirect"));
 Fake board;uno::Kernel shell(board);shell.boot();
 board.text.clear();shell.run("ls /bin");
 assert(board.text=="menu guide sh python help uname uptime pwd ls cd cat echo mkdir touch rm cp mv grep wc head tail history micro nano ps spawn kill free df gpio adc pwm save load format reboot clear\r\n");
 shell.run("echo original > /tmp/check");
 board.text.clear();shell.run("gpio 13 1 > /tmp/check");
 assert(board.text.find("command cannot be redirected")!=std::string::npos);
 assert(!board.writes[13]);
 board.text.clear();shell.run("cat /tmp/check");
 assert(board.text=="original\r\n");
 board.text.clear();shell.run("gpio 13 > /tmp/check");
 assert(board.text.empty());
 shell.run("cat /tmp/check");assert(board.text=="0\r\n");
 // A broken UTF-8 sequence must not silently change the command being run.
 auto send=[&](const char* s){while(*s)shell.input(*s++);};
 for(const char* malformed:{"gpio 13 1\xe3\r\n","gpio 13 \xff" "1\n","gpio 13 \xc2" "1\n","gpio 13 1\xed\xa0\x80\n"}){
  board.text.clear();send(malformed);
  assert(board.text.find("invalid UTF-8 command")!=std::string::npos);
  assert(!board.writes[13]);
 }
 send("gpio 13 1\xff\x15gpio 13 1\n");
 assert(board.writes[13]==1 && board.pins[13]==1);
 send("gpio 13 0\xe3\x03gpio 13 0\n");
 assert(board.writes[13]==2 && board.pins[13]==0);
 std::cout<<"PASS: shell registry, parser boundaries, /bin and GPIO redirect policy\n";
}
int main(){shellTests();Fake h;uno::Kernel k(h);k.boot();
 auto cmd=[&](const char*s,const char*want=""){h.text.clear();k.run(s);if(h.text.find(want)==std::string::npos){std::cerr<<s<<" => "<<h.text<<" expected "<<want<<'\n';abort();}if(!*want)assert(h.text.empty());};
 cmd("ls /","etc/");cmd("mkdir /home/test");cmd("cd /home/test");cmd("pwd","/home/test");cmd("echo 'hello world' > a");cmd("echo second >> a");cmd("cat a","hello world\r\nsecond\r\n");cmd("cat a > b");cmd("cat b","hello world\r\nsecond");cmd("cat a/","error:");cmd("cd ..");cmd("rm test","directory not empty");cmd("rm /dev","protected");cmd("mkdir /proc/no","read-only");cmd("cat /proc/version","UnoOS");cmd("echo 1 >/dev/gpio13");assert(h.pins[13]==1);cmd("cat /dev/gpio13","1");cmd("cat /dev/adc0","100");cmd("echo 128 > /dev/pwm9");assert(h.pins[9]==128);cmd("spawn blink 13 100","[2]");assert(!h.pins[13]);h.clock+=100;k.tick();assert(h.pins[13]);cmd("spawn counter 50","[3]");h.clock+=50;k.tick();cmd("ps","counter");cmd("kill 2");assert(!h.pins[13]);cmd("kill 2","not found");cmd("save","saved");cmd("echo changed > /home/test/a");cmd("load","restored");cmd("cat /home/test/a","changed");uno::Kernel k2(h);h.text.clear();k2.boot();assert(h.text.find("snapshot restored")!=std::string::npos);k2.run("cat /home/test/a");assert(h.text.find("changed")!=std::string::npos);cmd("cat /home/test/a","changed");cmd("echo 'oops","unterminated");cmd("echo x >","missing redirect");cmd("echo x | cat","operator not supported");cmd("echo x > /proc/version","read-only");cmd("echo a > /tmp/foo");cmd("cat missing > /tmp/foo","not a regular");cmd("cat /tmp/foo","a");cmd("reboot","Rebooting");assert(h.reset);
 std::string big(191,'x');cmd(big.c_str(),"not found");big+='x';cmd(big.c_str(),"line too long");
 h.text.clear();for(char c:std::string("pwd\r\n"))k.input(c);assert(h.text.find("/\r\nroot@uno:/# ")!=std::string::npos);assert(h.text.find("root@uno:/# ")==h.text.rfind("root@uno:/# "));
 // Full file append must not truncate original.
 std::string s="echo "+std::string(170,'x')+" > /tmp/big";cmd(s.c_str());s="echo "+std::string(170,'y')+" >> /tmp/big";for(int i=0;i<10;i++)cmd(s.c_str());cmd(s.c_str(),"capacity exceeded");cmd("cat /tmp/big",std::string(170,'x').c_str());
 // Wrap-safe scheduler.
 h.clock=0xfffffff0u;cmd("spawn blink 12 20","[4]");h.clock+=19;k.tick();assert(!h.pins[12]);h.clock++;k.tick();assert(h.pins[12]);
 // Editor: interactive input, CRLF suppression, cursor, save, discard, persistence.
 Fake eh;uno::Kernel e(eh);e.boot();
 auto keys=[&](const std::string& v){for(char c:v)e.input(c);};
 keys("nano /home/note\r\n");keys("abc\r\ndef\x1b[A\x1b[H");keys("X");keys("\x0f\x18");
 eh.text.clear();e.run("cat /home/note");assert(eh.text=="Xabc\r\ndef");
 keys("nano /home/note\n");keys("Z\x18");assert(eh.text.find("Save changes?")!=std::string::npos);keys("n");
 eh.text.clear();e.run("cat /home/note");assert(eh.text=="Xabc\r\ndef");
 keys("nano /home/note\n");keys("\x0b\x1b[F\x15\x18");keys("c\x18y");
 eh.text.clear();e.run("cat /home/note");assert(eh.text=="defXabc\r\n");
 keys("nano /tmp/full\n");keys(std::string(uno::FileBytes,'x'));assert(eh.text.find("File full")!=std::string::npos);keys("\x1b[H\x1b[3~\x7f\x0f\x18");
 eh.text.clear();e.run("cat /tmp/full");assert(eh.text==std::string(uno::FileBytes-2,'x'));
 eh.text.clear();e.run("nano /dev/gpio13");assert(eh.text.find("read-only")!=std::string::npos);
 e.run("save");uno::Kernel e2(eh);e2.boot();eh.text.clear();e2.run("cat /home/note");assert(eh.text=="defXabc\r\n");
 // More lines than viewport, scrolling and movement at bounds.
 keys("nano /tmp/scroll\n");for(int n=0;n<20;++n)keys("a\n");keys("\x1b[A\x1b[H\x1b[3~\x0f\x18");
 eh.text.clear();e.run("cat /tmp/scroll");assert(eh.text==std::string("a\r\na\r\na\r\na\r\na\r\na\r\na\r\na\r\na\r\na\r\na\r\na\r\na\r\na\r\na\r\na\r\na\r\na\r\na\r\n\r\n"));
 // micro: selection replacement, clipboard, undo/redo, search, autoindent, command mode.
 Fake mh;uno::Kernel m(mh);m.boot();auto mk=[&](const std::string& v){for(char c:v)m.input(c);};
 auto content=[&](const char* filename,const std::string& value){mh.text.clear();m.run(filename);assert(mh.text==value);};
 mk("micro /home/m\nabc def");mk("\x1b[1;2D\x1b[1;2D\x1b[1;2D");assert(mh.text.find("\x1b[7mdef")!=std::string::npos||mh.text.find("\x1b[7md")!=std::string::npos);
 mk("\x03\x18\x1a\x19\x16\x13\x11");content("cat /home/m","abc def");
 mk("micro /home/m\n\x01");mk("hello");mk("\x1a\x19\x13\x11");content("cat /home/m","hello");
 mk("micro /home/m\n\x06");mk("ell\n");assert(mh.text.find("Match selected")!=std::string::npos);mk("X\x13\x11");content("cat /home/m","hXo");
 mk("micro /home/m\n\x1b[F!");mk("\x11");assert(mh.text.find("Save changes?")!=std::string::npos);mk("c\x1a\x11");content("cat /home/m","hXo");
 mk("micro /home/indent\n    if true\nhello");mk("\x05save\n\x05quit\n");content("cat /home/indent","    if true\r\n    hello");
 mk("micro /home/m\n\x1b[F\x04\x13\x11");content("cat /home/m","hXo\r\nhXo");
 mk("micro /home/long\n");mk(std::string(uno::FileBytes-1,'z'));mk("\x04");assert(mh.text.find("File full")!=std::string::npos);mk("\x13\x11");content("cat /home/long",std::string(uno::FileBytes-1,'z'));
 m.run("save");uno::Kernel m2(mh);m2.boot();mh.text.clear();m2.run("cat /home/long");assert(mh.text==std::string(uno::FileBytes-1,'z'));
 mk("micro /tmp/color.sh\nwhile true");assert(mh.text.find("\x1b[35mwhile")!=std::string::npos);mk("\x13\x11");content("cat /tmp/color.sh","while true");
 // UTF-8: byte-atomic input, Japanese paths, wide columns, editing, search and persistence.
 Fake jh;uno::Kernel j(jh);j.boot();auto jk=[&](const std::string& v){for(char c:v)j.input(c);};
 auto jc=[&](const char* command,const std::string& expected){jh.text.clear();j.run(command);assert(jh.text==expected);};
 jk(u8"mkdir /home/日本\n");jk(u8"micro /home/日本/メモ.txt\n日本語ABC\n漢字かな");
 assert(jh.text.find("Col 9")!=std::string::npos);
 jk("\x1b[H\x1b[C\x1b[3~");jk(u8"仮");jk("\x1b[F\x7f\x13\x11");jc(u8"cat /home/日本/メモ.txt",u8"日本語ABC\r\n漢仮か");
 jk(u8"micro /home/日本/メモ.txt\n\x06仮\n");assert(jh.text.find("Match selected")!=std::string::npos);jk(u8"字\x1a\x19\x13\x11");jc(u8"cat /home/日本/メモ.txt",u8"日本語ABC\r\n漢字か");
 // Vertical movement uses screen cells, not byte offsets; a width-two character is never split.
 jk(u8"micro /tmp/縦\n日本語\nabcde\x1b[H\x1b[C\x1b[C\x1b[C\x1b[A");jk("X\x13\x11");jc(u8"cat /tmp/縦",u8"日X本語\r\nabcde");
 jk(u8"micro /tmp/濁点\nか\u3099\x7f");jk(u8"が\x1b[1;2D\x03\x18\x16\x13\x11");jc(u8"cat /tmp/濁点",u8"が");
 jk(u8"echo 日本語\x7f本 > /tmp/日本語\n");jc(u8"cat /tmp/日本語",u8"日本本\r\n");
 jk("micro /tmp/utf8full\n");jk(std::string(uno::FileBytes-3,'a'));jk(u8"日");assert(jh.text.find("File full")!=std::string::npos);jk("\x13\x11");jc("cat /tmp/utf8full",std::string(uno::FileBytes-3,'a'));
 jk("micro /tmp/invalid\n");jk(std::string("\xc0\xaf\xed\xa0\x80\xf4\x90\x80\x80",9));jk(std::string("\xe3",1));jk("A\x13\x11");jc("cat /tmp/invalid","A");
 jk("micro /tmp/wide\n");for(int i=0;i<40;++i)jk(u8"日");jk("\x13\x11");std::string wide;for(int i=0;i<40;++i)wide+=u8"日";jc("cat /tmp/wide",wide);assert(uno::utf8::valid(wide.data(),wide.size()));
 j.run("save");uno::Kernel j2(jh);j2.boot();jh.text.clear();j2.run(u8"cat /home/日本/メモ.txt");assert(jh.text==u8"日本語ABC\r\n漢字か");
 std::cout<<"PASS: UTF-8 Japanese input, paths, wide columns, vertical movement, search, undo/redo, selection, combining kana, malformed input, atomic capacity, EEPROM restore\n";
 // Legacy fixed-width snapshot: construct the previous disk layout, including CRC.
 Fake old;uint8_t legacy[24*283]{};auto node=[&](int i,int dir,int parent,const char* name,const char* data){uint8_t* p=legacy+283*i;p[0]=1;p[1]=dir;p[2]=parent;strcpy((char*)p+3,name);strcpy((char*)p+27,data);};
 node(0,1,0,"","");node(1,1,0,"etc","");node(2,1,0,"bin","");node(3,1,0,"dev","");node(4,1,0,"proc","");node(5,1,0,"home","");node(6,0,5,"old","legacy file");
 uint32_t crc=~0u;for(uint8_t x:legacy){crc^=x;for(int j=0;j<8;++j)crc=(crc>>1)^((0u-(crc&1u))&0xedb88320u);}crc=~crc;old.mem[0]=0xa5;old.mem[1]='U';old.mem[2]='O';old.mem[3]='S';old.mem[4]=1;for(int j=0;j<4;++j)old.mem[5+j]=uint8_t(crc>>(8*j));memcpy(old.mem+9,legacy,sizeof(legacy));uno::Kernel legacyK(old);legacyK.boot();assert(old.text.find("Legacy snapshot read-only")!=std::string::npos);old.text.clear();legacyK.run("cat /home/old");assert(old.text=="legacy file");legacyK.run("save");assert(old.mem[4]==1);assert(old.text.find("locked")!=std::string::npos);
 // Storage capacity and atomic failures. Data area = 3384 bytes.
 Fake full;uno::Kernel fk(full);fk.boot();auto fkcmd=[&](const std::string& c){full.text.clear();fk.run(c.c_str());};
 for(int i=0;i<3;i++){std::string f="/tmp/f"+std::to_string(i);for(int j=0;j<5;j++){fkcmd("echo "+std::string(169,char('a'+i))+(j?" >> ":" > ")+f);assert(full.text.empty());}}
 fkcmd("cat /tmp/f0 > /tmp/overflow");assert(full.text.find("flash full")!=std::string::npos);fkcmd("ls /tmp");assert(full.text.find("overflow")==std::string::npos);
 fkcmd("cat /tmp/f0");std::string prior=full.text;fkcmd("cat /tmp/f0 > /tmp/f1");assert(full.text.empty());fkcmd("cat /tmp/f1");assert(full.text==prior);
 fkcmd("rm /tmp/f1");fkcmd("cat /tmp/f0 > /tmp/copied");assert(full.text.empty());fkcmd("cat /tmp/copied");assert(full.text==prior);
 fkcmd("save");assert(full.text.find("saved")!=std::string::npos);uno::Kernel restored(full);restored.boot();full.text.clear();restored.run("cat /tmp/copied");assert(full.text==prior);
 fkcmd("micro /tmp/blocked");for(char c:std::string(1023,'q'))fk.input(c);fk.input(19);assert(full.text.find("not saved")!=std::string::npos);fk.input(17);fk.input('n');fkcmd("ls /tmp");assert(full.text.find("blocked")==std::string::npos);
 Fake rh;uno::Kernel rk(rh);rk.boot();std::array<std::string,10> model{};std::array<bool,10> present{};std::mt19937 gen(42);
 auto rc=[&](const std::string& c){rh.text.clear();rk.run(c.c_str());};
 for(int iter=0;iter<400;iter++){unsigned id=gen()%10,op=gen()%5;std::string f="/tmp/r"+std::to_string(id);std::string text(gen()%160+1,char('a'+id));if(op==0){rc("rm "+f);if(present[id])assert(rh.text.empty());present[id]=false;model[id].clear();}else if(op<=2){bool append=op==2;auto proposed=(append?model[id]:std::string())+text+"\n";size_t used=21;for(unsigned i=0;i<10;i++)if(i!=id)used+=model[i].size();bool fits=proposed.size()<uno::FileBytes&&used+proposed.size()<=3384;rc("echo "+text+(append?" >> ":" > ")+f);assert(rh.text.empty()==fits);if(fits){model[id]=proposed;present[id]=true;}}else if(op==3){rc("touch "+f);assert(rh.text.empty());present[id]=true;}else{rc("save");assert(rh.text.find("saved")!=std::string::npos);rc("load");assert(rh.text.find("restored")!=std::string::npos);}
  for(unsigned i=0;i<10;i++){rc("cat /tmp/r"+std::to_string(i));if(!present[i])assert(rh.text.find("not a regular file")!=std::string::npos);else{std::string expected;for(char c:model[i]){if(c=='\n')expected+='\r';expected+=c;}assert(rh.text==expected);}}}
 // Smaller storage must not be mutated.
 Fake small;small.capacity=800;uno::Kernel sk(small);sk.boot();sk.run("echo x > /tmp/a");assert(small.text.find("locked")!=std::string::npos);for(auto b:small.mem)assert(b==255);
 // Legacy v2 migration: <=4096 bytes can commit safely into bank 1; larger stays read-only.
 auto legacy2=[&](Fake& disk,int count){int off=11;auto put=[&](uint8_t b){disk.mem[off++]=b;};for(int i=0;i<24;i++){bool used=i<6+count,dir=i<6;std::string name=i==0?"":i==1?"dev":i==2?"proc":i==3?"bin":i==4?"tmp":i==5?"home":"f"+std::to_string(i);put(used);put(used&&dir);put(i<6||!used?0:5);for(int j=0;j<24;j++)put(used&&j<int(name.size())?name[j]:0);int len=used&&!dir?500:0;put(len&255);put(len>>8);for(int j=0;j<len;j++)put('x');}disk.mem[0]=0xa5;disk.mem[1]='U';disk.mem[2]='O';disk.mem[3]='S';disk.mem[4]=2;disk.mem[9]=off&255;disk.mem[10]=off>>8;uint32_t c=~0u;for(int i=11;i<off;i++){c^=disk.mem[i];for(int j=0;j<8;j++)c=(c>>1)^((0u-(c&1u))&0xedb88320u);}c=~c;for(int i=0;i<4;i++)disk.mem[5+i]=uint8_t(c>>(8*i));};
 Fake large;legacy2(large,10);uint8_t previous[8192];memcpy(previous,large.mem,sizeof(previous));uno::Kernel lk(large);lk.boot();assert(large.text.find("read-only")!=std::string::npos);lk.run("echo x > /home/new");assert(!memcmp(previous,large.mem,sizeof(previous)));large.text.clear();lk.run("cat /home/f6");assert(large.text==std::string(500,'x'));
 Fake mid;legacy2(mid,3);memcpy(previous,mid.mem,sizeof(previous));uno::Kernel midK(mid);midK.boot();midK.run("echo migrated > /home/new");assert(!memcmp(previous,mid.mem,4096));assert(mid.mem[4096+4]==3);uno::Kernel mid2(mid);mid2.boot();mid.text.clear();mid2.run("cat /home/new");assert(mid.text=="migrated\r\n");
 // Corrupt latest bank and recover previous generation.
 Fake ab;uno::Kernel abK(ab);abK.boot();abK.run("echo old > /tmp/a");abK.run("echo new > /tmp/a");ab.mem[4096+100]^=1;uno::Kernel ab2(ab);ab2.boot();ab.text.clear();ab2.run("cat /tmp/a");assert(ab.text=="old\r\n");
 // Simulated interrupted erase/program, including every byte boundary for a 2-page commit.
 Fake power;uno::Kernel pk(power);pk.boot();pk.run("echo old > /tmp/a");for(int i=0;i<5;i++)pk.run(("echo "+std::string(169,'p')+(i?" >> ":" > ")+"/tmp/payload").c_str());
 int active=(power.mem[4096+4]==3?4096:0); // six commits, active bank 1
 assert(active==4096);uint8_t stable[8192];memcpy(stable,power.mem,8192);
 unsigned checked=0;for(int cut=0;cut<=4096;cut++){Fake disk;memcpy(disk.mem,stable,8192);uno::Kernel before(disk);before.boot();disk.budget=cut;before.run("echo new > /tmp/a");assert(!memcmp(disk.mem+active,stable+active,4096));disk.budget=-1;uno::Kernel after(disk);after.boot();disk.text.clear();after.run("cat /tmp/a");assert(disk.text=="old\r\n"||disk.text=="new\r\n");disk.text.clear();after.run("cat /tmp/payload");std::string expected;for(int i=0;i<5;i++)expected+=std::string(169,'p')+"\r\n";assert(disk.text==expected);++checked;}
 unsigned ecount=power.erases,pcount=power.programs;pk.run("save");pk.run("micro /tmp/a");pk.input(19);pk.input(17);assert(power.erases==ecount&&power.programs==pcount);
 Fake unknown;unknown.mem[50]=1;uno::Kernel unknownK(unknown);unknownK.boot();unknownK.run("echo x > /tmp/no");assert(unknown.erases==0&&unknown.programs==0);unknownK.run("format YES");unknown.text.clear();unknownK.run("echo ok > /tmp/yes");assert(unknown.text.empty());
 std::cout<<"PASS: "<<checked<<" interrupted erase/program boundaries, previous bank retained, no-op save, explicit format\n";
 // Five delta edits, redo branching, and large replacements stay reversible.
 Fake dh;uno::Kernel dk(dh);dk.boot();auto key=[&](const std::string& v){for(char c:v)dk.input(c);};key("micro /tmp/delta\nabcde");key(std::string(5,'\x1a'));key(std::string(5,'\x19'));key("\x13\x11");dh.text.clear();dk.run("cat /tmp/delta");assert(dh.text=="abcde");key("micro /tmp/delta\n\x01");key(std::string(1023,'x'));key("\x01\x18");
 if(uno::UndoBytes>=1023){key("\x1a\x19\x1a");}
 else {assert(dh.text.find("Undo limit")!=std::string::npos);key("\x1a");assert(dh.text.find("Undo limit reached")!=std::string::npos);key("\x19\x16");key("\x7f\x1a\x19\x1a");}
 key("\x13\x11");dh.text.clear();dk.run("cat /tmp/delta");assert(dh.text==std::string(1023,'x'));
 // A large valid edit must be atomic even when it cannot be recorded. UTF-8 clipboard stays full-sized.
 Fake uh;uno::Kernel uk(uh);uk.boot();auto ukey=[&](const std::string& v){for(char c:v)uk.input(c);};
 std::string japanese;for(int i=0;i<300;i++)japanese+=u8"日";
 ukey("micro /tmp/jp.py\n");ukey(japanese);ukey("\x01\x03\x18\x16\x13\x11");uh.text.clear();uk.run("cat /tmp/jp.py");assert(uh.text==japanese);
 // Syntax state is maintained across the horizontally scrolled viewport.
 ukey("micro /tmp/comment.py\n# ");ukey(std::string(120,'x'));uh.text.clear();ukey("\x0c");assert(uh.text.find("\x1b[32mx")!=std::string::npos);ukey("\x13\x11");
 // Shell: UTF-8 cursor editing, editing keys, history, completion and bounded viewport.
 Fake sh;uno::Kernel shell(sh);shell.boot();
 auto skey=[&](const std::string& v){for(char c:v)shell.input(c);};
 auto scmd=[&](const char* c,const std::string& expected){sh.text.clear();shell.run(c);if(sh.text!=expected){std::cerr<<c<<" got "<<sh.text<<" expected "<<expected<<'\n';abort();}};
 skey(u8"echo 日本語\x1b[D\x7f漢\x1b[F > /tmp/shell\n");scmd("cat /tmp/shell",u8"日漢語\r\n");
 skey(u8"echo 日本語\x1b[D\x1b[3~\x1b[F > /tmp/shell\n");scmd("cat /tmp/shell",u8"日本\r\n");
 skey("echo inserted\x01\x06\x05 > /tmp/keys\n");scmd("cat /tmp/keys","inserted\r\n");
 skey("echo last > /tmp/hist\n");skey("\x1b[A\x1b[H\x1b[F\n");scmd("cat /tmp/hist","last\r\n");
 skey("echo second > /tmp/hist\n");skey("\x1b[A\x1b[A\n");scmd("cat /tmp/hist","last\r\n");
 skey("\x1b[A\x1b[B");sh.text.clear();skey("\n");assert(sh.text=="\r\nroot@uno:/# ");
 skey("ec\tcompleted > /tmp/complete\n");scmd("cat /tmp/complete","completed\r\n");
 sh.text.clear();skey("c\t");assert(sh.text.find("cat")!=std::string::npos&&sh.text.find("cp")!=std::string::npos);skey("\x15");
 std::string longcmd="echo "+std::string(150,'x')+" > /tmp/long";
 skey(longcmd+"\n");skey("\x1b[A\n");scmd("cat /tmp/long",std::string(150,'x')+"\r\n");
 skey("echo "+std::string(180,'z')+" > /tmp/no\n");sh.text.clear();shell.run("cat /tmp/no");assert(sh.text.find("not a regular")!=std::string::npos);
 skey("echo "+std::string(190,'q'));skey("\x15" "echo ok > /tmp/keys\n");scmd("cat /tmp/keys","ok\r\n");
 // Completion of directory and file arguments, including Japanese common prefixes.
 scmd(u8"mkdir /home/日本","");
 scmd(u8"echo ref > /home/日本/資料甲","");
 scmd(u8"echo ref > /home/日本/資料乙","");
 skey(u8"cat /home/日\t資\t甲\t\n");assert(sh.text.find("ref\r\n")!=std::string::npos);
 skey(u8"cat /home/日本/資料\t");assert(sh.text.find(u8"資料甲")!=std::string::npos&&sh.text.find(u8"資料乙")!=std::string::npos);skey("\x15");
 // Different multibyte names can share only the first byte: never insert that byte.
 scmd(u8"mkdir /home/候補","");
 scmd(u8"mkdir /home/候補/漢","");
 scmd(u8"mkdir /home/候補/海","");
 skey(u8"cd /home/候補/\t");assert(sh.text.find(u8"漢/")!=std::string::npos);skey("\n");scmd("pwd",u8"/home/候補\r\n");scmd("cd /","");
 // History eviction never retains partial UTF-8/commands, even with near-limit records.
 for(int x=0;x<8;x++)skey("echo "+std::string(160,char('a'+x))+"\n");
 sh.text.clear();shell.run("history");assert(sh.text=="1 echo "+std::string(160,'h')+"\r\n");
 skey("\x1b[A\x1b[A");sh.text.clear();skey("\n");assert(sh.text.find(std::string(160,'h'))!=std::string::npos);
 std::cout<<"PASS: shell UTF-8 cursor editing, history eviction, completion, overflow recovery\n";
 // Filesystem commands: non-overwriting transfers, move directories, rollback and persistence.
 Fake th;uno::Kernel tk(th);tk.boot();
 auto tc=[&](const char* c,const std::string& want=""){th.text.clear();tk.run(c);if((want.empty()&&!th.text.empty())||(!want.empty()&&th.text.find(want)==std::string::npos)){std::cerr<<c<<" got "<<th.text<<" expected "<<want<<'\n';abort();}};
 tc(u8"mkdir /home/資料");tc(u8"echo '日本 語' > /home/資料/a");tc(u8"cp /home/資料/a /tmp");
 tc("cat /tmp/a",u8"日本 語\r\n");tc(u8"cp /home/資料/a /tmp/a","already exists");
 tc("cp /tmp/a /tmp/a","same file");tc("cp /tmp/a /dev/gpio13","read-only");tc("cp /home /tmp","unsupported");
 tc("mv /dev /tmp","unsupported");tc(u8"mv /home/資料 /home/資料/sub","into itself");
 tc(u8"mkdir /home/資料/sub");tc(u8"mv /home/資料 /home/資料/sub","into itself");
 tc(u8"cd /home/資料/sub");tc(u8"mv /home/資料 /tmp/日本");tc("pwd",u8"/tmp/日本/sub");
 tc(u8"cat /tmp/日本/a",u8"日本 語\r\n");tc("mv /tmp/a /tmp/a");tc(u8"mv /tmp/a /tmp/日本/a","already exists");
 th.budget=0;tc("mv /tmp/a /tmp/b","write failed");tc("cat /tmp/a",u8"日本 語\r\n");tc("cat /tmp/b","not a regular");
 th.budget=1500;tc("cp /tmp/a /tmp/b","write failed");tc("cat /tmp/b","not a regular");th.budget=-1;
 tc("cp /tmp/a /tmp/b");tc("mv /tmp/b /tmp/c");tc("cat /tmp/b","not a regular");tc("cat /tmp/c",u8"日本 語\r\n");
 uno::Kernel tk2(th);tk2.boot();th.text.clear();tk2.run(u8"cat /tmp/日本/a");assert(th.text==u8"日本 語\r\n");
 th.text.clear();tk2.run("cat /tmp/c");assert(th.text==u8"日本 語\r\n");
 tc("echo alpha > /tmp/text");tc(u8"echo '日本 語' >> /tmp/text");tc("echo alpha beta >> /tmp/text");
 tc("wc /tmp/text","3 5 28 /tmp/text");tc(u8"grep -n 日本 /tmp/text",u8"2:日本 語\r\n");
 tc("grep alpha /tmp/text","alpha\r\nalpha beta\r\n");tc("grep missing /tmp/text");
 tc("head -n 2 /tmp/text",u8"alpha\r\n日本 語\r\n");tc("tail -n 1 /tmp/text","alpha beta\r\n");tc("tail -n 0 /tmp/text");tc("head -n -1 /tmp/text","usage:");
 tc("grep alpha /tmp/text > /tmp/filtered");tc("cat /tmp/filtered","alpha\r\nalpha beta\r\n");
 // Unterminated final line and blank lines.
 auto tkey=[&](const std::string& v){for(char c:v)tk.input(c);};
 tkey("micro /tmp/nonl\na\n\nb\x13\x11");tc("tail -n 1 /tmp/nonl","b");assert(th.text=="b");tc("tail -n 2 /tmp/nonl","\r\nb");assert(th.text=="\r\nb");
 tc("grep b /tmp/nonl","b\r\n");tc("head -n 0 /tmp/nonl");tc("head -n 8 /tmp/nonl","a\r\n\r\nb");
 // For a one-page commit, exhaust every byte interruption for both metadata move
 // and copy. Reboot must see the complete old or complete new namespace.
 Fake td;uno::Kernel tdK(td);tdK.boot();tdK.run(u8"echo 日本 > /tmp/src");
 unsigned transfers=0;
 for(bool move:{false,true})for(int cut=0;cut<=2048;cut++){
  Fake disk;memcpy(disk.mem,td.mem,8192);uno::Kernel before(disk);before.boot();disk.budget=cut;
  before.run(move?"mv /tmp/src /tmp/dst":"cp /tmp/src /tmp/dst");assert(!memcmp(disk.mem,td.mem,4096));disk.budget=-1;
  uno::Kernel after(disk);after.boot();disk.text.clear();after.run("cat /tmp/src");bool hasSrc=disk.text==u8"日本\r\n";if(!hasSrc)assert(disk.text.find("not a regular")!=std::string::npos);
  disk.text.clear();after.run("cat /tmp/dst");bool hasDst=disk.text==u8"日本\r\n";if(!hasDst)assert(disk.text.find("not a regular")!=std::string::npos);
  assert(move?(hasSrc!=hasDst):hasSrc);++transfers;
 }
 std::cout<<"PASS: "<<transfers<<" interrupted cp/mv erase/program boundaries\n";
 std::cout<<"PASS: cp/mv persistence, safe destination checks, rollback, grep/wc/head/tail and redirection\n";
 // Editor document navigation and sticky visual column through short lines.
 Fake gh;uno::Kernel gk(gh);gk.boot();auto gkey=[&](const std::string& v){for(char c:v)gk.input(c);};
 gkey(u8"micro /tmp/goto\n日本語abc\nx\n日本語abc");
 gkey("\x1b[H\x1b[C\x1b[C\x1b[A\x1b[A");gkey("X");
 gkey("\x07" "3\n");gkey("Y\x07" "99\n");assert(gh.text.find("Line not found")!=std::string::npos);
 gkey("\x1b[1;5H!\x1b[1;5F?\x13\x11");gh.text.clear();gk.run("cat /tmp/goto");assert(gh.text==u8"!日本X語abc\r\nx\r\nY日本語abc?");
 std::cout<<"PASS: editor go-to-line, document boundaries, sticky Japanese visual column\n";
 // Beginner workflow entirely through serial menu, including Japanese filenames
 // with spaces, editor function keys, and explicit saves.
 Fake ui;uno::Kernel uik(ui);uik.boot();
 auto uiKeys=[&](const std::string& v){for(char c:v)uik.input(c);};
 assert(ui.text.find(u8"はじめよう")!=std::string::npos&&ui.text.find(u8"選択 > ")!=std::string::npos);
 assert(ui.erases==0&&ui.programs==0);
 uiKeys("9\n");assert(ui.text.find(u8"その番号はありません")!=std::string::npos);uiKeys("7\n");
 uiKeys("1\n");assert(ui.text.find(u8"新しいファイル")!=std::string::npos&&ui.text.find(u8"F2 保存")!=std::string::npos);
 uiKeys(u8"こんにちは Arduino");assert(ui.erases==0);
 uiKeys("\x1bOQ\x1b[21~");assert(ui.text.find(u8"保存しました")!=std::string::npos);
 assert(ui.erases>0&&ui.programs>0);
 uiKeys("2\n");assert(ui.text.find(u8"メモ.txt")!=std::string::npos);
 uiKeys("N\n");assert(ui.text.find(u8"ファイル名 > ")!=std::string::npos);
 uiKeys("not/a/file\n");assert(ui.text.find(u8"使用できない名前")!=std::string::npos);
 uiKeys(u8"実験 note.txt\n");uiKeys(u8"測定結果");uiKeys("\x1b[12~\x1b[21~");
 uiKeys("N\n");uiKeys(u8"実験 note.txt\n");assert(ui.text.find(u8"同じ名前")!=std::string::npos);
 uiKeys("\x03");uiKeys("0\n");
 // LED hardware menu manually changes state and stops its own blink task.
 uiKeys("3\n1\n");assert(ui.pins[13]==1);uiKeys("2\n");assert(ui.pins[13]==0);
 uiKeys("3\n");assert(ui.pins[13]==0);ui.clock+=500;uik.tick();assert(ui.pins[13]==1);
 uiKeys("4\n");assert(ui.pins[13]==0);ui.clock+=1000;uik.tick();assert(ui.pins[13]==0);
 uiKeys("5\n");assert(ui.text.find("A0 = 100 / 1023")!=std::string::npos);uiKeys("0\n");
 // Starter is delivered in RAM and never silently saved or overwrites an existing file.
 unsigned writesBefore=ui.programs;uiKeys("4\n");assert(ui.text.find(u8"数字を変えてみよう")!=std::string::npos&&ui.programs==writesBefore);
 uiKeys("\x11");assert(ui.text.find(u8"未保存の変更")!=std::string::npos);uiKeys("n");assert(ui.programs==writesBefore);
 uiKeys("5\n");assert(ui.text.find(u8"先に 4")!=std::string::npos);
 uiKeys("4\n\x13\x11");assert(ui.programs>writesBefore);writesBefore=ui.programs;
 ui.text.clear();uiKeys("5\r\n");assert(ui.text.find(u8"実行: /home/led.sh")!=std::string::npos);
 unsigned ledBefore=ui.writes[13],onEdges=0;int prev=ui.pins[13];
 for(int z=0;z<2200;z++){ui.clock++;uik.tick();if(ui.pins[13]&&!prev)onEdges++;prev=ui.pins[13];}
 assert(onEdges==3&&ui.writes[13]>=ledBefore+6&&ui.pins[13]==0&&ui.programs==writesBefore);
 assert(ui.text.find(u8"できた！")!=std::string::npos&&ui.text.find(u8"実行完了")!=std::string::npos);
 ui.text.clear();uiKeys("5\n");for(int z=0;z<5;z++)uik.tick();assert(ui.pins[13]==1);
 uiKeys("\x03");assert(!ui.pins[13]&&ui.text.find(u8"中断しました")!=std::string::npos);
 uiKeys("0\n");ui.text.clear();uik.run(u8"cat /home/メモ.txt");assert(ui.text==u8"こんにちは Arduino");
 ui.text.clear();uik.run(u8"cat '/home/実験 note.txt'");assert(ui.text==u8"測定結果");
 ui.text.clear();uik.run("cat /home/led.sh");assert(ui.text.find("repeat 3")!=std::string::npos);
 // Re-open a customized lesson from the menu, verify no replacement.
 uik.run("micro /home/led.sh");uiKeys("\x01" "echo customized\x13\x11");uik.run("menu");uiKeys("4\n");assert(ui.text.find("customized")!=std::string::npos);uiKeys("\x11");
 ui.text.clear();uik.run("cat /home/led.sh");assert(ui.text=="echo customized");
 // File browser navigates subdirectories, and 0 goes back up one level.
 Fake fb;uno::Kernel fbk(fb);fbk.boot();auto fbKeys=[&](const std::string& v){for(char c:v)fbk.input(c);};
 fbk.run(u8"mkdir /home/授業");fbk.run(u8"echo '学習' > /home/授業/記録.txt");
 fbKeys("menu\n7\n2\n1\n");assert(fb.text.find(u8"ファイル: /home/授業")!=std::string::npos);fbKeys("1\n");assert(fb.text.find(u8"記録.txt")!=std::string::npos&&fb.text.find(u8"学習")!=std::string::npos);
 fbKeys("\x11");fb.text.clear();fbKeys("0\n");assert(fb.text.find(u8"ファイル: /home =====")!=std::string::npos);
 // Reboot from populated flash retains guided files.
 uno::Kernel reUi(ui);reUi.boot();ui.text.clear();reUi.run(u8"cat '/home/実験 note.txt'");assert(ui.text==u8"測定結果");
 std::cout<<"PASS: Japanese beginner menu, file browser/new file, function-key editor, LED experiment and lesson save/run/cancel\n";
 // Default Arduino IDE Serial Monitor flow: every action is a line plus Enter.
 // No ANSI escape sequences or control keys required for writing or running.
 Fake plain;uno::Kernel plk(plain);plk.boot();auto plKeys=[&](const std::string& v){for(char c:v)plk.input(c);};
 assert(plain.text.find(u8"かんたんモード")!=std::string::npos);
 plain.text.clear();plKeys("\r\n");assert(plain.text.find(u8"はじめよう")!=std::string::npos);
 plKeys(u8"1\r\n1\r\n最初の行\r\n1\r\n二行目\r\n2\r\n1\r\n変更した行\r\n3\r\n2\r\n6\r\n5\r\n");
 assert(plain.text.find(u8"保存しました")!=std::string::npos);
 unsigned plainWrites=plain.programs;
 plKeys(u8"1\r\n1\r\nこれは破棄\r\n0\r\n2\r\n");assert(plain.programs==plainWrites);
 plKeys(u8"2\r\nN\r\nレポート.txt\r\n1\r\n0\r\n1\r\n\r\n5\r\n0\r\n");
 plKeys("4\r\n2\r\n2\r\nrepeat 2\r\n2\r\n4\r\n  sleep 20\r\n2\r\n6\r\n  sleep 20\r\n5\r\n");
 plKeys("5\r\n");unsigned plainOn=0;int lastLed=plain.pins[13];for(int q=0;q<200;q++){plain.clock++;plk.tick();if(plain.pins[13]&&!lastLed)plainOn++;lastLed=plain.pins[13];}
 assert(plainOn==2&&!plain.pins[13]&&plain.text.find(u8"実行完了")!=std::string::npos);
 plKeys("5\r\n");for(int q=0;q<4;q++)plk.tick();assert(plain.pins[13]);
 plKeys("0\r\n");assert(!plain.pins[13]&&plain.text.find(u8"中断しました")!=std::string::npos);
 // Failed save stays in the editor and does not discard the text.
 plKeys(u8"1\r\n1\r\n保存再試行\r\n");plain.budget=0;plKeys("5\r\n");assert(plain.text.find(u8"容量不足・書込み不可")!=std::string::npos);
 plain.budget=-1;plKeys("5\r\n");assert(plain.text.find(u8"保存しました")!=std::string::npos);
 assert(plain.text.find('\x1b')==std::string::npos);
 plKeys("0\r\n");plain.text.clear();plk.run(u8"cat /home/メモ.txt");assert(plain.text==u8"変更した行\r\n二行目\r\n保存再試行\r\n");
 plain.text.clear();plk.run(u8"cat /home/レポート.txt");assert(plain.text=="0\r\n\r\n");
 plain.text.clear();plk.run("cat /home/led.sh");assert(plain.text.find("repeat 2\r\n")!=std::string::npos);
 std::cout<<"PASS: default Serial Monitor line-only workflow (CRLF, numeric text, edit/delete/undo, save failure retry, script edit/run/0-stop); no ANSI escapes\n";
 // Script runner: bounded foreground commands, timed waits without blocking the
 // cooperative scheduler, wraparound, line-aware errors, no flash writes while running.
 Fake sf;uno::Kernel sfk(sf);sfk.boot();
 auto sfKeys=[&](const std::string& v){for(char c:v)sfk.input(c);};
 auto writeScript=[&](const std::string& path,const std::string& body){sfk.run(("micro "+path).c_str());sfKeys("\x01");sfKeys(body);sfKeys("\x13\x11");};
 auto testScript=[&](const std::string& path,const std::string& body,const std::string& expected){writeScript(path,body);sf.text.clear();unsigned before=sf.programs;sfk.run(("sh "+path).c_str());for(int q=0;q<30;q++){sf.clock++;sfk.tick();}assert(sf.text.find(expected)!=std::string::npos&&sf.programs==before);};
 writeScript("/tmp/t.sh",u8"# LED\nrepeat 2\n  gpio 13 1\nsleep 30\n  gpio 13 0\nsleep 30\nend\necho done");
 sfk.run("spawn blink 12 20");
 sf.clock=0xfffffff0u; // reset task timing by replacing job before near-wrap script
 sfk.run("kill 2");sfk.run("spawn blink 12 20");
 sf.text.clear();sfk.run("sh /tmp/t.sh");
 for(int q=0;q<4;q++){sfk.tick();}assert(sf.pins[13]==1&&!sf.pins[12]);
 sf.clock+=20;sfk.tick();assert(sf.pins[12]==1&&sf.pins[13]==1);
 sf.clock+=9;sfk.tick();assert(sf.pins[13]==1);sf.clock++;sfk.tick();assert(sf.pins[13]==0);
 for(int q=0;q<200;q++){sf.clock++;sfk.tick();}
 assert(sf.text.find("done\r\n")!=std::string::npos&&sf.text.find(u8"実行完了")!=std::string::npos);
 sfk.run("echo keep > /tmp/keep");
 testScript("/tmp/x.sh","rm /tmp/keep\necho skipped",u8"1行目");assert(sf.text.find("skipped\r\n")==std::string::npos);
 sf.text.clear();sfk.run("cat /tmp/keep");assert(sf.text=="keep\r\n");
 testScript("/tmp/x.sh","echo overwrite > /tmp/keep",u8"エラーで停止");
 sf.text.clear();sfk.run("cat /tmp/keep");assert(sf.text=="keep\r\n");
 testScript("/tmp/x.sh","sh /tmp/t.sh",u8"エラーで停止");
 testScript("/tmp/x.sh","repeat 2\nendif",u8"2行目");
 testScript("/tmp/x.sh","repeat 1\necho no end",u8"end がありません");
 testScript("/tmp/x.sh","end",u8"エラーで停止");
 testScript("/tmp/x.sh","sleep 60001",u8"エラーで停止");
 testScript("/tmp/x.sh","echo "+std::string(192,'a'),u8"長さまたは文字");
 testScript("/tmp/x.sh",u8"echo \"日本語\"\n# コメント\n\nadc 0",u8"日本語\r\n");
 writeScript("/tmp/x.sh","sleep 60000\necho should-not-run");sf.text.clear();sfk.run("sh /tmp/x.sh");sfk.tick();sfKeys("echo ignored\n");sfKeys("\x03");
 sf.clock+=60001;sfk.tick();assert(sf.text.find("should-not-run\r\n")==std::string::npos&&sf.text.find(u8"中断しました")!=std::string::npos);
 sf.text.clear();sfk.run("pwd");assert(sf.text=="/\r\n");
 std::cout<<"PASS: cooperative scripts, repeat/end, timed wait across clock wrap, Ctrl+C, command allowlist and error handling\n";


 {
 // New script features and limits.
 auto longScript=[&](const std::string& body,int ticks=200){
  writeScript("/tmp/x.sh",body);sf.text.clear();unsigned before=sf.programs;
  sfk.run("sh /tmp/x.sh");for(int z=0;z<ticks;z++){sf.clock++;sfk.tick();}
  assert(sf.programs==before);
 };
 longScript("let n = 3\nlet total = 0\nrepeat $n\nrepeat 2\nlet total = total + 1\nif total >= 4\necho $total\nelse\nif total != 1\necho low $total\nendif\nendif\nend\nend\nlet a = -2147483648\nlet b = a / 2\nlet c = b - 1\nlet d = -7 % 3\nlet e = d * -8\necho $a $b $c $d $e\nlet sample = adc 0\nlet led = 1\ngpio 13 $led\nlet read = gpio 13\necho $sample $read\nlet wait = 2\nsleep $wait\necho done");
 assert(sf.text.find("low 2\r\nlow 3\r\n4\r\n5\r\n6\r\n")!=std::string::npos);
 assert(sf.text.find("-2147483648 -1073741824 -1073741825 -1 8\r\n100 1\r\ndone\r\n")!=std::string::npos);
 assert(sf.text.find(u8"実行完了")!=std::string::npos);
 longScript("if 1 == 2\nrepeat missing\nif missing > other\nrm /tmp/keep\nlet z = 1 / 0\nendif\nend\nelse\nif 2 <= 2\nif 9 > 8\necho safe\nendif\nendif\nendif");
 assert(sf.text.find("safe\r\n")!=std::string::npos&&sf.text.find("error:")==std::string::npos);
 testScript("/tmp/x.sh","echo $total","undefined variable");
 testScript("/tmp/x.sh","let v = 2147483647 + 1","integer overflow");
 testScript("/tmp/x.sh","let v = -2147483648 / -1","integer overflow");
 testScript("/tmp/x.sh","let v = 9 % 0","division by zero");
 testScript("/tmp/x.sh","let 1x = 4","variable name");
 testScript("/tmp/x.sh","let v = adc 6","ADC channel");
 testScript("/tmp/x.sh","let v = gpio 14","digital pin");
 testScript("/tmp/x.sh","if 1 == 1\nelse\nelse","duplicate else");
 testScript("/tmp/x.sh","if 1 == 1\nend","end must match");
 testScript("/tmp/x.sh","if 1 == 1\necho yes",u8"endif がありません");
 testScript("/tmp/x.sh","repeat 1\nrepeat 1\nrepeat 1\nrepeat 1\nrepeat 1\nrepeat 1\nrepeat 1","nesting limit");
 std::string vars;for(int z=0;z<17;z++)vars+="let v"+std::to_string(z)+" = "+std::to_string(z)+"\n";
 testScript("/tmp/x.sh",vars,"variable table full");
 longScript("repeat 100\nrepeat 100\n# counted\nend\nend",10010);assert(sf.text.find("10000")!=std::string::npos);
 std::cout<<"PASS: variables, signed arithmetic, nested repeat/if/else, ADC/GPIO, argument expansion, skipped branches, capacity/overflow/step limits\n";
 Fake sensor;uno::Kernel sk(sensor);sk.boot();
 auto skeys=[&](const std::string& v){for(char c:v)sk.input(c);};
 skeys("8\n2\n");assert(sensor.text.find(u8"先に")!=std::string::npos);
 skeys("1\n0\n2\n");assert(sensor.programs==0);skeys("1\n5\n");assert(sensor.programs>0);
 unsigned saved=sensor.programs;
 for(int value:{100,800}){sensor.analogBase=value;sensor.text.clear();skeys("2\n");
  for(int z=0;z<10;z++){sk.tick();}assert(sensor.pins[13]==(value>=512));
  assert(sensor.text.find("A0: "+std::to_string(value))!=std::string::npos);
  for(int z=0;z<2800;z++){sensor.clock++;sk.tick();}
  assert(!sensor.pins[13]&&sensor.programs==saved&&sensor.text.find(u8"実行完了")!=std::string::npos);
  assert(sensor.text.find(u8"センサーと条件分岐")!=std::string::npos&&sensor.text.find('\x1b')==std::string::npos);
 }
 skeys("2\n");for(int z=0;z<10;z++){sk.tick();}assert(sensor.pins[13]);skeys("0\r\n");assert(!sensor.pins[13]&&sensor.programs==saved);
 std::cout<<"PASS: Japanese sensor lesson (line-only, ADC low/high, explicit save, stop, no ANSI/flash writes while running)\n";
 // Differential UTF-8 backward boundaries against the previous forward definition.
 auto boundaries=[](const std::string& v){
  using namespace uno::utf8;
  for(size_t p=0;p<=v.size();p++){
   size_t a=0;while(a<p){size_t q=next(v.data(),v.size(),a);if(q>p)break;a=q;}
   assert(floorBoundary(v.data(),v.size(),p)==a);
   size_t b=0;while(b<p){size_t q=next(v.data(),v.size(),b);if(q>=p)break;b=q;}
   assert(uno::utf8::prev(v.data(),v.size(),p)==b);
  }
 };
 boundaries(u8"日本語か\u3099\u0301\r\n\u3099a\U000e0100\u0301");
 std::mt19937 utfRand(3928);for(int z=0;z<1000;z++){
  std::string v;for(int i=0;i<40;i++){if(utfRand()%7==0)v+=u8"か\u3099";else v+=char(utfRand()%256);}boundaries(v);
 }
 Fake opt;uno::Kernel ok(opt);ok.boot();
 auto oc=[&](const char* c,const std::string& want){opt.text.clear();ok.run(c);assert(opt.text==want);};
 oc("echo a\\>b>/tmp/q","");oc("echo 'c d'>>/tmp/q","");oc("cat /tmp/q","a>b\r\nc d\r\n");
 oc("echo a\"b c\"d '' z","ab cd  z\r\n");
 opt.text.clear();ok.run("echo x>/tmp/q>/tmp/y");assert(opt.text.find("multiple redirects")!=std::string::npos);
 oc("cat /tmp/q","a>b\r\nc d\r\n");
 auto okeys=[&](const std::string& v){for(char c:v)ok.input(c);};
 ok.run("micro /tmp/typed");opt.text.clear();ok.beginInputBatch();okeys(u8"日本語abc");assert(opt.text.empty());ok.endInputBatch();assert(!opt.text.empty());
 okeys("\x1a");assert(opt.text.find("Undo")!=std::string::npos);okeys("\x19\x1b[H!");okeys("\x1a\x13\x11");oc("cat /tmp/typed",u8"日本語abc");
 ok.run("micro /tmp/typed");okeys("\x1b[1;5F!\x7f");unsigned prior=opt.programs;okeys("\x13\x11");assert(opt.programs==prior);
 oc("echo raw > /tmp/raw","");prior=opt.programs;ok.run("micro /tmp/raw");okeys("\x13\x11");assert(opt.programs==prior);oc("cat /tmp/raw","raw\r\n");
 std::cout<<"PASS: UTF-8 differential boundaries, in-place lexer, grouped undo, batched redraw, normalized no-op saves\n";
 // Four-page snapshot: interrupt all byte boundaries of a metadata update.
 Fake four;uno::Kernel fourk(four);fourk.boot();std::array<std::string,3> data;
 for(int f=0;f<3;f++)for(int z=0;z<5;z++){
  std::string a(174,char('a'+f));data[f]+=a+"\r\n";
  fourk.run(("echo "+a+(z?" >> ":" > ")+"/tmp/f"+std::to_string(f)).c_str());
 }
 uint8_t stable4[8192];memcpy(stable4,four.mem,sizeof(stable4));assert(stable4[4]==3&&stable4[4096+4]==3);
 for(int cut=0;cut<=8192;cut++){
  Fake disk;memcpy(disk.mem,stable4,sizeof(stable4));uno::Kernel before(disk);before.boot();disk.budget=cut;
  before.run("mv /tmp/f0 /tmp/moved");assert(!memcmp(disk.mem,stable4,4096));
  disk.budget=-1;uno::Kernel after(disk);after.boot();
  disk.text.clear();after.run("cat /tmp/f0");bool original=disk.text==data[0];if(!original)assert(disk.text.find("not a regular")!=std::string::npos);
  disk.text.clear();after.run("cat /tmp/moved");if(original)assert(disk.text.find("not a regular")!=std::string::npos);else assert(disk.text==data[0]);
  for(int f=1;f<3;f++){disk.text.clear();after.run(("cat /tmp/f"+std::to_string(f)).c_str());assert(disk.text==data[f]);}
  if(cut==8192)assert(!original);
 }
 std::cout<<"PASS: 8193 interrupted four-page rename boundaries preserve previous bank and all payloads\n";
 }
 // Incremental viewport matches forced full redraw after mixed mutations,
 // multi-line batches, Japanese, syntax, selection, history and both scroll axes.
 {
  Fake f;uno::Kernel e(f);e.boot();f.text.clear();e.run("micro /tmp/screen.py");
  Screen screen;screen.feed(f.text);f.text.clear();
  auto keys=[&](const std::string& v){for(char c:v)e.input(c);screen.feed(f.text);f.text.clear();};
  auto same=[&]{Screen fresh=screen;e.input(12);fresh.feed(f.text);f.text.clear();screen.sameEditor(fresh);screen=fresh;};
  keys("if x:\n  echo \"hello\"\n# comment\n日本語" );same();
  keys("\x1b[1;5H");keys("# ");keys("が");keys("\x1b[B\x1b[C\x7f");same();
  keys("\x1b[1;2C\x03\x18\x16\x1a\x19");same();
  keys("\x1b[1;5F");
  e.beginInputBatch();for(int i=0;i<18;i++)for(char c:std::string("\n# 日本語"))e.input(c);e.endInputBatch();screen.feed(f.text);f.text.clear();same();
  keys(std::string(100,'x'));same();keys("\x1b[1;5H\x1b[B");same();
  keys("\x1b[200~print(1)\nprint(2)\x1b[201~");same();
  std::mt19937 random(71);const char* events[]={"a","日","\n","\x7f","\x1b[A","\x1b[B","\x1b[C","\x1b[D","\x1a","\x19","\x1b[1;2C","\x03","\x18","\x16"};
  for(int i=0;i<240;i++){keys(events[random()%14]);if(i%5==0)same();}same();
  keys("\x13");same();
  std::cout<<"PASS: ANSI incremental/full viewport equivalence, 240 mixed randomized actions, UTF-8, selection and scroll\n";
 }
 // Match the streaming search against a simple independent string search.
 {
  Fake disk;uno::Kernel e(disk);e.boot();std::mt19937 random(239);std::array<std::string,16> lines;
  for(size_t i=0;i<lines.size();i++){for(int j=0;j<80;j++)lines[i]+=char('a'+random()%3);e.run(("echo "+lines[i]+(i?" >> ":" > ")+"/tmp/grep").c_str());}
  for(int trial=0;trial<160;trial++){
   std::string pattern;for(unsigned j=0,n=random()%20;j<n;j++)pattern+=char('a'+random()%3);
   std::string expected;for(size_t i=0;i<lines.size();i++)if(lines[i].find(pattern)!=std::string::npos)expected+=std::to_string(i+1)+":"+lines[i]+"\r\n";
   disk.text.clear();e.run(("grep -n \""+pattern+"\" /tmp/grep").c_str());assert(disk.text==expected);
  }
  std::cout<<"PASS: 160 streaming grep patterns against independent line-search reference\n";
 }
 // Simulate sticky block-device read failure exactly as board HAL reports it.
 // No redirect or copy can publish a truncated file; old bank remains untouched.
 {
  // Names share their first 22 bytes. A failed lookup or rename must
  // leave the current snapshot intact, including after reboot.
  Fake disk;uno::Kernel e(disk);e.boot();
  const std::string prefix="/tmp/"+std::string(22,'x');
  auto run=[&](std::string cmd){disk.text.clear();e.run(cmd.c_str());return disk.text;};
  run("echo one > "+prefix+"1");run("echo two > "+prefix+"2");
  run("mv "+prefix+"2 /tmp/日本語");e.boot();
  assert(run("cat "+prefix+"1")=="one\r\n");
  assert(run("cat /tmp/日本語")=="two\r\n");
  disk.budget=0;run("mv /tmp/日本語 "+prefix+"2");disk.budget=-1;
  assert(run("cat /tmp/日本語")=="two\r\n");
  disk.readBudget=6;unsigned writes=disk.programs;
  run("echo lost > "+prefix+"1");assert(!disk.capacity&&writes==disk.programs);
  disk.readBudget=-1;disk.capacity=8192;e.boot();
  assert(run("cat "+prefix+"1")=="one\r\n");
 }
 {
  Fake disk;uno::Kernel e(disk);e.boot();e.run("echo abcdef > /tmp/source");e.run("echo safe > /tmp/dest");
  uint8_t saved[8192];memcpy(saved,disk.mem,sizeof(saved));
  const char* commands[]={"cat /tmp/source > /tmp/dest","cp /tmp/source /tmp/copy","wc /tmp/source > /tmp/dest","grep no /tmp/source > /tmp/dest","head /tmp/source > /tmp/dest","tail /tmp/source > /tmp/dest","micro /tmp/source"};
  for(auto c:commands){
   disk.capacity=8192;disk.readBudget=-1;e.boot();disk.text.clear();disk.readBudget=2;unsigned writes=disk.programs;e.run(c);
   assert(disk.text.find("file read failed")!=std::string::npos&&disk.programs==writes&&!memcmp(saved,disk.mem,sizeof(saved)));
   disk.capacity=8192;disk.readBudget=-1;e.run("cat /tmp/dest");assert(disk.text.find("safe\r\n")!=std::string::npos);
  }
  disk.readBudget=2;e.run("echo new > /tmp/dest");assert(disk.capacity==0); // failed source during commit
  disk.capacity=8192;disk.readBudget=-1;e.boot();disk.text.clear();e.run("cat /tmp/dest");assert(disk.text=="safe\r\n");
  e.run("echo echo unsafe > /tmp/stop.sh");e.run("sh /tmp/stop.sh");disk.readBudget=1;disk.text.clear();e.tick();assert(disk.text.find("保存データを読み込めません")!=std::string::npos&&disk.text.find("unsafe")==std::string::npos);
  disk.capacity=8192;disk.readBudget=-1;e.run("cat /tmp/dest");assert(disk.text.find("safe\r\n")!=std::string::npos);
  std::cout<<"PASS: 7 read-failure routes, no partial redirect/copy, failed commit recovery and script stop\n";
 }
 // A malformed new bank with its CRC recomputed must still fail structure validation.
 {
  Fake disk;uno::Kernel e(disk);e.boot();e.run("echo old > /tmp/a");e.run("echo new > /tmp/a");
  uint8_t* bank=disk.mem+4096;bank[16]=2;uint32_t crc=~0u;int total=bank[9]+256*bank[10];
  for(int i=9;i<total;i++){if(i==15)continue;crc^=bank[i];for(int j=0;j<8;j++)crc=(crc>>1)^((0u-(crc&1u))&0xedb88320u);}
  crc=~crc;for(int j=0;j<4;j++)bank[5+j]=uint8_t(crc>>(8*j));
  e.boot();disk.text.clear();e.run("cat /tmp/a");assert(disk.text=="old\r\n");
  std::cout<<"PASS: structurally invalid bank rejected even with a valid CRC\n";
 }
 std::cout<<"PASS: full-size Japanese clipboard, oversized undo safety, streaming syntax highlighting\n";
 std::cout<<"PASS: flash transactions, 400 randomized operations, allocation failure atomicity, EEPROM protection, delta undo/redo\n";
 std::cout<<"PASS: micro selection, clipboard, undo/redo, search, autoindent, command mode, duplication, capacity, legacy snapshot\n";
 std::cout<<"Host sizeof(Kernel): "<<sizeof(uno::Kernel)<<" bytes\n";
 std::cout<<"PASS: nano editing, save/discard, cut/paste, limits, scrolling, virtual-path protection, EEPROM restore\n";
 std::cout<<"PASS: filesystem, virtual devices, scheduler, EEPROM snapshot, malformed input, bounds and clock wraparound\n";
}
