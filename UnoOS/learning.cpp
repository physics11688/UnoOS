#include "kernel.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>

namespace uno {
namespace {
constexpr const char* Memo="/home/メモ.txt";
constexpr const char* Lesson="/home/led.sh";
constexpr const char* SensorLesson="/home/sensor.sh";
constexpr const char lessonCode[]=
 "# LEDを3回点滅させよう\n"
 "repeat 3\n"
 "  gpio 13 1\n"
 "  sleep 300\n"
 "  gpio 13 0\n"
 "  sleep 300\n"
 "end\n"
 "echo \"できた！\"\n";
constexpr const char sensorCode[]=
 "# A0の値でLEDを制御する\n"
 "let threshold = 512\n"
 "repeat 5\n"
 "  let value = adc 0\n"
 "  echo \"A0:\" $value\n"
 "  if value >= threshold\n"
 "    gpio 13 1\n"
 "  else\n"
 "    gpio 13 0\n"
 "  endif\n"
 "  sleep 500\n"
 "end\n";
#if UNOOS_FILES
// The lessons for this board's LED.
struct LedText {
 char text[320];
 LedText(const char* s,int pin){
  size_t n=0;
  while(*s&&n+12<sizeof(text)){
   if(!strncmp(s,"gpio 13",7)){n+=size_t(snprintf(text+n,sizeof(text)-n,"gpio %d",pin));s+=7;}
   else text[n++]=*s++;
  }
  text[n]=0;
 }
};
static_assert(sizeof(sensorCode)+24<320&&sizeof(lessonCode)+24<320,"lessons fit");
#define LED(code) LedText(code,led()).text
#else
#define LED(code) code
#endif
// Scripts and the editor are mutually exclusive. Reuse the existing full-size
// clipboard as byte storage; memcpy avoids unaligned access/aliasing.
constexpr unsigned Variables=16, Nesting=6, MaxSteps=10000, ArgumentBytes=12;
struct Variable {char name[12];int32_t value;};
struct Frame {uint16_t pos,row;uint8_t kind,remaining,flags;};
constexpr unsigned VarSpace=sizeof(Variable)*Variables, FrameSpace=sizeof(Frame)*Nesting;
constexpr unsigned ArgSpace=ArgumentBytes*16, Scratch=VarSpace+FrameSpace;
static_assert(Scratch+ArgSpace<=FileBytes,"script workspace fits shared buffer");
enum {Loop=1,Conditional=2,Enabled=1,ParentEnabled=2,HasElse=4};
bool identifier(const char* s){
 auto first=[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_';};
 if(!*s||!first(*s)||strlen(s)>=sizeof(Variable::name))return false;
 for(++s;*s;s++)if(!first(*s)&&!(*s>='0'&&*s<='9'))return false;
 return true;
}
Frame frameAt(const char* buf,unsigned i){Frame f{};memcpy(&f,buf+VarSpace+i*sizeof(f),sizeof(f));return f;}
void frameSet(char* buf,unsigned i,const Frame& f){memcpy(buf+VarSpace+i*sizeof(f),&f,sizeof(f));}
bool eq(const char* a,const char* b){return strcmp(a,b)==0;}
// Only decimal digits; bounds prevent overflow before conversion.
bool smallNumber(const char* s,unsigned limit,unsigned& result){
 if(!s||!*s)return false;
 unsigned n=0;for(;*s;s++){if(*s<'0'||*s>'9')return false;unsigned digit=unsigned(*s-'0');if(n>limit/10||(n==limit/10&&digit>limit%10))return false;n=n*10+digit;}
 result=n;return true;
}
}
void Kernel::showMenu(){
 if(menuPage==1){
  h.output("\r\n===== UnoOS | はじめよう =====\r\n"
   " 1  メモを書く\r\n"
   " 2  ファイルを開く・作る\r\n"
   " 3  "
#if !UNOOS_FILES
   "Arduino "
#endif
   "LED・センサー実験\r\n"
   " 4  LEDプログラムを作る\r\n"
   " 5  LEDプログラムを実行する\r\n"
   " 6  はじめてガイド\r\n"
   " 7  編集モードを切り替える\r\n"
   " 8  センサーで条件分岐を学ぶ\r\n");
  if(runtime)h.output(" 9  Pythonを使う\r\n");
  h.output(" 0  コマンド入力に切り替える\r\n");
  h.output(simpleUI?"編集: かんたんモード (Arduino IDE シリアルモニタ対応)\r\n":"編集: microモード (ANSI対応ターミナル用)\r\n");
  h.output("番号を入力してEnter。コマンドも直接入力できます。\r\n");
 }else if(menuPage==2){
 #if UNOOS_FILES
  fmt("\r\n===== LED・センサー実験 =====\r\n 1  LEDを点灯 (GPIO%d)\r\n",led());
  h.output(" 2  LEDを消灯\r\n"
   " 3  LEDを点滅 (0.5秒ごと)\r\n"
   " 4  点滅を停止\r\n");
  fmt(" 5  アナログ入力 0 (GPIO%d) を読む\r\n",h.analogPin(0));
  h.output(" 0  戻る\r\n"
   "※ 基板のLEDがない種類では、このピンにLEDをつなぎます。外部回路は先生と確認してください。\r\n");
#else
  h.output("\r\n===== Arduino 実験 =====\r\n"
   " 1  LEDを点灯 (D13)\r\n"
   " 2  LEDを消灯\r\n"
   " 3  LEDを点滅 (0.5秒ごと)\r\n"
   " 4  点滅を停止\r\n"
   " 5  アナログ入力 A0 を読む\r\n"
   " 0  戻る\r\n"
   "※ D13の基板LEDを使います。外部回路は先生と確認してください。\r\n");
#endif
 }else if(menuPage==3){
  char b[96];path(browserDir,b,sizeof(b));fmt("\r\n===== ファイル: %s =====\r\n",b);
  unsigned index=0;
  for(int i=1;i<Nodes;i++)if(nodes[i].used&&nodes[i].parent==browserDir){
   index++;if(nodes[i].dir)fmt(" %2u  %s/\r\n",index,nodes[i].name);
   else fmt(" %2u  %s (%u B)\r\n",index,nodes[i].name,(unsigned)nodes[i].length);
  }
  if(!index)h.output(" まだファイルがありません。\r\n");
  h.output(" N  新しいファイル\r\n 0  戻る\r\n番号で開く・編集、Nで新規作成。\r\n");
 }else if(menuPage==4){
  h.output("\r\n新しいファイル名を入力してください (例: report.txt、実験.txt)。\r\n0 または空行で戻ります。名前は最大"
#if UNOOS_FILES
   "63"
#else
   "23"
#endif
   "バイトです。\r\n");
 }else if(menuPage==5){
  h.output("\r\n===== センサーと条件分岐 =====\r\n"
   " 1  センサープログラムを作る・編集する\r\n"
   " 2  センサープログラムを実行する\r\n"
   " 0  戻る\r\n"
   "let で値を記憶し、if で条件に応じてLEDを切り替えます。\r\n"
   "A0の配線は先生と確認してください。未接続の値は不安定です。\r\n");
 }
}
void Kernel::guide(){
 h.output("\r\n===== 最初の4つのチャレンジ =====\r\n"
 "1. メモ: menu → 1 → 1で行を追加 → 5で保存して戻る。\r\n"
 "2. LED: menu → 3 → 1で点灯、2で消灯。基板のLEDを観察しよう。\r\n"
 "3. プログラム: menu → 4 → 2で行を選び、数字を変える → 5で保存。\r\n"
 "   メインメニューの5で実行します。0 + Enterで停止できます。\r\n"
 "   repeat は繰り返し回数、sleep は待ち時間 (ミリ秒) です。\r\n"
 "4. センサー: メニュー8 → 1でlet/ifを学ぶ → 保存 → 2で実行。\r\n"
 "microを使う場合はメニュー7で切替。Ctrl+S 保存、Ctrl+Q 終了。\r\n"
 "困ったら menu (メニュー)、help (コマンド)、Ctrl+C (実行中断)。\r\n");
}
bool Kernel::menuSelect(const char* s){
 if(!menuPage||menuPage==4)return false;
 // The line editor accepts ordinary shell commands from guided menus too.
 while(*s==' '||*s=='\t')s++;
 if(!*s){showMenu();return true;}
 unsigned n=0;const char* p=s;while(*p>='0'&&*p<='9')p++;
 if(p>s){const char* q=p;while(*q==' '||*q=='\t')q++;if(!*q){
  char number[4];size_t size=p-s;if(size>=sizeof(number)){h.output("その番号はありません。\r\n");return true;}
  memcpy(number,s,size);number[size]=0;if(!smallNumber(number,Nodes,n)){h.output("その番号はありません。\r\n");return true;}menuChoice(n);return true;
 }}
 if(menuPage==3&&(eq(s,"n")||eq(s,"N"))){menuPage=4;showMenu();return true;}
 return false;
}
bool Kernel::menuFilePath(const char* name,char* outPath){
 path(browserDir,outPath,96);size_t size=strlen(outPath),n=strlen(name);
 if(*outPath!='/'||!n||n>=NameBytes||eq(name,".")||eq(name,"..")||strchr(name,'/')||!utf8::valid(name,n)||size+1+n>=96){
  h.output("名前が長すぎるか、使用できない名前です。別の名前を入力してください。\r\n");return false;
 }
 if(size>1)outPath[size++]='/';
 memcpy(outPath+size,name,n+1);return true;
}
void Kernel::menuName(const char* name){
 if(!*name||eq(name,"0")){menuPage=3;showMenu();return;}
 char b[96];if(!menuFilePath(name,b))return;
 if(child(browserDir,name)>=0){h.output("同じ名前のファイルがあります。別の名前にしてください。\r\n");return;}
 menuPage=3;editOpen(b,false,nullptr,simpleUI);if(!ed.active)showMenu();
}
void Kernel::menuChoice(unsigned choice){
 auto lessonRun=[&](const char* file){
  if(resolve(file)<0){h.output("先にプログラムを作成し、保存してください。\r\n");return;}
  for(auto& t:tasks)if(t.used&&t.kind==1&&t.pin==led()){h.output("先に実験メニューでLEDの点滅を停止してください。\r\n");return;}
  startScript(file,true);
 };
 if(menuPage==1){
  switch(choice){
   case 0:menuPage=0;h.output("コマンド入力です。menu でいつでも戻れます。\r\n");return;
   case 1:editOpen(Memo,false,nullptr,simpleUI);if(!ed.active)showMenu();return;
   case 2:{int home=resolve("/home");if(home<0||!nodes[home].dir){h.output("/home がありません。mkdir /home で作成できます。\r\n");return;}
    browserDir=home;menuPage=3;showMenu();return;}
   case 3:menuPage=2;showMenu();return;
   case 4:editOpen(Lesson,false,LED(lessonCode),simpleUI);if(!ed.active)showMenu();return;
   case 5:if(resolve(Lesson)<0){h.output("先に 4 でプログラムを作成し、保存してください。\r\n");return;}lessonRun(Lesson);return;
   case 6:guide();return;
   case 7:simpleUI=!simpleUI;showMenu();return;
   case 8:menuPage=5;showMenu();return;
   case 9:if(runtime){startRuntime();return;}break;
   default:break;
  }
 }else if(menuPage==2){
  // Deterministic LED state: stop D13's blink task before manual changes.
  if(choice==0){menuPage=1;showMenu();return;}
  if(choice==1||choice==2||choice==4){
   for(auto& t:tasks)if(t.used&&t.kind==1&&t.pin==led())t=Task{};
   h.mode(led(),1);h.digital(led(),choice==1);h.output(choice==1?"LEDを点灯しました。\r\n":"LEDを消灯しました。\r\n");return;
  }
  if(choice==3){
   char a[]="spawn",b[]="blink",c[4],d[]="500";c[0]=char('0'+led()/10);c[1]=char('0'+led()%10);c[2]=0;char* argv[]={a,b,c,d};
   commandError=false;command(4,argv);if(!commandError)h.output("LEDが点滅します。4 で停止できます。\r\n");else h.output("点滅できませんでした。4 で停止してから再試行してください。\r\n");return;
  }
  if(choice==5){fmt("A0 = %d / 1023\r\n",h.analog(0));h.output("センサー未接続の値は安定しないことがあります。\r\n");return;}
 }else if(menuPage==3){
  if(choice==0){
   int home=resolve("/home");if(browserDir!=home&&browserDir!=0){browserDir=nodes[browserDir].parent;}
   else menuPage=1;
   showMenu();return;
  }
  unsigned index=0;
  for(int i=1;i<Nodes;i++)if(nodes[i].used&&nodes[i].parent==browserDir&&++index==choice){
   if(nodes[i].dir){browserDir=i;showMenu();return;}
   char b[96];if(menuFilePath(nodes[i].name,b)){editOpen(b,false,nullptr,simpleUI);if(!ed.active)showMenu();}return;
  }
 }
 if(menuPage==5){
  if(choice==0){menuPage=1;showMenu();return;}
  if(choice==1){editOpen(SensorLesson,false,LED(sensorCode),simpleUI);if(!ed.active)showMenu();return;}
  if(choice==2){lessonRun(SensorLesson);return;}
 }
 h.output("その番号はありません。menu でメニューを確認できます。\r\n");
}
void Kernel::startScript(const char* name,bool lesson){
 int i=regularFile(name);if(i<0){h.output("先にファイルを保存してください。\r\n");return;}
#if UNOOS_FILES
 if(nodes[i].length>=uint32_t(FileBytes)){error("script too long");return;}
#endif
 script=Script{};memset(work,0,Scratch+ArgSpace);script.active=true;script.lesson=lesson;script.node=i;
 fmt("\r\n実行: %s  (0 + Enter / Ctrl+Cで中断)\r\n",name);
}
void Kernel::stopScript(const char* status){
 bool lesson=script.lesson;script=Script{};len=cursor=0;line[0]=0;overflow=false;shellEsc=0;shellUtf.reset();
 if(lesson){h.mode(led(),1);h.digital(led(),0);}
 fmt("\r\n[プログラム] %s\r\n",status);
 if(menuPage)showMenu();
 prompt();
}
bool Kernel::scriptAllowed(const char* c,bool red){
 if(!red){
  const char* allowed[]={"echo","gpio","adc","pwm","sleep","cat","ls","pwd","uptime","wc","grep","head","tail","ps","df","free"};
  for(auto name:allowed)if(eq(c,name))return true;
 }
 error("script: unsupported command or redirection");return false;
}
bool Kernel::scriptValue(const char* text,int32_t& value){
 if(*text=='$'||identifier(text)){
  if(*text=='$')text++;
  if(!identifier(text)){error("invalid variable name");return false;}
  for(unsigned i=0;i<Variables;i++){Variable v;memcpy(&v,work+i*sizeof(v),sizeof(v));if(v.name[0]&&eq(v.name,text)){value=v.value;return true;}}
  error("undefined variable");fmt("変数: %s\r\n",text);return false;
 }
 char* end;errno=0;long n=strtol(text,&end,10);
 if(errno||end==text||*end||n<INT32_MIN||n>INT32_MAX){error("expected integer or variable");return false;}
 value=int32_t(n);return true;
}
bool Kernel::scriptAssign(const char* name,int32_t value){
 if(!identifier(name)){error("variable name: ASCII letters/digits/_ (1..11 bytes, first not digit)");return false;}
 int slot=-1;
 for(unsigned i=0;i<Variables;i++){Variable v;memcpy(&v,work+i*sizeof(v),sizeof(v));if(v.name[0]&&eq(v.name,name)){slot=i;break;}if(!v.name[0]&&slot<0)slot=i;}
 if(slot<0){error("variable table full (16 variables)");return false;}
 Variable v{};strcpy(v.name,name);v.value=value;memcpy(work+slot*sizeof(v),&v,sizeof(v));return true;
}
bool Kernel::scriptExpand(int argc,char** argv){
 for(int i=1;i<argc;i++)if(argv[i][0]=='$'){
  int32_t value;if(!scriptValue(argv[i],value))return false;
  char* dest=work+Scratch+i*ArgumentBytes;snprintf(dest,ArgumentBytes,"%ld",(long)value);argv[i]=dest;
 }
 return true;
}
void Kernel::scriptControl(int argc,char** argv){
 if(!script.active||!eq(argv[0],"sleep")){error("let/if/else/endif/repeat/end/sleep are for sh scripts");return;}
 unsigned n=0;
 if(argc!=2||!smallNumber(argv[1],60000,n)){error("usage: sleep MS (0..60000)");return;}
 script.waiting=n!=0;script.due=h.now()+n;
}
bool Kernel::scriptDirective(char* text){
 while(*text==' '||*text=='\t')text++;
 size_t len=strcspn(text," \t");
 auto word=[&](const char* w){return strlen(w)==len&&!strncmp(text,w,len);};
 bool loop=word("repeat"),endLoop=word("end"),cond=word("if"),otherwise=word("else"),endIf=word("endif"),let=word("let");
 Frame current{};if(script.depth)current=frameAt(work,script.depth-1);
 bool enabled=!script.depth||(current.flags&Enabled);
 // Non-structural statements in a skipped branch have no side effects.
 if(!loop&&!endLoop&&!cond&&!otherwise&&!endIf&&!let)return !enabled;
 if(let&&!enabled)return true;
 char* argv[6];int argc=0;
 while(*text){while(*text==' '||*text=='\t')text++;if(!*text)break;
  if(argc==6){error("too many directive arguments");return true;}argv[argc++]=text;
  while(*text&&*text!=' '&&*text!='\t')text++;
  if(*text)*text++=0;
 }
 if(let){
  if(argc<4||!eq(argv[2],"=")){error("usage: let NAME = VALUE | LEFT OP RIGHT | adc CHANNEL");return true;}
  int32_t a=0,b=0;int64_t result=0;
  if(argc==4){if(!scriptValue(argv[3],a))return true;result=a;}
  else if(argc==5&&(eq(argv[3],"adc")||eq(argv[3],"gpio"))){
   if(!scriptValue(argv[4],a))return true;
   if(eq(argv[3],"adc")){if(!analogOk(a)){error(adcError);return true;}result=h.analog(a);}
   else{if(!pinOk(a)){error(pinError);return true;}result=h.digital(a);}
  }else if(argc==6){
   if(!scriptValue(argv[3],a)||!scriptValue(argv[5],b))return true;
   const char* op=argv[4];
   if(eq(op,"+"))result=int64_t(a)+b;
   else if(eq(op,"-"))result=int64_t(a)-b;
   else if(eq(op,"*"))result=int64_t(a)*b;
   else if(eq(op,"/")||eq(op,"%")){if(!b){error("division by zero");return true;}result=eq(op,"/")?int64_t(a)/b:int64_t(a)%b;}
   else{error("arithmetic operator: + - * / %");return true;}
  }else{error("invalid let expression");return true;}
  if(result<INT32_MIN||result>INT32_MAX){error("integer overflow (signed 32-bit)");return true;}
  scriptAssign(argv[1],int32_t(result));return true;
 }
 if(loop||cond){
  if(argc!=(loop?2:4)){error(loop?"usage: repeat N":"usage: if LEFT OP RIGHT");return true;}
  if(script.depth>=Nesting){error("control nesting limit (6)");return true;}
  Frame f{};f.kind=loop?Loop:Conditional;f.pos=script.pos;f.row=script.row;
  bool run=enabled;
  if(loop){if(enabled){int32_t n;if(!scriptValue(argv[1],n))return true;if(n<1||n>100){error("repeat count must be 1..100");return true;}f.remaining=n;}}
  else{
   const char* op=argv[2];int kind=eq(op,"==")?1:eq(op,"!=")?2:eq(op,"<")?3:eq(op,"<=")?4:eq(op,">")?5:eq(op,">=")?6:0;
   if(!kind){error("comparison operator: == != < <= > >=");return true;}
   if(enabled){int32_t a,b;if(!scriptValue(argv[1],a)||!scriptValue(argv[3],b))return true;
    run=kind==1?a==b:kind==2?a!=b:kind==3?a<b:kind==4?a<=b:kind==5?a>b:a>=b;
   }
  }
  f.flags=(enabled?ParentEnabled:0)|(run?Enabled:0);
  frameSet(work,script.depth++,f);return true;
 }
 if(argc!=1||!script.depth){error("unmatched end / else / endif");return true;}
 if(otherwise){
  if(current.kind!=Conditional||current.flags&HasElse){error("else without matching if, or duplicate else");return true;}
  current.flags=(current.flags&ParentEnabled)|HasElse|((current.flags&ParentEnabled)&&!(current.flags&Enabled)?Enabled:0);
  frameSet(work,script.depth-1,current);
 }else if(endIf){
  if(current.kind!=Conditional){error("endif must match if");return true;}script.depth--;
 }else if(endLoop){
  if(current.kind!=Loop){error("end must match repeat");return true;}
  if((current.flags&Enabled)&&current.remaining>1){current.remaining--;script.pos=current.pos;script.row=current.row;frameSet(work,script.depth-1,current);}
  else script.depth--;
 }
 return true;
}
void Kernel::scriptTick(){
 if(script.waiting){if(int32_t(h.now()-script.due)<0)return;script.waiting=false;}
 const size_t size=nodes[script.node].length;
 if(script.pos>=size){
  if(script.depth){Frame f=frameAt(work,script.depth-1);fmt("エラー: %u行目までに %s がありません。\r\n",(unsigned)script.row,f.kind==Loop?"end":"endif");stopScript("エラーで停止");}
  else stopScript("実行完了");
  return;
 }
 if(script.steps>=MaxSteps){stopScript("実行行数の上限 (10000) に達しました");return;}
 script.steps++;
 size_t n=0;bool tooLong=false;script.row++;
 while(script.pos<size){char c=fileByte(script.node,script.pos++);if(!c){stopScript("保存データを読み込めません。先生に相談してください。");return;}if(c=='\n')break;if(c=='\r'&&(script.pos==size||fileByte(script.node,script.pos)=='\n'))continue;if(n+1<sizeof(line))line[n++]=c;else tooLong=true;}
 if(n&&line[n-1]=='\r')n--;
 line[n]=0;
 if(tooLong||!utf8::valid(line,n,true)||strchr(line,'\r')){fmt("エラー: %u行目の長さまたは文字が無効です。\r\n",(unsigned)script.row);stopScript("エラーで停止");return;}
 char* text=line;while(*text==' '||*text=='\t')text++;
 if(!*text||*text=='#')return;
 commandError=false;
 if(!scriptDirective(text))execute(line);
 if(commandError){fmt("エラー: %u行目。help / guide で使い方を確認してください。\r\n",(unsigned)script.row);stopScript("エラーで停止");}
}
}
