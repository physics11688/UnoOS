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
  uint8_t flags;

  bool canRedirect(int argc) const {
    return (flags & Redirect) || ((flags & ReadPinOnly) && argc==2);
  }
};

// Keep the original tab order. Script keywords have no interactive completion.
// Fixed-width names avoid a pointer table on the board.
static constexpr Command commands[] = {
  {"menu", CommandId::Menu, Complete},
  {"guide", CommandId::Guide, Complete},
  {"sh", CommandId::Sh, Complete},
  {"python", CommandId::Python, Complete},
  {"help", CommandId::Help, Complete | Redirect},
  {"uname", CommandId::Uname, Complete | Redirect},
  {"uptime", CommandId::Uptime, Complete | Script | Redirect},
  {"pwd", CommandId::Pwd, Complete | Script | Redirect},
  {"ls", CommandId::Ls, Complete | Script | Redirect},
  {"cd", CommandId::Cd, Complete},
  {"cat", CommandId::Cat, Complete | Script | Redirect},
  {"echo", CommandId::Echo, Complete | Script | Redirect},
  {"mkdir", CommandId::Mkdir, Complete},
  {"touch", CommandId::Touch, Complete},
  {"rm", CommandId::Rm, Complete},
  {"cp", CommandId::Cp, Complete},
  {"mv", CommandId::Mv, Complete},
  {"grep", CommandId::Grep, Complete | Script | Redirect},
  {"wc", CommandId::Wc, Complete | Script | Redirect},
  {"head", CommandId::Head, Complete | Script | Redirect},
  {"tail", CommandId::Tail, Complete | Script | Redirect},
  {"history", CommandId::History, Complete | Redirect},
  {"micro", CommandId::Micro, Complete},
  {"nano", CommandId::Nano, Complete},
  {"ps", CommandId::Ps, Complete | Script | Redirect},
  {"spawn", CommandId::Spawn, Complete},
  {"kill", CommandId::Kill, Complete},
  {"free", CommandId::Free, Complete | Script | Redirect},
  {"df", CommandId::Df, Complete | Script | Redirect},
  {"gpio", CommandId::Gpio, Complete | Script | ReadPinOnly},
  {"adc", CommandId::Adc, Complete | Script | Redirect},
  {"pwm", CommandId::Pwm, Complete | Script},
  {"save", CommandId::Save, Complete},
  {"load", CommandId::Load, Complete},
  {"format", CommandId::Format, Complete},
  {"reboot", CommandId::Reboot, Complete},
  {"clear", CommandId::Clear, Complete},
  {"sleep", CommandId::Sleep, Script},
  {"repeat", CommandId::Repeat, 0},
  {"end", CommandId::End, 0},
  {"let", CommandId::Let, 0},
  {"if", CommandId::If, 0},
  {"else", CommandId::Else, 0},
  {"endif", CommandId::Endif, 0},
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
