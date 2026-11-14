/* A2X r27 ABI extension. Native libffi descriptions stay native (x87 extended
 * precision); separate compact descriptions drive the existing ARM register
 * marshaller. No guest method/type metadata is rewritten. */
#include <ffi/ffi.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <dlfcn.h>
#include <pthread.h>
#include <time.h>
#include <objc/runtime.h>
#include <objc/message.h>
#include <mach/mach.h>
#include "a64i.h"
#include "work/dispatch-cache-init.inc"
#include "work/fatal-registers-helper.inc"
#if A2X_NATIVE_ABORT_DIAGNOSTIC
#include "work/native-abort-diagnostic.inc"
#include "work/foundation-collections-trace.inc"
#endif
#if A2X_PLAN_CACHE_DIAGNOSTIC
#include "work/plan-cache-diagnostic.inc"
#endif
#include "work/swift-async-boundary.inc"

/* Bridge diagnostic options are startup-only: snapshot presence (including
 * empty strings and "0") before host main can enter any bridge function.
 * This extension is an LC_LOAD_DYLIB dependency of the A2X host, so dyld runs
 * this constructor before host/guest execution and before worker threads.
 * Later setenv/unsetenv calls intentionally do not reconfigure diagnostics;
 * ordinary application environment reads are unaffected. */
static struct {
    unsigned char abi_trace;
    unsigned char assert_trace;
    unsigned char cache_trace;
    unsigned char class_name_trace;
    unsigned char dynamic_imp_trace;
    unsigned char eh_trace;
    unsigned char layout_trace;
    unsigned char ld_trace;
    unsigned char progress_trace;
    unsigned char property_trace;
    unsigned char protocol_trace;
    unsigned char recursion_trace;
    unsigned char sret_trace;
    unsigned char va_trace;
} a2x_diagnostics;
__attribute__((constructor))
static void a2x_initialize_diagnostics(void) {
    a2x_diagnostics.abi_trace = getenv("A2X_ABI_TRACE") != NULL;
    a2x_diagnostics.assert_trace = getenv("A2X_ASSERT_TRACE") != NULL;
    a2x_diagnostics.cache_trace = getenv("A2X_CACHE_TRACE") != NULL;
    a2x_diagnostics.class_name_trace = getenv("A2X_CLASS_NAME_TRACE") != NULL;
    a2x_diagnostics.dynamic_imp_trace = getenv("A2X_DYNAMIC_IMP_TRACE") != NULL;
    a2x_diagnostics.eh_trace = getenv("A2X_EH_TRACE") != NULL;
    a2x_diagnostics.layout_trace = getenv("A2X_LAYOUT_TRACE") != NULL;
    a2x_diagnostics.ld_trace = getenv("A2X_LD_TRACE") != NULL;
    a2x_diagnostics.progress_trace = getenv("A2X_PROGRESS_TRACE") != NULL;
    a2x_diagnostics.property_trace = getenv("A2X_PROPERTY_TRACE") != NULL;
    a2x_diagnostics.protocol_trace = getenv("A2X_PROTOCOL_TRACE") != NULL;
    a2x_diagnostics.recursion_trace = getenv("A2X_RECURSION_TRACE") != NULL;
    a2x_diagnostics.sret_trace = getenv("A2X_SRET_TRACE") != NULL;
    a2x_diagnostics.va_trace = getenv("A2X_VA_TRACE") != NULL;
}

#define MAX_ARGS 64
#define MAX_BYTES 65536
typedef uintptr_t word;
#ifndef A2X_TRAMPOLINE_SHIFT
#define A2X_TRAMPOLINE_SHIFT 0
#endif
/* Header registration may make its first page read-only. Matching builders
 * place all executable continuation stubs in the declared code section. */
#define A2X_TRAMPOLINE(offset) ((offset) + A2X_TRAMPOLINE_SHIFT)
#include "work/bundle-owner-path.inc"
struct imp_ctx {
    word imp;
    ffi_cif cif;
    ffi_type *at[MAX_ARGS];
    const char *aenc[MAX_ARGS];
    int na;
    ffi_type *rt;
    char *types;
};
struct diag_dec { uint64_t imm; uint8_t rd,rn,rm,ra,sf,op,S,f; };
static word diag_read(word p) {
    word v=0;vm_size_t copied=0;
    vm_read_overwrite(mach_task_self(),p,sizeof v,(vm_address_t)&v,&copied);return v;
}
static void trace_pair_store(a64 *s,const struct diag_dec *d) {
    if((d->f&2) || d->rn==31 || d->sf<8) return;
    word value=0;
    if(d->f&1) memcpy(&value,s->v[d->rd],8);else if(d->rd!=31) value=s->x[d->rd];
    if(value) return;
    word p=s->x[d->rn]+(d->op==1?0:d->imm);
    /* Read only bytes the original instruction is about to write. */
    word isa;memcpy(&isa,(void *)p,8);
    word cls=isa&0x00007ffffffffff8ULL;
    if(cls<0x100000000ULL) return;
    word ro=diag_read(cls+32)&0x00007ffffffffff8ULL;
    if(diag_read(ro)&0x80000000u) { ro=diag_read(ro+8);if(ro&1) ro=diag_read(ro&~(word)1); }
    char name[97]={0};vm_size_t copied=0;
    vm_read_overwrite(mach_task_self(),diag_read(ro+24),96,(vm_address_t)name,&copied);
    if(!copied || !name[0]) return;
    fprintf(stderr,"A2X STORE pc=%llx lr=%llx dest=%lx class=%s isa=%lx rn=%u rt=%u rt2=%u size=%u x8=%llx x0=%llx\n",s->pc,s->x[30],p,name,isa,d->rn,d->rd,d->ra,2*d->sf,s->x[8],s->x[0]);
}
_Static_assert(sizeof(long double) == 16, "native x87 ABI required");
_Static_assert(offsetof(struct imp_ctx, rt) == 0x430, "r27 imp context");
_Static_assert(sizeof(struct imp_ctx) == 0x440, "r27 imp context size");

static void fail(word base, const char *why) __attribute__((noreturn));
static void fail(word base, const char *why) {
    ((void (*)(const char *, const char *))(base + 0x3460))("long double ABI", why);
    abort();
}
static size_t up(size_t n, size_t a) { return (n + a - 1) & ~(a - 1); }
static void *allocate(word base, size_t n) {
    if (n > MAX_BYTES) fail(base, "value exceeds 64 KiB");
    void *p = calloc(1, n < 16 ? 16 : n);
    if (!p) fail(base, "out of memory");
    return p;
}
/* libobjc calls .cxx_destruct with self only. Keep the guest method's original
 * encoding and supply its selector before entering the ordinary two-argument
 * translated IMP, including any diagnostics attached to that boundary. */
struct destructor_adapter {
    ffi_cif cif;
    ffi_type *arguments[1];
    IMP translated;
    SEL selector;
};
static void destructor_call(ffi_cif *cif,void *ret,void **arguments,void *opaque) {
    (void)cif;(void)ret;
    struct destructor_adapter *adapter=opaque;
    ((void (*)(id,SEL))adapter->translated)(*(id *)arguments[0],adapter->selector);
}
static IMP adapt_destructor(word base,IMP translated,SEL selector) {
    struct destructor_adapter *adapter=calloc(1,sizeof *adapter);
    if(!adapter) fail(base,"destructor adapter allocation failed");
    adapter->translated=translated;adapter->selector=selector;
    adapter->arguments[0]=&ffi_type_pointer;
    if(ffi_prep_cif(&adapter->cif,FFI_DEFAULT_ABI,1,&ffi_type_void,adapter->arguments)!=FFI_OK)
        fail(base,"destructor adapter CIF failed");
    void *entry=NULL;
    ffi_closure *closure=ffi_closure_alloc(sizeof *closure,&entry);
    if(!closure || ffi_prep_closure_loc(closure,&adapter->cif,destructor_call,adapter,entry)!=FFI_OK)
        fail(base,"destructor adapter closure failed");
    return (IMP)entry;
}
/* This is called only at r27's freshly allocated class-pair registration
 * site. objc_allocateClassPair already realizes the pair, so registering an
 * own destructor does not recompute the x86 fast destructor bit. Both values
 * below were checked against this host's libobjc and allocation/destruction
 * tests. Never enable the native constructor: A2X owns its manual ctor chain.
 * Publish before registration/any allocation, because instance isa snapshots
 * the class's destructor flag. Inherited/native classes are not modified. */
static void register_destructor_class(word base,Class cls) {
    unsigned count=0;Method *methods=class_copyMethodList(cls,&count);
    SEL selector=sel_registerName(".cxx_destruct");int own=0;
    for(unsigned i=0;i<count;i++) if(method_getName(methods[i])==selector) {own=1;break;}
    free(methods);
    if(own) {
        word rw=*(word *)((char *)cls+32)&0x00007ffffffffff8ULL;
        if(!rw || !(*(uint32_t *)rw&0x80000000u)) fail(base,"new class lacks realized metadata");
        word ro=*(word *)(rw+8);if(ro&1)ro=*(word *)(ro&~(word)1);
        if(!ro) fail(base,"new class lacks read-only metadata");
        __atomic_fetch_or((uint32_t *)ro,0x104u,__ATOMIC_RELAXED);
        __atomic_fetch_or((uint16_t *)((char *)cls+0x1e),4u,__ATOMIC_RELEASE);
    }
    objc_registerClassPair(cls);
}
static int has_ld(ffi_type *t, int depth) {
    if (t->type == FFI_TYPE_LONGDOUBLE) return 1;
    if (t->type != FFI_TYPE_STRUCT || depth > 64) return 0;
    for (ffi_type **e = t->elements; e && *e; e++)
        if (has_ld(*e, depth + 1)) return 1;
    return 0;
}
/* Clang returns a record containing exactly one x87 value in ST(0). Apple's
 * libffi 40 classifies that record as a 16-byte non-x87 aggregate. A scalar
 * long-double return description has the identical value layout and the
 * correct machine return convention. This changes the CIF, never ObjC types. */
static int single_x87(ffi_type *t) {
    while (t->type == FFI_TYPE_STRUCT && t->size == sizeof(long double)
           && t->elements && t->elements[0] && !t->elements[1]) t = t->elements[0];
    return t->type == FFI_TYPE_LONGDOUBLE;
}

struct node { ffi_type compact; ffi_type *native; struct node *next; };
struct arena { struct node *nodes; unsigned count; word base; };
struct union_scope { const char *start, *end; int integer_dominant; struct union_scope *previous; };
static _Thread_local struct union_scope *current_union;
struct record_layout { char *encoding; size_t length; ffi_type type; struct record_layout *next; };
static struct record_layout *record_layouts;
static pthread_mutex_t record_mutex=PTHREAD_MUTEX_INITIALIZER;
struct shape { size_t size, alignment; unsigned empty; };
static const char *quoted_end(const char *p) {
    if(*p=='"') { p++; while(*p && *p!='"') { if(*p=='\\' && p[1]) p++; p++; } if(*p) p++; }
    return p;
}
static const char *encoding_end(const char *p) {
    while(*p && strchr("rnNoORVA",*p)) p++;
    if(*p=='^') return encoding_end(p+1);
    if(*p=='@') { p++; if(*p=='?') p++; return quoted_end(p); }
    if(*p=='b') { p++; while(*p>='0' && *p<='9') p++; return p; }
    if(*p=='{' || *p=='(' || *p=='[') {
        char close=*p=='{'?'}':*p=='('?')':']'; p++;
        while(*p && *p!=close) {
            if(*p=='"') p=quoted_end(p);
            else if(*p=='{' || *p=='(' || *p=='[') p=encoding_end(p);
            else p++;
        }
        return *p?p+1:p;
    }
    return *p?p+1:p;
}
/* Check a C++ record's physical extent without treating an empty class as a
 * SIMD lane. Do not use this inference for register-sized or HFA/HVA values.
 * In the supported case (>64 bytes, alignment 4, last method argument) both
 * targets pass/return the entire record in memory, and a uint32 storage graph
 * describes that exact ABI, including bytes that C++ considers padding. */
static const char *empty_record_shape(const char *p,struct shape *s,int depth) {
    if(depth>64) return NULL;
    while(*p && strchr("rnNoORVA",*p)) p++;
    *s=(struct shape){.alignment=1};
    if(*p=='{') {
        p++; while(*p && *p!='=' && *p!='}') p++;
        if(*p++!='=') return NULL;
        unsigned fields=0;
        while(*p && *p!='}') {
            p=quoted_end(p); struct shape child;
            p=empty_record_shape(p,&child,depth+1); if(!p) return NULL;
            s->size=up(s->size,child.alignment)+child.size;
            if(child.alignment>s->alignment) s->alignment=child.alignment;
            s->empty+=child.empty; fields++;
            if(s->size>MAX_BYTES) return NULL;
        }
        if(*p++!='}') return NULL;
        if(!fields) { s->size=1; s->empty=1; }
        s->size=up(s->size,s->alignment); return p;
    }
    if(*p=='[') {
        p++; size_t count=0;
        while(*p>='0' && *p<='9') { count=count*10+(unsigned)(*p++-'0'); if(count>MAX_BYTES) return NULL; }
        struct shape element; p=empty_record_shape(p,&element,depth+1);
        if(!p || *p++!=']' || !count || element.size>MAX_BYTES/count) return NULL;
        *s=element; s->size*=count; return p;
    }
    switch(*p) {
    case 'c':case 'C':case 'B':s->size=1;break;
    case 's':case 'S':s->size=2;break;
    case 'i':case 'I':case 'f':s->size=4;break;
    case 'l':case 'L':case 'q':case 'Q':case 'd':s->size=8;break;
    case '^':case '@':case '#':case '*':case ':':s->size=8;break;
    default:return NULL;
    }
    s->alignment=s->size; return encoding_end(p);
}
static struct record_layout *find_record(const char *p,size_t length) {
    for(struct record_layout *r=record_layouts;r;r=r->next)
        if(r->length==length && !memcmp(r->encoding,p,length)) return r;
    return NULL;
}
static void prepare_empty_record(word base,const char *types) {
    const char *p=encoding_end(types); char *end;
    size_t frame=strtoull(p,&end,10); if(end==p || frame>MAX_BYTES) return; p=end;
    while(*p) {
        const char *start=p,*type_end=encoding_end(p);
        size_t offset=strtoull(type_end,&end,10);
        if(end==type_end) return;
        if(!*end && *start=='{' && frame>offset) {
            struct shape s; const char *q=empty_record_shape(start,&s,0);
            size_t span=frame-offset;
            if(q==type_end && s.empty && s.size==span && span>64 && (span&7)==4 && s.alignment==4) {
                size_t length=(size_t)(type_end-start);
                pthread_mutex_lock(&record_mutex);
                if(!find_record(start,length)) {
                    struct record_layout *r=allocate(base,sizeof *r);
                    r->encoding=strndup(start,length); r->length=length;
                    r->type=(ffi_type){.size=span,.alignment=4,.type=FFI_TYPE_STRUCT};
                    r->type.elements=allocate(base,(span/4+1)*sizeof(void *));
                    for(size_t i=0;i<span/4;i++) r->type.elements[i]=&ffi_type_uint32;
                    r->next=record_layouts; record_layouts=r;
                }
                pthread_mutex_unlock(&record_mutex);
            }
        }
        p=end;
    }
}
/* Clang encodes binary16 storage as a space on both targets. Permit its
 * storage descriptor only when an integer member covers the representation
 * and the union exceeds 16 bytes. The latter is essential: Intel Clang uses
 * MEMORY even for an 8-byte half union; libffi's integer descriptor would use
 * registers. Above 16 bytes both are MEMORY. Integer coverage also prevents
 * an ARM HFA classification. Scalar/small/floating-only half remain refused. */
static int integer_dominant_half_union(const char *p, const char **end) {
    if (*p++ != '(') return 0;
    while (*p && *p != '=' && *p != ')') p++;
    if (*p++ != '=') return 0;
    size_t maximum=0, integer_bytes=0, alignment=1;
    int saw_half=0;
    while (*p && *p != ')') {
        size_t count=1;
        int array=*p=='[';
        if(array) {
            p++; count=0;
            while(*p>='0' && *p<='9') { count=count*10+(unsigned)(*p++-'0'); if(count>MAX_BYTES) return 0; }
            if(!count) return 0;
        }
        char kind=*p++;
        size_t size;
        int integer=1;
        switch(kind) {
        case 'c':case 'C':case 'B':size=1;break;
        case 's':case 'S':size=2;break;
        case 'i':case 'I':size=4;break;
        case 'l':case 'L':case 'q':case 'Q':size=8;break;
        case 'f':size=4;integer=0;break;
        case 'd':size=8;integer=0;break;
        case ' ':size=2;integer=0;saw_half=1;break;
        default:return 0;
        }
        if(array && *p++!=']') return 0;
        size_t bytes=count*size;
        if(bytes>MAX_BYTES) return 0;
        if(bytes>maximum) maximum=bytes;
        if(integer && bytes>integer_bytes) integer_bytes=bytes;
        if(size>alignment) alignment=size;
    }
    if(*p!=')') return 0;
    *end=p+1;
    size_t total=up(maximum,alignment);
    return saw_half && total>16 && integer_bytes>=total;
}
static ffi_type *compact_type(struct arena *a, ffi_type *native, int depth) {
    if (native->type == FFI_TYPE_LONGDOUBLE) return &ffi_type_double;
    if (!has_ld(native, 0)) return native;
    if (depth > 64 || ++a->count > 4096) fail(a->base, "type graph too large");
    for (struct node *n = a->nodes; n; n = n->next)
        if (n->native == native) return &n->compact;
    struct node *n = allocate(a->base, sizeof *n);
    n->native = native; n->next = a->nodes; a->nodes = n;
    unsigned count = 0;
    while (native->elements[count]) {
        if (++count > MAX_BYTES / sizeof(void *) - 1) fail(a->base, "too many fields");
    }
    n->compact.type = FFI_TYPE_STRUCT;
    n->compact.elements = allocate(a->base, (count + 1) * sizeof(void *));
    size_t offset = 0, alignment = 1;
    for (unsigned i = 0; i < count; i++) {
        ffi_type *t = compact_type(a, native->elements[i], depth + 1);
        n->compact.elements[i] = t;
        if (!t->alignment || !t->size) fail(a->base, "unlaid field type");
        offset = up(offset, t->alignment) + t->size;
        if (t->alignment > alignment) alignment = t->alignment;
    }
    n->compact.alignment = (unsigned short)alignment;
    n->compact.size = up(offset, alignment);
    if (n->compact.size > MAX_BYTES) fail(a->base, "compact type exceeds 64 KiB");
    return &n->compact;
}
static void release_arena(struct arena *a) {
    while (a->nodes) {
        struct node *n = a->nodes; a->nodes = n->next;
        free(n->compact.elements); free(n);
    }
}
static void convert(ffi_type *native, ffi_type *compact, void *dst,
                    const void *src, int to_native) {
    if (native->type == FFI_TYPE_VOID) return;
    if (native->type == FFI_TYPE_LONGDOUBLE) {
        if (to_native) {
            double d; memcpy(&d, src, sizeof d);
            long double x = (long double)d; memcpy(dst, &x, sizeof x);
        } else {
            long double x; memcpy(&x, src, sizeof x);
            double d = (double)x; memcpy(dst, &d, sizeof d);
        }
    } else if (native == compact) {
        memcpy(dst, src, native->size);
    } else {
        size_t no = 0, co = 0;
        for (unsigned i = 0; native->elements[i]; i++) {
            ffi_type *nt = native->elements[i], *ct = compact->elements[i];
            no = up(no, nt->alignment); co = up(co, ct->alignment);
            convert(nt, ct, (char *)dst + (to_native ? no : co),
                    (const char *)src + (to_native ? co : no), to_native);
            no += nt->size; co += ct->size;
        }
    }
}
static void *tlv(word base, word offset) {
    void *descriptor = (void *)(base + offset);
    typedef void *(*accessor)(void *);
    return (*(accessor *)descriptor)(descriptor);
}
#include "work/rpath-caller-bridge.inc"
static void category_protocols(word base,Class cls,word list) {
    if(!list) return;
    word count=*(word *)list;
    if(count>4096) fail(base,"invalid category protocol list");
    for(word i=0;i<count;i++) {
        word record=((word *)(list+8))[i];
        if(!record) continue;
        const char *name=*(const char **)(record+8);
        if(!name) fail(base,"null category protocol name");
        Protocol *protocol=objc_getProtocol(name);
        if(!protocol) {
            ((void (*)(word,word,word,word))(base+0x24d700))((word)&record,1,0,0);
            protocol=objc_getProtocol(name);
        }
        if(!protocol) fail(base,"category protocol registration failed");
        BOOL added=class_addProtocol(cls,protocol);
        if(a2x_diagnostics.protocol_trace) fprintf(stderr,"A2X category protocol %s <%s> added=%d conforms=%d\n",class_getName(cls),name,added,class_conformsToProtocol(cls,protocol));
    }
}
static void category_properties(word base,Class cls,word list) {
    if(!list) return;
    uint32_t stride=*(uint32_t *)list,count=*(uint32_t *)(list+4);
    if(stride<16 || stride>256 || count>4096) fail(base,"invalid category property list");
    for(uint32_t i=0;i<count;i++) {
        const char **entry=(const char **)(list+8+(size_t)i*stride);
        const char *name=entry[0],*text=entry[1];
        if(!name || !text) fail(base,"null category property metadata");
        objc_property_attribute_t attributes[64]; char names[64][2];
        unsigned n=0;
        const char *p=text;
        while(*p) {
            if(n==64) fail(base,"too many property attributes");
            names[n][0]=*p++; names[n][1]=0;
            const char *start=p; int nesting=0,quoted=0;
            while(*p && (*p!=',' || nesting || quoted)) {
                if(*p=='"') quoted=!quoted;
                else if(!quoted && strchr("{([",*p)) nesting++;
                else if(!quoted && strchr("})]",*p)) nesting--;
                p++;
            }
            if(quoted || nesting) fail(base,"unbalanced property attributes");
            attributes[n].name=names[n]; attributes[n].value=strndup(start,(size_t)(p-start));
            if(!attributes[n].value) fail(base,"out of memory copying property metadata");
            n++; if(*p==',') p++;
        }
        /* Match the translator's class-property registration contract:
         * add missing declarations through libobjc; retain declarations the
         * native class already owns. Replacing a cached native property can
         * attempt an in-place write to read-only shared-cache metadata. */
        BOOL added=class_addProperty(cls,name,attributes,n);
        for(unsigned k=0;k<n;k++) free((void *)attributes[k].value);
        if(a2x_diagnostics.property_trace) fprintf(stderr,"A2X category property %s.%s added=%d %s\n",class_getName(cls),name,added,text);
    }
}
static int homogeneous(word base, ffi_type *t, int *is_double) {
    if (t->type != FFI_TYPE_STRUCT) return 0;
    *is_double = -1;
    int n = ((int (*)(ffi_type *, int *))(base + 0x251ab0))(t, is_double);
    return n >= 1 && n <= 4 && t->size == (size_t)n * (*is_double ? 8 : 4) ? n : 0;
}
static void hfa_copy(ffi_type *t, unsigned char *buf, unsigned char *vectors,
                     size_t *offset, int *index, int into_vectors) {
    if (t->type == FFI_TYPE_STRUCT) {
        for (ffi_type **e = t->elements; *e; e++)
            hfa_copy(*e, buf, vectors, offset, index, into_vectors);
    } else {
        *offset = up(*offset, t->alignment);
        if (into_vectors) {
            memset(vectors + 16 * *index, 0, 16);
            memcpy(vectors + 16 * *index, buf + *offset, t->size);
        } else memcpy(buf + *offset, vectors + 16 * *index, t->size);
        (*index)++; *offset += t->size;
    }
}

/* Optional translation-boundary diagnostic. The selector filter is fixed at
 * first use from the launch environment, not looked up for every callback.
 * A missing normal-exit line may also mean exception unwinding, not a hang. */
static _Thread_local unsigned long method_trace_callback_calls;
static _Thread_local unsigned long method_trace_send_calls;
static pthread_once_t method_trace_once = PTHREAD_ONCE_INIT;
static int method_trace_ready;
static SEL method_trace_selector;
static unsigned long method_trace_sequence;
static void method_trace_init(void) {
    const char *filter = getenv("A2X_METHOD_TRACE");
    if (filter && *filter) method_trace_selector = sel_registerName(filter);
    __atomic_store_n(&method_trace_ready, 1, __ATOMIC_RELEASE);
}
static uint64_t method_trace_now(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return 0;
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}
struct method_trace_span {
    int active;
    unsigned long seq, callbacks, sends;
    word receiver, arg2;
    uint64_t begin_ns;
};
static void method_trace_begin(struct method_trace_span *span, ffi_cif *cif,
                               void **args, struct imp_ctx *ctx) {
    span->active = 0;
    if (!__atomic_load_n(&method_trace_ready, __ATOMIC_ACQUIRE))
        pthread_once(&method_trace_once, method_trace_init);
    if (!method_trace_selector || ctx->na < 2 || cif->nargs < 2 ||
        !ctx->aenc[1] || ctx->aenc[1][0] != ':' ||
        cif->arg_types[1]->type != FFI_TYPE_POINTER ||
        *(SEL *)args[1] != method_trace_selector) return;
    span->active = 1;
    span->seq = __atomic_add_fetch(&method_trace_sequence, 1, __ATOMIC_RELAXED);
    span->receiver = cif->arg_types[0]->type == FFI_TYPE_POINTER ? *(word *)args[0] : 0;
    span->arg2 = cif->nargs >= 3 && cif->arg_types[2]->type == FFI_TYPE_POINTER ? *(word *)args[2] : 0;
    span->callbacks = method_trace_callback_calls;
    span->sends = method_trace_send_calls;
    span->begin_ns = method_trace_now();
    fprintf(stderr, "A2X METHOD entry seq=%lu thread=%lx main=%d imp=%lx receiver=%lx arg2=%lx callback=%lu send=%lu monotonic_ns=%llu selector=%s\n",
            span->seq, (word)pthread_self(), pthread_main_np(), ctx->imp,
            span->receiver, span->arg2, span->callbacks, span->sends,
            (unsigned long long)span->begin_ns, sel_getName(method_trace_selector));
}
static void method_trace_end(const struct method_trace_span *span) {
    if (!span->active) return;
    uint64_t now = method_trace_now();
    fprintf(stderr, "A2X METHOD normal-exit seq=%lu thread=%lx receiver=%lx arg2=%lx callback_first=%lu callback_last=%lu send_first=%lu send_last=%lu elapsed_us=%llu monotonic_ns=%llu\n",
            span->seq, (word)pthread_self(), span->receiver, span->arg2,
            span->callbacks, method_trace_callback_calls,
            span->sends, method_trace_send_calls,
            (unsigned long long)(now >= span->begin_ns ? (now - span->begin_ns) / 1000 : 0),
            (unsigned long long)now);
}

static void native_to_guest(word base, ffi_cif *cif, void *ret, void **args,
                            struct imp_ctx *ctx) {
    typedef void (*handler_fn)(ffi_cif *, void *, void **, void *);
    handler_fn original = (handler_fn)(base + A2X_TRAMPOLINE(0xf20));
    if(a2x_diagnostics.progress_trace && !(++method_trace_callback_calls&4095)) {
        const char *name=ctx->na>=2 && ctx->aenc[1] && ctx->aenc[1][0]==':'?sel_getName(*(SEL *)args[1]):"(block)";
        fprintf(stderr,"A2X PROGRESS callback thread=%lx count=%lu imp=%lx receiver=%lx selector=%s pc=%lx\n",(word)pthread_self(),method_trace_callback_calls,ctx->imp,cif->nargs?*(word *)args[0]:0,name,*(word *)tlv(base,0x319b20));
    }
    struct method_trace_span method_span;
    method_trace_begin(&method_span, cif, args, ctx);
    static _Thread_local unsigned diagnostic_depth,diagnostic_lines;
    int depth_trace=a2x_diagnostics.recursion_trace;
    if(depth_trace && ++diagnostic_depth>=128 && (diagnostic_lines++<100 || !(diagnostic_depth&(diagnostic_depth-1)))) {
        const char *selector=ctx->na>=2 && ctx->aenc[1] && ctx->aenc[1][0]==':'?sel_getName(*(SEL *)args[1]):"(block)";
        fprintf(stderr,"A2X RECURSION depth=%u imp=%lx receiver=%lx selector=%s signature=%s pc=%lx\n",diagnostic_depth,ctx->imp,cif->nargs?*(word *)args[0]:0,selector,ctx->types,*(word *)tlv(base,0x319b20));
    }
    if(a2x_diagnostics.sret_trace && cif->rtype->type==FFI_TYPE_STRUCT && cif->rtype->size==64)
        fprintf(stderr,"A2X SRET callback imp=%lx receiver=%lx selector=%s ret=%p signature=%s\n",ctx->imp,*(word *)args[0],sel_getName(*(SEL *)args[1]),ret,ctx->types);
    if(a2x_diagnostics.va_trace && cif->nargs>=4 && !strcmp(sel_getName(*(SEL *)args[1]),"_logAtLogLevel:withFormat:"))
        fprintf(stderr,"A2X VA native callback imp=%lx level=%lx format=%lx sp=%lx\n",ctx->imp,*(word *)args[2],*(word *)args[3],*(word *)tlv(base,0x3199d0));
    int needed = has_ld(cif->rtype, 0);
    for (unsigned i = 0; i < cif->nargs && !needed; i++) needed = has_ld(cif->arg_types[i], 0);
    if (!needed) { original(cif, ret, args, ctx); if(depth_trace) diagnostic_depth--; method_trace_end(&method_span); return; }
    if (cif->nargs > MAX_ARGS || ctx->na != (int)cif->nargs
        || (ctx->rt != cif->rtype && !(single_x87(ctx->rt) && cif->rtype == &ffi_type_longdouble)))
        fail(base, "r27 callback context mismatch");
    struct arena a = { .base = base };
    struct imp_ctx shadow = *ctx;
    void *converted[MAX_ARGS] = {0};
    for (unsigned i = 0; i < cif->nargs; i++) {
        shadow.at[i] = compact_type(&a, cif->arg_types[i], 0);
        converted[i] = allocate(base, shadow.at[i]->size);
        convert(cif->arg_types[i], shadow.at[i], converted[i], args[i], 0);
    }
    shadow.rt = compact_type(&a, ctx->rt, 0);
    if (ffi_prep_cif(&shadow.cif, FFI_DEFAULT_ABI, cif->nargs, shadow.rt, shadow.at) != FFI_OK)
        fail(base, "compact callback CIF failed");
    void *compact_ret = allocate(base, shadow.rt->size);
    if (a2x_diagnostics.ld_trace) fprintf(stderr, "A2X LD native-to-guest: ret=%zu/%zu nargs=%u\n",
                                      cif->rtype->size, shadow.rt->size, cif->nargs);
    original(&shadow.cif, compact_ret, converted, &shadow);
    convert(ctx->rt, shadow.rt, ret, compact_ret, 1);
    free(compact_ret);
    for (unsigned i = 0; i < cif->nargs; i++) free(converted[i]);
    release_arena(&a);
    if(depth_trace) diagnostic_depth--;
    method_trace_end(&method_span);
}

extern void *_NSConcreteStackBlock[], *_NSConcreteMallocBlock[], *_NSConcreteGlobalBlock[];
static int is_block(word v) {
    if (v < 4096 || (v & 7)) return 0;
    void *isa = *(void **)v;
    return isa == _NSConcreteStackBlock || isa == _NSConcreteMallocBlock || isa == _NSConcreteGlobalBlock;
}
struct send_encoding { struct send_encoding *next; size_t length; char text[]; };
static struct send_encoding *send_encodings[1024];
static pthread_mutex_t send_encoding_mutex=PTHREAD_MUTEX_INITIALIZER;
/* r27's uncached send points its aenc[] entries into tbuf at rbp-0x630.
 * That block-scoped buffer's lifetime has ended before the marshaller starts:
 * the compiler reuses exactly those bytes for store[]. Cache hits own their
 * encoding, but a full probe chain exposes the dangling pointers. Intern the
 * original immutable signature before that reuse, preserving all byte offsets.
 * This fixes the uncached path itself; it does not enlarge or bypass the cache.
 * Owned descriptors also remain valid if the native method throws. */
static void preserve_send_encoding(word base,unsigned char *frame,ffi_cif *cif) {
    const char **enc=*(const char ***)(frame-0x908);
    if(enc!=(const char **)(frame-0x430)) return;
    const char *types=*(const char **)(frame-0x8e8);
    size_t length=strnlen(types,MAX_BYTES);
    if(length==MAX_BYTES) fail(base,"uncached encoding exceeds 64 KiB");
    size_t offsets[MAX_ARGS];
    for(unsigned i=0;i<cif->nargs;i++) {
        word address=(word)enc[i],start=(word)types;
        if(address<start || address>=start+length) fail(base,"uncached encoding context mismatch");
        offsets[i]=(size_t)(address-start);
    }
    uint32_t hash=2166136261u;
    for(size_t i=0;i<length;i++) hash=(hash^(unsigned char)types[i])*16777619u;
    unsigned slot=hash&1023;
    pthread_mutex_lock(&send_encoding_mutex);
    struct send_encoding *owned=send_encodings[slot];
    while(owned && (owned->length!=length || memcmp(owned->text,types,length))) owned=owned->next;
    if(!owned) {
        owned=malloc(sizeof *owned+length+1);
        if(!owned) { pthread_mutex_unlock(&send_encoding_mutex);fail(base,"out of memory owning send encoding"); }
        owned->length=length;memcpy(owned->text,types,length+1);
        owned->next=send_encodings[slot];send_encodings[slot]=owned;
    }
    pthread_mutex_unlock(&send_encoding_mutex);
    for(unsigned i=0;i<cif->nargs;i++) enc[i]=owned->text+offsets[i];
    *(const char **)(frame-0x8e8)=owned->text;
}
#include "work/foundation-collections-bridge.inc"
static int dynamic_method_api(const char *name) {
    if(!name) return 0;
    if(*name=='_') name++;
    return !strcmp(name,"class_addMethod")?1:!strcmp(name,"class_replaceMethod")?2:
           !strcmp(name,"method_setImplementation")?3:0;
}
struct dynamic_imp { word guest; char *types; IMP native; struct dynamic_imp *next; };
static struct dynamic_imp *dynamic_imps;
static pthread_mutex_t dynamic_imp_mutex=PTHREAD_MUTEX_INITIALIZER;
static IMP typed_dynamic_imp(word base,word guest,const char *types,SEL sel) {
    if(guest<0x100000000ULL || guest>=0x180000000ULL) return (IMP)guest;
    if(!types || !*types) fail(base,"dynamic IMP has no type encoding");
    pthread_mutex_lock(&dynamic_imp_mutex);
    struct dynamic_imp *p=dynamic_imps;
    while(p && (p->guest!=guest || strcmp(p->types,types))) p=p->next;
    if(!p) {
        p=calloc(1,sizeof *p);if(!p) { pthread_mutex_unlock(&dynamic_imp_mutex);fail(base,"dynamic IMP allocation"); }
        p->guest=guest;p->types=strdup(types);
        if(!p->types) { pthread_mutex_unlock(&dynamic_imp_mutex);fail(base,"dynamic IMP encoding allocation"); }
        p->native=((IMP (*)(word,const char *,const char *))(base+0x251b90))(guest,types,sel_getName(sel));
        p->next=dynamic_imps;dynamic_imps=p;
        if(a2x_diagnostics.dynamic_imp_trace) fprintf(stderr,"A2X dynamic IMP selector=%s guest=%lx native=%p types=%s\n",sel_getName(sel),guest,(void *)p->native,types);
    }
    IMP result=p->native;pthread_mutex_unlock(&dynamic_imp_mutex);return result;
}
/* Keep the original native method implementation and encoding. Only its ABI
 * adapter is synthesized, exactly as for methods registered from image lists.
 * The returned old IMP is translated back using the existing ownership check. */
__attribute__((visibility("default")))
int a2x_dynamic_sig_door(const char *name,word target,word *xs,unsigned char *vs,word sp,word base) {
#if A2X_FOUNDATION_COLLECTIONS
    if(a2x_foundation_collection_call(base,name,target,xs)) return 1;
#endif
    int api=dynamic_method_api(name);
    if(!api) return ((int (*)(const char *,word,word *,unsigned char *,word))(base + A2X_TRAMPOLINE(0xfe0)))(name,target,xs,vs,sp);
    IMP old=NULL;
    if(api==1 || api==2) {
        Class cls=(Class)((word (*)(word))(base+0x2351a0))(xs[0]);
        SEL sel=(SEL)xs[1];const char *types=(const char *)xs[3];
        IMP imp=typed_dynamic_imp(base,xs[2],types,sel);
        if(api==1) { xs[0]=(unsigned char)class_addMethod(cls,sel,imp,types);return 1; }
        old=class_replaceMethod(cls,sel,imp,types);
    } else {
        Method method=(Method)xs[0];
        IMP imp=typed_dynamic_imp(base,xs[1],method_getTypeEncoding(method),method_getName(method));
        old=method_setImplementation(method,imp);
    }
    word guest=((word (*)(word))(base+0x24c2d0))((word)old);
    xs[0]=guest?guest:(word)old;return 1;
}
/* Called at the common slow-send entry, before it reads ARM arguments using
 * native sizes. Frame offsets are asserted against the one supported r27. */
static int guest_to_native(word base, unsigned char *frame) {
    ffi_cif *cif = *(ffi_cif **)(frame - 0x860);
    if (!cif || cif->nargs > MAX_ARGS) fail(base, "invalid send CIF");
    if(a2x_diagnostics.abi_trace) fprintf(stderr,"A2X slow CIF ret=%u size=%zu flags=%x bytes=%u\n",
        cif->rtype->type,cif->rtype->size,cif->flags,cif->bytes);
    if(a2x_diagnostics.va_trace) {
        word *rf=*(word **)(frame-0x888);
        if(rf[1] && (!strcmp(sel_getName((SEL)rf[1]),"initWithFormat:arguments:") || (a2x_diagnostics.cache_trace && !strncmp(sel_getName((SEL)rf[1]),"format",6)))) {
            const char **enc=*(const char ***)(frame-0x908);
            Method method=class_getInstanceMethod(object_getClass((id)rf[0]),(SEL)rf[1]);
            fprintf(stderr,"A2X VA send metadata selector=%s method=%s imp=%p at=%p enc=%p\n",sel_getName((SEL)rf[1]),method?method_getTypeEncoding(method):"missing",method?(void *)method_getImplementation(method):NULL,(void *)cif->arg_types,(void *)enc);
            for(unsigned i=0;i<cif->nargs;i++) fprintf(stderr,"A2X VA send encoding %u %s\n",i,enc&&enc[i]?enc[i]:"missing");
        }
    }
    int needed = has_ld(cif->rtype, 0);
    for (unsigned i = 0; i < cif->nargs && !needed; i++) needed = has_ld(cif->arg_types[i], 0);
    if (!needed) return 0;
    struct arena a = { .base = base };
    unsigned char *rf = *(unsigned char **)(frame - 0x888);
    word *rx = (word *)rf, sp = *(word *)tlv(base, 0x3199d0), original_x8 = rx[8];
    const char **enc = *(const char ***)(frame - 0x908);
    void *values[MAX_ARGS] = {0};
    int ngrn = 0, nsrn = 0;
    for (unsigned i = 0; i < cif->nargs; i++) {
        ffi_type *nt = cif->arg_types[i], *ct = compact_type(&a, nt, 0);
        unsigned char *compact = allocate(base, ct->size);
        int isd, nh = homogeneous(base, ct, &isd);
        if (ct->type == FFI_TYPE_FLOAT || ct->type == FFI_TYPE_DOUBLE) {
            if (nsrn < 8) memcpy(compact, rf + 80 + 16 * nsrn++, ct->size);
            else { sp = up(sp, ct->size); memcpy(compact, (void *)sp, ct->size); sp += ct->size; }
        } else if (nh) {
            if (nsrn + nh <= 8) {
                size_t o = 0; int k = nsrn;
                hfa_copy(ct, compact, rf + 80, &o, &k, 0); nsrn = k;
            } else { nsrn = 8; sp = up(sp, ct->alignment); memcpy(compact, (void *)sp, ct->size); sp += up(ct->size, 8); }
        } else if (ct->type == FFI_TYPE_STRUCT && ct->size > 16) {
            word ptr;
            if (ngrn < 8) ptr = rx[ngrn++];
            else { sp = up(sp, 8); memcpy(&ptr, (void *)sp, 8); sp += 8; }
            memcpy(compact, (void *)ptr, ct->size);
        } else if (ct->type == FFI_TYPE_STRUCT) {
            int n = (int)up(ct->size, 8) / 8;
            if (ngrn + n <= 8) { memcpy(compact, rx + ngrn, ct->size); ngrn += n; }
            else { ngrn = 8; sp = up(sp, ct->alignment); memcpy(compact, (void *)sp, ct->size); sp += up(ct->size, 8); }
        } else {
            if (ngrn < 8) memcpy(compact, rx + ngrn++, ct->size);
            else { sp = up(sp, ct->size); memcpy(compact, (void *)sp, ct->size); sp += ct->size; }
            if (ct->type == FFI_TYPE_POINTER && enc && enc[i]) {
                word v = *(word *)compact;
                if ((enc[i][0] == '@' && enc[i][1] == '?') || (enc[i][0] == '@' && is_block(v)))
                    v = ((word (*)(word))(base + 0x231960))(v);
                else if (i >= 2 && (enc[i][0] == '@' || enc[i][0] == '#'))
                    v = ((word (*)(word))(base + 0x2351a0))(v);
                memcpy(compact, &v, sizeof v);
            }
        }
        values[i] = allocate(base, nt->size);
        convert(nt, ct, values[i], compact, 1);
        free(compact);
    }
    ffi_type *rt = cif->rtype, *ct = compact_type(&a, rt, 0);
    void *native_ret = allocate(base, rt->size), *compact_ret = allocate(base, ct->size);
    void (*fn)(void) = *(void (**)(void))(frame - 0x8c0);
    if (!fn) {
        int super = *(int *)(frame - 0x87c);
        int stret = rt->type == FFI_TYPE_STRUCT && rt->size > 16;
        word slot = super ? (stret ? 0x319d80 : 0x319d78) : (stret ? 0x319d88 : 0x319d70);
        fn = *(void (**)(void))(base + slot);
    }
    if (a2x_diagnostics.ld_trace) fprintf(stderr, "A2X LD guest-to-native: ret=%zu/%zu nargs=%u\n", rt->size, ct->size, cif->nargs);
    ffi_call(cif, fn, native_ret, values);
    convert(rt, ct, compact_ret, native_ret, 0);
    int isd, nh = homogeneous(base, ct, &isd);
    if (ct->type == FFI_TYPE_FLOAT || ct->type == FFI_TYPE_DOUBLE) {
        memset(rf + 80, 0, 16); memcpy(rf + 80, compact_ret, ct->size);
    } else if (nh) {
        size_t o = 0; int k = 0; hfa_copy(ct, compact_ret, rf + 80, &o, &k, 1);
    } else if (ct->type == FFI_TYPE_STRUCT && ct->size > 16) {
        if (!original_x8 || (original_x8 & (ct->alignment - 1))) fail(base, "invalid ARM result buffer");
        memcpy((void *)original_x8, compact_ret, ct->size);
    } else if (ct->type == FFI_TYPE_STRUCT) {
        rx[0] = rx[1] = 0; memcpy(rx, compact_ret, ct->size);
    } else if (ct->type != FFI_TYPE_VOID) {
        word v = 0; memcpy(&v, compact_ret, ct->size);
        if (ct->type == FFI_TYPE_SINT8) v = (word)(intptr_t)(int8_t)v;
        if (ct->type == FFI_TYPE_SINT16) v = (word)(intptr_t)(int16_t)v;
        if (ct->type == FFI_TYPE_SINT32) v = (word)(intptr_t)(int32_t)v;
        rx[0] = v;
    }
    free(compact_ret); free(native_ret);
    for (unsigned i = 0; i < cif->nargs; i++) free(values[i]);
    release_arena(&a);
    return 1;
}

/* op 0: parser; 1: callback; 2: slow send; 3: native CIF preparation;
 * 4: optional landing diagnostics; 5: typed catch-class translation.
 * ObjC type_info contract: apple-oss-distributions/objc4/runtime/objc-exception.mm. */
__attribute__((visibility("default")))
word a2x_ld_dispatch(word base, word op, void *a, void *b, void *c, void *d) {
    if (op == 0) {
        const char *t = a;
        while (*t && strchr("rnNoORVA", *t)) t++;
        if (*t == 'D') { *(ffi_type **)b = &ffi_type_longdouble; return (word)(t + 1); }
        if(*t=='{') {
            const char *end=encoding_end(t);
            pthread_mutex_lock(&record_mutex);
            struct record_layout *r=find_record(t,(size_t)(end-t));
            if(r) *(ffi_type **)b=&r->type;
            pthread_mutex_unlock(&record_mutex);
            if(r) return (word)end;
        }
        if (*t == ' ' && current_union && current_union->integer_dominant
            && t>current_union->start && t<current_union->end) {
            *(ffi_type **)b=&ffi_type_uint16;
            return (word)(t+1);
        }
        return (word)((const char *(*)(const char *, ffi_type **))(base + A2X_TRAMPOLINE(0xf00)))(a, b);
    }
    if (op == 1) { native_to_guest(base, a, b, c, d); return 0; }
    if (op == 2) return (word)guest_to_native(base, a);
    if (op == 12) {
        unsigned char *frame=a; ffi_cif *cif=*(ffi_cif **)(frame-0x860);
        if(!cif || cif->nargs>MAX_ARGS) fail(base,"invalid send CIF");
        preserve_send_encoding(base,frame,cif);
        return (word)guest_to_native(base,frame);
    }
    if (op == 3) {
        ffi_type *rt = c;
        if (rt->type == FFI_TYPE_STRUCT)
            ((void (*)(ffi_type *))(base + 0x2507c0))(rt);
        if (single_x87(rt)) rt = &ffi_type_longdouble;
        word packed = (word)b;
        ffi_status status=ffi_prep_cif(a, (ffi_abi)(unsigned)packed, (unsigned)(packed >> 32), rt, d);
        if(a2x_diagnostics.abi_trace) {
            ffi_cif *cif=a;
            fprintf(stderr,"A2X CIF status=%d abi=%u nargs=%u ret=%u size=%zu align=%u flags=%x bytes=%u\n",
                    status,(unsigned)cif->abi,cif->nargs,rt->type,rt->size,rt->alignment,cif->flags,cif->bytes);
        }
        return status;
    }
    if (op == 4) {
        word *state = a;
        int result = ((int (*)(void *, void *))(base + A2X_TRAMPOLINE(0xf40)))(a, b);
        fprintf(stderr, "A2X EH landing: result=%d x0=%lx x1=%lx sp=%lx pc=%lx lr=%lx\n",
                result, state[0], state[1], state[31], state[32], state[30]);
        return (word)result;
    }
    if (op == 5) {
        word *catch_type = a;
        word objc_vtable = (word)dlsym(RTLD_DEFAULT, "objc_ehtype_vtable") + 2*sizeof(void *);
        word native_catch[3];
        void *view = a;
        if (catch_type[0] == objc_vtable && catch_type[2]) {
            memcpy(native_catch, catch_type, sizeof native_catch);
            native_catch[2] = ((word (*)(word))(base + 0x2351a0))(catch_type[2]);
            view = native_catch;
            if (a2x_diagnostics.eh_trace)
                fprintf(stderr,"A2X EH ObjC class: guest=%lx native=%lx thrown=%lx\n",
                        catch_type[2],native_catch[2],((word *)b)[2]);
        }
        unsigned char matched = ((unsigned char (*)(void *, void *, void **))d)(view,b,c);
        if (a2x_diagnostics.eh_trace) fprintf(stderr,"A2X EH typed match=%u\n",matched);
        return matched;
    }
    if (op == 6) {
        struct union_scope scope={.start=a,.previous=current_union};
        scope.integer_dominant=integer_dominant_half_union(a,&scope.end);
        current_union=&scope;
        const char *result=((const char *(*)(const char *,ffi_type **))(base + A2X_TRAMPOLINE(0xf60)))(a,b);
        current_union=scope.previous;
        return (word)result;
    }
    if(op==7) {
        prepare_empty_record(base,b);
        return ((word (*)(word,const char *,const char *))(base + A2X_TRAMPOLINE(0xf80)))((word)a,b,c);
    }
    if(op==8) {
        unsigned char *entry=b,*list=c,*ro=d;
        uint32_t stride=*(uint32_t *)list,count=*(uint32_t *)(list+4);
        if(stride<32 || count>65536 || entry<list+8 || (word)(entry-list-8)%stride)
            fail(base,"r27 ivar-list context mismatch");
        size_t index=(size_t)(entry-list-8)/stride;
        if(index>=count) fail(base,"r27 ivar index mismatch");
        const char *name=*(const char **)(entry+8),*encoding=*(const char **)(entry+16);
        uint32_t alignment=*(uint32_t *)(entry+24),size=*(uint32_t *)(entry+28);
        if(alignment==UINT32_MAX) alignment=3;
        if(alignment>15) fail(base,"unsupported ivar alignment");
        if(a2x_diagnostics.layout_trace) {
            const char *clsname=class_getName((Class)a);
            if(!strcmp(clsname,"DVTStructuredLayoutView") || !strcmp(clsname,"DVTLogAspect") || !strcmp(clsname,"IDEEditorAreaContainer"))
                fprintf(stderr,"A2X layout %s guest-start=%u guest-end=%u native-super-size=%zu ivar=%s off=%d size=%u align=%u encoding=%s\n",clsname,*(uint32_t *)(ro+4),*(uint32_t *)(ro+8),class_getInstanceSize(class_getSuperclass((Class)a)),name,**(int32_t **)entry,size,alignment,encoding);
        }
        int32_t *offset_variable=*(int32_t **)entry;
        if(encoding && *encoding=='b' && offset_variable && *offset_variable>=0) {
            char *end; unsigned long bits=strtoul(encoding+1,&end,10);
            size_t offset=(unsigned)*offset_variable;
            size_t limit=*(uint32_t *)(ro+8);
            if(index+1<count) {
                int32_t *next=*(int32_t **)(entry+stride);
                if(!next || *next<0) fail(base,"invalid guest ivar offset");
                limit=(unsigned)*next;
            }
            int ordered=1;
            if(index) { int32_t *previous=*(int32_t **)(entry-stride); ordered=previous && *previous>=0 && (unsigned)*previous<offset; }
            /* Clang's b8 metadata may describe an eight-byte allocation unit
             * although adjacent fields occupy consecutive bytes. Preserve
             * that measured physical extent rather than allocating the unit
             * once per field. Overlapping/non-byte bitfields are not inferred. */
            if(!*end && bits && bits<=64 && !(bits&7) && ordered && limit>offset
               && bits/8<=limit-offset && limit-offset<size) {
                size=(uint32_t)(bits/8);
                while(alignment && (offset&(((size_t)1<<alignment)-1))) alignment--;
                if(a2x_diagnostics.layout_trace) fprintf(stderr,"A2X packed ivar %s offset=%zu size=%u alignment=%u\n",name,offset,size,alignment);
            }
        }
        return class_addIvar((Class)a,name,size,(uint8_t)alignment,encoding);
    }
    if(op==9) {
        static _Thread_local int tracing;
        if(a2x_diagnostics.progress_trace && !(++method_trace_send_calls&65535)) {
            word *rf=tlv(base,0x319c58);
            fprintf(stderr,"A2X PROGRESS send thread=%lx count=%lu receiver=%lx selector=%s pc=%lx\n",(word)pthread_self(),method_trace_send_calls,rf[0],rf[1]?sel_getName((SEL)rf[1]):"(null)",*(word *)tlv(base,0x319b20));
        }
        if(!tracing && a2x_diagnostics.assert_trace) {
            word *rf=tlv(base,0x319c58);
            const char *selector=rf[1]?sel_getName((SEL)rf[1]):"";
            int method_failure=!strcmp(selector,"handleFailureInMethod:object:fileName:lineNumber:assertionSignature:messageFormat:arguments:");
            if(method_failure || !strcmp(selector,"handleFailureInFunction:fileName:lineNumber:assertionSignature:messageFormat:arguments:")) {
                static _Thread_local unsigned failures;
                if(failures++<8) {
                    tracing=1;
                    unsigned line=method_failure?5:4,fmt=method_failure?7:6;
                    fprintf(stderr,"A2X original assertion selector=%s line=%lu pc=%lx\n",selector,rf[line],*(word *)tlv(base,0x319b20));
                    for(unsigned i=method_failure?4:2;i<=fmt;i++) if(i!=line && rf[i]) {
                        const char *text=((const char *(*)(id,SEL))objc_msgSend)((id)rf[i],sel_registerName("UTF8String"));
                        fprintf(stderr,"A2X original assertion arg%u=%s\n",i,text?text:"(null)");
                    }
                    word ap=method_failure?diag_read(*(word *)tlv(base,0x3199d0)):rf[7];
                    for(unsigned i=0;i<3;i++) {
                        word object=diag_read(ap+i*sizeof(word));
                        /* Only NSString objects are inspected as strings; raw vararg words may be scalars. */
                        word isa=diag_read(object); Class cls=(Class)(isa&0x00007ffffffffff8ULL);
                        if(!object || !diag_read((word)cls+32)) { fprintf(stderr,"A2X original assertion value%u=%lx\n",i,object); continue; }
                        cls=object_getClass((id)object);
                        fprintf(stderr,"A2X original assertion value%u=%lx class=%s\n",i,object,class_getName(cls));
                        for(Class c=cls;c;c=class_getSuperclass(c)) if(!strcmp(class_getName(c),"NSString")) {
                            const char *text=((const char *(*)(id,SEL))objc_msgSend)((id)object,sel_registerName("UTF8String"));
                            fprintf(stderr,"A2X original assertion value%u text=%s\n",i,text?text:"(null)");break;
                        }
                    }
                    tracing=0;
                }
            }
            if(a2x_diagnostics.va_trace && (!strcmp(selector,"initWithFormat:arguments:") || !strcmp(selector,"_logAtLogLevel:withFormat:"))) {
                tracing=1;
                int logger=!strcmp(selector,"_logAtLogLevel:withFormat:");
                id format=(id)rf[logger?3:2];
                const char *text=((const char *(*)(id,SEL))objc_msgSend)(format,sel_registerName("UTF8String"));
                word pointer=logger?*(word *)tlv(base,0x3199d0):rf[3],values[4]={0};
                vm_size_t copied=0;
                kern_return_t status=vm_read_overwrite(mach_task_self(),pointer,sizeof values,(vm_address_t)values,&copied);
                fprintf(stderr,"A2X VA guest %s format=%s pointer=%lx read=%d data=%lx,%lx,%lx,%lx\n",selector,text?text:"(null)",pointer,status,values[0],values[1],values[2],values[3]);
                tracing=0;
            }
            int count=!strcmp(selector,"_handleAssertionWithDescription:signature:extraBacktrace:handler:exception:exceptionDescription:")?2:
                (!strcmp(selector,"logAndLeakString:") || !strcmp(selector,"logAndLeakSignatureString:") || !strcmp(selector,"logAndLeakBacktraceString:"));
            if(count) {
                tracing=1;
                fprintf(stderr,"A2X assertion diagnostic %s\n",selector);
                for(int i=0;i<count;i++) {
                    id object=(id)rf[i+2];
                    for(Class cls=object?object_getClass(object):Nil;cls;cls=class_getSuperclass(cls)) {
                        if(!strcmp(class_getName(cls),"NSString")) {
                            const char *text=((const char *(*)(id,SEL))objc_msgSend)(object,sel_registerName("UTF8String"));
                            fprintf(stderr,"A2X assertion text %s\n",text?text:"(null)"); break;
                        }
                    }
                }
                tracing=0;
            }
        }
        return ((word (*)(word,word,word))(base + A2X_TRAMPOLINE(0xfa0)))((word)a,(word)b,(word)c);
    }
    if(op==10) {
        Class cls=a; word category=(word)b;
        ((void (*)(Class,word,int,void *))(base+0x24f510))(object_getClass((id)cls),*(word *)(category+24),1,NULL);
        category_properties(base,cls,*(word *)(category+40));
        category_protocols(base,cls,*(word *)(category+32));
        return 0;
    }
    if(op==11) {
        ffi_cif *cif=a; void **values=d;
        word before_x8=0;SEL traced_selector=NULL;
        if(a2x_diagnostics.sret_trace && cif->rtype->type==FFI_TYPE_STRUCT && cif->rtype->size>16) {
            before_x8=((word *)tlv(base,0x319c58))[8];traced_selector=*(SEL *)values[1];
            if(cif->rtype->size==64) fprintf(stderr,"A2X SRET send receiver=%lx selector=%s x8=%lx ret=%p pc=%lx\n",*(word *)values[0],sel_getName(traced_selector),before_x8,c,*(word *)tlv(base,0x319b20));
        }
        if(a2x_diagnostics.va_trace && cif->nargs>=4) {
            SEL sel=*(SEL *)values[1]; const char *name=sel_getName(sel);
            if(!strcmp(name,"initWithFormat:arguments:") || (a2x_diagnostics.cache_trace && !strncmp(name,"format",6))) {
                word pointer=*(word *)values[3],raw[5]={0}; vm_size_t copied=0;
                kern_return_t status=vm_read_overwrite(mach_task_self(),pointer,sizeof raw,(vm_address_t)raw,&copied);
                fprintf(stderr,"A2X VA native send receiver=%lx class=%s format=%lx argument=%lx read=%d raw=%lx,%lx,%lx,%lx,%lx\n",*(word *)values[0],class_getName(object_getClass(*(id *)values[0])),*(word *)values[2],pointer,status,raw[0],raw[1],raw[2],raw[3],raw[4]);
                for(unsigned i=0;i<cif->nargs;i++) fprintf(stderr,"A2X VA native type %u type=%u size=%zu value=%lx\n",i,cif->arg_types[i]->type,cif->arg_types[i]->size,*(word *)values[i]);
            }
        }
        ffi_call(cif,(void (*)(void))b,c,values);
        if(traced_selector) {
            word after_x8=((word *)tlv(base,0x319c58))[8];
            if(before_x8!=after_x8) fprintf(stderr,"A2X SRET changed selector=%s size=%zu before=%lx after=%lx\n",sel_getName(traced_selector),cif->rtype->size,before_x8,after_x8);
        }
        return 0;
    }
    if(op==13) {
        trace_pair_store(a,b);
        return ((int (*)(a64 *,const struct diag_dec *))(base + A2X_TRAMPOLINE(0xfc0)))(a,b);
    }
    if(op==17) return (word)a2x_caller_dlopen(base,(const char*)a,(int)(word)b);
    if(op==18) return (word)a2x_caller_resolve(base,(const char*)a,(const char*)b,(char*)c);
    if(op==19) return (word)adapt_destructor(base,(IMP)a,(SEL)b);
    if(op==20) {register_destructor_class(base,(Class)a);return 0;}
    if(op==21) return a2x_log_fatal_registers(base,a);
    if(op==22) {
#if A2X_NATIVE_ABORT_DIAGNOSTIC
        a2x_native_tlv_diagnostic(base,(word)a,b);
#endif
        a2x_async_boundary_prepare(base,(word)a,b);return 0;
    }
    if(op==23) {a2x_async_boundary_enter((word)a,b);return 0;}
    if(op==25) return a2x_bundle_owner_length(a,(word)b);
#if A2X_NATIVE_ABORT_DIAGNOSTIC
    if(op==24) {nsc_trace(base,(word)a,b,(word)d);return a2x_native_abort_diagnostic(base,(word)a,b,c,(word)d);}
#endif
    if(op==16) {
        if(a2x_diagnostics.class_name_trace) {
            static _Thread_local unsigned lines;
            if(lines>=32) return 0;
            word record=(word)a,cls=diag_read(record),bits=diag_read(cls+32),saved=diag_read(record+24);
            word raw=bits&0x00007ffffffffff8ULL,flags=diag_read(raw),rawname=diag_read(raw+24);
            if(lines<32 && (flags&0x80000000u)) {
                word ro=raw;
                if(flags&0x80000000u) {ro=diag_read(raw+8);if(ro&1)ro=diag_read(ro&~(word)1);}
                char requested[128]={0},recovered[128]={0};vm_size_t copied=0;
                vm_read_overwrite(mach_task_self(),(word)b,127,(vm_address_t)requested,&copied);
                vm_read_overwrite(mach_task_self(),diag_read(ro+24),127,(vm_address_t)recovered,&copied);
                fprintf(stderr,"A2X CLASS NAME record=%lx class=%lx bits=%lx saved=%lx flags=%lx rawname=%lx recovered=%s requested=%s\n",record,cls,bits,saved,flags,rawname,recovered,requested);
                lines++;
            }
        }
        return 0;
    }
    if(op==15) {
#if A2X_FOUNDATION_COLLECTIONS
        if(a2x_foundation_collection_api(a)) return 1;
#endif
        if(dynamic_method_api(a)) return 1;
        return ((int (*)(const char *))(base + A2X_TRAMPOLINE(0xee0)))(a);
    }
    fail(base, "invalid dispatch operation");
}
