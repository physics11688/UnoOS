#pragma once
#include <stddef.h>
#include <stdint.h>

namespace uno {
// Contract for an optional foreground language runtime. It may use ONLY the
// borrowed workspace until end(), and must not keep pointers into it afterward.
// All callbacks are synchronous, non-reentrant, and should return promptly.
enum class FileResult : uint8_t {
  Ok, Missing, InvalidPath, Directory, ReadOnly, TooLarge, InvalidText, NoNodes, NoSpace, IoError, Busy
};
enum class RuntimeState : uint8_t { Running, Finished, Failed, Interrupted };
enum class RuntimeStop : uint8_t { Finished, Failed, Interrupted, Reset };

struct RuntimeHost {
  // NUL-terminated UTF-8 text; reads return byte length (excluding NUL).
  // Path/size errors leave destination and length unchanged. Invalid
  // content or an I/O fault while reading clears destination and length.
  virtual FileResult readText(const char* path, char* dst, size_t capacity, size_t& length)=0;
  // Exact-length UTF-8 text (NUL not required). No virtual device writes,
  // no automatic format, and no access to the raw EEPROM/DataFlash.
  virtual FileResult writeText(const char* path, const char* src, size_t length)=0;
  virtual void print(const char*)=0;
  virtual uint32_t millis()=0;
protected:
  ~RuntimeHost()=default;
};

struct LanguageRuntime {
  // For a file: workspace contains the exact source plus NUL; length may be 0.
  // For a REPL: workspace is empty. The workspace is owned by UnoOS.
  virtual RuntimeState begin(RuntimeHost&, char* workspace, size_t capacity,
                             size_t length, bool interactive)=0;
  virtual RuntimeState input(char)=0;
  virtual RuntimeState tick()=0;
  // Exactly once for each begin(), including a failed begin or reset.
  virtual void end(RuntimeStop)=0;
protected:
  ~LanguageRuntime()=default;
};
}
