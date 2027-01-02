#pragma once
#include <stdint.h>
#include <string.h>

namespace uno {
enum class CommandId : uint8_t {
  Menu, Guide, Sh, Python, Help, Uname, Uptime, Pwd,
  Ls, Cd, Cat, Echo, Mkdir, Touch, Rm, Cp,
  Mv, Grep, Wc, Head, Tail, History, Micro, Nano,
  Ps, Spawn, Kill, Free, Df, Gpio, Adc, Pwm,
  Save, Load, Format, Reboot, Clear, Sleep, Repeat, End,
  Let, If, Else, Endif,
  Unknown
};

namespace shell {
enum Flag : uint8_t { Complete=1, Script=2, Redirect=4, ReadPinOnly=8 };
struct Command {
  char name[8];
  CommandId id;
  // Counts include the command. Zero delegates to syntax-specific handlers.
  uint8_t flags:4,minimum:2,maximum:2;
  bool accepts(int count) const {
    return !minimum || (count>=minimum && count<=maximum);
  }

  bool canRedirect(int argc) const {
    return (flags & Redirect) || ((flags & ReadPinOnly) && argc==2);
  }
};

// Keep the original tab order. Script keywords have no interactive completion.
// Fixed-width names avoid a pointer table on the board.
static constexpr Command commands[] = {
  {"menu", CommandId::Menu, Complete, 1, 1},
  {"guide", CommandId::Guide, Complete, 1, 1},
  {"sh", CommandId::Sh, Complete, 2, 2},
  {"python", CommandId::Python, Complete, 1, 2},
  {"help", CommandId::Help, Complete | Redirect, 1, 2},
  {"uname", CommandId::Uname, Complete | Redirect, 1, 2},
  {"uptime", CommandId::Uptime, Complete | Script | Redirect, 1, 1},
  {"pwd", CommandId::Pwd, Complete | Script | Redirect, 1, 1},
  {"ls", CommandId::Ls, Complete | Script | Redirect, 1, 2},
  {"cd", CommandId::Cd, Complete, 1, 2},
  {"cat", CommandId::Cat, Complete | Script | Redirect, 2, 2},
  {"echo", CommandId::Echo, Complete | Script | Redirect, 0, 0},
  {"mkdir", CommandId::Mkdir, Complete, 2, 2},
  {"touch", CommandId::Touch, Complete, 2, 2},
  {"rm", CommandId::Rm, Complete, 2, 2},
  {"cp", CommandId::Cp, Complete, 3, 3},
  {"mv", CommandId::Mv, Complete, 3, 3},
  {"grep", CommandId::Grep, Complete | Script | Redirect, 0, 0},
  {"wc", CommandId::Wc, Complete | Script | Redirect, 2, 2},
  {"head", CommandId::Head, Complete | Script | Redirect, 0, 0},
  {"tail", CommandId::Tail, Complete | Script | Redirect, 0, 0},
  {"history", CommandId::History, Complete | Redirect, 1, 1},
  {"micro", CommandId::Micro, Complete, 2, 2},
  {"nano", CommandId::Nano, Complete, 2, 2},
  {"ps", CommandId::Ps, Complete | Script | Redirect, 1, 1},
  {"spawn", CommandId::Spawn, Complete, 0, 0},
  {"kill", CommandId::Kill, Complete, 2, 2},
  {"free", CommandId::Free, Complete | Script | Redirect, 1, 1},
  {"df", CommandId::Df, Complete | Script | Redirect, 1, 1},
  {"gpio", CommandId::Gpio, Complete | Script | ReadPinOnly, 2, 3},
  {"adc", CommandId::Adc, Complete | Script | Redirect, 2, 2},
  {"pwm", CommandId::Pwm, Complete | Script, 3, 3},
  {"save", CommandId::Save, Complete, 1, 1},
  {"load", CommandId::Load, Complete, 1, 1},
  {"format", CommandId::Format, Complete, 0, 0},
  {"reboot", CommandId::Reboot, Complete, 1, 1},
  {"clear", CommandId::Clear, Complete, 1, 1},
  {"sleep", CommandId::Sleep, Script, 0, 0},
  {"repeat", CommandId::Repeat, 0, 0, 0},
  {"end", CommandId::End, 0, 0, 0},
  {"let", CommandId::Let, 0, 0, 0},
  {"if", CommandId::If, 0, 0, 0},
  {"else", CommandId::Else, 0, 0, 0},
  {"endif", CommandId::Endif, 0, 0, 0},
};
static_assert(sizeof(commands)/sizeof(commands[0]) == unsigned(CommandId::Unknown),
              "Each command needs a registry entry");

static inline const Command* lookup(const char* name) {
  for(const auto& entry : commands)
    if(entry.name[0]==name[0] && strcmp(entry.name,name)==0) return &entry;
  return nullptr;
}
} // namespace shell
} // namespace uno
