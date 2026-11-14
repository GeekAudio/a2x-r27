/* Read-only r27 occupancy diagnostics. Main patcher pins g_plans/find/add.
 * Slots only change NULL -> published pointer; no plan or object is read.
 * Requires build A2X_PLAN_CACHE_DIAGNOSTIC=1 and startup env
 * A2X_PLAN_CACHE_TRACE=1. Call from the typed AsyncStream next prepare path.
 * Selects calls 1,4,16,64 itself. "stable" means occupancy, not plan contents.
 */
#ifndef A2X_PLAN_CACHE_DIAGNOSTIC_INCLUDED
#define A2X_PLAN_CACHE_DIAGNOSTIC_INCLUDED
#ifndef A2X_PLAN_CACHE_DIAGNOSTIC
#define A2X_PLAN_CACHE_DIAGNOSTIC 0
#endif
#if A2X_PLAN_CACHE_DIAGNOSTIC
#include <stdint.h>
#include <stddef.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>

#ifndef A2X_PC_TABLE_OFFSET
#define A2X_PC_TABLE_OFFSET ((intptr_t)0x2a8fe70)
#endif
#ifndef A2X_PC_SLOTS
#define A2X_PC_SLOTS 4096u
#endif
#define A2X_PC_PROBES 8u
#define A2X_PC_BITMAP_BYTES (A2X_PC_SLOTS / 8u)
_Static_assert(sizeof(uintptr_t) == 8, "r27 plan table has 8-byte slots");
_Static_assert(A2X_PC_SLOTS >= 8 && A2X_PC_SLOTS <= 32768 &&
               (A2X_PC_SLOTS & (A2X_PC_SLOTS - 1u)) == 0,
               "plan table requires a power-of-two slot count from 8 to 32768");
_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "sequence must be lock-free");
_Static_assert(__atomic_always_lock_free(sizeof(uintptr_t), 0), "pointer reads must be lock-free");
struct a2x_pc_stats { unsigned occupied, full8_windows, max_cluster; };
static unsigned a2x_pc_trace_enabled;
static _Atomic unsigned a2x_pc_sequence;

__attribute__((constructor)) static void a2x_pc_initialize(void) {
    int saved_errno = errno;
    const char *option = getenv("A2X_PLAN_CACHE_TRACE");
    a2x_pc_trace_enabled = option && option[0] == '1' && option[1] == '\0';
    errno = saved_errno;
}
static unsigned a2x_pc_bit(const unsigned char *bitmap, unsigned index) {
    return (bitmap[index >> 3] >> (index & 7u)) & 1u;
}
/* Pure circular statistics; count >= 8. Each full8 window is a possible hash
 * start with eight occupied probe slots. Cut after an empty slot to count a
 * cluster crossing slot 4095 -> 0 exactly once. */
static struct a2x_pc_stats a2x_pc_statistics(const unsigned char *bitmap, unsigned count) {
    struct a2x_pc_stats result = {0, 0, 0};
    unsigned first_empty = 0;
    while (first_empty < count && a2x_pc_bit(bitmap, first_empty)) first_empty++;
    if (first_empty == count) {
        result.occupied = result.full8_windows = result.max_cluster = count;
        return result;
    }
    unsigned index = first_empty, run = 0;
    for (unsigned visited = 0; visited < count; visited++) {
        if (++index == count) index = 0;
        if (a2x_pc_bit(bitmap, index)) {
            result.occupied++;
            run++;
            if (run > result.max_cluster) result.max_cluster = run;
            if (run >= A2X_PC_PROBES) result.full8_windows++;
        } else run = 0;
    }
    return result;
}
/* Two bitmaps use 1KB for 4096 slots, capped at 8KB for 32768. Every pointer is
 * atomically acquired; only its NULL/non-NULL state is retained. Equal passes
 * and monotonic slots establish occupancy at the boundary between passes. */
static void a2x_pc_snapshot(const uintptr_t *table, unsigned char *bitmap) {
    for (unsigned byte = 0; byte < A2X_PC_BITMAP_BYTES; byte++) {
        unsigned bits = 0;
        for (unsigned bit = 0; bit < 8; bit++)
            if (__atomic_load_n(&table[byte * 8u + bit], __ATOMIC_ACQUIRE)) bits |= 1u << bit;
        bitmap[byte] = (unsigned char)bits;
    }
}
static unsigned a2x_pc_same(const unsigned char *first, const unsigned char *second) {
    unsigned difference = 0;
    for (unsigned i = 0; i < A2X_PC_BITMAP_BYTES; i++) difference |= first[i] ^ second[i];
    return difference == 0;
}
/* Saturating atomic counter; no mutex/application state, no sequence wrap. */
static unsigned a2x_pc_next_selected(void) {
    unsigned prior = atomic_load_explicit(&a2x_pc_sequence, memory_order_relaxed);
    while (prior < 64) {
        if (atomic_compare_exchange_weak_explicit(&a2x_pc_sequence, &prior,
                prior + 1, memory_order_relaxed, memory_order_relaxed)) {
            unsigned current = prior + 1;
            return (current == 1 || current == 4 || current == 16 || current == 64) ? current : 0;
        }
    }
    return 0;
}
static char *a2x_pc_text(char *out, const char *text) {
    while (*text) *out++ = *text++;
    return out;
}
static char *a2x_pc_unsigned(char *out, unsigned number) {
    char digits[10];
    unsigned count = 0;
    do { digits[count++] = (char)('0' + number % 10u); number /= 10u; } while (number);
    while (count) *out++ = digits[--count];
    return out;
}
/* Only arithmetic validation; the caller pins the host/table mapping. A
 * negative signed offset supports a table segment before the host header.
 * -(offset+1)+1 is defined even for INTPTR_MIN. No candidate pointer is read.
 * Require a representable one-past table address as well as 8-byte alignment.
 */
static int a2x_pc_table_address(uintptr_t base, intptr_t offset, uintptr_t *out) {
    if (!base) return 0;
    uintptr_t address;
    if (offset < 0) {
        uintptr_t magnitude = (uintptr_t)(-(offset + 1)) + 1u;
        if (base < magnitude) return 0;
        address = base - magnitude;
    } else {
        uintptr_t magnitude = (uintptr_t)offset;
        if (base > UINTPTR_MAX - magnitude) return 0;
        address = base + magnitude;
    }
    if (!address || (address & (sizeof(uintptr_t) - 1u)) ||
        address > UINTPTR_MAX - A2X_PC_SLOTS * sizeof(uintptr_t)) return 0;
    *out = address;
    return 1;
}
static void a2x_plan_cache_observe(uintptr_t base) {
    if (!a2x_pc_trace_enabled) return;
    uintptr_t address;
    if (!a2x_pc_table_address(base, (intptr_t)A2X_PC_TABLE_OFFSET, &address)) return;
    unsigned sequence = a2x_pc_next_selected();
    if (!sequence) return;
    int saved_errno = errno;
    const uintptr_t *table = (const uintptr_t *)address;
    unsigned char first[A2X_PC_BITMAP_BYTES], second[A2X_PC_BITMAP_BYTES];
    a2x_pc_snapshot(table, first);
    a2x_pc_snapshot(table, second);
    unsigned stable = a2x_pc_same(first, second);
    struct a2x_pc_stats stats = a2x_pc_statistics(second, A2X_PC_SLOTS);
    char line[256], *out = line;
    out = a2x_pc_text(out, "[a2x-plan-cache] seq="); out = a2x_pc_unsigned(out, sequence);
    out = a2x_pc_text(out, " slots="); out = a2x_pc_unsigned(out, A2X_PC_SLOTS);
    out = a2x_pc_text(out, " occupied="); out = a2x_pc_unsigned(out, stats.occupied);
    out = a2x_pc_text(out, " full8_windows="); out = a2x_pc_unsigned(out, stats.full8_windows);
    out = a2x_pc_text(out, " max_cluster="); out = a2x_pc_unsigned(out, stats.max_cluster);
    out = a2x_pc_text(out, " stable="); out = a2x_pc_unsigned(out, stable);
    out = a2x_pc_text(out, stable ? " state=stable\n" : " state=concurrent_growth\n");
    /* Fixed fields plus six <=10-digit values fit in 256 bytes. Best-effort
     * single write: no retry, stdio, allocation or application error change. */
    (void)write(STDERR_FILENO, line, (size_t)(out - line));
    errno = saved_errno;
}
#endif /* A2X_PLAN_CACHE_DIAGNOSTIC */
#endif /* A2X_PLAN_CACHE_DIAGNOSTIC_INCLUDED */
