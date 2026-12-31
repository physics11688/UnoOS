#pragma once
#include <stdint.h>
#include <stddef.h>
#include "utf8.h"
#include "runtime.h"

namespace uno {
// Select the larger profile in this header (or compile with -DUNOOS_ROOMY=1).
#ifndef UNOOS_ROOMY
#define UNOOS_ROOMY 0
#endif
constexpr int Nodes=24, FileBytes=2048, BankBytes=4096, BlockBytes=1024,
              UndoBytes=UNOOS_ROOMY?2048:512, UndoSteps=5, NameBytes=24, Tasks=8, LineBytes=192, HistoryBytes=256, QueryBytes=64;
static_assert(FileBytes<=65535 && BankBytes<=65535 && UndoBytes<=65535,"16-bit buffer indexes");
struct HAL {
  virtual uint32_t now()=0;
  virtual void output(const char*)=0;
  virtual void mode(int pin,int mode)=0; // 0 input, 1 output, 2 pullup
  virtual int digital(int pin)=0;
  virtual void digital(int pin,int val)=0;
  virtual int analog(int pin)=0;
  virtual void pwm(int pin,int val)=0;
  virtual void reboot()=0;
  virtual int storeSize()=0;
  virtual uint8_t loadByte(int)=0;
  virtual bool eraseBlock(int)=0;
  virtual bool programBlock(int,const uint8_t*)=0;
  virtual ~HAL() {}
};
// RAM layout only. FlashFS serializes fields individually in the original format.
struct Node { uint16_t offset,length; char name[NameBytes]; uint8_t used:1,dir:1,parent:5; };
struct Task { uint32_t interval,due,count; uint8_t pid,pin; uint8_t used:1,kind:2,state:1; };
static_assert(Nodes<=32,"five-bit node index");
class Kernel : private RuntimeHost {
  HAL& h;
  LanguageRuntime* runtime=nullptr;
  bool runtimeActive=false;
  // Mutually exclusive owners: editor (text + tail clipboard), shell
  // capture/copy, sh scratch, optional foreground language runtime.
  char work[FileBytes]{};
  void startRuntime(const char* file=nullptr);
  void runtimeState(RuntimeState,bool promptAfter);
  void finishRuntime(RuntimeStop,bool promptAfter);
  static constexpr const char* AutorunFile="/home/main.py";
  static constexpr uint32_t AutorunDelay=2000;
  bool autorunPending=false; uint32_t autorunAt=0;
  void offerAutorun(); void autorunTick(); bool cancelAutorun(char);
  FileResult readText(const char*,char*,size_t,size_t&) override;
  FileResult writeText(const char*,const char*,size_t) override;
  void print(const char* s) override {if(runtimeActive)h.output(s);}
  uint32_t millis() override {return h.now();}
  FileResult loadText(const char*,char*,size_t,size_t&);
  FileResult storeText(const char*,const char*,size_t,bool=false);
  FileResult storeAt(int,const char*,const char*,size_t,bool);
  Node nodes[Nodes]{};
  int8_t bank=-1; uint32_t generation=0, settingsEpoch=0; bool writeLocked=false;
  Task tasks[Tasks]{};
  uint8_t cwd=0, nextPid=2;
  uint32_t started=0;
  char line[LineBytes]{}, history[HistoryBytes]{}; uint16_t len=0, cursor=0, historyUsed=0, historyAt=HistoryBytes;
  uint8_t shellEsc=0, shellSeqLen=0, shellCols=66; char shellSeq[12]{};
  bool overflow=false, sawCR=false, batching=false, drawPending=false; utf8::Input shellUtf;
  void shellDraw(); void remember(); void recall(bool); void complete();
  uint8_t menuPage=0, browserDir=0; bool simpleUI=true;
  void showMenu(); void menuChoice(unsigned); void menuName(const char*); void guide();
  bool menuFilePath(const char*,char*); bool menuSelect(const char*);
  struct Script {
    uint32_t due=0; uint16_t pos=0, row=0, steps=0;
    int8_t node=-1; uint8_t depth=0, stopKey=0; bool active=false, waiting=false, lesson=false;
  } script;
  void startScript(const char*,bool=false); void scriptTick();
  void stopScript(const char*); bool scriptAllowed(const char*,bool);
  void scriptControl(int,char**); bool scriptDirective(char*); bool scriptValue(const char*,int32_t&); bool scriptAssign(const char*,int32_t); bool scriptExpand(int,char**);
  char pathBuf[96]{}; uint16_t captured=0; bool captureOn=false, captureFull=false, commandError=false;
  void out(const char*); void fmt(const char*,...); void error(const char*);
  int child(int,const char*) const; int resolve(const char*) const;
  bool parentOf(const char*,int&,char*) const; int create(int,const char*,bool);
  char fileByte(int,size_t) const;
  bool setFile(int,const char*,bool); bool commit(int=-1,const char* = "",bool=false);
  bool commitBytes(int,const char*,size_t,bool);
  bool mount(int,bool); bool blankStorage();
  void initFS(); void path(int,char*,size_t) const; bool writeFile(const char*,const char*,bool);
  bool readFile(const char*); int regularFile(const char*); bool readRange(int,size_t,size_t);
  void transfer(const char*,const char*,bool); bool deviceWrite(const char*,const char*);
  bool save(); bool load(); 
  struct EditState { uint16_t offset, at, removed, inserted, before, after; };
  struct Editor {
    bool active=false, dirty=false, confirm=false, cr=false, nano=false, selecting=false, undoLost=false, simple=false, typing=false, pasting=false, pasteStopped=false, autoIndent=true;
    uint8_t mode=0;
    uint16_t pos=0, size=0, top=0, left=0, anchor=0, goalCol=0xffff;
    bool screenValid=false, screenSelection=false;
    uint16_t screenTop=0, screenLeft=0, dirtyFirst=0xffff, dirtyLast=0;
    uint16_t queryLen=0, cutSize=0, savedSize=0; uint32_t savedHash=0;
    EditState history[UndoSteps]{}; char undo[UndoBytes]{};
    uint16_t undoUsed=0; uint8_t historySize=0, historyIndex=0; int8_t savedNode=-1;
  } ed;
  char* clipboard(){return work+FileBytes-ed.cutSize;}
  bool editCopy(size_t,size_t,bool);
  void editOpen(const char*,bool,const char* starter=nullptr,bool simple=false); void editInput(char); void editLineInput(char); void editLineAction(const char*); void editLineDraw(const char*); void editDraw(const char* = "");
  bool editSave(); void editClose(); bool editInsert(const char*,size_t,char prefix=0,bool coalesce=false);
  bool editReplace(size_t,size_t,const char*,size_t,size_t,char prefix=0,bool coalesce=false);
  bool editRecord(size_t,size_t,const char*,size_t,size_t,char,bool); void editDirty(); void editMark(size_t,size_t,const char*,size_t,char=0); void editUndo(bool); void editFind(); void editReset();
  size_t editStart(size_t) const; size_t editEnd(size_t) const;
  void execute(char*); void command(int,char**); void prompt();
public:
  explicit Kernel(HAL& hal,LanguageRuntime* app=nullptr):h(hal),runtime(app){}
  void boot(); void tick(); void input(char); void run(const char*);
  // Text files for the firmware's own settings, at any time.
  FileResult settings(const char* path,char* dst,size_t capacity,size_t& length){return loadText(path,dst,capacity,length);}
  // RAM-only token changes on successful mount or fresh filesystem, including format/load.
  uint32_t settingsRevision() const{return settingsEpoch;}
  bool busy() const {return runtimeActive;}
  void beginInputBatch(){batching=true;} void endInputBatch();
};
}
