#include "kernel.h"
#include <string.h>
#include <stdio.h>
#include <new>
namespace uno {
namespace {
constexpr size_t Width=60, Height=12;
enum Syntax { Plain, Shell, CLike, Python, Json, Ini };
Syntax syntax(const char* f){const char* e=strrchr(f,'.');if(!e)return Plain;if(!strcmp(e,".sh"))return Shell;if(!strcmp(e,".c")||!strcmp(e,".cpp")||!strcmp(e,".h")||!strcmp(e,".ino"))return CLike;if(!strcmp(e,".py"))return Python;if(!strcmp(e,".json"))return Json;if(!strcmp(e,".ini")||!strcmp(e,".conf"))return Ini;return Plain;}
bool word(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_';}
// Scan one token at a time; no file-sized color array on the stack.
uint8_t colorToken(const char* s,size_t n,size_t i,Syntax lang,size_t& end){
 if(lang==Plain){end=n;return 0;}
 const char* keywords=" if else elif fi for while do done then case esac function return int char bool void float double const static struct class public private include define def import from as in try except finally with pass break continue true false null True False None echo sleep exit export local ";
 size_t j=i+1;uint8_t color=0;char c=s[i];
 if(((lang==Shell||lang==Python||lang==Ini)&&c=='#')||(lang==Ini&&c==';')||(lang==CLike&&c=='/'&&j<n&&s[j]=='/')){j=n;color=1;}
 else if(c=='"'||c=='\''){while(j<n){if(s[j]=='\\'&&j+1<n){j+=2;continue;}if(s[j++]==c)break;}color=2;}
 else if(word(c)){while(j<n&&word(s[j]))++j;if(c>='0'&&c<='9')color=3;else if(j-i<30){char token[32];token[0]=' ';memcpy(token+1,s+i,j-i);token[j-i+1]=' ';token[j-i+2]=0;if(strstr(keywords,token))color=4;}}
 end=j;return color;
}
const char* ansi(uint8_t color){switch(color){case 1:return "\x1b[32m";case 2:return "\x1b[33m";case 3:return "\x1b[36m";case 4:return "\x1b[35m";default:return "\x1b[0m";}}
}
size_t Kernel::editStart(size_t p) const {while(p&&ed.data[p-1]!='\n')--p;return p;}
size_t Kernel::editEnd(size_t p) const {while(p<ed.size&&ed.data[p]!='\n')++p;return p;}
void Kernel::editReset(){ed.~Editor();new (&ed) Editor();}
void Kernel::editOpen(const char* file,bool nano){
 int p;char name[NameBytes];if(!parentOf(file,p,name)||p==child(0,"dev")||p==child(0,"proc")||p==child(0,"bin")){error("invalid or read-only editor path");return;}
 int n=child(p,name);if(n>=0&&nodes[n].dir){error("is a directory");return;}
 editReset();ed.nano=nano;strcpy(pathBuf,file);
 if(n>=0){for(size_t i=0;fileByte(n,i);++i){unsigned char c=fileByte(n,i);if(c=='\r'&&fileByte(n,i+1)=='\n')continue;if(c=='\t'){if(ed.size+4>=FileBytes){error("expanded tabs exceed file capacity");return;}memcpy(ed.data+ed.size,"    ",4);ed.size+=4;}else {if(ed.size+1>=FileBytes){error("expanded text exceeds file capacity");return;}ed.data[ed.size++]=char(c);}}ed.data[ed.size]=0;if(!utf8::valid(ed.data,ed.size,true)||strchr(ed.data,'\r')){error("invalid UTF-8 or unsupported control character");return;}}
 ed.savedNode=n;ed.active=true;h.output("\x1b[2J\x1b[H");editDraw(n<0?"New file":"File opened");
}
void Kernel::editDraw(const char* status){
 size_t row=0,col=utf8::cells(ed.data,editStart(ed.pos),ed.pos);for(size_t i=0;i<ed.pos;++i)if(ed.data[i]=='\n')++row;
 if(row<ed.top)ed.top=row;
 if(row>=ed.top+Height)ed.top=row-Height+1;
 if(col<ed.left)ed.left=col;
 if(col>=ed.left+Width)ed.left=col-Width+1;
 h.output("\x1b[?25l\x1b[H\x1b[7m\x1b[2K");fmt(" UnoOS %s  ",ed.nano?"nano":"micro");char title[96];size_t titleLen=utf8::atCell(pathBuf,0,strlen(pathBuf),43);memcpy(title,pathBuf,titleLen);title[titleLen]=0;fmt("%s%s",title,ed.dirty?" *":"");h.output("\x1b[0m\r\n");
 size_t p=0,r=0;while(r<ed.top&&p<ed.size){if(ed.data[p++]=='\n')++r;}bool exists=r==ed.top;
 size_t lo=ed.pos<ed.anchor?ed.pos:ed.anchor,hi=ed.pos>ed.anchor?ed.pos:ed.anchor;
 for(size_t i=0;i<Height;++i){h.output("\x1b[2K");if(exists){if(!ed.nano)fmt("\x1b[90m%3u \x1b[0m",unsigned(ed.top+i+1));size_t end=editEnd(p);if(utf8::cells(ed.data,p,end)>ed.left){Syntax lang=ed.nano?Plain:syntax(pathBuf);size_t tokenEnd=0;uint8_t color=0;
      size_t j=p,cell=0;int lastColor=-1;bool lastSel=false;while(j<end){while(tokenEnd<=j-p)color=colorToken(ed.data+p,end-p,tokenEnd,lang,tokenEnd);size_t k=utf8::next(ed.data,end,j),w=utf8::cells(ed.data,j,k);if(cell+w>ed.left+Width)break;if(cell>=ed.left){bool sel=ed.selecting&&j>=lo&&j<hi;if(lastColor!=color||lastSel!=sel){h.output(ansi(color));if(sel)h.output("\x1b[7m");lastColor=color;lastSel=sel;}for(size_t z=j;z<k;){unsigned bytes=utf8::length((unsigned char)ed.data[z]);if(!bytes)bytes=1;char b[5];memcpy(b,ed.data+z,bytes);b[bytes]=0;h.output(b);z+=bytes;}}else if(cell+w>ed.left)h.output(" ");cell+=w;j=k;}h.output("\x1b[0m");}if(end<ed.size)p=end+1;else exists=false;}h.output("\r\n");}
 h.output("\x1b[2K\x1b[7m");fmt(" %s  Ln %u, Col %u | %u/%u B ",ed.dirty?"Modified":"UTF-8 LF",unsigned(row+1),unsigned(col+1),unsigned(ed.size),unsigned(FileBytes-1));if(ed.undoLost)h.output("Undo limit ");h.output("\x1b[0m\r\n\x1b[2K");
 if(ed.confirm)h.output("Save changes? Y Yes / N No / C Cancel");else if(ed.mode)fmt("%s: %s",ed.mode==1?"Find":ed.mode==3?"Go to line":"Command",ed.query);else if(*status)fmt("%.68s",status);else if(ed.nano)h.output("^O Save  ^X Exit  ^K Cut Line  ^U Paste");else h.output("^S Save  ^Q Quit  ^F Find  ^G Line  ^Z Undo  ^Y Redo");
 h.output("\r\n\x1b[2K");if(!ed.nano)h.output("^A All  ^C Copy  ^X Cut  ^V Paste  Shift+Arrows Select");else h.output("Arrows Move   Home/End   Del/Backspace");
 if(ed.mode)fmt("\x1b[15;%uH\x1b[?25h",unsigned((ed.mode==1?7:ed.mode==3?13:10)+utf8::cells(ed.query,0,ed.queryLen)));else fmt("\x1b[%u;%uH\x1b[?25h",unsigned(row-ed.top+2),unsigned(col-ed.left+(ed.nano?1:5)));
}
// Undo stores only the replaced bytes, not a full text snapshot per keystroke.
bool Kernel::editRecord(size_t a,size_t b,const char* t,size_t n,size_t cursor){
 if(ed.historyIndex<ed.historySize){ed.undoUsed=ed.history[ed.historyIndex].offset;ed.historySize=ed.historyIndex;}
 size_t bytes=b-a+n;
 // An edit larger than the entire history budget must never overflow it.
 // Keep the edit, explicitly mark the discontinuity, and clear stale history.
 if(bytes>UndoBytes){ed.historySize=ed.historyIndex=0;ed.undoUsed=0;ed.undoLost=true;return false;}
 while(ed.historySize&&(ed.historySize==UndoSteps||ed.undoUsed+bytes>UndoBytes)){
  size_t drop=ed.history[0].removed+ed.history[0].inserted;
  memmove(ed.undo,ed.undo+drop,ed.undoUsed-drop);ed.undoUsed-=drop;
  for(unsigned i=1;i<ed.historySize;i++){ed.history[i-1]=ed.history[i];ed.history[i-1].offset-=drop;}
  --ed.historySize;--ed.historyIndex;
 }
 auto& h=ed.history[ed.historySize++];h.offset=ed.undoUsed;h.at=a;h.removed=b-a;h.inserted=n;h.before=ed.pos;h.after=cursor;
 memcpy(ed.undo+ed.undoUsed,ed.data+a,b-a);if(n)memcpy(ed.undo+ed.undoUsed+b-a,t,n);ed.undoUsed+=bytes;ed.historyIndex=ed.historySize;return true;
}
// Compare normalized text directly against flash, without a RAM copy.
void Kernel::editDirty(){size_t i=0;int n=ed.savedNode;
 if(n>=0)for(size_t j=0;j<nodes[n].length;j++){char c=fileByte(n,j);if(c=='\r'&&fileByte(n,j+1)=='\n')continue;if(c=='\t'){for(int k=0;k<4;k++){if(i>=ed.size||ed.data[i++]!=' '){ed.dirty=true;return;}}}else if(i>=ed.size||ed.data[i++]!=c){ed.dirty=true;return;}}
 ed.dirty=i!=ed.size;
}
void Kernel::editUndo(bool redo){
 if((redo&&ed.historyIndex>=ed.historySize)||(!redo&&!ed.historyIndex)){editDraw(redo?"No more redo":ed.undoLost?"Undo limit reached; older edits unavailable":"No more undo");return;}
 auto& h=ed.history[redo?ed.historyIndex++:--ed.historyIndex];size_t a=h.at,old=redo?h.removed:h.inserted,n=redo?h.inserted:h.removed;
 memmove(ed.data+a+n,ed.data+a+old,ed.size-a-old+1);memcpy(ed.data+a,ed.undo+h.offset+(redo?h.removed:0),n);ed.size=ed.size-old+n;ed.pos=redo?h.after:h.before;ed.selecting=false;editDirty();editDraw(redo?"Redo":"Undo");
}
bool Kernel::editReplace(size_t a,size_t b,const char* t,size_t n,size_t cursor){
 if(a>b||b>ed.size||n>FileBytes-1-(ed.size-(b-a))){editDraw("File full; edit not made");return false;}
 if(a==b&&!n){ed.selecting=false;return true;}
 bool recorded=editRecord(a,b,t,n,cursor);
 memmove(ed.data+a+n,ed.data+b,ed.size-b+1);if(n)memcpy(ed.data+a,t,n);ed.size=ed.size-(b-a)+n;ed.pos=utf8::ceilBoundary(ed.data,ed.size,cursor<=ed.size?cursor:ed.size);if(recorded)ed.history[ed.historyIndex-1].after=ed.pos;ed.selecting=false;editDirty();return true;
}
bool Kernel::editInsert(const char* t,size_t n){size_t a=ed.pos,b=ed.pos;if(ed.selecting){a=ed.anchor<ed.pos?ed.anchor:ed.pos;b=ed.anchor>ed.pos?ed.anchor:ed.pos;}return editReplace(a,b,t,n,a+n);}
bool Kernel::editSave(){
 int p;char name[NameBytes];if(!parentOf(pathBuf,p,name)){editDraw("Invalid path; not saved");return false;}int n=child(p,name);bool fresh=n<0;if(fresh){n=create(p,name,false);if(n<0){editDraw("Filesystem full; not saved");return false;}}if(nodes[n].dir){editDraw("Is a directory; not saved");return false;}
 if(!setFile(n,ed.data,false)){if(fresh)nodes[n]=Node{};editDraw("Flash full, locked or write failed; not saved");return false;}ed.savedNode=n;ed.dirty=false;editDraw("Written to FlashFS (persistent)");return true;
}
void Kernel::editClose(){ed.active=false;h.output("\x1b[0m\x1b[?25h\x1b[2J\x1b[H");prompt();}
void Kernel::editFind(){
 if(!ed.queryLen){editDraw("Empty search");return;}size_t start=ed.pos;if(ed.selecting&&ed.anchor>start)start=ed.anchor;
 const char* match=strstr(ed.data+start,ed.query);if(!match&&start)match=strstr(ed.data,ed.query);if(!match){editDraw("Not found");return;}size_t offset=size_t(match-ed.data);ed.anchor=utf8::floorBoundary(ed.data,ed.size,offset);ed.pos=utf8::ceilBoundary(ed.data,ed.size,offset+ed.queryLen);ed.selecting=true;editDraw("Match selected; Ctrl+N next");
}
void Kernel::editInput(char c){
 unsigned char u=c;if(u<32||u==127)ed.utf.reset();if(c=='\n'&&ed.cr){ed.cr=false;return;}ed.cr=c=='\r';
 auto quit=[&]{if(ed.dirty){ed.confirm=true;editDraw();}else editClose();};
 if(ed.confirm){if(c=='y'||c=='Y'){ed.confirm=false;if(editSave())editClose();}else if(c=='n'||c=='N')editClose();else if(c=='c'||c=='C'||c==3||c==27){ed.confirm=false;editDraw("Exit cancelled");}return;}
 if(ed.mode){if(c==27||c==3){ed.mode=0;editDraw("Cancelled");return;}if(c=='\r'||c=='\n'){int mode=ed.mode;ed.mode=0;if(mode==1)editFind();else if(mode==3){
   unsigned row=0;bool valid=ed.queryLen>0;for(size_t i=0;i<ed.queryLen;i++){char digit=ed.query[i];if(digit<'0'||digit>'9'||row>FileBytes){valid=false;break;}row=row*10+unsigned(digit-'0');}
   ed.queryLen=0;ed.query[0]=0;if(!valid||!row||row>FileBytes){editDraw("Enter a valid line number");return;}
   size_t p=0;while(row>1&&p<ed.size){if(ed.data[p++]=='\n')row--;}
   if(row>1){editDraw("Line not found");return;}ed.pos=p;ed.selecting=false;ed.goalCol=0xffff;editDraw("Line selected");
  }else {bool save=!strcmp(ed.query,"save"),exit=!strcmp(ed.query,"quit"),help=!strcmp(ed.query,"help");ed.query[0]=0;ed.queryLen=0;if(save)editSave();else if(exit)quit();else if(help)editDraw("Commands: save, quit, help");else editDraw("Unknown editor command");}return;}if(c==8||c==127){if(ed.queryLen){ed.queryLen=utf8::prev(ed.query,ed.queryLen,ed.queryLen);ed.query[ed.queryLen]=0;}}else if(u>=32){int result=ed.utf.feed(c);if(result==0)return;if(result==1){size_t n=strlen(ed.utf.buf);if(ed.queryLen+n<sizeof(ed.query)&&utf8::cells(ed.query,0,ed.queryLen)+utf8::cells(ed.utf.buf,0,n)<=(ed.mode==3?48u:54u)){memcpy(ed.query+ed.queryLen,ed.utf.buf,n+1);ed.queryLen+=n;}}}editDraw();return;}
 if(c==27){ed.esc=1;ed.seqLen=0;return;}
 if(ed.esc==1){ed.esc=(c=='['||c=='O')?2:0;return;}
 if(ed.esc==2){if(u>=0x40&&u<=0x7e){ed.esc=0;ed.seq[ed.seqLen]=0;size_t a=editStart(ed.pos),b=editEnd(ed.pos),col=utf8::cells(ed.data,a,ed.pos);
   bool shift=!strcmp(ed.seq,"1;2")||!strcmp(ed.seq,"2");
   bool document=!strcmp(ed.seq,"1;5")&&(c=='H'||c=='F');
   bool vertical=(c=='A'||c=='B')&&(!ed.seqLen||shift);
   if(vertical){if(ed.goalCol==0xffff)ed.goalCol=col;col=ed.goalCol;}else ed.goalCol=0xffff;
   if(document){ed.pos=c=='H'?0:ed.size;ed.selecting=false;editDraw();return;}
   bool move=(c=='A'||c=='B'||c=='C'||c=='D'||c=='H'||c=='F')&&(!ed.seqLen||shift);
   if(move){if(shift&&!ed.selecting){ed.anchor=ed.pos;ed.selecting=true;}if(!shift)ed.selecting=false;switch(c){case 'A':if(a){size_t q=editStart(a-1);ed.pos=utf8::atCell(ed.data,q,a-1,col);}break;case 'B':if(b<ed.size){size_t q=b+1;ed.pos=utf8::atCell(ed.data,q,editEnd(q),col);}break;case 'C':if(ed.pos<ed.size)ed.pos=utf8::next(ed.data,ed.size,ed.pos);break;case 'D':if(ed.pos)ed.pos=utf8::prev(ed.data,ed.size,ed.pos);break;case 'H':ed.pos=a;break;case 'F':ed.pos=b;break;default:break;}}
   else if(c=='~'){if(!strcmp(ed.seq,"3")){if(ed.selecting)editInsert("",0);else if(ed.pos<ed.size)editReplace(ed.pos,utf8::next(ed.data,ed.size,ed.pos),"",0,ed.pos);}else if(!strcmp(ed.seq,"1")||!strcmp(ed.seq,"7")){ed.pos=a;ed.selecting=false;}else if(!strcmp(ed.seq,"4")||!strcmp(ed.seq,"8")){ed.pos=b;ed.selecting=false;}else if(!strcmp(ed.seq,"5")||!strcmp(ed.seq,"6")){ed.selecting=false;for(size_t j=0;j<Height;++j){a=editStart(ed.pos);b=editEnd(ed.pos);if(ed.seq[0]=='5'&&a)ed.pos=editStart(a-1);else if(ed.seq[0]=='6'&&b<ed.size)ed.pos=b+1;}}}
   editDraw();return;}
  if(u>=0x20&&u<=0x3f&&ed.seqLen+1<sizeof(ed.seq)){ed.seq[ed.seqLen++]=c;return;}ed.esc=0;return;}
 ed.goalCol=0xffff;
 if(c==12){editDraw();return;}
 if((ed.nano&&c==15)||(!ed.nano&&c==19)){editSave();return;}
 if((ed.nano&&c==24)||(!ed.nano&&c==17)){quit();return;}
 if(ed.nano&&c==11){size_t a=editStart(ed.pos),b=editEnd(ed.pos);if(b<ed.size)++b;ed.cutSize=b-a;if(ed.cutSize){memcpy(ed.cut,ed.data+a,ed.cutSize);editReplace(a,b,"",0,a);}editDraw("Line cut");return;}
 if((ed.nano&&c==21)||(!ed.nano&&c==22)){if(ed.cutSize&&editInsert(ed.cut,ed.cutSize))editDraw("Pasted");return;}
 if(!ed.nano){if(c==1){ed.anchor=0;ed.pos=ed.size;ed.selecting=true;editDraw();return;}if(c==3||c==24){size_t a=ed.pos,b=ed.pos;if(ed.selecting){a=ed.anchor<ed.pos?ed.anchor:ed.pos;b=ed.anchor>ed.pos?ed.anchor:ed.pos;}else{a=editStart(ed.pos);b=editEnd(ed.pos);if(b<ed.size)++b;}ed.cutSize=b-a;memcpy(ed.cut,ed.data+a,ed.cutSize);if(c==24&&ed.cutSize)editReplace(a,b,"",0,a);editDraw(c==24?"Cut":"Copied to editor clipboard");return;}
  if(c==26||c==25){editUndo(c==25);return;}if(c==6||c==5||c==7){ed.mode=c==6?1:c==7?3:2;ed.queryLen=0;ed.query[0]=0;editDraw();return;}if(c==14){editFind();return;}
  if(c==4){size_t a=editStart(ed.pos),b=editEnd(ed.pos);char buf[FileBytes];size_t n=b-a;memcpy(buf,ed.data+a,n);if(b<ed.size){buf[n++]='\n';++b;}else{memmove(buf+1,buf,n);buf[0]='\n';++n;}if(editReplace(b,b,buf,n,b+n))editDraw("Line duplicated");return;}
 }
 if(c==8||c==127){if(ed.selecting)editInsert("",0);else if(ed.pos){size_t p=utf8::prev(ed.data,ed.size,ed.pos);editReplace(p,ed.pos,"",0,p);};editDraw();return;}
 if(c=='\r'||c=='\n'){char buf[FileBytes];buf[0]='\n';size_t n=1;if(!ed.nano){size_t p=editStart(ed.pos);while(p<ed.pos&&ed.data[p]==' '&&n<sizeof(buf))buf[n++]=ed.data[p++];}if(editInsert(buf,n))editDraw();return;}
 if(c=='\t'){if(editInsert("    ",4))editDraw();return;}
 if(u>=32){int result=ed.utf.feed(c);if(result==1){if(editInsert(ed.utf.buf,strlen(ed.utf.buf)))editDraw();}else if(result<0)editDraw("Invalid UTF-8 input ignored");}
}
}
