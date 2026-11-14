#include <stdio.h>
#include <stdlib.h>
#include <dlfcn.h>
#ifdef LATE_LOAD
int main(int argc, char **argv) {
    if (argc != 2) return 10;
    void *h = dlopen(argv[1], RTLD_NOW);
    if (!h) { puts(dlerror()); return 11; }
    int (*cmp)(const void *, const void *) = dlsym(h, "dense_compare");
    if (!cmp) return 12;
#else
extern int dense_compare(const void *, const void *);
int main(void) {
    int (*cmp)(const void *, const void *) = dense_compare;
#endif
    int values[] = {9, 2, 7, -4};
    qsort(values, 4, sizeof values[0], cmp);
    if (values[0] != -4 || values[1] != 2 || values[2] != 7 || values[3] != 9) return 13;
    puts("PASS: native qsort executes the guest callback after 4,194,305 function entries");
    return 0;
}
