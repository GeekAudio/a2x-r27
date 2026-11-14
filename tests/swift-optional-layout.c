/* Diagnostic only: construct Swift metadata and inspect empty enum payloads.
 * No runtime or Apple image mutation by this program.
 * ABI declarations: swift/include/swift/Runtime/Metadata.h and ABI/ValueWitness.def.
 */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { void *metadata; uintptr_t state; } response;
typedef response (__attribute__((swiftcall)) *optional_fn)(uintptr_t, void *);
typedef response (__attribute__((swiftcall)) *tuple_fn)(uintptr_t, void *, void *, const char *, void *);
typedef void (__attribute__((swiftcall)) *store_fn)(void *, unsigned, unsigned, void *);
typedef unsigned (__attribute__((swiftcall)) *tag_fn)(void *, unsigned, void *);
#ifdef A2X_DIRECT_SWIFT_METADATA
extern void *swift_getObjCClassMetadata(void *);
extern void *swift_getTypeByMangledNameInContext2(const char *,size_t,void *,void *);
extern void *swift_getObjectType(void *);
#endif
static unsigned failures;
static void *symbol(void *h, const char *name) {
    void *p=dlsym(h,name);
    if (!p) { fprintf(stderr,"missing %s: %s\n",name,dlerror()); exit(2); }
    return p;
}
static void inspect(const char *name, void *metadata, unsigned slot, unsigned bias) {
    uintptr_t *witness=((uintptr_t **)metadata)[-1];
    uint64_t data[260]={0};
    size_t size=witness[8];
    if (size>sizeof(data)-8) abort();
    store_fn store=(store_fn)witness[7];
    tag_fn tag=(tag_fn)witness[6];
    for (unsigned c=1;c<=3;c++) {
        memset(data,0,sizeof(data));
        store(data,c,3,metadata);
        printf("%s size=%zu empty=%u words=%016llx,%016llx,%016llx decoded=%u\n",
               name,size,c,(unsigned long long)data[0],(unsigned long long)data[1],
               (unsigned long long)data[2],tag(data,3,metadata));
#if defined(__aarch64__)
        unsigned shift=0; /* Swift ARM64 ObjCReservedLowBits. */
#else
        unsigned shift=1; /* Swift Darwin x86_64 ObjCReservedLowBits. */
#endif
        uint64_t expected=(uint64_t)(c+bias)<<shift;
        if (data[slot]!=expected) {
            fprintf(stderr,"ABI_MISMATCH %s case=%u expected=%llu actual=%llu\n",
                    name,c,(unsigned long long)expected,(unsigned long long)data[slot]);
            failures++;
        }
    }
    fflush(stdout);
}
int main(void) {
    dlopen("/System/Library/Frameworks/Foundation.framework/Foundation",RTLD_NOW|RTLD_GLOBAL);
    void *swift=dlopen("/usr/lib/swift/libswiftCore.dylib",RTLD_NOW|RTLD_GLOBAL);
    if (!swift) { fprintf(stderr,"%s\n",dlerror()); return 2; }
    void *(*getClass)(const char *)=symbol(RTLD_DEFAULT,"objc_getClass");
#ifdef A2X_DIRECT_SWIFT_METADATA
    void *(*getMetadata)(void *)=swift_getObjCClassMetadata;
#else
    void *(*getMetadata)(void *)=symbol(swift,"swift_getObjCClassMetadata");
#endif
    optional_fn optional=(optional_fn)symbol(swift,"$sSqMa");
    tuple_fn tuple=(tuple_fn)symbol(swift,"swift_getTupleTypeMetadata2");
    void *integer=symbol(swift,"$sSiN");
    void *object=getMetadata(getClass("NSObject"));
#ifdef A2X_DIRECT_SWIFT_METADATA
    void *(*allocate)(void *,size_t)=symbol(RTLD_DEFAULT,"class_createInstance");
    void (*release)(void *)=symbol(RTLD_DEFAULT,"objc_release");
    void *instance=allocate(getClass("NSObject"),0);
    if (swift_getObjectType(instance)!=object) {
        fprintf(stderr,"ABI_MISMATCH dynamic ObjC metadata identity\n");failures++;
    }
    release(instance);
#endif
    if (getenv("A2X_TEST_ARM_METADATA")) {
        void *(*adapt)(void *)=symbol(RTLD_DEFAULT,"a2x_arm_objc_metadata");
        object=adapt(object);
        if (adapt(object)!=object) abort();
    }
    void *maybe=optional(0,object).metadata;
    void *pair=tuple(0,integer,object,0,0).metadata;
    void *maybe_pair=tuple(0,integer,maybe,0,0).metadata;
    if (getenv("A2X_TEST_METADATA_CONTROLS")) {
        int (*check)(void)=symbol(RTLD_DEFAULT,"a2x_arm_metadata_regression");
        if (check()) abort();
    }
    inspect("NSObject",object,0,(unsigned)-1);
    inspect("NSObject?",maybe,0,0);
    inspect("(Int,NSObject)",pair,1,(unsigned)-1);
    inspect("(Int,NSObject?)",maybe_pair,1,0);
#ifdef A2X_DIRECT_SWIFT_METADATA
    const char mangling[]="Si6offset_So8NSObjectCSg4nodet";
    void *resolved=swift_getTypeByMangledNameInContext2(mangling,sizeof(mangling)-1,0,0);
    if (!resolved) abort();
    inspect("resolved (offset:Int,node:NSObject?)",resolved,1,0);
#endif
    printf("ABI validation: %u mismatches\n",failures);
    return failures ? 1 : 0;
}
