#include <assert.h>
#include <stdint.h>
#include <stdio.h>
extern void FaultProbeBegin(void);
extern unsigned FaultProbeEnd(void);
extern const unsigned char literal_page[];
__asm__(".section __TEXT,__text,regular,pure_instructions\n.p2align 12\n.globl _literal_page\n_literal_page:\n.rept 8192\n.byte 0x5a\n.endr\n.text\n");
int main(void) {
    uint64_t sum=0;
    FaultProbeBegin();
    for(unsigned i=0;i<100;i++)sum+=*(const volatile uint32_t *)(literal_page+4*(i&255));
    /* Deliberately cross a 4 KiB code-page boundary. */
    for(unsigned i=0;i<10;i++)sum+=*(const volatile uint32_t *)(literal_page+4094);
    unsigned faults=FaultProbeEnd();
    assert(sum==UINT64_C(110)*UINT32_C(0x5a5a5a5a));
    printf("Literal boundary: checksum=%llu recoverable_faults=%u\n",(unsigned long long)sum,faults);fflush(stdout);
    assert(faults==0);
    puts("PASS: sealed code literals read through their current data view");
}
