#pragma once
#include <stdint.h>
#include <stddef.h>
#include "utf8.h"
#include "runtime.h"

namespace uno {
enum class CommandId : uint8_t;
// Select the larger profile in this header (or compile with -DUNOOS_ROOMY=1).
#ifndef UNOOS_ROOMY
#define UNOOS_ROOMY 0
#endif
// Boards with a file system of their own (MicroPython on Pico and ESP32) build
// with UNOOS_FILES=1: the node table then mirrors that file system.
#ifndef UNOOS_FILES
#define UNOOS_FILES 0
#endif
#if UNOOS_FILES
constexpr int Nodes=120, FileBytes=16384, UndoBytes=8192, UndoSteps=32, NameBytes=64, HistoryBytes=1024;
#else
#ifdef UNOPYTHON_R4_COMPACT
constexpr int UndoBytes=864;
#else
constexpr int UndoBytes=UNOOS_ROOMY?2048:512;
#endif
constexpr int Nodes=24, FileBytes=2048, UndoSteps=5, NameBytes=24, HistoryBytes=256;
#endif
constexpr int BankBytes=4096, BlockBytes=1024, Tasks=8, LineBytes=192, QueryBytes=64;
// Room for long programs, seen as a window of blocks that ends where the Flash
// ends. A board offers the blocks from areaFirst() on; by default none.
constexpr int AreaBlock=2048, AreaBlocks=32, LongBytes=16384, LongNote=5;
constexpr uint16_t LongMark=0xC000; // Node::offset of a long program: mark and first block
constexpr size_t LongUnit=64;       // a multiple of what the Flash writes at once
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
#if UNOOS_FILES
  // Paths are absolute UTF-8. Failures return false or -1, never throw.
  struct Listing {virtual void add(const char* path,bool dir,uint32_t bytes)=0;protected:~Listing()=default;};
  virtual bool list(Listing&)=0; // every directory before its contents
  virtual int read(const char* path,uint32_t at,char* dst,size_t n)=0;
  virtual bool write(const char* path,const char* src,size_t n,bool append)=0; // all or nothing
  virtual bool makeDir(const char* path)=0;
  virtual bool remove(const char* path)=0;
  virtual bool rename(const char* from,const char* to)=0;
  virtual bool copy(const char* from,const char* to)=0;
  virtual bool format()=0;
  virtual void space(uint32_t& bytes,uint32_t& free)=0;
  virtual void memory(uint32_t& bytes,uint32_t& free)=0;
  virtual const char* board()=0;
  virtual bool pinOk(int)=0;
  virtual int analogPin(int channel)=0; // its GPIO number, -1 for no such channel
  virtual int led()=0;
#else
  virtual int storeSize()=0;
  virtual uint8_t loadByte(int)=0;
  virtual bool eraseBlock(int)=0;
  virtual bool programBlock(int,const uint8_t*)=0;
  virtual int areaFirst(){return AreaBlocks;}
  virtual const char* area(int){return nullptr;} // readable like any memory
  virtual bool areaErase(int){return false;}     // one block
  virtual bool areaWrite(int,const char*,size_t){return false;} // erased, within one block, multiples of LongUnit
#endif
  virtual ~HAL() {}
};
#if UNOOS_FILES
constexpr char pinError[]="no such pin on this board (see ls /dev)", adcError[]="no such ADC channel (see ls /dev)",
                  pwmError[]="usage: pwm PIN VALUE (0..255); pins: ls /dev";
#else
constexpr char pinError[]="digital pin must be 0..13", adcError[]="ADC channel must be 0..5",
                  pwmError[]="PWM pin: 3,5,6,9,10,11; value: 0..255";
#endif
// RAM layout only. FlashFS serializes fields individually in the original format.
#if UNOOS_FILES
struct Node { uint32_t length; char name[NameBytes]; uint8_t used:1,dir:1,stored:1; uint8_t parent; };
static_assert(Nodes<=127,"signed 8-bit node index");
#else
struct Node { uint16_t offset,length,nameAt; uint8_t initial; uint8_t used:1,dir:1,parent:5; };
static_assert(sizeof(Node)==8,"FlashFS index size");
static_assert(Nodes<=32,"five-bit node index");
#endif
struct Task { uint32_t interval,due,count; uint8_t pid,pin; uint8_t used:1,kind:2,state:1; };
class Kernel : private RuntimeHost {
  HAL& h;
#if UNOOS_FILES
  mutable char page[256]; mutable int8_t pageNode=-1; mutable uint32_t pageAt=0; mutable bool readFault=false; uint16_t skipped=0;
  void refresh();
  bool pinOk(long p) const {return p>=0&&p<=MaxPin&&h.pinOk(int(p));}
  bool analogOk(long c) const {return c>=0&&c<=255&&h.analogPin(int(c))>=0;}
  bool pwmPin(int p) const {return pinOk(p);}
  int led() const {return h.led();}
  static constexpr int MaxPin=63;
  bool storageFault(int) const {bool f=readFault;readFault=false;return f;}
#else
  static bool pinOk(long p) {return p>=0&&p<=MaxPin;}
  static bool analogOk(long c) {return c>=0&&c<=5;}
  static bool pwmPin(int p) {return p==3||p==5||p==6||p==9||p==10||p==11;}
  static constexpr int led() {return 13;}
  static constexpr int MaxPin=13;
  bool storageFault(int i) const {return nodes[i].offset<0xfffe&&!h.storeSize();}
#endif
  LanguageRuntime* runtime=nullptr;
  bool runtimeActive=false, autorunPending=false, writeLocked=false;
  int8_t bank=-1;
  // Mutually exclusive owners: editor (text + tail clipboard), shell
  // capture/copy, sh scratch, optional foreground language runtime.
  alignas(4) char work[FileBytes]{};
  void startRuntime(const char* file=nullptr);
  void runtimeState(RuntimeState,bool promptAfter);
  void finishRuntime(RuntimeStop,bool promptAfter);
  static constexpr const char* AutorunFile="/home/main.py";
  static constexpr uint32_t AutorunDelay=2000;
  uint32_t autorunAt=0;
  void offerAutorun(); void autorunTick(); bool cancelAutorun(char);
  FileResult readText(const char*,char*,size_t,size_t&) override;
  FileResult writeText(const char*,const char*,size_t) override;
  void print(const char* s) override {if(runtimeActive)h.output(s);}
  uint32_t millis() override {return h.now();}
  FileResult loadText(const char*,char*,size_t,size_t&);
  FileResult storeText(const char*,const char*,size_t,bool=false);
  FileResult storeAt(int,const char*,const char*,size_t,bool);
  Node nodes[Nodes]{};
  struct Name {char text[NameBytes];};
  Name nodeName(int i) const;
#if !UNOOS_FILES
  // A transaction introduces at most one new or renamed path component.
  Name pendingName{};
  void stageName(int i,const char* text);
#endif
  uint32_t generation=0, settingsEpoch=0;
  Task tasks[Tasks]{};
  uint32_t started=0;
  uint8_t cwd=0, nextPid=2;
  static constexpr int PathBytes=96;
#ifdef UNOPYTHON_R4_COMPACT
  // History survives Python. Line, redirection path and undo data do not.
  char *const line;
#else
  char line[LineBytes+PathBytes+UndoBytes]{};
#endif
  char* pathBuf(){return line+LineBytes;}
  char* undoStorage(){return pathBuf()+PathBytes;}
  char history[HistoryBytes]{}; uint16_t len=0, cursor=0, historyUsed=0, historyAt=HistoryBytes;
  uint8_t shellEsc=0, shellSeqLen=0, shellCols=66; char shellSeq[12]{};
  bool overflow=false, invalidInput=false, sawCR=false, batching=false, drawPending=false; utf8::Input shellUtf;
  void shellDraw(); void remember(); void recall(bool); void complete();
  uint8_t menuPage=0, browserDir=0; bool simpleUI=true;
  void showMenu(); void menuChoice(unsigned); void menuName(const char*); void guide();
  bool menuFilePath(const char*,char*); bool menuSelect(const char*);
  struct Script {
    uint32_t due=0; uint16_t pos=0, row=0, steps=0;
    int8_t node=-1; uint8_t depth=0, stopKey=0; bool active=false, waiting=false, lesson=false;
  } script;
  void startScript(const char*,bool=false); void scriptTick();
  void stopScript(const char*);
  void scriptControl(int,char**); bool scriptDirective(char*); bool scriptValue(const char*,int32_t&); bool scriptAssign(const char*,int32_t); bool scriptExpand(int,char**);
  uint16_t captured=0; bool captureOn=false, captureFull=false, commandError=false;
  void out(const char*); void fmt(const char*,...); void error(const char*);
  int child(int,const char*) const; int resolve(const char*) const;
  bool parentOf(const char*,int&,char*) const; int create(int,const char*,bool);
  char fileByte(int,size_t) const;
  bool setFile(int,const char*,bool); bool commit(int=-1,const char* = "",bool=false);
  bool commitBytes(int,const char*,size_t,bool);
#if !UNOOS_FILES
  bool mount(int,bool); bool blankStorage();
#endif
#if !UNOOS_FILES
  // last: block of the newest complete upload, 0 for none; next: where to look for room.
  struct Upload {uint16_t size=0,lastSize=0,length=0;uint8_t first=0,last=0,next=0;bool same=false;uint32_t keep=0;} upload;
  bool damaged=false; // a long program was lost, e.g. overwritten by a larger firmware
  bool isLong(int) const; bool longFits(size_t,size_t) const; const char* longText(int) const;
  uint32_t blocksInUse() const; bool areaWrite(size_t,const char*,size_t);
  FileResult longMove(size_t); FileResult longCopy(size_t); FileResult longAside(); FileResult longWrite(const char*,size_t);
  size_t longCapacity() const override; void longBegin() override; FileResult longAdd(const char*,size_t) override;
  FileResult longEnd(const char*,size_t,const char*&,size_t&) override; FileResult longSave(const char*) override;
  bool longBase(const char*&,size_t&) override; void longKeep(bool) override; bool longForget() override;
  size_t storedBytes(int) const; uint32_t areaSum(size_t,size_t) const;
#else
  bool isLong(int) const {return false;} const char* longText(int) const {return nullptr;}
#endif
  void initFS(); void path(int,char*,size_t) const; bool writeFile(const char*,const char*,bool);
  bool readFile(const char*); int regularFile(const char*); bool readRange(int,size_t,size_t);
  void transfer(const char*,const char*,bool); bool deviceWrite(const char*,const char*);
  bool save(); bool load();
  // The parts that differ between the UNO's own Flash format and a file system.
  const char* version(); void mountAll(); void memoryInfo(); void storageInfo(); void formatAll();
  void defaultText(int,uint16_t,uint16_t); bool added(int); bool erased(int);
  struct EditState { uint16_t offset, at, removed, inserted, before, after; };
  struct Editor {
    bool active=false, dirty=false, confirm=false, cr=false, nano=false, selecting=false, undoLost=false, simple=false, typing=false, pasting=false, pasteStopped=false, autoIndent=true;
    uint8_t mode=0;
    uint16_t pos=0, size=0, top=0, left=0, anchor=0, goalCol=0xffff;
    bool screenValid=false, screenSelection=false;
    uint16_t screenTop=0, screenLeft=0, dirtyFirst=0xffff, dirtyLast=0;
    uint16_t queryLen=0, cutSize=0, savedSize=0; uint32_t savedHash=0;
    EditState history[UndoSteps]{};
    uint16_t undoUsed=0; uint8_t historySize=0, historyIndex=0; int8_t savedNode=-1;
  } ed;
  char* clipboard(){return work+FileBytes-ed.cutSize;}
  bool editCopy(size_t,size_t,bool);
  void editOpen(const char*,bool,const char* starter=nullptr,bool simple=false); void editInput(char); void editLineInput(char); void editLineAction(const char*); void editLineDraw(const char*); void editDraw(const char* = "");
  bool editSave(); void editClose(); bool editInsert(const char*,size_t,char prefix=0,bool coalesce=false);
  bool editReplace(size_t,size_t,const char*,size_t,size_t,char prefix=0,bool coalesce=false);
  bool editRecord(size_t,size_t,const char*,size_t,size_t,char,bool); void editDirty(); void editMark(size_t,size_t,const char*,size_t,char=0); void editUndo(bool); void editFind(); void editReset();
  size_t editStart(size_t) const; size_t editEnd(size_t) const;
  void execute(char*); void command(CommandId,int,char**); void prompt();
public:
#ifdef UNOPYTHON_R4_COMPACT
  static constexpr int IdleBytes=LineBytes+PathBytes+UndoBytes;
  Kernel(HAL& hal,LanguageRuntime& app,char* storage)
    :h(hal),runtime(&app),line(storage){}
#else
  explicit Kernel(HAL& hal,LanguageRuntime* app=nullptr):h(hal),runtime(app){}
#endif
  void boot(); void tick(); void input(char); void run(const char*);
  // Text files for the firmware's own settings, at any time.
  FileResult settings(const char* path,char* dst,size_t capacity,size_t& length){return loadText(path,dst,capacity,length);}
  // RAM-only token changes on successful mount or fresh filesystem, including format/load.
  uint32_t settingsRevision() const{return settingsEpoch;}
  bool busy() const {return runtimeActive;}
  void beginInputBatch(){batching=true;} void endInputBatch();
};
}
