#include "closure_arena.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>

static ffi_cif signature;
static ffi_type *arguments[] = { &ffi_type_uint64 };
static atomic_int failed;
static void callback(ffi_cif *cif, void *result, void **args, void *data) {
    *(uint64_t *)result = *(uint64_t *)args[0] + (uintptr_t)data;
}
static void *worker(void *data) {
    uintptr_t thread = (uintptr_t)data;
    /* Four writers allocate/prepare/execute 96 MiB of real closures. Every
       closure is checked, including the ones beyond the old 64 MiB cap. */
    const size_t stride = (sizeof(ffi_closure) + 15) & ~(size_t)15;
    size_t count = (24U << 20) / stride;
    void *first = NULL;
    for (size_t i = 0; i < count; i++) {
        void *code = NULL;
        ffi_closure *cl = a2x_closure_alloc(&code);
        uintptr_t add = thread * count + i;
        if (!cl || ffi_prep_closure_loc(cl, &signature, callback, (void *)add, code) != FFI_OK) {
            atomic_store(&failed, 1); break;
        }
        if (!first) first = code;
        if (a2x_closure_find((uintptr_t)code) != cl ||
            a2x_closure_find((uintptr_t)code + 1) != NULL ||
            ((uint64_t (*)(uint64_t))code)(7) != 7 + add) {
            atomic_store(&failed, 1); break;
        }
        if (!(i % 8192) && !a2x_closure_find((uintptr_t)first)) {
            atomic_store(&failed, 1); break;
        }
    }
    return NULL;
}
int main(void) {
    if (ffi_prep_cif(&signature, FFI_DEFAULT_ABI, 1, &ffi_type_uint64, arguments) != FFI_OK) return 2;
    pthread_t threads[4];
    for (uintptr_t i = 0; i < 4; i++) if (pthread_create(&threads[i], NULL, worker, (void *)i)) return 3;
    for (int i = 0; i < 4; i++) pthread_join(threads[i], NULL);
    if (atomic_load(&failed) || a2x_closure_find(0) || a2x_closure_find((uintptr_t)main)) return 1;
    puts("PASS: 96 MiB of closures across four writers execute and retain exact ownership beyond 64 arenas");
    return 0;
}
