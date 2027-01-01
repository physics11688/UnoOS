#include "kernel.h"
#include "UiText.h"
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
  message(UNOOS_FILES?ui::mainMenuFiles:ui::mainMenu);
  if(runtime)message(ui::pythonMenu);
  message(ui::shellMenu);
  message(simpleUI?ui::simpleMode:ui::ansiMode);
  message(ui::selection);
 }else if(menuPage==2){
 #if UNOOS_FILES
  fmt("\r\n===== LED・センサー実験 =====\r\n 1  LEDを点灯 (GPIO%d)\r\n",led());
  message(ui::ledActions);
  fmt(" 5  アナログ入力 0 (GPIO%d) を読む\r\n",h.analogPin(0));
  message(ui::ledWiring);
#else
  message(ui::ledMenu);
#endif
 }else if(menuPage==3){
  char b[96];path(browserDir,b,sizeof(b));fmt("\r\n===== ファイル: %s =====\r\n",b);
  unsigned index=0;
  for(int i=1;i<Nodes;i++)if(nodes[i].used&&nodes[i].parent==browserDir){
   index++;if(nodes[i].dir)fmt(" %2u  %s/\r\n",index,nodes[i].name);
   else fmt(" %2u  %s (%u B)\r\n",index,nodes[i].name,(unsigned)nodes[i].length);
  }
  if(!index)message(ui::emptyDir);
  message(ui::fileActions);
 }else if(menuPage==4){
  message(UNOOS_FILES?ui::newNameFiles:ui::newName);
 }else if(menuPage==5){
  message(ui::sensorMenu);
 }
}
void Kernel::guide(){
 message(ui::guide);
}
bool Kernel::menuSelect(const char* s){
 if(!menuPage||menuPage==4)return false;
 // The line editor accepts ordinary shell commands from guided menus too.
 while(*s==' '||*s=='\t')s++;
 if(!*s){showMenu();return true;}
 unsigned n=0;const char* p=s;while(*p>='0'&&*p<='9')p++;
 if(p>s){const char* q=p;while(*q==' '||*q=='\t')q++;if(!*q){
  char number[4];size_t size=p-s;if(size>=sizeof(number)){message(ui::badNumber);return true;}
  memcpy(number,s,size);number[size]=0;if(!smallNumber(number,Nodes,n)){message(ui::badNumber);return true;}menuChoice(n);return true;
 }}
 if(menuPage==3&&(eq(s,"n")||eq(s,"N"))){menuPage=4;showMenu();return true;}
 return false;
}
bool Kernel::menuFilePath(const char* name,char* outPath){
 path(browserDir,outPath,96);size_t size=strlen(outPath),n=strlen(name);
 if(*outPath!='/'||!n||n>=NameBytes||eq(name,".")||eq(name,"..")||strchr(name,'/')||!utf8::valid(name,n)||size+1+n>=96){
  message(ui::invalidName);return false;
 }
 if(size>1)outPath[size++]='/';
 memcpy(outPath+size,name,n+1);return true;
}
void Kernel::menuName(const char* name){
 if(!*name||eq(name,"0")){menuPage=3;showMenu();return;}
 char b[96];if(!menuFilePath(name,b))return;
 if(child(browserDir,name)>=0){message(ui::duplicateName);return;}
 menuPage=3;editOpen(b,false,nullptr,simpleUI);if(!ed.active)showMenu();
}
void Kernel::menuChoice(unsigned choice){
 auto lessonRun=[&](const char* file){
  if(resolve(file)<0){message(ui::saveFirst);return;}
  for(auto& t:tasks)if(t.used&&t.kind==1&&t.pin==led()){message(ui::stopBlink);return;}
  startScript(file,true);
 };
 if(menuPage==1){
  switch(choice){
   case 0:menuPage=0;message(ui::shellMode);return;
   case 1:editOpen(Memo,false,nullptr,simpleUI);if(!ed.active)showMenu();return;
   case 2:{int home=resolve("/home");if(home<0||!nodes[home].dir){message(ui::noHome);return;}
    browserDir=home;menuPage=3;showMenu();return;}
   case 3:menuPage=2;showMenu();return;
   case 4:editOpen(Lesson,false,LED(lessonCode),simpleUI);if(!ed.active)showMenu();return;
   case 5:if(resolve(Lesson)<0){message(ui::createFirst);return;}lessonRun(Lesson);return;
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
   h.mode(led(),1);h.digital(led(),choice==1);message(choice==1?ui::ledOn:ui::ledOff);return;
  }
  if(choice==3){
   char a[]="spawn",b[]="blink",c[4],d[]="500";c[0]=char('0'+led()/10);c[1]=char('0'+led()%10);c[2]=0;char* argv[]={a,b,c,d};
   commandError=false;command(4,argv);if(!commandError)message(ui::blinking);else message(ui::blinkFail);return;
  }
  if(choice==5){fmt("A0 = %d / 1023\r\n",h.analog(0));message(ui::sensorWarning);return;}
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
 message(ui::badChoice);
}
void Kernel::startScript(const char* name,bool lesson){
 int i=regularFile(name);if(i<0){message(ui::saveFile);return;}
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
 while(script.pos<size){char c=fileByte(script.node,script.pos++);if(!c){stopScript("保存データを読み込めません。先生に相談してください。");return;}if(c=='\n')break;if(c=='\r'&&(script.pos==size||fileByte(script.node,script.pos)=='\n'))continue;if(n+1<LineBytes)line[n++]=c;else tooLong=true;}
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
