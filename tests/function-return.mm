#import <Foundation/Foundation.h>
#include <functional>
#include <utility>
#include <cstdio>
#include <cassert>
using Function=std::function<void()>;
using Pair=std::pair<Function,Function>;
static int calls;
@interface ReturnReceiver:NSObject
+(Function)function;
+(Pair)pair;
@end
@implementation ReturnReceiver
+(Function)function { return []{++calls;}; }
+(Pair)pair { return {[]{++calls;},[]{++calls;}}; }
@end
static void check(Function &f) {
    auto *words=reinterpret_cast<uintptr_t*>(&f);
    fprintf(stderr,"RETURN address=%p callable=%p\n",&f,(void*)words[3]);
    assert(words[3]==reinterpret_cast<uintptr_t>(&f));
    f();
}
int main(){ @autoreleasepool {
    for(int i=0;i<100;++i){
        Function f=[ReturnReceiver function]; check(f);
        Pair p=[ReturnReceiver pair]; check(p.first); check(p.second);
    }
    assert(calls==300);
    puts("PASS: 300 real ARM non-trivial function/pair returns constructed in caller storage");
}}
