#include "kernel.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>

namespace uno {
namespace {
constexpr const char* Memo="/home/メモ.txt";
constexpr const char* Lesson="/home/led.sh";
constexpr const char lessonCode[]=
 "# LEDを3回点滅させよう\n"
 "repeat 3\n"
 "  gpio 13 1\n"
 "  sleep 300\n"
 "  gpio 13 0\n"
 "  sleep 300\n"
 "end\n"
 "echo \"できた！\"\n";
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
   " 3  Arduino LED・センサー実験\r\n"
   " 4  LEDプログラムを作る\r\n"
   " 5  LEDプログラムを実行する\r\n"
   " 6  はじめてガイド\r\n"
   " 7  編集モードを切り替える\r\n"
   " 0  コマンド入力に切り替える\r\n");
  h.output(simpleUI?"編集: かんたんモード (Arduino IDE シリアルモニタ対応)\r\n":"編集: microモード (ANSI対応ターミナル用)\r\n");
  h.output("番号を入力してEnter。コマンドも直接入力できます。\r\n");
 }else if(menuPage==2){
  h.output("\r\n===== Arduino 実験 =====\r\n"
   " 1  LEDを点灯 (D13)\r\n"
   " 2  LEDを消灯\r\n"
   " 3  LEDを点滅 (0.5秒ごと)\r\n"
   " 4  点滅を停止\r\n"
   " 5  アナログ入力 A0 を読む\r\n"
   " 0  戻る\r\n"
   "※ D13の基板LEDを使います。外部回路は先生と確認してください。\r\n");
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
  h.output("\r\n新しいファイル名を入力してください (例: report.txt、実験.txt)。\r\n0 または空行で戻ります。名前は最大23バイトです。\r\n");
 }
}
void Kernel::guide(){
 h.output("\r\n===== 最初の3つのチャレンジ =====\r\n"
 "1. メモ: menu → 1 → 1で行を追加 → 5で保存して戻る。\r\n"
 "2. LED: menu → 3 → 1で点灯、2で消灯。基板のLEDを観察しよう。\r\n"
 "3. プログラム: menu → 4 → 2で行を選び、数字を変える → 5で保存。\r\n"
 "   メインメニューの5で実行します。0 + Enterで停止できます。\r\n"
 "   repeat は繰り返し回数、sleep は待ち時間 (ミリ秒) です。\r\n"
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
 if(menuPage==1){
  switch(choice){
   case 0:menuPage=0;h.output("コマンド入力です。menu でいつでも戻れます。\r\n");return;
   case 1:editOpen(Memo,false,nullptr,simpleUI);if(!ed.active)showMenu();return;
   case 2:{int home=resolve("/home");if(home<0||!nodes[home].dir){h.output("/home がありません。mkdir /home で作成できます。\r\n");return;}
    browserDir=home;menuPage=3;showMenu();return;}
   case 3:menuPage=2;showMenu();return;
   case 4:editOpen(Lesson,false,lessonCode,simpleUI);if(!ed.active)showMenu();return;
   case 5:
    if(resolve(Lesson)<0){h.output("先に 4 でプログラムを作成し、保存してください。\r\n");return;}
    for(auto& t:tasks)if(t.used&&t.kind==1&&t.pin==13){h.output("先に実験メニューでLEDの点滅を停止してください。\r\n");return;}
    startScript(Lesson,true);return;
   case 6:guide();return;
   case 7:simpleUI=!simpleUI;showMenu();return;
   default:break;
  }
 }else if(menuPage==2){
  // Deterministic LED state: stop D13's blink task before manual changes.
  if(choice==0){menuPage=1;showMenu();return;}
  if(choice==1||choice==2||choice==4){
   for(auto& t:tasks)if(t.used&&t.kind==1&&t.pin==13)t=Task{};
   h.mode(13,1);h.digital(13,choice==1);h.output(choice==1?"LEDを点灯しました。\r\n":"LEDを消灯しました。\r\n");return;
  }
  if(choice==3){
   char a[]="spawn",b[]="blink",c[]="13",d[]="500";char* argv[]={a,b,c,d};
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
 h.output("その番号はありません。menu でメニューを確認できます。\r\n");
}
void Kernel::startScript(const char* name,bool lesson){
 int i=regularFile(name);if(i<0){h.output("先にファイルを保存してください。\r\n");return;}
 script=Script{};script.active=true;script.lesson=lesson;script.node=i;
 fmt("\r\n実行: %s  (0 + Enter / Ctrl+Cで中断)\r\n",name);
}
void Kernel::stopScript(const char* status){
 bool lesson=script.lesson;script=Script{};len=cursor=0;line[0]=0;overflow=false;shellEsc=0;shellUtf.reset();
 if(lesson){h.mode(13,1);h.digital(13,0);}
 fmt("\r\n[プログラム] %s\r\n",status);
 if(menuPage)showMenu();
 prompt();
}
bool Kernel::scriptAllowed(const char* c,bool red){
 if(!red){
  const char* allowed[]={"echo","gpio","adc","pwm","sleep","repeat","end","cat","ls","pwd","uptime","wc","grep","head","tail","ps","df","free"};
  for(auto name:allowed)if(eq(c,name))return true;
 }
 error("script: unsupported command or redirection");return false;
}
void Kernel::scriptControl(int argc,char** argv){
 if(!script.active){error("sleep/repeat/end are for sh scripts");return;}
 unsigned n=0;
 if(eq(argv[0],"sleep")){
  if(argc!=2||!smallNumber(argv[1],60000,n)){error("usage: sleep MS (0..60000)");return;}
  script.waiting=n!=0;script.due=h.now()+n;
 }else if(eq(argv[0],"repeat")){
  if(argc!=2||script.remaining||!smallNumber(argv[1],100,n)||!n){error("usage: repeat N (1..100, no nesting)");return;}
  script.remaining=n;script.loopPos=script.pos;script.loopRow=script.row;
 }else{
  if(argc!=1||!script.remaining){error("end without repeat");return;}
  if(--script.remaining){script.pos=script.loopPos;script.row=script.loopRow;}
 }
}
void Kernel::scriptTick(){
 if(script.waiting){if(int32_t(h.now()-script.due)<0)return;script.waiting=false;}
 const size_t size=nodes[script.node].length;
 if(script.pos>=size){if(script.remaining){fmt("エラー: %u行目までに end がありません。\r\n",(unsigned)script.row);stopScript("エラーで停止");}
  else stopScript("実行完了");
  return;
 }
 size_t n=0;bool tooLong=false;script.row++;
 while(script.pos<size){char c=fileByte(script.node,script.pos++);if(c=='\n')break;if(c=='\r'&&(script.pos==size||fileByte(script.node,script.pos)=='\n'))continue;if(n+1<sizeof(line))line[n++]=c;else tooLong=true;}
 if(n&&line[n-1]=='\r')n--;
 line[n]=0;
 if(tooLong||!utf8::valid(line,n,true)||strchr(line,'\r')){fmt("エラー: %u行目の長さまたは文字が無効です。\r\n",(unsigned)script.row);stopScript("エラーで停止");return;}
 const char* text=line;while(*text==' '||*text=='\t')text++;
 if(!*text||*text=='#')return;
 // Foreground script reuses the shell line buffer. Writes, nested runs and
 // interactive commands are excluded so the Flash source cannot move.
 execute(line);
 if(commandError){fmt("エラー: %u行目。help / guide で使い方を確認してください。\r\n",(unsigned)script.row);stopScript("エラーで停止");}
}
}
