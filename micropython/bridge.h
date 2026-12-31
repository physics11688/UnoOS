// Between UnoOS (C++) and MicroPython (C). No C++ frame is ever unwound by a
// Python exception: every up_ function catches it and reports a failure.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// module.c, for the shell
uint32_t up_now(void);
void up_output(const char *s, size_t n);
int up_key(void); // the next typed character, -1 for none
enum { UP_MODE, UP_READ_PIN, UP_WRITE_PIN, UP_ANALOG, UP_PWM, UP_PIN_OK, UP_ANALOG_PIN, UP_LED, UP_REBOOT,
       UP_FORMAT, UP_SPACE, UP_FREE_SPACE, UP_MEMORY, UP_FREE_MEMORY, UP_BEGIN, UP_END };
int32_t up_number(int what, int a, int b); // -1 after a failure
enum { UP_MKDIR, UP_REMOVE, UP_RENAME, UP_COPY };
bool up_file(int what, const char *a, const char *b);
bool up_text(int what, char *to, size_t n); // 0: board name, 1: state of the wireless link
bool up_list(void (*add)(void *, const char *, bool, uint32_t), void *context);
int up_read(const char *path, uint32_t at, char *to, size_t n);
bool up_write(const char *path, const char *from, size_t n, bool append);
// The link's sockets; read as in LinkNet.
bool up_accept(void);
int up_receive(uint8_t *to, size_t n);
bool up_send(const uint8_t *from, size_t n);
void up_hang_up(bool server);
void up_random(uint8_t *to, size_t n);
bool up_running(void);
void up_stop(void); // Ctrl+C for the running program
void up_reset(void); // forget all names of the last program
bool up_more(const char *text); // an unfinished block
bool up_execute(const char *source, size_t n, bool interactive, char *error, size_t capacity, int *line);
// shell.cpp, for the module
void shell_boot(void);
void shell_step(void);
void shell_listen(bool on); // the server socket is ready, or gone
void shell_arrived(void);
void shell_screen(const char *s, size_t n);
int shell_typed(void); // for a running program, -1 for none
#ifdef __cplusplus
}
#endif
