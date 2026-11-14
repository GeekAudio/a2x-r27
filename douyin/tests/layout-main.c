#include <stdio.h>
extern int layout_big(void);
extern int layout_small(void);
int main(void) {
    if (layout_big() + layout_small() != 42) {
        puts("FAIL: mapped data or cross-image call is incorrect");
        return 1;
    }
    puts("PASS: large dependency, zero-fill storage, and second dependency execute correctly");
    return 0;
}
