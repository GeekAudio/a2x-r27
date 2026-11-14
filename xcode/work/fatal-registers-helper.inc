/* Passive A2X r27 stop-record companion. Include after a64i.h, before the
 * dispatcher, then add: if (op == 21) return a2x_log_fatal_registers(base, a);
 * A2X_FATAL_REG_TRACE is presence-based, matching the existing diagnostics:
 * absent = disabled; a present empty value or "0" also enables it.
 * The x86 hook must call only an already-resolved dispatcher, after the host's
 * stop-once guard, and preserve the interrupted host register state.
 */
#ifndef A2X_FATAL_REGISTERS_HELPER_INCLUDED
#define A2X_FATAL_REGISTERS_HELPER_INCLUDED
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <mach/mach.h>

struct a2x_fatal_integer_state {
    uint64_t x[31];
    uint64_t sp, pc, nzcv, fpcr, fpsr;
};
_Static_assert(sizeof(struct a2x_fatal_integer_state) == 0x120, "A64 integer prefix");
_Static_assert(offsetof(a64, x) == 0, "A64 x0 offset");
_Static_assert(offsetof(a64, sp) == 0xf8, "A64 sp offset");
_Static_assert(offsetof(a64, pc) == 0x100, "A64 pc offset");
_Static_assert(offsetof(a64, nzcv) == 0x108, "A64 nzcv offset");
_Static_assert(offsetof(a64, fpcr) == 0x110, "A64 fpcr offset");
_Static_assert(offsetof(a64, fpsr) == 0x118, "A64 fpsr offset");
_Static_assert(offsetof(a64, v) == 0x120, "No SIMD state or pointed-to memory copied");

static unsigned char a2x_fatal_register_trace;
__attribute__((constructor))
static void a2x_initialize_fatal_register_diagnostic(void) {
    a2x_fatal_register_trace = getenv("A2X_FATAL_REG_TRACE") != NULL;
}

struct a2x_fatal_text {
    char *data;
    size_t capacity, used;
    unsigned overflow;
};
static void a2x_fatal_character(struct a2x_fatal_text *out, char c) {
    if (out->used < out->capacity) out->data[out->used++] = c;
    else out->overflow = 1;
}
static void a2x_fatal_literal(struct a2x_fatal_text *out, const char *text) {
    while (*text) a2x_fatal_character(out, *text++);
}
static void a2x_fatal_hex(struct a2x_fatal_text *out, uint64_t value) {
    static const char digits[] = "0123456789abcdef";
    for (unsigned shift = 64; shift; ) {
        shift -= 4;
        a2x_fatal_character(out, digits[(value >> shift) & 15]);
    }
}
/* Pure formatting, also usable by an offline unit test. No libc formatting,
 * allocation, symbol resolution, register-address dereference, or NUL byte.
 * A capacity failure returns zero, so the caller never emits a partial block.
 */
static size_t a2x_format_fatal_registers(char *output, size_t capacity,
                                      const struct a2x_fatal_integer_state *state,
                                      int available) {
    struct a2x_fatal_text out = {output, capacity, 0, 0};
    a2x_fatal_literal(&out, "a2x-regs: begin\n");
    if (!available) {
        a2x_fatal_literal(&out, "a2x-regs: unavailable state-read\n");
    } else {
        for (unsigned index = 0; index < 36; index++) {
            uint64_t value;
            if (!(index & 3)) a2x_fatal_literal(&out, "a2x-regs:");
            a2x_fatal_character(&out, ' ');
            if (index < 31) {
                a2x_fatal_character(&out, 'x');
                a2x_fatal_character(&out, (char)('0' + index / 10));
                a2x_fatal_character(&out, (char)('0' + index % 10));
                value = state->x[index];
            } else {
                switch (index) {
                    case 31: a2x_fatal_literal(&out, "sp"); value = state->sp; break;
                    case 32: a2x_fatal_literal(&out, "pc"); value = state->pc; break;
                    case 33: a2x_fatal_literal(&out, "nzcv"); value = state->nzcv; break;
                    case 34: a2x_fatal_literal(&out, "fpcr"); value = state->fpcr; break;
                    default: a2x_fatal_literal(&out, "fpsr"); value = state->fpsr; break;
                }
            }
            a2x_fatal_character(&out, '=');
            a2x_fatal_hex(&out, value);
            if ((index & 3) == 3) a2x_fatal_character(&out, '\n');
        }
    }
    a2x_fatal_literal(&out, "a2x-regs: end\n");
    return out.overflow ? 0 : out.used;
}

static uintptr_t a2x_log_fatal_registers(uintptr_t base, const void *current_state) {
    if (!a2x_fatal_register_trace) return 0;
    struct a2x_fatal_integer_state snapshot;
    vm_size_t copied = 0;
    /* This is the only state read. A failed or partial read is explicitly
     * unavailable; its bytes are never formatted as register values.
     * mach_task_self_ is a loader-bound data symbol, not a first-use lookup.
     */
    int available = current_state &&
        vm_read_overwrite(mach_task_self_, (vm_address_t)(uintptr_t)current_state,
                          (vm_size_t)sizeof snapshot, (vm_address_t)(uintptr_t)&snapshot,
                          &copied) == KERN_SUCCESS && copied == sizeof snapshot;
    char output[1024];
    size_t count = a2x_format_fatal_registers(output, sizeof output, &snapshot, available);
    if (count) {
        /* Same fd as the unchanged host report; no stdout/stderr reassignment.
         * A single bounded write, no retry loop if output is unavailable.
         */
        int fd = *(const int *)(base + 0x3194d0);
        ssize_t ignored = write(fd, output, count);
        (void)ignored;
    }
    return 0;
}
#endif
