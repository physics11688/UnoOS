#include "kernel.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

struct Meter : uno::HAL {
 uint8_t mem[8192]; int pins[14]{}; int cache=-1;
 unsigned reads=0,cacheMisses=0,calls=0,bytes=0,erases=0,programs=0;
 Meter(){memset(mem,255,sizeof(mem));}
 void clear(){reads=cacheMisses=calls=bytes=erases=programs=0;cache=-1;}
 uint32_t now() override{return 0;} void output(const char* s)override{calls++;bytes+=strlen(s);}
 void mode(int,int)override{} int digital(int p)override{return pins[p];}
 void digital(int p,int v)override{pins[p]=v;} int analog(int)override{return 512;}
 void pwm(int p,int v)override{pins[p]=v;}void reboot()override{}
 int storeSize()override{return sizeof(mem);}
 uint8_t loadByte(int p)override{assert(p>=0&&p<storeSize());reads++;if((p&~31)!=cache){cache=p&~31;cacheMisses++;}return mem[p];}
 bool eraseBlock(int p)override{assert(p>=0&&p%1024==0&&p+1024<=storeSize());erases++;cache=-1;memset(mem+p,255,1024);return true;}
 bool programBlock(int p,const uint8_t*data)override{assert(p>=0&&p%1024==0&&p+1024<=storeSize());programs++;cache=-1;for(int i=0;i<1024;i++){if(mem[p+i]!=255)return false;mem[p+i]=data[i];}return true;}
 void show(const char* label)const{std::printf("%-18s reads=%u cache32=%u calls=%u bytes=%u erase=%u program=%u\n",label,reads,cacheMisses,calls,bytes,erases,programs);}
};
int main(){
 Meter m;uno::Kernel k(m);k.boot();
 std::printf("Kernel=%zu Node=%zu Task=%zu\n",sizeof(k),sizeof(uno::Node),sizeof(uno::Task));
 for(int f=0;f<3;f++)for(int j=0;j<5;j++){
  auto s="echo "+std::string(174,char('a'+f))+(j?" >> ":" > ")+"/tmp/f"+std::to_string(f);
  assert(s.size()<uno::LineBytes);k.run(s.c_str());
 }
 m.clear();k.run("mv /tmp/f0 /tmp/new");m.show("commit-4pages");assert(m.programs==4);
 // FNV-1a over physical flash image: format compatibility with the baseline.
 uint32_t hash=2166136261u;for(auto b:m.mem)hash=(hash^b)*16777619u;std::printf("flash-image=%08lx\n",(unsigned long)hash);
 m.clear();k.boot();m.show("boot-2banks");
 m.clear();k.run("cat /tmp/new");m.show("cat-875B");assert(m.bytes==880);
 m.clear();k.run("micro /tmp/new");m.show("open-875B");for(char c:std::string("\x1b[1;5F"))k.input(c);
 m.clear();for(int i=0;i<80;i++)k.input('x');m.show("edit-80-unbatched");
 k.input(17);k.input('n');
 k.run("micro /tmp/new");for(char c:std::string("\x1b[1;5F"))k.input(c);
 m.clear();
 for(int i=0;i<80;){
#ifdef UNOOS_BENCH_BATCH
  k.beginInputBatch();
#endif
  for(int j=0;j<32&&i<80;j++,i++)k.input('x');
#ifdef UNOOS_BENCH_BATCH
  k.endInputBatch();
#endif
 }
 m.show("edit-80-paste");
 k.input(17);k.input('n');
 m.clear();k.run("grep aaaaaaaaaaaaaaaaaaaaaaaaaaaaaab /tmp/new");m.show("grep-miss-875B");assert(m.bytes==0);
 k.run("micro /tmp/short.py");for(char c:std::string("# Arduino\nprint(1)\n# 日本語\n"))k.input(c);
 m.clear();for(int i=0;i<40;i++)k.input('x');m.show("edit-40-visible");
}
