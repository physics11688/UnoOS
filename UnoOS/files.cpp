// The kernel on a board that has a file system of its own. The node table is a
// listing of it, read at start and again after every Python session.
#include "kernel.h"
#if UNOOS_FILES
#include <stdio.h>
#include <string.h>

namespace uno {
static const char Hostname[]="uno\n",Welcome[]="Welcome to UnoOS\n";
const char* Kernel::version(){static char b[96];snprintf(b,sizeof(b),"UnoOS 0.2.1 %s\r\n",h.board());return b;}
void Kernel::defaultText(int i,uint16_t,uint16_t n){nodes[i].length=n;}

char Kernel::fileByte(int i,size_t j) const {
 const auto& n=nodes[i];if(j>=n.length)return 0;
 if(!n.stored)return (n.length==sizeof(Hostname)-1?Hostname:Welcome)[j];
 const uint32_t base=uint32_t(j)&~uint32_t(sizeof(page)-1);
 if(pageNode!=i||pageAt!=base){
  char name[96];path(i,name,sizeof(name));
  const size_t want=n.length-base<sizeof(page)?n.length-base:sizeof(page);
  pageNode=-1;
  if(h.read(name,base,page,want)!=int(want)){readFault=true;return 0;}
  pageNode=int8_t(i);pageAt=base;
 }
 return page[j-base];
}
void Kernel::refresh(){
 char here[96],browsed[96];path(cwd,here,sizeof(here));path(browserDir,browsed,sizeof(browsed));
 pageNode=-1;readFault=false;initFS();
 struct Add final : HAL::Listing {
  Kernel& k;unsigned skipped=0;explicit Add(Kernel& kernel):k(kernel){}
  void add(const char* name,bool dir,uint32_t bytes) override {
   int p,i;char b[NameBytes];
   if(*name!='/'||!k.parentOf(name,p,b)){skipped++;return;}
   i=k.child(p,b);
   if(i<0)i=k.create(p,b,dir);
   // A real file never replaces a virtual directory such as /dev.
   if(i<0||bool(k.nodes[i].dir)!=dir){skipped++;return;}
   k.nodes[i].stored=1;k.nodes[i].length=dir?0:bytes;
  }
 } add(*this);
 writeLocked=!h.list(add);
 if(add.skipped&&add.skipped!=skipped)fmt("[ !! ] %u件のファイルは、名前が長いか数が多いため、UnoOSでは表示しません。\r\n",add.skipped);
 skipped=uint16_t(add.skipped);
 int i=resolve(here);cwd=i>=0&&nodes[i].dir?uint8_t(i):0;
 i=resolve(browsed);browserDir=i>=0&&nodes[i].dir?uint8_t(i):0;
}
bool Kernel::load(){refresh();return !writeLocked;}
bool Kernel::save(){return !writeLocked;}
void Kernel::mountAll(){
 fmt("\r\nUnoOS 0.2.1 | %s\r\n[ OK ] Cooperative scheduler\r\n",h.board());
 h.output(load()?"[ OK ] Flash filesystem + virtual devices\r\n":"[ !! ] Unknown or damaged storage; read-only (format YES erases data)\r\n");
 if(writeLocked)h.output("保存できない状態です。データを残して先生に相談してください。\r\n");
}
bool Kernel::commit(int i,const char* data,bool append){return commitBytes(i,data,strlen(data),append);}
bool Kernel::commitBytes(int i,const char* data,size_t n,bool append){
 if(writeLocked||i<0)return false;
 char name[96];path(i,name,sizeof(name));if(*name!='/')return false;
 // Text that was only built in has to be written along with what is added.
 char whole[64];
 if(append&&!nodes[i].stored&&nodes[i].length){
  size_t old=nodes[i].length;if(old+n>=sizeof(whole))return false;
  for(size_t j=0;j<old;j++)whole[j]=fileByte(i,j);
  memcpy(whole+old,data,n);data=whole;n+=old;append=false;
 }
 pageNode=-1;
 if(!h.write(name,data,n,append))return false;
 nodes[i].length=append?nodes[i].length+uint32_t(n):uint32_t(n);nodes[i].stored=1;
 return true;
}
bool Kernel::added(int i){
 char name[96];path(i,name,sizeof(name));if(*name!='/')return false;
 if(!(nodes[i].dir?h.makeDir(name):h.write(name,"",0,false)))return false;
 nodes[i].stored=1;return true;
}
bool Kernel::erased(int i){
 char name[96];path(i,name,sizeof(name));
 if(nodes[i].stored&&(*name!='/'||!h.remove(name)))return false;
 pageNode=-1;nodes[i]=Node{};return true;
}
void Kernel::memoryInfo(){
 uint32_t all=0,left=0;h.memory(all,left);
 fmt("Python heap: %lu B, free %lu B\r\nKernel object: %u B\r\n",(unsigned long)all,(unsigned long)left,(unsigned)sizeof(Kernel));
 fmt("Undo pool: %u B\r\nShared workspace: %u B\r\nPython runtime: %s\r\n",(unsigned)UndoBytes,(unsigned)sizeof(work),runtime?"attached":"not installed");
}
void Kernel::storageInfo(){
 int n=0;for(auto& x:nodes)n+=x.used!=0;
 uint32_t all=0,left=0;h.space(all,left);
 fmt("Files: %d/%d nodes; editor: %d bytes max per file\r\nStorage: %lu B, free %lu B; %s\r\n",n,Nodes,FileBytes-1,(unsigned long)all,(unsigned long)left,writeLocked?"read-only":"writable");
}
void Kernel::formatAll(){
 const bool ok=h.format();cwd=browserDir=0;refresh();
 if(ok&&!writeLocked)out("Formatted\r\n");else{writeLocked=true;error("format failed; reboot required");}
}
}
#endif
