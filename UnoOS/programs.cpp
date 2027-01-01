// Programs too long for the shared workspace. Their text lies in blocks of the
// Flash that the firmware leaves free, where the interpreter reads it directly.
// The file system only notes the first block, the length and a checksum.
#include "kernel.h"
#include <string.h>

namespace uno {
#if !UNOOS_FILES
namespace {
constexpr size_t blocksOf(size_t bytes){return (bytes+AreaBlock-1)/AreaBlock;}
}
bool Kernel::isLong(int i) const {return nodes[i].used&&nodes[i].offset>=LongMark&&nodes[i].offset<0xfffe;}
size_t Kernel::storedBytes(int i) const {return isLong(i)?size_t(LongNote):nodes[i].length;}
const char* Kernel::longText(int i) const {return h.area((nodes[i].offset&(AreaBlocks-1))*AreaBlock);}
bool Kernel::longFits(size_t first,size_t length) const {
 // One byte more: the text ends with NUL.
 return length&&length<size_t(LongBytes)&&int(first)>=h.areaFirst()&&first+blocksOf(length+1)<=size_t(AreaBlocks);
}
uint32_t Kernel::blocksInUse() const {
 uint32_t mask=0;
 for(int i=1;i<Nodes;i++)if(isLong(i))for(size_t b=nodes[i].offset&(AreaBlocks-1),n=blocksOf(nodes[i].length+1);n--;b++)mask|=1u<<b;
 return mask;
}
size_t Kernel::longCapacity() const {return h.areaFirst()<AreaBlocks?size_t(LongBytes):0;}
void Kernel::longBegin(){
 // Sending the same program again costs no write: compare it with the last one.
 upload.same=upload.last!=0;upload.first=upload.last;upload.size=0;
}
bool Kernel::longBase(const char*& text,size_t& length){
 if(!runtimeActive||!longCapacity())return false;
 if(!upload.last){
  // After a start: what was saved is most likely what is worked on.
  int p,i=-1;char b[NameBytes];if(parentOf("/home/main.py",p,b))i=child(p,b);
  if(i<0||!isLong(i))for(i=1;i<Nodes&&!isLong(i);)i++;
  if(i>=Nodes)return false;
  upload.last=uint8_t(nodes[i].offset&(AreaBlocks-1));upload.length=nodes[i].length;
  upload.lastSize=uint16_t((upload.length/LongUnit+1)*LongUnit);
 }
 text=h.area(upload.last*AreaBlock);length=upload.length;return true;
}
void Kernel::longKeep(bool on){
 upload.keep=0;
 if(on&&upload.last)for(size_t b=upload.last,n=blocksOf(upload.lastSize);n--;b++)upload.keep|=1u<<b;
}
bool Kernel::longForget(){
 const bool room=(upload.keep&~blocksInUse())!=0;upload.keep=0;upload.last=0;return room;
}
bool Kernel::areaWrite(size_t at,const char* p,size_t n){
 while(n){
  if(at%AreaBlock==0&&!h.areaErase(int(at)))return false;
  size_t part=AreaBlock-at%AreaBlock;if(part>n)part=n;
  if(!h.areaWrite(int(at),p,part)||memcmp(h.area(int(at)),p,part))return false;
  at+=part;p+=part;n-=part;
 }
 return true;
}
// Find room for the text so far and n bytes more, and copy it there. Each new
// program starts behind the previous one, which spreads the wear of the Flash.
FileResult Kernel::longMove(size_t n){
 const size_t kept=blocksOf(upload.size),need=blocksOf(upload.size+n),from=upload.first;
 const uint32_t taken=blocksInUse()|upload.keep;const size_t low=size_t(h.areaFirst());
 size_t to=AreaBlocks;
 if(!upload.next)upload.next=uint8_t(low+h.now()%(AreaBlocks-low)); // not the same place after every start
 for(size_t k=0;k<AreaBlocks-low&&to==AreaBlocks;k++){
  size_t s=(upload.next>low?upload.next-low:0)+k;s=low+s%(AreaBlocks-low);
  // Blocks are copied in ascending order, so only a later place must not overlap.
  if(s+need>AreaBlocks||(kept&&s>=from&&s<from+kept))continue;
  bool free=true;for(size_t b=s;b<s+need;b++)if(taken>>b&1)free=false;
  if(free)to=s;
 }
 return to==AreaBlocks?FileResult::NoSpace:longCopy(to);
}
// Move the text so far. The places may overlap: its last block goes first if it
// moves up, its first one if it moves down.
FileResult Kernel::longCopy(size_t to){
 const size_t from=upload.first,blocks=blocksOf(upload.size);
 char part[64];upload.last=0;
 for(size_t k=0;k<blocks;k++){
  const size_t b=to>from?blocks-1-k:k;
  for(size_t at=b*AreaBlock;at<(b+1)*AreaBlock&&at<upload.size;at+=sizeof(part)){
   memcpy(part,h.area(int(from*AreaBlock+at)),sizeof(part));
   if(!areaWrite(to*AreaBlock+at,part,sizeof(part)))return FileResult::IoError;
  }
 }
 upload.first=uint8_t(to);upload.same=false;return FileResult::Ok;
}
// A large program in the middle would leave no room for its next version on either
// side, so it goes to an end of the area.
FileResult Kernel::longAside(){
 const size_t n=blocksOf(upload.size),low=size_t(h.areaFirst()),high=AreaBlocks-n;
 if(upload.same||3*n<=AreaBlocks-low||upload.first==low||upload.first==high)return FileResult::Ok;
 const uint32_t taken=blocksInUse(),mask=(1u<<n)-1;
 if(!(taken&mask<<low))return longCopy(low);
 if(!(taken&mask<<high))return longCopy(high);
 return FileResult::Ok;
}
FileResult Kernel::longAdd(const char* p,size_t n){
 if(!runtimeActive)return FileResult::Busy;
 if(n%LongUnit||!longCapacity())return FileResult::InvalidPath;
 if(upload.size+n>=size_t(LongBytes))return FileResult::TooLarge;
 return longWrite(p,n);
}
FileResult Kernel::longWrite(const char* p,size_t n){
 if(upload.same&&upload.size+n<=blocksOf(upload.lastSize)*AreaBlock&&!memcmp(h.area(upload.first*AreaBlock+upload.size),p,n)){upload.size+=uint16_t(n);return FileResult::Ok;}
 const size_t end=upload.first+blocksOf(upload.size+n);
 bool move=upload.same||!upload.size||end>size_t(AreaBlocks);
 if(!move){const uint32_t taken=blocksInUse()|upload.keep;for(size_t b=upload.first;b<end;b++)if(taken>>b&1)move=true;}
 if(move){FileResult r=longMove(n);if(r!=FileResult::Ok)return r;}
 upload.last=0;
 if(!areaWrite(upload.first*AreaBlock+upload.size,p,n))return FileResult::IoError;
 upload.size+=uint16_t(n);return FileResult::Ok;
}
FileResult Kernel::longEnd(const char* p,size_t n,const char*& text,size_t& length){
 text=nullptr;length=0;
 const size_t whole=n/LongUnit*LongUnit,total=upload.size+n;
 if(whole){FileResult r=longAdd(p,whole);if(r!=FileResult::Ok)return r;}
 if(total>=size_t(LongBytes))return FileResult::TooLarge;
 // The rest is filled with NUL bytes, at least one.
 char rest[LongUnit]{};memcpy(rest,p+whole,n-whole);
 FileResult r=longWrite(rest,sizeof(rest));if(r==FileResult::Ok)r=longAside();
 if(r!=FileResult::Ok)return r;
 upload.last=upload.first;upload.lastSize=upload.size;upload.length=uint16_t(total);
 upload.next=uint8_t(upload.first+blocksOf(upload.size));
 text=h.area(upload.first*AreaBlock);length=total;return FileResult::Ok;
}
// Give the program that was just finished a name.
FileResult Kernel::longSave(const char* path){
 if(!runtimeActive)return FileResult::Busy;
 if(!upload.last||!upload.length)return FileResult::InvalidText;
 int p;char b[NameBytes];if(!path||!parentOf(path,p,b))return FileResult::InvalidPath;
 if(writeLocked||p==child(0,"dev")||p==child(0,"proc")||p==child(0,"bin"))return FileResult::ReadOnly;
 int i=child(p,b);if(i>=0&&nodes[i].dir)return FileResult::Directory;
 if(i>=0&&nodes[i].offset==(LongMark|upload.last)&&nodes[i].length==upload.length)return FileResult::Ok;
 const bool fresh=i<0;if(fresh)i=create(p,b,false);
 if(i<0)return FileResult::NoNodes;
 const Node old=nodes[i];
 nodes[i].offset=uint16_t(LongMark|upload.last);nodes[i].length=upload.length;
 if(commit())return FileResult::Ok;
 nodes[i]=fresh?Node{}:old;return FileResult::IoError;
}
#endif
}
