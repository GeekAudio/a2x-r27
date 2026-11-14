#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
__thread unsigned long tlv_register_value=1234;
extern void tlv_register_check(uint64_t *);
static void *worker(void *arg) {
    uintptr_t id=(uintptr_t)arg;
    unsigned failures=0;
    /* The assembly's first invocation is the cold TLV allocation on each
     * new thread. Its inputs are normal register values, never invalid ptrs. */
    for(unsigned k=0;k<256;k++) {
        _Alignas(16) uint64_t output[16]={0};
        tlv_register_check(output);
        for(unsigned i=1;i<=8;i++)if(output[i]!=11*i)failures++;
        unsigned char *bytes=(void *)output;
        for(unsigned i=0;i<16;i++) {
            if(bytes[80+i]!=0x2a)failures++;
            if(bytes[96+i]!=0x5a)failures++;
        }
        if(output[0]!=(uintptr_t)&tlv_register_value)failures++;
        if(k && tlv_register_value!=1000+id)failures++;
        tlv_register_value=1000+id;
    }
    return (void *)(uintptr_t)failures;
}
int main(void) {
    pthread_t threads[8];unsigned total=0;
    for(uintptr_t i=0;i<8;i++)if(pthread_create(&threads[i],0,worker,(void *)i))return 2;
    for(unsigned i=0;i<8;i++){void *result=0;if(pthread_join(threads[i],&result))return 3;total+=(unsigned)(uintptr_t)result;}
    printf("TLV cold/hot threads=8 calls=2048 register/vector/address/value checks=86008 failures=%u\n",total);
    return total?1:0;
}
