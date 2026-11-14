#include <stdint.h>
#include <assert.h>
#include <stdio.h>
typedef struct { uint64_t word[4]; } QueryArgument;
#ifdef NATIVE_CALLEE
uint64_t NodeCreateNewNodeQuery(uint64_t a,uint64_t b,uint32_t c,
                              uint64_t d,uint64_t e,QueryArgument q) {
    assert(a==11 && b==22 && c==33 && d==44 && e==55);
    for (unsigned i=0;i<4;i++) assert(q.word[i]==UINT64_C(0x1234567800000000)+i);
    return UINT64_C(0x8765432100000000);
}
#else
extern uint64_t NodeCreateNewNodeQuery(uint64_t,uint64_t,uint32_t,uint64_t,uint64_t,QueryArgument);
int main(void) {
    QueryArgument q;
    for(unsigned i=0;i<4;i++) q.word[i]=UINT64_C(0x1234567800000000)+i;
    for(unsigned i=0;i<100;i++)
        assert(NodeCreateNewNodeQuery(11,22,33,44,55,q)==UINT64_C(0x8765432100000000));
    puts("PASS: 100 typed NodeCreateNewNodeQuery aggregate calls");
}
#endif
