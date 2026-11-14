/* Passive r27 native-door diagnostic. No guest or native argument is changed.
 * Include in the extension, then reserve operation 24:
 * if (op==24) return a2x_native_abort_diagnostic(base,(uintptr_t)a,b,c,(uintptr_t)d);
 * A2X_NATIVE_ABORT_TRACE=1 enables one record at the first exact _abort binding.
 * A2X_NATIVE_ABORT_SWIFT_SLOTS=1 additionally reads the TWO pinned, unslid
 * swift-frontend 6.4.2 slots below. Enable only for SHA256
 * 020a521df9efc127b6817a2ed2f1560155108f0a0ead1ee1fa98147f5944eb4f mapped
 * at 0x100000000. Output labels them raw addresses, not verified bindings.
 */
#ifndef A2X_NATIVE_ABORT_DIAGNOSTIC_INCLUDED
#define A2X_NATIVE_ABORT_DIAGNOSTIC_INCLUDED
#include <errno.h>
#include <stdint.h>
#include <stddef.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <unistd.h>
#include <mach/mach.h>

_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "abort diagnostic must not acquire atomic locks");
static unsigned char nad_enabled, nad_swift_slots;
static _Atomic unsigned nad_recorded;
static const uintptr_t nad_pinned_slots[2] = {0x10838e3f8ULL,0x10838e400ULL};

#ifndef A2X_NAD_LOOKUP
#define A2X_NAD_LOOKUP(base,target) \
    (((const char *(*)(uintptr_t))((base)+0x34f0))((target)))
#endif
#ifndef A2X_NAD_WRITE
#define A2X_NAD_WRITE(fd,buffer,length) write((fd),(buffer),(length))
#endif
#ifndef A2X_NAD_SLOT
#define A2X_NAD_SLOT(index) nad_pinned_slots[(index)]
#endif

static int nad_read(uintptr_t address, void *output, size_t length) {
    if (!address || !length || address>UINTPTR_MAX-length) return 0;
    vm_size_t copied=0;
    return vm_read_overwrite(mach_task_self_,(vm_address_t)address,
            (vm_size_t)length,(vm_address_t)(uintptr_t)output,&copied)==KERN_SUCCESS
            && copied==length;
}
static int nad_is_abort(const char *name) {
    /* a64_native_name returns immutable loader-owned names. No dereference of
     * a guest register is involved, and no strlen/dlsym/stdio lazy path runs. */
    static const char exact[]="_abort";
    if (!name) return 0;
    for (unsigned i=0;i<sizeof exact;i++) if (name[i]!=exact[i]) return 0;
    return 1;
}
struct nad_output {char data[4096];size_t count;unsigned overflow;};
static void nad_character(struct nad_output *out,char ch) {
    if(out->count<sizeof out->data) out->data[out->count++]=ch;
    else out->overflow=1;
}
static void nad_literal(struct nad_output *out,const char *text) {
    while(*text) nad_character(out,*text++);
}
static void nad_hex(struct nad_output *out,uintptr_t value) {
    static const char digits[]="0123456789abcdef";
    for(unsigned shift=64;shift;) {shift-=4;nad_character(out,digits[(value>>shift)&15]);}
}
static void nad_field(struct nad_output *out,const char *key,uintptr_t value) {
    nad_literal(out,key);nad_hex(out,value);
}
__attribute__((constructor))
static void nad_initialize(void) {
    int saved=errno;
    const char *enabled=getenv("A2X_NATIVE_ABORT_TRACE");
    const char *slots=getenv("A2X_NATIVE_ABORT_SWIFT_SLOTS");
    nad_enabled=enabled&&enabled[0]=='1'&&!enabled[1];
    nad_swift_slots=slots&&slots[0]=='1'&&!slots[1];
    if(nad_enabled) {
        /* Resolve ordinary imports on the constructor thread. Nothing is
         * allocated, symbol-resolved or first-use formatted in the probe. */
        uintptr_t value=0x1234,copy=0;
        (void)nad_read((uintptr_t)&value,&copy,sizeof copy);
        (void)A2X_NAD_WRITE(STDERR_FILENO,"",0);
    }
    errno=saved;
}
static uintptr_t a2x_native_abort_diagnostic(uintptr_t base,uintptr_t target,
        const void *xs,const void *vs,uintptr_t guest_sp) {
    (void)vs;
    if(!nad_enabled || !target || !xs ||
       atomic_load_explicit(&nad_recorded,memory_order_relaxed)) return 0;
    /* Verified r27 name lookup is an atomic, allocation-free read. Preserve
     * errno before calling it as well, so the whole enabled path is covered. */
    int saved=errno;
    const char *name=A2X_NAD_LOOKUP(base,target);
    if(!nad_is_abort(name)) {errno=saved;return 0;}
    unsigned expected=0;
    if(!atomic_compare_exchange_strong_explicit(&nad_recorded,&expected,1,
            memory_order_relaxed,memory_order_relaxed)) {errno=saved;return 0;}
    struct nad_output out={0};
    nad_literal(&out,"A2X NATIVE ABORT begin");
    nad_field(&out," target=",target);nad_field(&out," xs=",(uintptr_t)xs);
    nad_field(&out," asp=",guest_sp);nad_literal(&out,"\n");
    uintptr_t registers[32];
    if(!nad_read((uintptr_t)xs,registers,sizeof registers)) {
        nad_literal(&out,"A2X NATIVE ABORT registers=unavailable\n");
    } else {
        for(unsigned i=0;i<32;i++) {
            if(!(i&3))nad_literal(&out,"A2X NATIVE ABORT regs");
            nad_literal(&out," x");nad_character(&out,(char)('0'+i/10));
            nad_character(&out,(char)('0'+i%10));nad_character(&out,'=');
            nad_hex(&out,registers[i]);if((i&3)==3)nad_literal(&out,"\n");
        }
        /* ARM frame records are [previous FP, LR]. Never use the values as
         * executable addresses. Read only a bounded ascending stack chain.
         * A native/guest stack transition outside this window ends the trace. */
        uintptr_t low=registers[31],high=0,fp=registers[29];
        int bounded=low<=UINTPTR_MAX-(8u<<20);
        if(bounded)high=low+(8u<<20);
        const char *stop="depth-limit";
        for(unsigned i=0;i<16;i++) {
            if(!fp) {stop="zero";break;}
            if(fp&15) {stop="alignment";break;}
            if(!bounded || fp<low || fp>high-16) {stop="stack-window";break;}
            uintptr_t pair[2];
            if(!nad_read(fp,pair,sizeof pair)) {stop="read-unavailable";break;}
            nad_literal(&out,"A2X NATIVE ABORT frame");nad_field(&out," fp=",fp);
            nad_field(&out," previous=",pair[0]);nad_field(&out," lr=",pair[1]);
            nad_literal(&out,"\n");
            if(!pair[0]) {stop="zero";break;}
            if(pair[0]<=fp) {stop="nonascending";break;}
            fp=pair[0];
        }
        nad_literal(&out,"A2X NATIVE ABORT frame-stop=");nad_literal(&out,stop);
        nad_literal(&out,"\n");
    }
    if(nad_swift_slots)for(unsigned i=0;i<2;i++) {
        uintptr_t address=A2X_NAD_SLOT(i),value=0;
        int available=nad_read(address,&value,sizeof value);
        nad_literal(&out,"A2X NATIVE ABORT raw-slot");nad_field(&out," address=",address);
        nad_literal(&out,available?" available=1":" available=0");
        if(available)nad_field(&out," value=",value);
        nad_literal(&out,"\n");
    }
    nad_literal(&out,"A2X NATIVE ABORT end\n");
    if(!out.overflow)(void)A2X_NAD_WRITE(STDERR_FILENO,out.data,out.count);
    errno=saved;
    return 0;
}
/* Explicit diagnostic for the pinned compiler's two ordinary TLV calls.
 * No values are changed; this establishes which ABI door selected the thunk. */
static void a2x_native_tlv_diagnostic(uintptr_t base,uintptr_t target,const uintptr_t *xs) {
    if(!nad_enabled || target!=base+0x2a5e0 || !xs)return;
    int saved=errno;uintptr_t regs[32];
    if(!nad_read((uintptr_t)xs,regs,sizeof regs)){errno=saved;return;}
    if(regs[30]<0x103be5f74 || regs[30]>=0x103be6110){errno=saved;return;}
    struct nad_output out={0};
    nad_literal(&out,"A2X TLV SWIFT DOOR");nad_field(&out," target=",target);
    nad_field(&out," lr=",regs[30]);nad_field(&out," x0=",regs[0]);
    nad_field(&out," x1=",regs[1]);nad_field(&out," x2=",regs[2]);
    nad_field(&out," x3=",regs[3]);nad_field(&out," x8=",regs[8]);
    const char *name=A2X_NAD_LOOKUP(base,target);
    nad_literal(&out,name?" has_name=1":" has_name=0");
    nad_literal(&out,"\n");if(!out.overflow)(void)A2X_NAD_WRITE(2,out.data,out.count);
    errno=saved;
}

#endif
