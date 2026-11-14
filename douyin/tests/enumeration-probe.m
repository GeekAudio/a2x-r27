#import <Foundation/Foundation.h>
#import <CoreMedia/CoreMedia.h>
#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/ndr.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <stdint.h>

#ifndef ENUM_FIXTURE
#error ENUM_FIXTURE must name the workspace fixture directory
#endif
static _Atomic int exceptions, stopServer;
static mach_port_t receivePort;
static int loadCompleted;
static void *faultPage;
static _Atomic int expectedFaults;

static int enumerate(const char *path, const char *phase) {
    NSError *error = nil;
    NSArray *names = [[NSFileManager defaultManager] contentsOfDirectoryAtPath:[NSString stringWithUTF8String:path] error:&error];
    if (!names) { fprintf(stderr, "%s enumeration failed: %s\n", phase, error.description.UTF8String); return 1; }
    fprintf(stderr, "%s enumeration: %lu entries\n", phase, (unsigned long)names.count);
    if (!strcmp(path, ENUM_FIXTURE)) {
        NSSet *expected = [NSSet setWithArray:@[@"alpha.txt", @"中文.txt", @".hidden", @"nested", @"alias.txt"]];
        if (![[NSSet setWithArray:names] isEqualToSet:expected]) return 2;
    }
    return 0;
}
@interface EnumerationLoadProbe : NSObject @end
@implementation EnumerationLoadProbe
+ (void)load { @autoreleasepool { loadCompleted = enumerate(ENUM_FIXTURE, "+load") == 0; } }
@end

static void *exceptionServer(void *unused) {
    union { mach_msg_header_t header; unsigned char bytes[4096]; } request;
    while (!atomic_load(&stopServer)) {
        memset(&request, 0, sizeof request);
        kern_return_t result = mach_msg(&request.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
            0, sizeof request, receivePort, 20, MACH_PORT_NULL);
        if (result == MACH_RCV_TIMED_OUT) continue;
        if (result != KERN_SUCCESS) break;
        atomic_fetch_add(&exceptions, 1);
        fprintf(stderr, "Mach monitor received exception message %d, size %u\n", request.header.msgh_id, request.header.msgh_size);
        /* This test monitor declines the exception. The kernel's next handler
           receives it normally; it never changes or resumes a thread. */
        struct { mach_msg_header_t header; NDR_record_t ndr; kern_return_t status; } reply = {0};
        reply.header.msgh_bits = MACH_MSGH_BITS(MACH_MSGH_BITS_REMOTE(request.header.msgh_bits), 0);
        reply.header.msgh_size = sizeof reply;
        reply.header.msgh_remote_port = request.header.msgh_remote_port;
        reply.header.msgh_id = request.header.msgh_id + 100;
        reply.ndr = NDR_record; reply.status = KERN_FAILURE;
        /* Positive control: the monitor must still see and handle a real
           access fault on the test's own protected data page. */
        if (faultPage && request.header.msgh_id == 2405 && request.header.msgh_size >= 84) {
            uint64_t address; memcpy(&address, request.bytes + 76, 8);
            if (address >= (uintptr_t)faultPage && address < (uintptr_t)faultPage + 4096) {
                reply.status = mach_vm_protect(mach_task_self(), (mach_vm_address_t)faultPage, 4096, FALSE, VM_PROT_READ | VM_PROT_WRITE);
                if (reply.status == KERN_SUCCESS) atomic_fetch_add(&expectedFaults, 1);
            }
        }
        mach_msg(&reply.header, MACH_SEND_MSG, sizeof reply, 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        request.header.msgh_remote_port = MACH_PORT_NULL;
        mach_msg_destroy(&request.header);
    }
    return NULL;
}
int main(int argc, char **argv) { @autoreleasepool {
    if (!loadCompleted) return 3;
    int realFault = argc > 1 && !strcmp(argv[1], "mach-fault");
    int monitor = realFault || (argc > 1 && !strcmp(argv[1], "mach"));
    exception_mask_t masks[EXC_TYPES_COUNT]; mach_port_t ports[EXC_TYPES_COUNT];
    exception_behavior_t behavior[EXC_TYPES_COUNT]; thread_state_flavor_t flavor[EXC_TYPES_COUNT];
    mach_msg_type_number_t count = EXC_TYPES_COUNT;
    pthread_t thread;
    if (monitor) {
        if (task_get_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS, masks, &count, ports, behavior, flavor)) return 4;
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &receivePort) ||
            mach_port_insert_right(mach_task_self(), receivePort, receivePort, MACH_MSG_TYPE_MAKE_SEND)) return 5;
        if (pthread_create(&thread, NULL, exceptionServer, NULL)) return 6;
        if (task_set_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS, receivePort,
                                    EXCEPTION_DEFAULT | MACH_EXCEPTION_CODES, THREAD_STATE_NONE)) return 7;
    }
    __block int invoked = 0;
    dispatch_once_t once = 0;
    dispatch_once(&once, ^{ invoked = 42; });
    dispatch_queue_t queue = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
    dispatch_group_t group = dispatch_group_create();
    NSString *captured = [NSString stringWithFormat:@"real captured value %d", 73];
    __block int copiedResult = 0, syncResult = 0, afterResult = 0;
    dispatch_group_async(group, queue, ^{
        @autoreleasepool { copiedResult = [captured isEqualToString:@"real captured value 73"] ? 73 : -1; }
    });
    if (dispatch_group_wait(group, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC))) return 13;
    dispatch_sync(queue, ^{ syncResult = 19; });
    __block unsigned long applySum = 0;
    dispatch_apply(8, queue, ^(size_t index) { __atomic_fetch_add(&applySum, index, __ATOMIC_RELAXED); });
    dispatch_group_enter(group);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_MSEC), queue, ^{ afterResult = 11; dispatch_group_leave(group); });
    if (dispatch_group_wait(group, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC))) return 14;
    if (copiedResult != 73 || syncResult != 19 || afterResult != 11 || applySum != 28) return 15;
    /* A real media API with its Block in argument 11 exercises the ARM stack
       path as well as register arguments. The callback fills actual data. */
    CMBlockBufferRef payload = NULL; CMSampleBufferRef sample = NULL;
    OSStatus media = CMBlockBufferCreateWithMemoryBlock(NULL, NULL, 16, NULL, NULL, 0, 16, 0, &payload);
    if (media) return 16;
    size_t sampleSize = 16; __block int mediaCalled = 0;
    static const unsigned char data[16] = {1,3,5,7,9,11,13,15,2,4,6,8,10,12,14,16};
    media = CMSampleBufferCreateWithMakeDataReadyHandler(NULL, payload, false, NULL, 1, 0, NULL, 1,
        &sampleSize, &sample, ^OSStatus(CMSampleBufferRef buffer) {
            mediaCalled++;
            return CMBlockBufferReplaceDataBytes(data, CMSampleBufferGetDataBuffer(buffer), 0, sizeof data);
        });
    if (media || !sample) return 17;
    media = CMSampleBufferMakeDataReady(sample);
    unsigned char copied[16];
    if (media || mediaCalled != 1 || !CMSampleBufferDataIsReady(sample) ||
        CMBlockBufferCopyDataBytes(payload, 0, sizeof copied, copied) || memcmp(data, copied, sizeof data)) return 18;
    CFRelease(sample); CFRelease(payload);
    int result = enumerate(argc > 2 ? argv[2] : ENUM_FIXTURE, "main");
    if (realFault) {
        faultPage = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (faultPage == MAP_FAILED) return 10;
        *(volatile unsigned char *)faultPage = 0x53;
        if (mprotect(faultPage, 4096, PROT_NONE)) return 11;
        if (*(volatile unsigned char *)faultPage != 0x53) return 12;
    }
    if (monitor) {
        task_set_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS, MACH_PORT_NULL, EXCEPTION_DEFAULT, THREAD_STATE_NONE);
        for (unsigned i = 0; i < count; i++) {
            task_set_exception_ports(mach_task_self(), masks[i], ports[i], behavior[i], flavor[i]);
            if (ports[i]) mach_port_deallocate(mach_task_self(), ports[i]);
        }
        atomic_store(&stopServer, 1); pthread_join(thread, NULL); mach_port_destroy(mach_task_self(), receivePort);
    }
    if (faultPage) munmap(faultPage, 4096);
    printf("callback=%d exceptions=%d real_faults=%d directory_result=%d\n", invoked, atomic_load(&exceptions), atomic_load(&expectedFaults), result);
    if (result || invoked != 42) return 8;
    if (atomic_load(&exceptions) != atomic_load(&expectedFaults) || atomic_load(&expectedFaults) != realFault) return 9;
    puts("PASS: real directory enumeration and native callback do not trigger the application's Mach crash monitor");
    return 0;
} }
