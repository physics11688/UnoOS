#include "kernel.h"
#include <string.h>

namespace uno {
namespace {
const char* fileError(FileResult r){
 switch(r){
  case FileResult::Missing:return "file not found";
  case FileResult::Directory:return "is a directory";
  case FileResult::TooLarge:return "source exceeds workspace";
  case FileResult::InvalidText:return "invalid UTF-8 source";
  case FileResult::IoError:return "storage I/O failed";
  default:return "invalid file path";
 }
}
}
FileResult Kernel::readText(const char* path,char* dst,size_t capacity,size_t& length){
 if(!runtimeActive)return FileResult::Busy;
 return loadText(path,dst,capacity,length);
}
FileResult Kernel::writeText(const char* path,const char* src,size_t length){
 if(!runtimeActive)return FileResult::Busy;
 if(!src)return FileResult::InvalidPath;
 if(length>=FileBytes)return FileResult::TooLarge;
 if(!utf8::valid(src,length,true))return FileResult::InvalidText;
 return storeText(path,src,length);
}
// Like MicroPython, a saved main.py starts at power-on. The delay leaves time to
// stop a program that would otherwise lock the user out at every boot.
void Kernel::offerAutorun(){
 int i=runtime?resolve(AutorunFile):-1;
 if(i<0||nodes[i].dir||!nodes[i].length)return;
 autorunPending=true;autorunAt=h.now()+AutorunDelay;
 h.output("\r\nmain.py を2秒後に自動実行します。何かキーを押すと中止します。\r\n");
}
void Kernel::autorunTick(){
 if(int32_t(h.now()-autorunAt)<0)return;
 autorunPending=false;h.output("\r\n");startRuntime(AutorunFile);
 if(!runtimeActive)prompt();
}
// Consume the key that cancels, so it cannot also choose a menu entry. An escape
// sequence has to reach the shell complete.
bool Kernel::cancelAutorun(char c){
 autorunPending=false;sawCR=c=='\r';
 h.output("\r\n自動実行を中止しました。\r\n");prompt();return c!=27;
}
void Kernel::startRuntime(const char* file){
 if(!runtime){error("Python runtime not installed");h.output("Python処理系はまだ組み込まれていません。UnoOS単体版です。\r\n");return;}
 // Do not let an OS GPIO task contend with the language runtime. Non-GPIO
 // counters are paused and rescheduled on exit (no burst of overdue ticks).
 for(const auto& t:tasks)if(t.used&&t.kind==1){
  error("stop GPIO blink jobs before Python (ps / kill PID)");
  h.output("先にLED点滅タスクを停止してください。\r\n");return;
 }
 size_t length=0;const char* text=nullptr;
 memset(work,0,sizeof(work));
 if(file){
  int i=resolve(file);if(i>0&&isLong(i))text=longText(i);
  FileResult r=text?FileResult::Ok:loadText(file,work,sizeof(work),length);
  if(r!=FileResult::Ok){error(fileError(r));h.output("Pythonファイルを開けませんでした。\r\n");return;}
 }
 runtimeActive=true;
 h.output("Pythonモード (Ctrl+CでUnoOSへ戻る)\r\n");
 const RuntimeState state=runtime->begin(*this,work,sizeof(work),length,!file);
 if(text&&state==RuntimeState::Running)runtime->longProgram(text);
 runtimeState(state,false);
}
void Kernel::runtimeState(RuntimeState state,bool promptAfter){
 if(state==RuntimeState::Running)return;
 finishRuntime(state==RuntimeState::Finished?RuntimeStop::Finished:state==RuntimeState::Interrupted?RuntimeStop::Interrupted:RuntimeStop::Failed,promptAfter);
}
void Kernel::finishRuntime(RuntimeStop reason,bool promptAfter){
 if(!runtimeActive)return;
 runtime->end(reason);runtimeActive=false;
#if UNOOS_FILES
 refresh(); // the program may have written files
#endif
 work[0]=0;
 len=cursor=0;line[0]=0;overflow=false;shellEsc=shellSeqLen=0;shellUtf.reset();
 uint32_t now=h.now();for(auto& t:tasks)if(t.used)t.due=now+t.interval;
 if(reason!=RuntimeStop::Reset)h.output(reason==RuntimeStop::Interrupted?"\r\n[Python] 中断しました。\r\n":reason==RuntimeStop::Failed?"\r\n[Python] エラーで終了しました。\r\n":"\r\n[Python] 終了しました。\r\n");
 if(promptAfter){if(menuPage)showMenu();prompt();}
}
}
