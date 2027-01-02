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
 const char* keywords=" if else elif fi for while do done then case esac function return int char bool void float double const static struct class public private include define def import from as in try except finally with pass break continue true false null True False None echo sleep repeat end let endif gpio adc pwm exit export local ";
 size_t j=i+1;uint8_t color=0;char c=s[i];
 if(((lang==Shell||lang==Python||lang==Ini)&&c=='#')||(lang==Ini&&c==';')||(lang==CLike&&c=='/'&&j<n&&s[j]=='/')){j=n;color=1;}
 else if(c=='"'||c=='\''){while(j<n){if(s[j]=='\\'&&j+1<n){j+=2;continue;}if(s[j++]==c)break;}color=2;}
 else if(word(c)){while(j<n&&word(s[j]))++j;if(c>='0'&&c<='9')color=3;else if(j-i<30){char token[32];token[0]=' ';memcpy(token+1,s+i,j-i);token[j-i+1]=' ';token[j-i+2]=0;if(strstr(keywords,token))color=4;}}
 end=j;return color;
}
#ifndef UNO_STATUS
#define UNO_STATUS(text) text
#endif
const char* jaStatus(const char* s,char (&decoded)[256]){
 (void)decoded;
 static const struct {const char* en;const char* ja;} messages[]={
  {"New file",UNO_STATUS("新しいファイルです。文字を入力して保存しましょう。")},
  {"File opened",UNO_STATUS("ファイルを開きました。自由に編集できます。")},
  {"Starter program",UNO_STATUS("数字を変えてみよう。保存したらメニューの5で実行。")},
  {"Written to FlashFS (persistent)",UNO_STATUS("保存しました。電源を切っても残ります。")},
  {"No changes; already saved",UNO_STATUS("変更はありません。保存済みです。")},
  {"File full; edit not made",UNO_STATUS("文字数の上限です。不要な文字を削除してください。")},
  {"Invalid path; not saved",UNO_STATUS("名前が無効です。保存できませんでした。")},
  {"Filesystem full; not saved",UNO_STATUS("ファイル数の上限です。保存できませんでした。")},
  {"Is a directory; not saved",UNO_STATUS("フォルダに保存できません。")},
  {"Flash full, locked or write failed; not saved",UNO_STATUS("容量不足・書込み不可です。先生に相談してください。")},
  {"Exit cancelled",UNO_STATUS("終了を取り消しました。")},
  {"Cancelled",UNO_STATUS("取り消しました。")},
  {"Undo",UNO_STATUS("元に戻しました。")},{"Redo",UNO_STATUS("やり直しました。")},
  {"No more undo",UNO_STATUS("これ以上元に戻せません。")},{"No more redo",UNO_STATUS("これ以上やり直せません。")},
  {"Undo limit reached; older edits unavailable",UNO_STATUS("元に戻せる回数の上限です。")},
  {"Empty search",UNO_STATUS("検索する文字を入力してください。")},{"Not found",UNO_STATUS("見つかりませんでした。")},
  {"Match selected; Ctrl+N next",UNO_STATUS("見つかりました。Ctrl+Nで次を検索。")},
  {"Enter a valid line number",UNO_STATUS("正しい行番号を入力してください。")},{"Line not found",UNO_STATUS("指定した行はありません。")},
  {"Line selected",UNO_STATUS("指定の行へ移動しました。")},
  {"Commands: save, quit, indent, help",UNO_STATUS("コマンド: save (保存), quit (終了), indent (自動字下げ切替), help (ヘルプ)")},
  {"Unknown editor command",UNO_STATUS("そのコマンドはありません。")},
  {"Line cut",UNO_STATUS("行を切り取りました。")},{"Pasted",UNO_STATUS("貼り付けました。")},
  {"Clipboard full; select less text",UNO_STATUS("コピーする範囲を小さくしてください。")},
  {"Clipboard takes space; Ctrl+K clears it",UNO_STATUS("クリップボードに空きが必要です。Ctrl+Kで消去できます。")},
  {"Clipboard takes space; Ctrl+O saves, reopen to clear",UNO_STATUS("クリップボードを空にするには保存して開き直してください。")},
  {"Clipboard cleared",UNO_STATUS("クリップボードを空にしました。")},
  {"Pasting",UNO_STATUS("貼り付け中…")},{"Paste complete",UNO_STATUS("貼り付けました。")},
  {"Paste stopped; capacity or invalid input",UNO_STATUS("容量上限または無効な文字で停止しました。残りは入りませんでした。")},
  {"Paste cancelled",UNO_STATUS("貼り付けを中止しました。")},
  {"Autoindent on",UNO_STATUS("自動インデントを有効にしました。")},
  {"Autoindent off",UNO_STATUS("自動インデントを無効にしました。")},
  {"Pasted; clipboard cleared to fit",UNO_STATUS("貼り付けました（容量確保のためコピー内容を消去）。")},
  {"Undo; clipboard cleared to fit",UNO_STATUS("元に戻しました（容量確保のためコピー内容を消去）。")},
  {"Redo; clipboard cleared to fit",UNO_STATUS("やり直しました（容量確保のためコピー内容を消去）。")},
  {"Cut",UNO_STATUS("切り取りました。")},{"Copied to editor clipboard",UNO_STATUS("エディタ内にコピーしました。")},
  {"Line duplicated",UNO_STATUS("行を複製しました。")},{"Invalid UTF-8 input ignored",UNO_STATUS("無効な文字を無視しました。")}
 };
 for(const auto& m:messages)if(!strcmp(s,m.en)){
#ifdef UNOOS_PACKED_STATUS
  const char* cursor=m.ja;
  packedChunk(cursor,decoded,sizeof(decoded));
  return decoded;
#else
  return m.ja;
#endif
 }
 return s;
}
// Reuse the old 256-byte formatting budget for both decoding and clipping.
void printStatus(HAL& h,const char* status,bool guided,bool clip){
 char buf[256];
 const char* msg=guided?jaStatus(status,buf):status;
 if(clip){
  size_t n=utf8::atCell(msg,0,strlen(msg),68);
  if(n>=sizeof(buf))n=sizeof(buf)-1;
  if(msg!=buf)memcpy(buf,msg,n);
  buf[n]=0;h.output(buf);
 }else{h.output(msg);h.output("\r\n");}
}
// A hash is only a fast negative test. A match is always verified bytewise.
uint32_t textHash(const char* data,size_t n){uint32_t c=2166136261u;for(size_t i=0;i<n;i++)c=(c^uint8_t(data[i]))*16777619u;return c;}
void copyInsert(char* dst,const char* text,size_t n,char prefix){
 if(prefix)*dst++=prefix;
 if(n){if(text)memcpy(dst,text,n);else memset(dst,' ',n);}
}
void reverseBytes(char* a,char* b){while(a<b){--b;if(a>=b)break;char t=*a;*a++=*b;*b=t;}}
void rotateBytes(char* a,char* b,char* c){reverseBytes(a,b);reverseBytes(b,c);reverseBytes(a,c);}
const char* ansi(uint8_t color){switch(color){case 1:return "\x1b[32m";case 2:return "\x1b[33m";case 3:return "\x1b[36m";case 4:return "\x1b[35m";default:return "\x1b[0m";}}
}
size_t Kernel::editStart(size_t p) const {while(p&&work[p-1]!='\n')--p;return p;}
size_t Kernel::editEnd(size_t p) const {while(p<ed.size&&work[p]!='\n')++p;return p;}
void Kernel::editReset(){ed.~Editor();new (&ed) Editor();work[0]=0;}
void Kernel::editOpen(const char* file,bool nano,const char* starter,bool simple){
 int p;char name[NameBytes];if(!parentOf(file,p,name)||p==child(0,"dev")||p==child(0,"proc")||p==child(0,"bin")){error("invalid or read-only editor path");return;}
 int n=child(p,name);
#if !UNOOS_FILES
 if(bank>=0&&!h.storeSize()){error("file read failed");return;}
#endif
 if(n>=0&&nodes[n].dir){error("is a directory");return;}
 editReset();ed.nano=nano;ed.simple=simple;strcpy(pathBuf(),file);len=cursor=0;line[0]=0;overflow=false;shellEsc=shellSeqLen=0;shellUtf.reset();
 if(n>=0){
  // Read the known length once; a failed read is never an empty/truncated file.
  bool cr=false;
  if(storageFault(n)){error("file read failed");return;}
  if(nodes[n].length>=FileBytes){error("file too long for this editor");h.output("長いプログラムは、パソコンのKakisuteAppで編集してください。\r\n");return;}
  for(size_t i=0;i<nodes[n].length;i++){
   char c=fileByte(n,i);
   if(!c){error("file read failed");return;}
   if(cr&&c!='\n'){error("invalid UTF-8 or unsupported control character");return;}
   cr=c=='\r';if(cr)continue;
   size_t width=c=='\t'?4:1;if(ed.size+width>=FileBytes){error("expanded text exceeds file capacity");return;}
   if(c=='\t')memset(work+ed.size,' ',width);else work[ed.size]=c;ed.size+=width;
  }
  work[ed.size]=0;if(cr||!utf8::valid(work,ed.size,true)){error("invalid UTF-8 or unsupported control character");return;}
 }
 ed.savedSize=ed.size;ed.savedHash=textHash(work,ed.size);
 if(n<0&&starter){size_t size=strlen(starter);if(size>=FileBytes||!utf8::valid(starter,size,true)){error("invalid starter program");return;}
  memcpy(work,starter,size+1);ed.size=size;ed.dirty=size!=0;}
 ed.savedNode=n;ed.active=true;if(!simple)h.output("\x1b[?2004h\x1b[2J\x1b[H");editDraw(n<0?(starter?"Starter program":"New file"):"File opened");
}
void Kernel::endInputBatch(){batching=false;if(drawPending){drawPending=false;if(ed.active&&!ed.simple)editDraw();}}
void Kernel::editDraw(const char* status){
 if((batching||ed.pasting)&&ed.active&&!ed.simple&&!*status&&!ed.confirm&&!ed.mode){drawPending=true;return;}
 drawPending=false;
 if(ed.simple){editLineDraw(status);return;}
 size_t row=0,col=utf8::cells(work,editStart(ed.pos),ed.pos);for(size_t i=0;i<ed.pos;++i)if(work[i]=='\n')++row;
 if(row<ed.top)ed.top=row;
 if(row>=ed.top+Height)ed.top=row-Height+1;
 if(col<ed.left)ed.left=col;
 if(col>=ed.left+Width)ed.left=col-Width+1;
 bool full=!ed.screenValid||ed.screenTop!=ed.top||ed.screenLeft!=ed.left||ed.selecting||ed.screenSelection;
 h.output("\x1b[?25l\x1b[H\x1b[7m\x1b[2K");fmt(" UnoOS %s  ",ed.nano?"nano":"micro");char title[96];size_t titleLen=utf8::atCell(pathBuf(),0,strlen(pathBuf()),43);memcpy(title,pathBuf(),titleLen);title[titleLen]=0;fmt("%s%s",title,ed.dirty?" *":"");h.output("\x1b[0m\r\n");
 size_t p=0,r=0;while(r<ed.top&&p<ed.size){if(work[p++]=='\n')++r;}bool exists=r==ed.top;
 size_t lo=ed.pos<ed.anchor?ed.pos:ed.anchor,hi=ed.pos>ed.anchor?ed.pos:ed.anchor;
 for(size_t i=0;i<Height;++i){
  size_t absolute=ed.top+i;
  if(!full&&(absolute<ed.dirtyFirst||absolute>ed.dirtyLast)){
   if(exists){size_t end=editEnd(p);if(end<ed.size)p=end+1;else exists=false;}continue;
  }
  if(!full)fmt("\x1b[%u;1H",unsigned(i+2));
  h.output("\x1b[2K");if(exists){if(!ed.nano)fmt("\x1b[90m%3u \x1b[0m",unsigned(ed.top+i+1));size_t end=editEnd(p);if(utf8::cells(work,p,end)>ed.left){Syntax lang=ed.nano?Plain:syntax(pathBuf());size_t tokenEnd=0;uint8_t color=0;
      size_t j=p,cell=0,runStart=0,runEnd=0;int lastColor=-1;bool lastSel=false;
      auto flush=[&]{if(runEnd>runStart){char last=work[runEnd];work[runEnd]=0;h.output(work+runStart);work[runEnd]=last;runStart=runEnd;}};
      while(j<end){
       while(tokenEnd<=j-p)color=colorToken(work+p,end-p,tokenEnd,lang,tokenEnd);
       size_t k=utf8::next(work,end,j),w=utf8::cells(work,j,k);if(cell+w>ed.left+Width)break;
       if(cell>=ed.left){
        bool sel=ed.selecting&&j>=lo&&j<hi;
        if(lastColor!=color||lastSel!=sel){flush();h.output(ansi(color));if(sel)h.output("\x1b[7m");lastColor=color;lastSel=sel;}
        if(runEnd==runStart)runStart=j;
        runEnd=k;
       }else if(cell+w>ed.left){flush();h.output(" ");}
       cell+=w;j=k;
      }
      flush();h.output("\x1b[0m");}if(end<ed.size)p=end+1;else exists=false;}h.output("\r\n");}
 ed.screenValid=true;ed.screenTop=ed.top;ed.screenLeft=ed.left;ed.screenSelection=ed.selecting;ed.dirtyFirst=0xffff;ed.dirtyLast=0;
 bool guided=menuPage!=0;
 if(!full)h.output("\x1b[14;1H");
 h.output("\x1b[2K\x1b[7m");if(guided)fmt(" %s  %u行 %u列 | %u/%u B ",ed.dirty?"未保存":ed.savedNode<0?"新規":"保存済み",unsigned(row+1),unsigned(col+1),unsigned(ed.size),unsigned(FileBytes-1));
 else fmt(" %s  Ln %u, Col %u | %u/%u B ",ed.dirty?"Modified":"UTF-8 LF",unsigned(row+1),unsigned(col+1),unsigned(ed.size),unsigned(FileBytes-1));
 if(ed.undoLost)h.output(guided?"履歴上限 ":"Undo limit ");
 h.output("\x1b[0m\r\n\x1b[2K");
 const char* label=guided?(ed.mode==1?"検索":ed.mode==3?"行番号":"コマンド"):(ed.mode==1?"Find":ed.mode==3?"Go to line":"Command");
 if(ed.confirm)h.output(guided?"未保存の変更があります。Y 保存 / N 破棄 / C 戻る":"Save changes? Y Yes / N No / C Cancel");
 else if(ed.mode)fmt("%s: %s",label,line);
 else if(*status)printStatus(h,status,guided,true);
 else if(guided)h.output("Ctrl+F 検索  Ctrl+G 行移動  Ctrl+Z 元に戻す");
 else if(ed.nano)h.output("^O Save  ^X Exit  ^K Cut Line  ^U Paste");
 else h.output("^S Save  ^Q Quit  ^F Find  ^G Line  ^Z Undo  ^Y Redo");
 h.output("\r\n\x1b[2K");
 if(guided)h.output("Ctrl+S / F2 保存    Ctrl+Q / F10 終了    矢印キーで移動");
 else if(!ed.nano)h.output("^A All  ^C Copy  ^X Cut  ^V Paste  Shift+Arrows Select");
 else h.output("Arrows Move   Home/End   Del/Backspace");
 if(ed.mode)fmt("\x1b[15;%uH\x1b[?25h",unsigned(utf8::cells(label,0,strlen(label))+3+utf8::cells(line,0,ed.queryLen)));
 else fmt("\x1b[%u;%uH\x1b[?25h",unsigned(row-ed.top+2),unsigned(col-ed.left+(ed.nano?1:5)));
}
// Undo stores only the replaced bytes, not a full text snapshot per keystroke.
bool Kernel::editRecord(size_t a,size_t b,const char* t,size_t n,size_t cursor,char prefix,bool coalesce){
 size_t inserted=n+(prefix?1:0);
 if(ed.historyIndex<ed.historySize){ed.undoUsed=ed.history[ed.historyIndex].offset;ed.historySize=ed.historyIndex;}
 // Consecutive typing becomes one undo step. Any navigation or shortcut
 // ends the group, and the fixed undo pool still bounds memory.
 if(coalesce&&ed.typing&&a==b&&ed.historySize&&ed.undoUsed+inserted<=UndoBytes){
  auto& last=ed.history[ed.historySize-1];
  if(size_t(last.at)+last.inserted==a){copyInsert(undoStorage()+ed.undoUsed,t,n,prefix);ed.undoUsed+=inserted;last.inserted+=inserted;last.after=cursor;return true;}
 }
 size_t bytes=b-a+inserted;
 if(bytes>UndoBytes){ed.historySize=ed.historyIndex=0;ed.undoUsed=0;ed.undoLost=true;return false;}
 while(ed.historySize&&(ed.historySize==UndoSteps||ed.undoUsed+bytes>UndoBytes)){
  size_t drop=ed.history[0].removed+ed.history[0].inserted;
  memmove(undoStorage(),undoStorage()+drop,ed.undoUsed-drop);ed.undoUsed-=drop;
  for(unsigned i=1;i<ed.historySize;i++){ed.history[i-1]=ed.history[i];ed.history[i-1].offset-=drop;}
  --ed.historySize;--ed.historyIndex;
 }
 auto& h=ed.history[ed.historySize++];h.offset=ed.undoUsed;h.at=a;h.removed=b-a;h.inserted=inserted;h.before=ed.pos;h.after=cursor;
 memcpy(undoStorage()+ed.undoUsed,work+a,b-a);copyInsert(undoStorage()+ed.undoUsed+b-a,t,n,prefix);ed.undoUsed+=bytes;ed.historyIndex=ed.historySize;return true;
}
// Most keystrokes change length or hash. Do not read Flash unless the
// normalized size and RAM hash match; then verify exactly (no collision risk).
void Kernel::editDirty(){
 int n=ed.savedNode;if(n<0){ed.dirty=ed.size!=0;return;}
 if(ed.size!=ed.savedSize||textHash(work,ed.size)!=ed.savedHash){ed.dirty=true;return;}
 size_t i=0;
 for(size_t j=0;j<nodes[n].length;j++){char c=fileByte(n,j);if(c=='\r'&&fileByte(n,j+1)=='\n')continue;if(c=='\t'){for(int k=0;k<4;k++){if(i>=ed.size||work[i++]!=' '){ed.dirty=true;return;}}}else if(i>=ed.size||work[i++]!=c){ed.dirty=true;return;}}
 ed.dirty=i!=ed.size;
}
// Mutations record the affected rows before moving bytes. No hashes or cached
// text copies: newline edits invalidate the remaining rows, not just one line.
void Kernel::editMark(size_t a,size_t b,const char* t,size_t n,char prefix){
 if(ed.simple)return;
 uint16_t row=0;for(size_t i=0;i<a;i++)if(work[i]=='\n')++row;
 if(row<ed.dirtyFirst)ed.dirtyFirst=row;
 bool shifts=prefix=='\n'||memchr(work+a,'\n',b-a)||(t&&memchr(t,'\n',n));
 uint16_t last=shifts?0xffff:row;
 if(last>ed.dirtyLast)ed.dirtyLast=last;
}
void Kernel::editUndo(bool redo){
 ed.typing=false;
 if((redo&&ed.historyIndex>=ed.historySize)||(!redo&&!ed.historyIndex)){editDraw(redo?"No more redo":ed.undoLost?"Undo limit reached; older edits unavailable":"No more undo");return;}
 auto& h=ed.history[redo?ed.historyIndex++:--ed.historyIndex];size_t a=h.at,old=redo?h.removed:h.inserted,n=redo?h.inserted:h.removed;
 editMark(a,a+old,undoStorage()+h.offset+(redo?h.removed:0),n);
 bool clear=ed.size-old+n+1+ed.cutSize>FileBytes;if(clear)ed.cutSize=0;
 memmove(work+a+n,work+a+old,ed.size-a-old+1);memcpy(work+a,undoStorage()+h.offset+(redo?h.removed:0),n);ed.size=ed.size-old+n;ed.pos=redo?h.after:h.before;ed.selecting=false;editDirty();editDraw(clear?(redo?"Redo; clipboard cleared to fit":"Undo; clipboard cleared to fit"):(redo?"Redo":"Undo"));
}
bool Kernel::editReplace(size_t a,size_t b,const char* t,size_t n,size_t cursor,char prefix,bool coalesce){
 size_t inserted=n+(prefix?1:0);
 if(a>b||b>ed.size||inserted>FileBytes-1-(ed.size-(b-a))){editDraw("File full; edit not made");return false;}
 if(a==b&&!inserted){ed.selecting=ed.typing=false;return true;}
 size_t newSize=ed.size-(b-a)+inserted;
 bool consume=newSize+1+ed.cutSize>FileBytes;
 // A paste can consume its tail clipboard when keeping both would exceed 2 KiB.
 // Other edits leave clipboard/text intact on overflow.
 if(consume&&!(ed.cutSize&&t==clipboard()&&n==ed.cutSize&&!prefix)){
  editDraw(ed.nano?"Clipboard takes space; Ctrl+O saves, reopen to clear":"Clipboard takes space; Ctrl+K clears it");return false;
 }
 editMark(a,b,t,n,prefix);
 bool recorded=editRecord(a,b,t,n,cursor,prefix,coalesce);
 if(consume){
  char* clip=clipboard();
  memmove(work+a,work+b,ed.size-b+1); // suffix+NUL before the clipboard
  rotateBytes(work+a,clip,work+FileBytes);ed.cutSize=0;
 }else{
  // Duplicated source ends at or before a; clipboard lies beyond the new text.
  memmove(work+a+inserted,work+b,ed.size-b+1);copyInsert(work+a,t,n,prefix);
 }
 ed.size=newSize;ed.pos=utf8::ceilBoundary(work,ed.size,cursor<=ed.size?cursor:ed.size);
 if(recorded)ed.history[ed.historyIndex-1].after=ed.pos;
 ed.selecting=false;ed.typing=coalesce&&recorded;editDirty();return true;
}
bool Kernel::editCopy(size_t a,size_t b,bool cut){
 size_t n=b-a;if(!n){ed.cutSize=0;return true;}
 if(!cut){
  if(ed.size+1+n>FileBytes){editDraw("Clipboard full; select less text");return false;}
  ed.cutSize=n;memcpy(clipboard(),work+a,n);return true;
 }
 // A cut moves the selected bytes to the end while shifting the remaining
 // text (and NUL) left. Full-size cuts need neither a duplicate nor free RAM.
 editMark(a,b,nullptr,0);
 bool recorded=editRecord(a,b,"",0,a,0,false);
 if(ed.size+1+n<=FileBytes){memcpy(work+FileBytes-n,work+a,n);memmove(work+a,work+b,ed.size-b+1);}
 else rotateBytes(work+a,work+b,work+FileBytes);
 ed.cutSize=n;ed.size-=n;ed.pos=utf8::ceilBoundary(work,ed.size,a);
 if(recorded)ed.history[ed.historyIndex-1].after=ed.pos;
 ed.selecting=ed.typing=false;editDirty();return true;
}
bool Kernel::editInsert(const char* t,size_t n,char prefix,bool coalesce){size_t a=ed.pos,b=ed.pos;if(ed.selecting){a=ed.anchor<ed.pos?ed.anchor:ed.pos;b=ed.anchor>ed.pos?ed.anchor:ed.pos;}return editReplace(a,b,t,n,a+n+(prefix?1:0),prefix,coalesce);}
bool Kernel::editSave(){
 int p;char name[NameBytes];if(!parentOf(pathBuf(),p,name)){editDraw("Invalid path; not saved");return false;}
 int n=child(p,name);if(n>=0&&nodes[n].dir){editDraw("Is a directory; not saved");return false;}
 ed.typing=false;
 if(n>=0&&n==ed.savedNode&&!ed.dirty){if(storageFault(n)){editDraw("Flash full, locked or write failed; not saved");return false;}if(ed.simple)h.output("変更はありません。保存済みです。\r\n");else editDraw("No changes; already saved");return true;}
 FileResult result=storeAt(p,name,work,ed.size,false);
 if(result!=FileResult::Ok){editDraw(result==FileResult::NoNodes?"Filesystem full; not saved":"Flash full, locked or write failed; not saved");return false;}
 ed.savedNode=child(p,name);ed.savedSize=ed.size;ed.savedHash=textHash(work,ed.size);ed.dirty=false;
 if(ed.simple)h.output("保存しました。電源を切っても残ります。\r\n");else editDraw("Written to FlashFS (persistent)");return true;
}
void Kernel::editClose(){drawPending=false;ed.active=false;len=cursor=0;line[0]=0;overflow=false;shellEsc=shellSeqLen=0;shellUtf.reset();if(!ed.simple)h.output("\x1b[?2004l\x1b[0m\x1b[?25h\x1b[2J\x1b[H");if(menuPage)showMenu();prompt();}
void Kernel::editFind(){
 if(!ed.queryLen){editDraw("Empty search");return;}size_t start=ed.pos;if(ed.selecting&&ed.anchor>start)start=ed.anchor;
 const char* match=strstr(work+start,line);if(!match&&start)match=strstr(work,line);if(!match){editDraw("Not found");return;}size_t offset=size_t(match-work);ed.anchor=utf8::floorBoundary(work,ed.size,offset);ed.pos=utf8::ceilBoundary(work,ed.size,offset+ed.queryLen);ed.selecting=true;editDraw("Match selected; Ctrl+N next");
}
// Line-oriented editor for Arduino IDE Serial Monitor; no escape sequences or
// Ctrl+S/Q are required. It reuses the existing file, history and shell buffers.
void Kernel::editLineDraw(const char* status){
 if(*status)printStatus(h,status,true,false);
 if(ed.mode==1){h.output("追加する1行を入力してEnter（空行も追加できます）。\r\n");return;}
 if(ed.mode==2||ed.mode==4){h.output(ed.mode==2?"変更する行番号 (0で戻る) > ":"削除する行番号 (0で戻る) > ");return;}
 if(ed.mode==3){h.output("新しい行の内容を入力してEnter > ");return;}
 if(ed.mode==5){h.output("未保存の変更があります。1 保存 / 2 破棄 / 0 戻る > ");return;}
 size_t total=0;for(size_t p=0;p<ed.size;){size_t b=editEnd(p);total++;p=b<ed.size?b+1:b;}
 if(ed.top>=total)ed.top=0;
 fmt("\r\n===== かんたん編集: %s =====\r\n",pathBuf());
 fmt("%s | %u/%u B\r\n",ed.dirty?"未保存":ed.savedNode<0?"新規":"保存済み",(unsigned)ed.size,(unsigned)FileBytes-1);
 size_t row=0;for(size_t a=0;a<ed.size;){
  size_t b=editEnd(a);
  if(row>=ed.top&&row<size_t(ed.top)+8){fmt("%3u | ",(unsigned)row+1);char last=work[b];work[b]=0;h.output(work+a);work[b]=last;h.output("\r\n");}
  row++;a=b<ed.size?b+1:b;
 }
 if(!total)h.output("  (空のファイル)\r\n");
 else fmt("表示: %u〜%u / %u行\r\n",(unsigned)ed.top+1,(unsigned)(size_t(ed.top)+8<total?size_t(ed.top)+8:total),(unsigned)total);
 h.output("1 行追加   2 行変更   3 行削除   4 次のページ\r\n"
          "5 保存して戻る   6 元に戻す   0 戻る\r\n選択 > ");
}
void Kernel::editLineAction(const char* text){
 // Mode 1 and mode 3 accept literal text: a numeric string, spaces and
 // quotation marks are all ordinary text here, not commands.
 if(ed.mode==1){
  size_t n=strlen(text);char prefix=ed.size&&work[ed.size-1]!='\n'?'\n':0;
  line[n++]='\n';ed.mode=0;
  if(editReplace(ed.size,ed.size,line,n,ed.size+n+(prefix?1:0),prefix)){
   size_t rows=0;for(size_t p=0;p<ed.size;p++)if(work[p]=='\n')rows++;
   ed.top=rows?((rows-1)/8)*8:0;editLineDraw("行を追加しました。");
  }return;
 }
 if(ed.mode==3){size_t a=ed.anchor,b=ed.goalCol,n=strlen(text);ed.mode=0;ed.goalCol=0xffff;
  if(editReplace(a,b,text,n,a+n))editLineDraw("行を変更しました。");
  return;
 }
 unsigned n=0;bool valid=*text!=0;for(const char* p=text;*p;p++){if(*p<'0'||*p>'9'||n>FileBytes){valid=false;break;}n=n*10+unsigned(*p-'0');}
 if(!valid||n>FileBytes){editLineDraw("番号を入力してください。");return;}
 if(ed.mode==5){
  if(n==1){ed.mode=0;if(editSave())editClose();}
  else if(n==2)editClose();else if(n==0){ed.mode=0;editLineDraw("");}
  else editLineDraw("その番号はありません。");
  return;
 }
 if(ed.mode==2||ed.mode==4){
  if(!n){ed.mode=0;editLineDraw("");return;}
  size_t a=0;unsigned row=1;while(row<n&&a<ed.size){size_t b=editEnd(a);if(b==ed.size)break;a=b+1;row++;}
  if(row!=n||a>=ed.size){editLineDraw("その行はありません。");return;}
  size_t b=editEnd(a);ed.top=((n-1)/8)*8;
  if(ed.mode==2){ed.anchor=a;ed.goalCol=b;ed.mode=3;editLineDraw("");}
  else{ed.mode=0;if(b<ed.size)b++;if(editReplace(a,b,"",0,a))editLineDraw("行を削除しました。");}
  return;
 }
 switch(n){
  case 0:if(ed.dirty){ed.mode=5;editLineDraw("");}else editClose();return;
  case 1:ed.mode=1;break;
  case 2:ed.mode=2;break;
  case 3:ed.mode=4;break;
  case 4:ed.top+=8;break;
  case 5:if(editSave())editClose();return;
  case 6:editUndo(false);return;
  default:editLineDraw("その番号はありません。");return;
 }
 editLineDraw("");
}
void Kernel::editLineInput(char c){
 unsigned char u=c;
 if(c=='\n'&&ed.cr){ed.cr=false;return;}ed.cr=c=='\r';
 if(u<32||u==127)shellUtf.reset();
 if(c=='\r'||c=='\n'){
  h.output("\r\n");if(overflow)editLineDraw("入力が長すぎます (1行191バイトまで)。");
  else {line[len]=0;editLineAction(line);}
  len=cursor=0;line[0]=0;overflow=false;return;
 }
 if(c==3){len=cursor=0;line[0]=0;overflow=false;ed.mode=0;editLineDraw("取り消しました。");return;}
 if(overflow)return;
 if(c==8||c==127){if(len){size_t p=utf8::prev(line,len,len),w=utf8::cells(line,p,len);len=p;line[len]=0;while(w--)h.output("\b \b");}return;}
 if(u<32)return;
 int r=shellUtf.feed(c);if(r!=1)return;
 size_t n=strlen(shellUtf.buf);if(len+n>=LineBytes){overflow=true;return;}
 memcpy(line+len,shellUtf.buf,n+1);len+=n;h.output(shellUtf.buf);
}
void Kernel::editInput(char c){
 // ANSI bracketed paste: preserve the user's Python indentation and
 // suppress editor commands/autoindent until the end marker. Each complete
 // UTF-8 scalar remains atomic; overflow rejects the remaining paste.
 if(ed.pasting){
  unsigned char u=c;
  auto done=[&](const char* status){ed.pasting=ed.typing=false;ed.cr=false;shellEsc=shellSeqLen=0;shellUtf.reset();editDraw(status);};
  if(c==3){done("Paste cancelled");return;}
  if(c==27){if(shellUtf.have)ed.pasteStopped=true;shellEsc=1;shellSeqLen=0;shellUtf.reset();return;}
  if(shellEsc==1){shellEsc=c=='['?2:0;return;}
  if(shellEsc==2){
   if(u>=0x40&&u<=0x7e){shellSeq[shellSeqLen]=0;shellEsc=0;if(c=='~'&&!strcmp(shellSeq,"201"))done(ed.pasteStopped?"Paste stopped; capacity or invalid input":"Paste complete");}
   else if(u>=0x20&&u<=0x3f&&size_t(shellSeqLen)+1<sizeof(shellSeq))shellSeq[shellSeqLen++]=c;
   else shellEsc=0;
   return;
  }
  if(c=='\n'&&ed.cr){ed.cr=false;return;}ed.cr=c=='\r';
  if(ed.pasteStopped)return;
  bool ok=true;
  if(c=='\n'||c=='\r'){shellUtf.reset();ok=editInsert("\n",1,0,true);}
  else if(c=='\t'){shellUtf.reset();ok=editInsert("    ",4,0,true);}
  else if(u>=32&&u!=127){int r=shellUtf.feed(c);if(r==1)ok=editInsert(shellUtf.buf,strlen(shellUtf.buf),0,true);else if(r<0){ed.pasteStopped=true;return;}}
  else shellUtf.reset();
  if(!ok)ed.pasteStopped=true;
  return;
 }
 unsigned char u=c;if(u<32||u==127){shellUtf.reset();ed.typing=false;}if(c=='\n'&&ed.cr){ed.cr=false;return;}ed.cr=c=='\r';
 auto quit=[&]{if(ed.dirty){ed.confirm=true;editDraw();}else editClose();};
 if(ed.confirm){if(c=='y'||c=='Y'){ed.confirm=false;if(editSave())editClose();}else if(c=='n'||c=='N')editClose();else if(c=='c'||c=='C'||c==3||c==27){ed.confirm=false;editDraw("Exit cancelled");}return;}
 if(ed.mode){if(c==27||c==3){ed.mode=0;editDraw("Cancelled");return;}if(c=='\r'||c=='\n'){int mode=ed.mode;ed.mode=0;if(mode==1)editFind();else if(mode==3){
   unsigned row=0;bool valid=ed.queryLen>0;for(size_t i=0;i<ed.queryLen;i++){char digit=line[i];if(digit<'0'||digit>'9'||row>FileBytes){valid=false;break;}row=row*10+unsigned(digit-'0');}
   ed.queryLen=0;line[0]=0;if(!valid||!row||row>FileBytes){editDraw("Enter a valid line number");return;}
   size_t p=0;while(row>1&&p<ed.size){if(work[p++]=='\n')row--;}
   if(row>1){editDraw("Line not found");return;}ed.pos=p;ed.selecting=false;ed.goalCol=0xffff;editDraw("Line selected");
  }else {bool save=!strcmp(line,"save"),exit=!strcmp(line,"quit"),help=!strcmp(line,"help"),indent=!strcmp(line,"indent");line[0]=0;ed.queryLen=0;if(save)editSave();else if(exit)quit();else if(indent){ed.autoIndent=!ed.autoIndent;editDraw(ed.autoIndent?"Autoindent on":"Autoindent off");}else if(help)editDraw("Commands: save, quit, indent, help");else editDraw("Unknown editor command");}return;}if(c==8||c==127){if(ed.queryLen){ed.queryLen=utf8::prev(line,ed.queryLen,ed.queryLen);line[ed.queryLen]=0;}}else if(u>=32){int result=shellUtf.feed(c);if(result==0)return;if(result==1){size_t n=strlen(shellUtf.buf);if(ed.queryLen+n<QueryBytes&&utf8::cells(line,0,ed.queryLen)+utf8::cells(shellUtf.buf,0,n)<=(ed.mode==3?48u:54u)){memcpy(line+ed.queryLen,shellUtf.buf,n+1);ed.queryLen+=n;}}}editDraw();return;}
 if(c==27){shellEsc=1;shellSeqLen=0;return;}
 if(shellEsc==1){shellEsc=(c=='['||c=='O')?2:0;return;}
 if(shellEsc==2){if(u>=0x40&&u<=0x7e){shellEsc=0;shellSeq[shellSeqLen]=0;
   if(c=='~'&&!strcmp(shellSeq,"200")){ed.pasting=true;ed.pasteStopped=false;ed.cr=false;ed.typing=false;editDraw("Pasting");return;}
   if((c=='Q'&&!shellSeqLen)||(c=='~'&&!strcmp(shellSeq,"12"))){editSave();return;}
   if(c=='~'&&!strcmp(shellSeq,"21")){quit();return;}
   size_t a=editStart(ed.pos),b=editEnd(ed.pos),col=utf8::cells(work,a,ed.pos);
   bool shift=!strcmp(shellSeq,"1;2")||!strcmp(shellSeq,"2");
   bool document=!strcmp(shellSeq,"1;5")&&(c=='H'||c=='F');
   bool vertical=(c=='A'||c=='B')&&(!shellSeqLen||shift);
   if(vertical){if(ed.goalCol==0xffff)ed.goalCol=col;col=ed.goalCol;}else ed.goalCol=0xffff;
   if(document){ed.pos=c=='H'?0:ed.size;ed.selecting=false;editDraw();return;}
   bool move=(c=='A'||c=='B'||c=='C'||c=='D'||c=='H'||c=='F')&&(!shellSeqLen||shift);
   if(move){if(shift&&!ed.selecting){ed.anchor=ed.pos;ed.selecting=true;}if(!shift)ed.selecting=false;switch(c){case 'A':if(a){size_t q=editStart(a-1);ed.pos=utf8::atCell(work,q,a-1,col);}break;case 'B':if(b<ed.size){size_t q=b+1;ed.pos=utf8::atCell(work,q,editEnd(q),col);}break;case 'C':if(ed.pos<ed.size)ed.pos=utf8::next(work,ed.size,ed.pos);break;case 'D':if(ed.pos)ed.pos=utf8::prev(work,ed.size,ed.pos);break;case 'H':ed.pos=a;break;case 'F':ed.pos=b;break;default:break;}}
   else if(c=='~'){if(!strcmp(shellSeq,"3")){if(ed.selecting)editInsert("",0);else if(ed.pos<ed.size)editReplace(ed.pos,utf8::next(work,ed.size,ed.pos),"",0,ed.pos);}else if(!strcmp(shellSeq,"1")||!strcmp(shellSeq,"7")){ed.pos=a;ed.selecting=false;}else if(!strcmp(shellSeq,"4")||!strcmp(shellSeq,"8")){ed.pos=b;ed.selecting=false;}else if(!strcmp(shellSeq,"5")||!strcmp(shellSeq,"6")){ed.selecting=false;for(size_t j=0;j<Height;++j){a=editStart(ed.pos);b=editEnd(ed.pos);if(shellSeq[0]=='5'&&a)ed.pos=editStart(a-1);else if(shellSeq[0]=='6'&&b<ed.size)ed.pos=b+1;}}}
   editDraw();return;}
  if(u>=0x20&&u<=0x3f&&size_t(shellSeqLen)+1<sizeof(shellSeq)){shellSeq[shellSeqLen++]=c;return;}shellEsc=0;return;}
 ed.goalCol=0xffff;
 if(c==12){ed.screenValid=false;editDraw();return;}
 if((ed.nano&&c==15)||(!ed.nano&&c==19)){editSave();return;}
 if((ed.nano&&c==24)||(!ed.nano&&c==17)){quit();return;}
 if(ed.nano&&c==11){size_t a=editStart(ed.pos),b=editEnd(ed.pos);if(b<ed.size)++b;if(editCopy(a,b,true))editDraw("Line cut");return;}
 if((ed.nano&&c==21)||(!ed.nano&&c==22)){if(ed.cutSize&&editInsert(clipboard(),ed.cutSize))editDraw(ed.cutSize?"Pasted":"Pasted; clipboard cleared to fit");return;}
 if(!ed.nano){if(c==11){ed.cutSize=0;editDraw("Clipboard cleared");return;}if(c==1){ed.anchor=0;ed.pos=ed.size;ed.selecting=true;editDraw();return;}if(c==3||c==24){size_t a=ed.pos,b=ed.pos;if(ed.selecting){a=ed.anchor<ed.pos?ed.anchor:ed.pos;b=ed.anchor>ed.pos?ed.anchor:ed.pos;}else{a=editStart(ed.pos);b=editEnd(ed.pos);if(b<ed.size)++b;}if(editCopy(a,b,c==24))editDraw(c==24?"Cut":"Copied to editor clipboard");return;}
  if(c==26||c==25){editUndo(c==25);return;}if(c==6||c==5||c==7){ed.mode=c==6?1:c==7?3:2;ed.queryLen=0;line[0]=0;editDraw();return;}if(c==14){editFind();return;}
  if(c==4){size_t a=editStart(ed.pos),b=editEnd(ed.pos);char prefix=0;if(b<ed.size)++b;else prefix='\n';
   size_t n=b-a;if(editReplace(b,b,work+a,n,b+n+(prefix?1:0),prefix))editDraw("Line duplicated");return;}
 }
 if(c==8||c==127){if(ed.selecting)editInsert("",0);else if(ed.pos){size_t p=utf8::prev(work,ed.size,ed.pos);editReplace(p,ed.pos,"",0,p);};editDraw();return;}
 if(c=='\r'||c=='\n'){size_t n=0;if(!ed.nano&&ed.autoIndent){size_t p=editStart(ed.pos);while(p<ed.pos&&work[p]==' '){n++;p++;}}if(editInsert(nullptr,n,'\n'))editDraw();return;}
 if(c=='\t'){if(editInsert("    ",4))editDraw();return;}
 if(u>=32){int result=shellUtf.feed(c);if(result==1){if(editInsert(shellUtf.buf,strlen(shellUtf.buf),0,true))editDraw();}else if(result<0)editDraw("Invalid UTF-8 input ignored");}
}
}
