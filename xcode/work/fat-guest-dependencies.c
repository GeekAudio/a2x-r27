/* Offline A2X r27 candidate: retain ARM ABI across universal plug-ins whose
 * dependencies are already guest images or have no native slice. This helper
 * makes no application-specific path or identifier decisions. */
typedef unsigned int u32;
typedef unsigned long u64;
typedef long isize;
typedef int (*want_fn)(const char *);
typedef int (*open_fn)(const char *, int, ...);
typedef isize (*pread_fn)(int, void *, u64, long);
typedef int (*close_fn)(int);
typedef int (*resolve_fn)(const char *, const char *, char *);
typedef int (*strcmp_fn)(const char *, const char *);
typedef char *(*realpath_fn)(const char *, char *);

static u32 little32(const unsigned char *p) {
    return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24;
}
static u32 big32(const unsigned char *p) {
    return (u32)p[3] | (u32)p[2] << 8 | (u32)p[1] << 16 | (u32)p[0] << 24;
}

int prefer_guest_dependencies(const char *path, u64 base) {
    want_fn arm_only = (want_fn)(base + 0x007bf0UL);
    if (arm_only(path)) return 1;
    if (!path || !*path) return 0;
    open_fn open_file = (open_fn)(base + 0x259344UL);
    pread_fn read_file = (pread_fn)(base + 0x259380UL);
    close_fn close_file = (close_fn)(base + 0x259182UL);
    int fd = open_file(path, 0);
    if (fd < 0) return 0;
    unsigned char header[32];
    u64 offset = 0;
    int found = 0;
    if (read_file(fd, header, 8, 0) == 8 && big32(header) >= 0xcafebabeU
        && big32(header) <= 0xcafebabfU) {
        u32 count = big32(header + 4);
        int fat64 = big32(header) == 0xcafebabfU;
        u32 stride = fat64 ? 32 : 20;
        if (count > 64) count = 0;
        for (u32 i = 0; i < count; i++) {
            if (read_file(fd, header, stride, 8 + (u64)i * stride) != stride) break;
            if (big32(header) != 0x0100000cU) continue;
            offset = big32(header + 8);
            if (fat64) offset = (offset << 32) | big32(header + 12);
            found = 1;
            break;
        }
    }
    unsigned char commands[65536];
    u32 size = 0, count = 0;
    if (found && read_file(fd, header, 32, offset) == 32
        && little32(header) == 0xfeedfacfU
        && little32(header + 4) == 0x0100000cU) {
        size = little32(header + 20);
        count = little32(header + 16);
        if (size > sizeof(commands)
            || read_file(fd, commands, size, offset + 32) != size) size = 0;
    }
    close_file(fd);
    resolve_fn resolve = (resolve_fn)(base + 0x00b4f0UL);
    strcmp_fn compare = (strcmp_fn)(base + 0x259446UL);
    realpath_fn canonicalize = (realpath_fn)(base + 0x259404UL);
    u32 cursor = 0;
    for (u32 i = 0; i < count && cursor + 8 <= size; i++) {
        unsigned char *lc = commands + cursor;
        u32 kind = little32(lc), length = little32(lc + 4);
        if (length < 8 || length > size - cursor) break;
        if ((kind == 0xc || kind == 0x80000018U || kind == 0x8000001fU
             || kind == 0x80000023U) && length >= 24) {
            u32 start = little32(lc + 8);
            if (start >= 24 && start < length) {
                u32 end = start;
                while (end < length && lc[end]) end++;
                char resolved[1024];
                const char *dependency = (const char *)lc + start;
                if (end < length && (dependency[0] == '/'
                    ? canonicalize(dependency, resolved) != (void *)0
                    : resolve(dependency, path, resolved))) {
                    u32 image_count = *(volatile u32 *)(base + 0x31cbb0UL);
                    if (image_count > 1024) image_count = 1024;
                    for (u32 j = 0; j < image_count; j++) {
                        const char *guest_path = (const char *)(base + 0x31cbc0UL + j * 0x698UL + 0x298);
                        if (!compare(guest_path, resolved)) return 1;
                    }
                    if (arm_only(resolved)) return 1;
                }
            }
        }
        cursor += length;
    }
    return 0;
}
