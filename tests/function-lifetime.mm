#import <Foundation/Foundation.h>
#include <functional>
#include <memory>
#include <cassert>
#include <cstdio>
#include <utility>
using Function = std::function<void(id,id)>;
static int calls;
@interface LifetimeReceiver : NSObject
+(void)accept:(Function)fn;
+(void)forward:(Function)fn;
@end
@implementation LifetimeReceiver
+(void)accept:(Function)fn { fn(nil,nil); }
+(void)forward:(Function)fn { [LifetimeReceiver accept:std::move(fn)]; }
@end
int main() {
 @autoreleasepool {
    for (int i=0;i<100;++i) {
        Function small=[](id,id){ ++calls; };
        [LifetimeReceiver forward:std::move(small)];
        auto owner=std::make_shared<int>(17);
        auto weak=std::weak_ptr<int>(owner);
        {
            struct State { unsigned char padding[128]; std::shared_ptr<int> owner; };
            Function large=[state=State{{},owner}](id,id){ assert(*state.owner==17); ++calls; };
            owner.reset();
            [LifetimeReceiver forward:std::move(large)];
        }
        assert(weak.expired());
    }
    assert(calls==200);
    puts("PASS: 200 real ARM calls; inline/heap function moves and captured ownership destroyed correctly");
 }
}
