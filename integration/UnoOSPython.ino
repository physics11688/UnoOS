// UnoOS and UnoPython in one firmware. tools/build_integrated.py puts this file
// and the sources of both projects into one sketch directory.
#include <DataFlashBlockDevice.h>
#include "BoardHAL.h"
#include "UnoBoardIO.h"
#include "UnoPythonRuntime.h"

// UnoOS runs on raw terminals, where a bare LF would not return to column 0.
struct PythonIO : BoardIO {
  void text(const char* s) override {
    uno::crlf(s,[](const char* p,size_t n){Serial.write((const uint8_t*)p,n);});
  }
  bool wifiSaved(char (&name)[33],char (&password)[64]) override;
};

static BoardHAL board;
static PythonIO pythonIO;
static UnoVM vm(pythonIO);
static uno::UnoPythonRuntime python(vm);
static uno::Kernel kernel(board,&python);
bool PythonIO::wifiSaved(char (&name)[33],char (&password)[64]) {return python.wifi(name,password);}

void setup() { board.begin(); kernel.boot(); }
void loop() { pythonIO.radioTick(); board.poll(kernel); }
