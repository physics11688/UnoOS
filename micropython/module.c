// The _unoos module and MicroPython's side of bridge.h.
#include <string.h>
#include "bridge.h"
#include "py/builtin.h"
#include "py/compile.h"
#include "py/gc.h"
#include "py/mperrno.h"
#include "py/mphal.h"
#include "py/objstr.h"
#include "py/repl.h"
#include "py/runtime.h"
#include "py/stream.h"
#include "py/mpthread.h"
#ifdef __unix__
// Tests on a PC: the terminal sends a signal for Ctrl+C while a program runs.
#include <poll.h>
#include <termios.h>
#include <unistd.h>
static void listen_for_stop(bool on) {
    struct termios t;
    if (tcgetattr(0, &t) == 0) {
        t.c_iflag &= ~(ICRNL | IXON);
        t.c_lflag &= ~(ICANON | ECHO | ISIG);
        t.c_lflag |= on ? ISIG : 0;
        t.c_oflag = on ? OPOST | ONLCR : 0; // boards add the CR in print()
        t.c_cc[VMIN] = 1;
        t.c_cc[VTIME] = 0;
        tcsetattr(0, TCSADRAIN, &t);
    }
    mp_hal_set_interrupt_char(on ? 3 : -1);
}
static void stop_threads(void) {
}
#else
#include "shared/runtime/interrupt_char.h"
#if MICROPY_PY_THREAD
void mp_thread_deinit(void);
#endif
static void listen_for_stop(bool on) {
    mp_hal_set_interrupt_char(on ? 3 : -1);
}
// What a soft reset does.
static void stop_threads(void) {
    #if MICROPY_PY_THREAD
    mp_thread_deinit();
    #endif
}
#endif

#define BOARD MP_STATE_VM(unoos_board)
#define SERVER MP_STATE_VM(unoos_sockets)[0]
#define CLIENT MP_STATE_VM(unoos_sockets)[1]

static mp_obj_t text(const char *s) {
    return s ? mp_obj_new_str(s, strlen(s)) : mp_const_none;
}
static volatile bool running;
// Ctrl+C that arrived in the middle of our own work belongs to the program: raise
// it again as soon as that continues.
static void keep_stop(void *exception) {
    if (running && mp_obj_is_subclass_fast(MP_OBJ_FROM_PTR(((mp_obj_base_t *)exception)->type), MP_OBJ_FROM_PTR(&mp_type_KeyboardInterrupt))) {
        mp_sched_keyboard_interrupt();
    }
}
// Call a method of the board object. MP_OBJ_NULL after an exception.
static mp_obj_t call(qstr method, size_t n, const mp_obj_t *args) {
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        mp_obj_t m[2 + 4];
        mp_load_method(BOARD, method, m);
        for (size_t i = 0; i < n; i++) {
            m[2 + i] = args[i];
        }
        mp_obj_t result = mp_call_method_n_kw(n, 0, m);
        nlr_pop();
        return result;
    }
    keep_stop(nlr.ret_val);
    return MP_OBJ_NULL;
}

uint32_t up_now(void) {
    return mp_hal_ticks_ms();
}
void up_output(const char *s, size_t n) {
    mp_hal_stdout_tx_strn(s, n);
}
int up_key(void) {
    #ifdef __unix__
    struct pollfd p = {0, POLLIN, 0};
    unsigned char c;
    if (poll(&p, 1, 0) != 1) {
        return -1;
    }
    if (read(0, &c, 1) != 1) {
        _exit(0);
    }
    return c;
    #else
    return (mp_hal_stdio_poll(MP_STREAM_POLL_RD) & MP_STREAM_POLL_RD) ? mp_hal_stdin_rx_chr() : -1;
    #endif
}
int32_t up_number(int what, int a, int b) {
    static const uint16_t names[] = {
        MP_QSTR_mode, MP_QSTR_read_pin, MP_QSTR_write_pin, MP_QSTR_analog, MP_QSTR_pwm, MP_QSTR_pin_ok, MP_QSTR_analog_pin,
        MP_QSTR_led, MP_QSTR_reboot, MP_QSTR_format, MP_QSTR_space, MP_QSTR_free_space, MP_QSTR_memory, MP_QSTR_free_memory,
        MP_QSTR_begin, MP_QSTR_end,
    };
    const mp_obj_t args[] = { MP_OBJ_NEW_SMALL_INT(a), MP_OBJ_NEW_SMALL_INT(b) };
    mp_obj_t r = call(names[what], 2, args);
    mp_int_t v = -1;
    if (r == mp_const_true) {
        v = 1;
    } else if (r == mp_const_false) {
        v = 0;
    } else if (r != MP_OBJ_NULL && mp_obj_is_int(r)) {
        mp_obj_get_int_maybe(r, &v);
    }
    return v;
}
bool up_file(int what, const char *a, const char *b) {
    static const uint16_t names[] = { MP_QSTR_make_dir, MP_QSTR_remove, MP_QSTR_rename, MP_QSTR_copy };
    mp_obj_t args[] = { text(a), text(b) };
    return call(names[what], b ? 2 : 1, args) == mp_const_true;
}
bool up_text(int what, char *to, size_t n) {
    mp_obj_t r = call(what ? MP_QSTR_remote : MP_QSTR_name, 0, NULL);
    if (r == MP_OBJ_NULL || !mp_obj_is_str(r)) {
        return false;
    }
    size_t size;
    const char *s = mp_obj_str_get_data(r, &size);
    if (size >= n) {
        size = n - 1;
    }
    memcpy(to, s, size);
    to[size] = 0;
    return true;
}
// files() returns a list of (path, is directory, size).
bool up_list(void (*add)(void *, const char *, bool, uint32_t), void *context) {
    mp_obj_t r = call(MP_QSTR_files, 0, NULL);
    if (r == MP_OBJ_NULL || !mp_obj_is_type(r, &mp_type_list)) {
        return false;
    }
    size_t n;
    mp_obj_t *items;
    mp_obj_list_get(r, &n, &items);
    for (size_t i = 0; i < n; i++) {
        size_t fields;
        mp_obj_t *f;
        mp_obj_tuple_get(items[i], &fields, &f);
        mp_int_t size = 0;
        mp_obj_get_int_maybe(f[2], &size);
        add(context, mp_obj_str_get_str(f[0]), f[1] == mp_const_true, size);
    }
    return true;
}
int up_read(const char *path, uint32_t at, char *to, size_t n) {
    mp_obj_t args[] = { text(path), mp_obj_new_int_from_uint(at), mp_obj_new_bytearray_by_ref(n, to) };
    mp_obj_t r = call(MP_QSTR_read, 3, args);
    return r != MP_OBJ_NULL && mp_obj_is_small_int(r) ? MP_OBJ_SMALL_INT_VALUE(r) : -1;
}
bool up_write(const char *path, const char *from, size_t n, bool append) {
    mp_obj_t args[] = { text(path), mp_obj_new_bytearray_by_ref(n, (void *)from), mp_obj_new_bool(append) };
    return call(MP_QSTR_write, 3, args) == mp_const_true;
}

// Memory for tidying up after a program that used all of it.
#define RESERVE MP_STATE_VM(unoos_reserve)
#define RESERVED 2048

// Stop what the last program may have left running.
#if MICROPY_PY_MACHINE_PWM && !defined(__unix__)
void machine_pwm_deinit_all(void);
#endif
void up_reset(void) {
    // Before the names go: the board looks among them for timers to stop.
    call(MP_QSTR_end, 0, NULL);
    stop_threads();
    #if MICROPY_PY_MACHINE_PWM && !defined(__unix__)
    machine_pwm_deinit_all();
    #endif
    m_del(byte, RESERVE, RESERVE ? RESERVED : 0);
    RESERVE = NULL;
    mp_obj_dict_t *names = &MP_STATE_VM(dict_main);
    mp_map_deinit(&names->map); // first, as there may be no memory for a new table
    mp_obj_dict_init(names, 1);
    mp_obj_dict_store(MP_OBJ_FROM_PTR(names), MP_OBJ_NEW_QSTR(MP_QSTR___name__), MP_OBJ_NEW_QSTR(MP_QSTR___main__));
    gc_collect();
    RESERVE = m_new_maybe(byte, RESERVED);
    call(MP_QSTR_begin, 0, NULL);
}
bool up_more(const char *s) {
    return mp_repl_continue_with_input(s);
}

typedef struct { char *at; size_t left; } room_t;
static void into(void *data, const char *s, size_t n) {
    room_t *r = data;
    if (n > r->left) {
        n = r->left;
    }
    memcpy(r->at, s, n);
    r->at += n;
    r->left -= n;
}
static void describe(mp_obj_t e, char *error, size_t capacity, int *line) {
    room_t room = { error, capacity - 1 };
    const mp_print_t print = { &room, into };
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        mp_print_str(&print, qstr_str(mp_obj_get_type(e)->name));
        char *start = room.at;
        into(&room, ": ", 2);
        char *value = room.at;
        mp_obj_print_helper(&print, e, PRINT_STR);
        if (room.at == value) {
            room.left += room.at - start;
            room.at = start;
        }
        // Innermost first: file, line, block. Point at the program, and name
        // the module if the error happened in one.
        size_t n, *trace;
        mp_obj_exception_get_traceback(e, &n, &trace);
        for (size_t i = 0; trace && i + 2 < n; i += 3) {
            if (trace[i] == MP_QSTR__lt_stdin_gt_) {
                *line = trace[i + 1];
                if (i) {
                    const char *file = qstr_str(trace[0]), *name = strrchr(file, '/');
                    mp_printf(&print, " (%s, line %d)", name ? name + 1 : file, (int)trace[1]);
                }
                break;
            }
        }
        nlr_pop();
    }
    *room.at = 0;
}
bool up_execute(const char *source, size_t n, bool interactive, char *error, size_t capacity, int *line) {
    mp_obj_dict_t *globals = mp_globals_get(), *locals = mp_locals_get();
    mp_globals_set(&MP_STATE_VM(dict_main));
    mp_locals_set(&MP_STATE_VM(dict_main));
    bool ok = false, full = false;
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        mp_lexer_t *lex = mp_lexer_new_from_str_len(MP_QSTR__lt_stdin_gt_, source, n, 0);
        mp_parse_tree_t tree = mp_parse(lex, interactive ? MP_PARSE_SINGLE_INPUT : MP_PARSE_FILE_INPUT);
        mp_obj_t program = mp_compile(&tree, MP_QSTR__lt_stdin_gt_, interactive);
        running = true;
        listen_for_stop(true);
        mp_call_function_0(program);
        if (!interactive) {
            // Not call(): Ctrl+C has to end this, too.
            mp_obj_t m[2];
            mp_load_method(BOARD, MP_QSTR_wait, m);
            mp_call_method_n_kw(0, 0, m);
        }
        listen_for_stop(false);
        mp_handle_pending(MP_HANDLE_PENDING_CALLBACKS_AND_EXCEPTIONS);
        nlr_pop();
        ok = true;
    } else {
        listen_for_stop(false);
        mp_handle_pending(MP_HANDLE_PENDING_CALLBACKS_AND_CLEAR_EXCEPTIONS);
        mp_obj_t e = MP_OBJ_FROM_PTR(nlr.ret_val);
        // sys.exit() is a normal end.
        ok = mp_obj_is_subclass_fast(MP_OBJ_FROM_PTR(mp_obj_get_type(e)), MP_OBJ_FROM_PTR(&mp_type_SystemExit));
        if (!ok) {
            full = mp_obj_is_subclass_fast(MP_OBJ_FROM_PTR(mp_obj_get_type(e)), MP_OBJ_FROM_PTR(&mp_type_MemoryError));
            describe(e, error, capacity, line);
        }
    }
    running = false;
    mp_globals_set(globals);
    mp_locals_set(locals);
    if (full) {
        // Without room for the next line the board would seem to be broken.
        gc_collect();
        gc_info_t info;
        gc_info(&info);
        if (info.max_free * MICROPY_BYTES_PER_GC_BLOCK < 4096) {
            m_del(byte, RESERVE, RESERVE ? RESERVED : 0);
            RESERVE = NULL;
            up_reset();
            size_t used = strlen(error);
            room_t room = { error + used, capacity - used - 1 };
            into(&room, "; variables cleared", 19);
            *room.at = 0;
        }
    }
    return ok;
}

#ifdef UNOOS_EMULATOR
#include "esp_private/adc_share_hw_ctrl.h"
void __wrap_adc_calc_hw_calibration_code(adc_unit_t unit, adc_atten_t atten) {
}
#endif

static mp_obj_t boot(mp_obj_t board) {
    BOARD = board;
    SERVER = CLIENT = MP_OBJ_NULL;
    RESERVE = NULL;
    listen_for_stop(false);
    shell_boot();
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(boot_obj, boot);
static mp_obj_t step(void) {
    shell_step();
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(step_obj, step);
// The wireless link. Everything here is C, as Ctrl+C could stop Python code in the
// middle of a message.
bool up_running(void) {
    return running;
}
void up_stop(void) {
    mp_sched_keyboard_interrupt();
}
// Call a method of a socket.
static mp_obj_t socket_call(mp_obj_t socket, qstr method, size_t n, const mp_obj_t *args) {
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        mp_obj_t m[2 + 3];
        mp_load_method(socket, method, m);
        for (size_t i = 0; i < n; i++) {
            m[2 + i] = args[i];
        }
        mp_obj_t result = mp_call_method_n_kw(n, 0, m);
        nlr_pop();
        return result;
    }
    keep_stop(nlr.ret_val);
    return MP_OBJ_NULL;
}
static mp_obj_t arrived(size_t n, const mp_obj_t *args) {
    shell_arrived();
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(arrived_obj, 0, 1, arrived);
// As WebREPL does: called when something arrives, also while a program runs.
static void watch(mp_obj_t socket) {
    #ifndef __unix__
    const mp_obj_t args[] = { MP_OBJ_NEW_SMALL_INT(0xfff), MP_OBJ_NEW_SMALL_INT(20), MP_OBJ_FROM_PTR(&arrived_obj) };
    socket_call(socket, MP_QSTR_setsockopt, 3, args);
    #endif
}
void up_hang_up(bool server) {
    mp_obj_t socket = server ? SERVER : CLIENT;
    if (server) {
        SERVER = MP_OBJ_NULL;
    } else {
        CLIENT = MP_OBJ_NULL;
    }
    if (socket != MP_OBJ_NULL) {
        socket_call(socket, MP_QSTR_close, 0, NULL);
    }
}
bool up_accept(void) {
    if (SERVER == MP_OBJ_NULL) {
        return false;
    }
    mp_obj_t r = socket_call(SERVER, MP_QSTR_accept, 0, NULL);
    if (r == MP_OBJ_NULL || !mp_obj_is_type(r, &mp_type_tuple)) {
        return false;
    }
    size_t n;
    mp_obj_t *parts;
    mp_obj_tuple_get(r, &n, &parts);
    CLIENT = parts[0];
    mp_obj_t no = mp_const_false;
    socket_call(CLIENT, MP_QSTR_setblocking, 1, &no);
    watch(CLIENT);
    return true;
}
// Bytes moved, 0 when closed, -1 after an error, -2 if it has to wait.
static int transfer(uint8_t *p, size_t n, bool send) {
    if (CLIENT == MP_OBJ_NULL) {
        return -1;
    }
    int result = -2;
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        const mp_stream_p_t *stream = mp_get_stream(CLIENT);
        int error = 0;
        mp_uint_t r = send ? stream->write(CLIENT, p, n, &error) : stream->read(CLIENT, p, n, &error);
        result = r != MP_STREAM_ERROR ? (int)r : mp_is_nonblocking_error(error) ? -2 : -1;
        nlr_pop();
    } else {
        keep_stop(nlr.ret_val);
    }
    return result;
}
int up_receive(uint8_t *to, size_t n) {
    return transfer(to, n, false);
}
bool up_send(const uint8_t *from, size_t n) {
    const mp_uint_t start = mp_hal_ticks_ms();
    while (n) {
        int r = transfer((uint8_t *)from, n, true);
        if (r > 0) {
            from += r;
            n -= r;
        } else if (r != -2 || mp_hal_ticks_ms() - start > 5000) {
            return false;
        } else {
            mp_hal_delay_us(500);
        }
    }
    return true;
}
void up_random(uint8_t *to, size_t n) {
    mp_obj_t size = MP_OBJ_NEW_SMALL_INT(n), r = call(MP_QSTR_random, 1, &size);
    mp_buffer_info_t in;
    if (r != MP_OBJ_NULL && mp_get_buffer(r, &in, MP_BUFFER_READ) && in.len == n) {
        memcpy(to, in.buf, n);
    } else {
        memset(to, 0, n);
        up_hang_up(false); // never greet with a number that is not random
    }
}
static mp_obj_t listen(mp_obj_t socket) {
    shell_listen(false);
    if (socket != mp_const_none) {
        SERVER = socket;
        watch(socket);
        shell_listen(true);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(listen_obj, listen);

// The stream for os.dupterm(): MicroPython copies its output into it and reads
// input() of a running program from it.
static mp_uint_t screen_write(mp_obj_t self, const void *from, mp_uint_t n, int *error) {
    shell_screen(from, n);
    return n;
}
static mp_uint_t screen_read(mp_obj_t self, void *to, mp_uint_t n, int *error) {
    int c = n ? shell_typed() : -1;
    if (c < 0) {
        *error = MP_EAGAIN;
        return MP_STREAM_ERROR;
    }
    *(uint8_t *)to = c;
    return 1;
}
static mp_uint_t screen_ioctl(mp_obj_t self, mp_uint_t request, uintptr_t arg, int *error) {
    return request == MP_STREAM_POLL ? arg & MP_STREAM_POLL_WR : 0;
}
static const mp_stream_p_t screen_stream = { .read = screen_read, .write = screen_write, .ioctl = screen_ioctl };
static MP_DEFINE_CONST_OBJ_TYPE(screen_type, MP_QSTR_Screen, MP_TYPE_FLAG_NONE, protocol, &screen_stream);
static const mp_obj_base_t screen_obj = { &screen_type };

static const mp_rom_map_elem_t globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR__unoos) },
    { MP_ROM_QSTR(MP_QSTR_boot), MP_ROM_PTR(&boot_obj) },
    { MP_ROM_QSTR(MP_QSTR_step), MP_ROM_PTR(&step_obj) },
    { MP_ROM_QSTR(MP_QSTR_arrived), MP_ROM_PTR(&arrived_obj) },
    { MP_ROM_QSTR(MP_QSTR_listen), MP_ROM_PTR(&listen_obj) },
    { MP_ROM_QSTR(MP_QSTR_screen), MP_ROM_PTR(&screen_obj) },
};
static MP_DEFINE_CONST_DICT(globals, globals_table);
const mp_obj_module_t unoos_module = { .base = { &mp_type_module }, .globals = (mp_obj_dict_t *)&globals };
MP_REGISTER_MODULE(MP_QSTR__unoos, unoos_module);
MP_REGISTER_ROOT_POINTER(mp_obj_t unoos_board);
MP_REGISTER_ROOT_POINTER(mp_obj_t unoos_sockets[2]);
MP_REGISTER_ROOT_POINTER(byte *unoos_reserve);
