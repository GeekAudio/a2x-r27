/* Initialize only the existing r27 A2X dispatcher cache before guest code.
 * Include in the native extension; no main-builder or host changes are made
 * by this file. No dlsym, allocation, I/O, permission changes or guest writes.
 * Ordinary executables without the exact __A2XDATA layout are left alone.
 */
#ifndef A2X_DISPATCH_CACHE_INIT_INCLUDED
#define A2X_DISPATCH_CACHE_INIT_INCLUDED
#include <stdint.h>
#include <stddef.h>
#include <stdatomic.h>
#include <mach/machine.h>
#include <mach/vm_prot.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>

_Static_assert(sizeof(uintptr_t) == 8 && sizeof(unsigned long) == 8,
               "A2X cache requires native x86_64 words");
_Static_assert(ATOMIC_LONG_LOCK_FREE == 2, "No locking in cache publication");
extern uintptr_t a2x_ld_dispatch(uintptr_t base, uintptr_t operation,
                                 void *a, void *b, void *c, void *d);

enum a2x_dispatch_cache_result {
    A2X_DISPATCH_CACHE_INVALID = -1,
    A2X_DISPATCH_CACHE_CONFLICT = -2,
    A2X_DISPATCH_CACHE_ABSENT = 0,
    A2X_DISPATCH_CACHE_INITIALIZED = 1,
    A2X_DISPATCH_CACHE_ALREADY_READY = 2
};
static int a2x_dispatch_cache_init_status;

static int a2x_cache_name_equal(const char actual[16], const char expected[16]) {
    for (unsigned i = 0; i < 16; i++) if (actual[i] != expected[i]) return 0;
    return 1;
}

/* The caller supplies dyld's already mapped main-image header. This parser is
 * read-only. Bounds are deliberately restricted to the small r27 header,
 * rather than interpreting arbitrary or unbounded load-command records.
 * Returns 1 for the exact known cache layout, 0 for an ordinary no-cache main,
 * or -1 for an incompatible/ambiguous layout. slot_out is set only on success.
 */
static int a2x_dispatch_cache_slot(const struct mach_header *header, uintptr_t *slot_out) {
    static const char text_name[16] = "__TEXT";
    static const char cache_name[16] = "__A2XDATA";
    static const char section_name[16] = "__dispatch";
    if (!header || !slot_out || header->magic != MH_MAGIC_64) return A2X_DISPATCH_CACHE_ABSENT;
    const struct mach_header_64 *mh = (const struct mach_header_64 *)header;
    if (mh->cputype != CPU_TYPE_X86_64 || mh->filetype != MH_EXECUTE)
        return A2X_DISPATCH_CACHE_ABSENT;
    if (!mh->ncmds || mh->ncmds > 256 || mh->sizeofcmds > 0x10000 ||
        mh->sizeofcmds < mh->ncmds * sizeof(struct load_command))
        return A2X_DISPATCH_CACHE_INVALID;
    uintptr_t header_address = (uintptr_t)header;
    size_t header_bytes = sizeof *mh + (size_t)mh->sizeofcmds;
    if (header_address > UINTPTR_MAX - header_bytes) return A2X_DISPATCH_CACHE_INVALID;
    const unsigned char *commands = (const unsigned char *)header + sizeof *mh;
    const struct segment_command_64 *text = NULL, *cache = NULL;
    size_t offset = 0;
    for (uint32_t i = 0; i < mh->ncmds; i++) {
        if (offset > mh->sizeofcmds || mh->sizeofcmds - offset < sizeof(struct load_command))
            return A2X_DISPATCH_CACHE_INVALID;
        const struct load_command *lc = (const struct load_command *)(commands + offset);
        if (lc->cmdsize < sizeof *lc || (lc->cmdsize & 7) || lc->cmdsize > mh->sizeofcmds - offset)
            return A2X_DISPATCH_CACHE_INVALID;
        if (lc->cmd == LC_SEGMENT_64) {
            if (lc->cmdsize < sizeof(struct segment_command_64)) return A2X_DISPATCH_CACHE_INVALID;
            const struct segment_command_64 *seg = (const struct segment_command_64 *)lc;
            if (seg->nsects > (lc->cmdsize - sizeof *seg) / sizeof(struct section_64) ||
                sizeof *seg + (size_t)seg->nsects * sizeof(struct section_64) != lc->cmdsize ||
                seg->vmaddr > UINT64_MAX - seg->vmsize) return A2X_DISPATCH_CACHE_INVALID;
            if (a2x_cache_name_equal(seg->segname, text_name)) {
                if (text) return A2X_DISPATCH_CACHE_INVALID;
                text = seg;
            }
            if (a2x_cache_name_equal(seg->segname, cache_name)) {
                if (cache) return A2X_DISPATCH_CACHE_INVALID;
                cache = seg;
            }
        }
        offset += lc->cmdsize;
    }
    if (offset != mh->sizeofcmds) return A2X_DISPATCH_CACHE_INVALID;
    if (!cache) return A2X_DISPATCH_CACHE_ABSENT;
    if (!text || text->vmaddr < 0x1000 || (text->vmaddr & 0xfff) ||
        text->fileoff != 0 || text->filesize < header_bytes || text->filesize > text->vmsize ||
        text->initprot != (VM_PROT_READ | VM_PROT_EXECUTE) ||
        cache->vmaddr != text->vmaddr - 0x1000 || cache->vmsize != 0x1000 ||
        cache->fileoff != 0 || cache->filesize != 0 ||
        cache->initprot != (VM_PROT_READ | VM_PROT_WRITE) ||
        cache->maxprot != (VM_PROT_READ | VM_PROT_WRITE) || cache->flags != 0 || cache->nsects != 1)
        return A2X_DISPATCH_CACHE_INVALID;
    const struct section_64 *section = (const struct section_64 *)(cache + 1);
    if (!a2x_cache_name_equal(section->sectname, section_name) ||
        !a2x_cache_name_equal(section->segname, cache_name) ||
        section->addr != cache->vmaddr || section->size != 16 || section->offset != 0 ||
        section->align != 3 || section->reloff != 0 || section->nreloc != 0 ||
        section->flags != S_ZEROFILL || section->reserved1 || section->reserved2 || section->reserved3)
        return A2X_DISPATCH_CACHE_INVALID;
    /* A dedicated segment must not overlap PAGEZERO or any other mapping. */
    offset = 0;
    for (uint32_t i = 0; i < mh->ncmds; i++) {
        const struct load_command *lc = (const struct load_command *)(commands + offset);
        if (lc->cmd == LC_SEGMENT_64) {
            const struct segment_command_64 *seg = (const struct segment_command_64 *)lc;
            if (seg != cache && seg->vmsize && cache->vmaddr < seg->vmaddr + seg->vmsize &&
                seg->vmaddr < cache->vmaddr + cache->vmsize) return A2X_DISPATCH_CACHE_INVALID;
        }
        offset += lc->cmdsize;
    }
    if (header_address < 0x1000 || (header_address & 0xfff)) return A2X_DISPATCH_CACHE_INVALID;
    /* Unsigned arithmetic also represents a negative slide without signed
     * overflow. The checked relative relationship below admits only the page
     * immediately before this main image's actual __TEXT/header address.
     */
    uintptr_t slide = header_address - (uintptr_t)text->vmaddr;
    uintptr_t slot = (uintptr_t)cache->vmaddr + slide;
    if (slot != header_address - 0x1000 || (slot & (sizeof(uintptr_t) - 1)))
        return A2X_DISPATCH_CACHE_INVALID;
    *slot_out = slot;
    return 1;
}

static int a2x_dispatch_cache_publish(_Atomic uintptr_t *slot, uintptr_t dispatcher) {
    if (!slot || !dispatcher) return A2X_DISPATCH_CACHE_INVALID;
    uintptr_t present = atomic_load_explicit(slot, memory_order_acquire);
    if (present) return present == dispatcher ? A2X_DISPATCH_CACHE_ALREADY_READY : A2X_DISPATCH_CACHE_CONFLICT;
    uintptr_t expected = 0;
    if (atomic_compare_exchange_strong_explicit(slot, &expected, dispatcher,
                                               memory_order_release, memory_order_relaxed))
        return A2X_DISPATCH_CACHE_INITIALIZED;
    return expected == dispatcher ? A2X_DISPATCH_CACHE_ALREADY_READY : A2X_DISPATCH_CACHE_CONFLICT;
}

__attribute__((constructor))
static void a2x_initialize_existing_dispatch_cache(void) {
    uintptr_t slot = 0;
    int status = a2x_dispatch_cache_slot(_dyld_get_image_header(0), &slot);
    if (status == 1)
        status = a2x_dispatch_cache_publish((_Atomic uintptr_t *)slot, (uintptr_t)&a2x_ld_dispatch);
    a2x_dispatch_cache_init_status = status;
}
#endif
