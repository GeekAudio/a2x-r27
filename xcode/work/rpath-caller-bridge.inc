/* A2X r27 guest dlopen calling-image adapter. Include after tlv() is defined.
 * Fixed offsets are restricted to the baseline SHA checked by the builder.
 * No guest file, load command, class, or application behavior is rewritten. */
static const char *a2x_path_image(word base, word pc, unsigned count) {
    for (unsigned i = 0; i < count; i++) {
        const unsigned char *image = (const void *)(base + 0x31cbc0 + (word)i * 0x698);
        word first, last;
        memcpy(&first, image + 0x130, sizeof first);
        memcpy(&last, image + 0x20, sizeof last);
        if (pc >= first && pc < last) return (const char *)image + 0x298;
    }
    return NULL;
}

static pthread_mutex_t *a2x_path_mutex(word base) {
    pthread_once((pthread_once_t *)(base + 0x3194d8),
                 (void (*)(void))(base + 0x48a0));
    return (void *)(base + 0x6e5bf8);
}

static int a2x_caller_resolve(word base, const char *path, const char *caller, char *out) {
    /* The lazy loader also calls the original resolver outside late_load.
     * Guard its entry, not just this file's dlopen caller, so the shared rps
     * scratch buffer has one synchronization discipline for all entry paths. */
    pthread_mutex_t *loader_lock = a2x_path_mutex(base);
    pthread_mutex_lock(loader_lock);
    int (*original)(const char *, const char *, char *) = (void *)(base + A2X_TRAMPOLINE(0xea0));
    int result = original(path, caller, out);
    /* All three prefix branches return their 1024-byte output through this C
     * argument. The old BC01 hook read a stack slot initialized only by @rpath,
     * so @loader_path/@executable_path could pass uninitialized data to realpath.
     * Failed realpath calls preserve the original resolver's pathname/result. */
    char canonical[1024];
    if (result && realpath(out, canonical))
        memcpy(out, canonical, strlen(canonical) + 1);
    pthread_mutex_unlock(loader_lock);
    return result;
}

static void *a2x_caller_dlopen(word base, const char *path, int flags) {
    void *(*original)(const char *, int) = (void *)(base + A2X_TRAMPOLINE(0xec0));
    if (!path || (strncmp(path, "@rpath/", 7) &&
                  strncmp(path, "@loader_path/", 13) &&
                  strncmp(path, "@executable_path/", 17)))
        return original(path, flags);

    /* Reuse the interpreter's recursive late-load lock: a helper-local lock
     * would not protect bundle_relative's static rps from dependency loading.
     * Startup runs before guest API calls. Late dependency resolution already
     * holds this mutex, including recursive calls from guest initializers. */
    pthread_mutex_t *loader_lock = a2x_path_mutex(base);
    pthread_mutex_lock(loader_lock);
    unsigned count = *(const unsigned *)(base + 0x31cbb0);
    char resolved[1024];
    const char *selected = path;
    if (count && count <= 1024) {
        const a64 *state = *(const a64 **)tlv(base, 0x319b50);
        word lr = state ? state->x[30] : 0;
        /* Native dyld selects the call site's return address. Using the guest
         * import-stub PC instead changes sibling-tail-call search semantics. */
        const char *caller = lr >= 4 ? a2x_path_image(base, lr - 4, count) : NULL;
        if (!caller) {
            word pc = *(const word *)tlv(base, 0x319b20);
            caller = a2x_path_image(base, pc, count);
        }
        if (!caller) caller = (const char *)(base + 0x31ce58);
        int (*resolve)(const char *, const char *, char *) = (void *)(base + 0xb4f0);
        if (resolve(path, caller, resolved)) selected = resolved;
    }
    pthread_mutex_unlock(loader_lock);
    /* Resolve before the original RTLD_NOLOAD branch, without expanding its
     * locking scope to native dyld or holding a new lock through initializers. */
    return original(selected, flags);
}
