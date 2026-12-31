#include "kernel.h"
#include <cassert>
#include <iostream>
#include <string>
#include <cstring>
#include <array>
#include <random>
struct Fake:uno::HAL{
 uint32_t clock=0; std::string text; uint8_t mem[8192]; int pins[14]{}; bool reset=false; int capacity=8192; int budget=-1; unsigned erases=0,programs=0;
 Fake(){memset(mem,255,sizeof(mem));}
 uint32_t now()override{return clock;} void output(const char*s)override{text+=s;}
 void mode(int,int)override{} int digital(int p)override{return pins[p];} void digital(int p,int v)override{pins[p]=v;}
 int analog(int p)override{return 100+p;} void pwm(int p,int v)override{pins[p]=v;} void reboot()override{reset=true;}
 int storeSize()override{return capacity;} uint8_t loadByte(int p)override{return mem[p];} bool eraseBlock(int p)override{if(p<0||p%1024||p+1024>storeSize())return false;++erases;for(int i=0;i<1024;i++){if(budget==0)return false;if(budget>0)--budget;mem[p+i]=255;}return true;} bool programBlock(int p,const uint8_t* b)override{if(p<0||p%1024||p+1024>storeSize())return false;++programs;for(int i=0;i<1024;i++){if(budget==0)return false;if(budget>0)--budget;if(mem[p+i]!=255)return false;mem[p+i]=b[i];}return true;}
};
int main(){Fake h;uno::Kernel k(h);k.boot();
 auto cmd=[&](const char*s,const char*want=""){h.text.clear();k.run(s);if(h.text.find(want)==std::string::npos){std::cerr<<s<<" => "<<h.text<<" expected "<<want<<'\n';abort();}if(!*want)assert(h.text.empty());};
 cmd("ls /","etc/");cmd("mkdir /home/test");cmd("cd /home/test");cmd("pwd","/home/test");cmd("echo 'hello world' > a");cmd("echo second >> a");cmd("cat a","hello world\r\nsecond\r\n");cmd("cat a > b");cmd("cat b","hello world\r\nsecond");cmd("cat a/","error:");cmd("cd ..");cmd("rm test","directory not empty");cmd("rm /dev","protected");cmd("mkdir /proc/no","read-only");cmd("cat /proc/version","UnoOS");cmd("echo 1 >/dev/gpio13");assert(h.pins[13]==1);cmd("cat /dev/gpio13","1");cmd("cat /dev/adc0","100");cmd("echo 128 > /dev/pwm9");assert(h.pins[9]==128);cmd("spawn blink 13 100","[2]");assert(!h.pins[13]);h.clock+=100;k.tick();assert(h.pins[13]);cmd("spawn counter 50","[3]");h.clock+=50;k.tick();cmd("ps","counter");cmd("kill 2");assert(!h.pins[13]);cmd("kill 2","not found");cmd("save","saved");cmd("echo changed > /home/test/a");cmd("load","restored");cmd("cat /home/test/a","changed");uno::Kernel k2(h);h.text.clear();k2.boot();assert(h.text.find("snapshot restored")!=std::string::npos);k2.run("cat /home/test/a");assert(h.text.find("changed")!=std::string::npos);cmd("cat /home/test/a","changed");cmd("echo 'oops","unterminated");cmd("echo x >","missing redirect");cmd("echo x | cat","operator not supported");cmd("echo x > /proc/version","read-only");cmd("echo a > /tmp/foo");cmd("cat missing > /tmp/foo","not a regular");cmd("cat /tmp/foo","a");cmd("reboot","Rebooting");assert(h.reset);
 std::string big(191,'x');cmd(big.c_str(),"not found");big+='x';cmd(big.c_str(),"line too long");
 h.text.clear();for(char c:std::string("pwd\r\n"))k.input(c);assert(h.text.find("/\r\nroot@uno:/# ")!=std::string::npos);assert(h.text.find("root@uno:/# ")==h.text.rfind("root@uno:/# "));
 // Full file append must not truncate original.
 std::string s="echo "+std::string(170,'x')+" > /tmp/big";cmd(s.c_str());s="echo "+std::string(170,'y')+" >> /tmp/big";for(int i=0;i<4;i++)cmd(s.c_str());cmd(s.c_str(),"capacity exceeded");cmd("cat /tmp/big",std::string(170,'x').c_str());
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
 std::cout<<"PASS: full-size Japanese clipboard, oversized undo safety, streaming syntax highlighting\n";
 std::cout<<"PASS: flash transactions, 400 randomized operations, allocation failure atomicity, EEPROM protection, delta undo/redo\n";
 std::cout<<"PASS: micro selection, clipboard, undo/redo, search, autoindent, command mode, duplication, capacity, legacy snapshot\n";
 std::cout<<"Host sizeof(Kernel): "<<sizeof(uno::Kernel)<<" bytes\n";
 std::cout<<"PASS: nano editing, save/discard, cut/paste, limits, scrolling, virtual-path protection, EEPROM restore\n";
 std::cout<<"PASS: filesystem, virtual devices, scheduler, EEPROM snapshot, malformed input, bounds and clock wraparound\n";
}
