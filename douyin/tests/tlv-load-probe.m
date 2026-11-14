#import <Foundation/Foundation.h>
#include <pthread.h>
#include <stdio.h>
static int anchor;
static __thread int localValue = 17;
static __thread int localZero[8];
static __thread void *localPointer = &anchor;
static int loaded;
@interface TLVLoadProbe : NSObject @end
@implementation TLVLoadProbe
+ (void)load {
    if (localValue != 17 || localZero[0] || localZero[7] || localPointer != &anchor) abort();
    localValue = 41; localZero[3] = 29; loaded = 1;
}
@end
static void *threadMain(void *unused) {
    if (localValue != 17 || localZero[3] || localPointer != &anchor) return (void *)1;
    localValue = 99; localZero[3] = 73;
    return NULL;
}
int main(void) {
    if (!loaded || localValue != 41 || localZero[3] != 29) return 2;
    pthread_t worker; void *result;
    if (pthread_create(&worker, NULL, threadMain, NULL) || pthread_join(worker, &result) || result) return 3;
    if (localValue != 41 || localZero[3] != 29 || localPointer != &anchor) return 4;
    puts("PASS: +load sees initialized/rebased TLS; worker thread has independent data and zero-fill");
    return 0;
}
