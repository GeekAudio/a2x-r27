/* A2X typed async result boundary, optionally with read-only diagnostics.
 * prepare(base,target,xs) before Swift door; enter(target,xs) at interp_run.
 * Enable A2X_SWIFT_ASYNC_TRACE at startup. Exact next(isolation:) symbol and
 * Iterator<Optional...Array> metadata only. Result=x0, Iterator metadata=x3,
 * child=x22, parent=child[0], resume=child[1]. Never match parent alone.
 * Repair mode tracks only the fully supported Optional<Array> element shape.
 * Diagnostic-only mode can observe deeper Optional shapes without conversion.
 * No allocation, locking, dlsym, stdio or Swift witness calls in consumer. */
#include <stdatomic.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <dlfcn.h>
#include <errno.h>
#include <unistd.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <string.h>
#ifndef A2X_SWIFT_ASYNC_REPAIR
#define A2X_SWIFT_ASYNC_REPAIR 0
#endif
#if ATOMIC_POINTER_LOCK_FREE != 2 || ATOMIC_INT_LOCK_FREE != 2
#error "Async diagnostic needs lock-free atomics"
#endif
_Static_assert(sizeof(uintptr_t)==8,"64-bit diagnostic");
#define SAB_SLOTS 4096u
#define SAB_PROBES 64u
struct sab_record { uintptr_t seq,parent,result,iterator,element,leaf,before,base; unsigned depth,repair; };
struct sab_slot {
    _Atomic unsigned state; /* 0 empty, 1 writer, 2 published, 3 consumer */
    _Atomic uintptr_t child,resume;
    struct sab_record record; /* only access while owning state 1 or 3 */
};
static struct sab_slot sab_slots[SAB_SLOTS];
static _Atomic unsigned sab_active,sab_refusals;
static _Atomic unsigned sab_diagnostic_disabled;
static _Atomic uintptr_t sab_sequence,sab_next;
static uintptr_t sab_iterator_desc,sab_optional_desc,sab_array_desc;
static unsigned sab_enabled,sab_trace;
struct sab_line { char text[768]; size_t used; };
static void sab_text(struct sab_line *line,const char *text) {
    while(*text&&line->used<sizeof line->text-1)line->text[line->used++]=*text++;
}
static void sab_field(struct sab_line *line,const char *name,uintptr_t value) {
    static const char digits[]="0123456789abcdef";
    sab_text(line,name);sab_text(line,"0x");int first=1;
    for(int shift=60;shift>=0;shift-=4) {
        unsigned digit=(unsigned)((value>>shift)&15u);
        if(digit||!first||!shift) {
            if(line->used<sizeof line->text-1)line->text[line->used++]=digits[digit];
            first=0;
        }
    }
}
static void sab_emit(struct sab_line *line) {
    if(!sab_trace)return;
    if(line->used<sizeof line->text)line->text[line->used++]='\n';
    int saved_errno=errno;
    ssize_t ignored=write(STDERR_FILENO,line->text,line->used);(void)ignored;
    errno=saved_errno;
}
static int sab_read(uintptr_t address,void *out,size_t size) {
    if(!address||size>32||address>UINTPTR_MAX-size)return 0;
    mach_vm_size_t copied=0;
    return mach_vm_read_overwrite(mach_task_self(),address,size,
           (mach_vm_address_t)(uintptr_t)out,&copied)==KERN_SUCCESS&&copied==size;
}
static void sab_refuse(const char *reason,uintptr_t target,uintptr_t detail) {
    if(atomic_fetch_add_explicit(&sab_refusals,1,memory_order_relaxed)>=32)return;
    struct sab_line line={{0},0};sab_text(&line,"A2X ASYNC refuse reason=");
    sab_text(&line,reason);sab_field(&line," target=",target);
    sab_field(&line," detail=",detail);sab_emit(&line);
}
/* r27 host.c:628: immutable names, lock-free address-keyed table. */
static int sab_name(uintptr_t base,uintptr_t address,const char *expected) {
    if(!base||!address)return 0;
    const char *name=((const char *(*)(uintptr_t))(base+0x34f0))(address);
    if(!name)return 0;if(*name=='_')name++;
    while(*expected&&*name==*expected){name++;expected++;}
    return !*expected&&!*name;
}
static int sab_descriptor(uintptr_t base,uintptr_t actual,uintptr_t cached,const char *name) {
    return actual&&((cached&&actual==cached)||sab_name(base,actual,name));
}
__attribute__((constructor)) static void sab_initialize(void) {
    sab_trace=getenv("A2X_SWIFT_ASYNC_TRACE")!=NULL;
    sab_enabled=sab_trace||A2X_SWIFT_ASYNC_REPAIR;
    if(!sab_enabled)return;
    /* Resolve only already loaded images. Missing identities may later be
     * proven by host import names, never by lazy dlsym in a signal path. */
    sab_iterator_desc=(uintptr_t)dlsym(RTLD_DEFAULT,"$sScS8IteratorVMn");
    sab_optional_desc=(uintptr_t)dlsym(RTLD_DEFAULT,"$sSqMn");
    sab_array_desc=(uintptr_t)dlsym(RTLD_DEFAULT,"$sSaMn");
    uintptr_t warm=0;(void)sab_read((uintptr_t)&sab_enabled,&warm,sizeof sab_enabled);
    volatile int warm_errno=errno;(void)warm_errno;
    ssize_t ignored=write(STDERR_FILENO,"",0);(void)ignored;
    struct sab_line line={{0},0};sab_text(&line,"A2X ASYNC enabled");
    sab_field(&line," iterator_descriptor=",sab_iterator_desc);
    sab_field(&line," optional_descriptor=",sab_optional_desc);
    sab_field(&line," array_descriptor=",sab_array_desc);sab_emit(&line);
}
#include "swift-async-optional-result.inc"
static void sab_stop(uintptr_t base,const char *detail) {
    ((void (*)(const char *,const char *))(base+0x3460))("Swift async result ABI",detail);
    _exit(139);
}
static int sab_layout(uintptr_t metadata,unsigned *extra) {
    uintptr_t witness=0;
    struct { uint64_t size,stride;uint32_t flags,extra; } layout;
    if(metadata<8||!sab_read(metadata-8,&witness,8)||witness>UINTPTR_MAX-64||
       !sab_read(witness+64,&layout,sizeof layout))return 0;
    if(layout.size!=8||layout.stride!=8||(layout.flags&255u)!=7u)return 0;
    *extra=layout.extra;return 1;
}
static int sab_metadata(uintptr_t base,uintptr_t iterator,struct sab_record *record) {
    uintptr_t words[3];
    if(!sab_read(iterator,words,sizeof words)||words[0]!=0x200||
       !sab_descriptor(base,words[1],sab_iterator_desc,"$sScS8IteratorVMn"))return 0;
    record->iterator=iterator;record->element=words[2];
    uintptr_t metadata=words[2];unsigned depth=0,extra=0;
    for(;;) {
        if(!sab_read(metadata,words,sizeof words)||!sab_layout(metadata,&extra))return 0;
        if(words[0]==0x202&&sab_descriptor(base,words[1],sab_optional_desc,"$sSqMn")) {
            if(depth==8||!extra)return 0;
            depth++;metadata=words[2];continue;
        }
        if(words[0]!=0x200||!sab_descriptor(base,words[1],sab_array_desc,"$sSaMn")||extra<=depth)return 0;
        record->leaf=metadata;record->depth=depth;return 1;
    }
}
static unsigned sab_hash(uintptr_t child) {
    uintptr_t value=child>>4;
    value^=value>>23;value*=UINT64_C(0x9e3779b97f4a7c15);value^=value>>32;
    return (unsigned)value&(SAB_SLOTS-1u);
}
static int sab_has_child(uintptr_t child) {
    if(!child)return 0;
    unsigned start=sab_hash(child);
    for(unsigned probe=0;probe<SAB_PROBES;probe++)
        if(atomic_load_explicit(&sab_slots[(start+probe)&(SAB_SLOTS-1u)].child,
                                memory_order_seq_cst)==child)return 1;
    return 0;
}
/* child is the reservation key, not state. Publish it atomically before any
 * record writes; clear it LAST on retirement. A successful acquire CAS from
 * zero therefore owns a fully retired slot.
 * Published records are counted; private reservations are not. */
static void sab_retire(struct sab_slot *slot,unsigned published) {
    atomic_store_explicit(&slot->resume,0,memory_order_relaxed);
    atomic_store_explicit(&slot->state,0,memory_order_relaxed);
    if(published)atomic_fetch_sub_explicit(&sab_active,1,memory_order_relaxed);
    atomic_store_explicit(&slot->child,0,memory_order_release);
}
/* Return an exclusively reserved slot, or NULL with reason 1=ambiguous,
 * 2=capacity. Different child keys sharing a hash are ordinary collisions.
 * Scan the whole window even after reserving: an earlier retired slot can
 * be a hole before an existing identical key. A per-bucket guard would turn
 * legitimate different-context concurrency into an artificial fatal error.
 */
static struct sab_slot *sab_reserve(uintptr_t child,unsigned *reason) {
    unsigned start=sab_hash(child),duplicate=0;
    struct sab_slot *owned=NULL;
    for(unsigned probe=0;probe<SAB_PROBES;probe++) {
        struct sab_slot *slot=&sab_slots[(start+probe)&(SAB_SLOTS-1u)];
        uintptr_t key=atomic_load_explicit(&slot->child,memory_order_seq_cst);
        if(!key&&!owned&&!duplicate) {
            if(atomic_compare_exchange_strong_explicit(&slot->child,&key,child,
                    memory_order_seq_cst,memory_order_seq_cst)) {
                owned=slot;
                atomic_store_explicit(&slot->state,1,memory_order_release);
                continue;
            }
        }
        if(key==child)duplicate=1;
    }
    /* Restart from the beginning AFTER reservation. While we were probing,
     * a previously occupied earlier slot could retire and another producer
     * could reserve this same child there. Continuing only forward misses
     * that interleaving. Our key stays reserved throughout this full pass. */
    if(owned)for(unsigned probe=0;probe<SAB_PROBES;probe++) {
        struct sab_slot *slot=&sab_slots[(start+probe)&(SAB_SLOTS-1u)];
        if(slot!=owned&&atomic_load_explicit(&slot->child,memory_order_seq_cst)==child)
            duplicate=1;
    }
    if(duplicate) {
        if(owned)sab_retire(owned,0);
        *reason=1;return NULL;
    }
    *reason=owned?0:2;return owned;
}
__attribute__((unused))
static void sab_prepare_impl(uintptr_t base,uintptr_t target,const uintptr_t *xs) {
    if(!sab_enabled||!xs||!target)return;
    uintptr_t verified=atomic_load_explicit(&sab_next,memory_order_acquire);
    if(verified) {if(target!=verified)return;}
    else {
        if(!sab_name(base,target,"$sScS8IteratorV4next9isolationxSgScA_pSgYi_tYaF"))return;
        atomic_store_explicit(&sab_next,target,memory_order_release);
    }
    struct sab_record record={0};record.result=xs[0];record.base=base;
    uintptr_t unused_word=0;
    record.repair=A2X_SWIFT_ASYNC_REPAIR &&
        a2x_array_optional_result_view(base,xs[3],0,&unused_word);
    /* Repair mode never reserves or publishes unsupported diagnostic types. */
    if(A2X_SWIFT_ASYNC_REPAIR&&!record.repair) {
        /* Still detect reuse of an older typed lifetime. Generic callers can
         * reuse the same child/resume with a different Element. No new slot
         * is needed, and unrelated hash collisions have no effect. */
        if(sab_has_child(xs[22]))sab_stop(base,"typed async context reused for unsupported result");
        if(sab_metadata(base,xs[3],&record)&&record.depth==1)
            sab_stop(base,"unsupported Optional<Array> witness layout");
        return;
    }
    uintptr_t child=xs[22],prefix[2];
    if(!sab_read(child,prefix,sizeof prefix)||!prefix[0]||!prefix[1]||(prefix[1]&3u)) {
        if(record.repair)sab_stop(base,"invalid async context for typed result");
        sab_refuse("invalid-context-prefix",target,child);return;
    }
    record.parent=prefix[0];
    unsigned reason=0;
    struct sab_slot *slot=sab_reserve(child,&reason);
    if(!slot) {
        if(record.repair)sab_stop(base,reason==1?"ambiguous async context lifetime":
                                             "typed async result bookkeeping capacity exceeded");
        if(reason==1) {
            /* An exact child can have only one outstanding next. Once a
             * diagnostic-only lifetime is ambiguous, disable further result
             * attribution instead of retaining potentially stale evidence.
             * Do not touch an unowned writer/consumer slot to cancel it. */
            if(!atomic_exchange_explicit(&sab_diagnostic_disabled,1,memory_order_acq_rel)) {
                struct sab_line line={{0},0};
                sab_text(&line,"A2X ASYNC disabled reason=ambiguous-reused-context");
                sab_field(&line," target=",target);sab_field(&line," child=",child);sab_emit(&line);
            }
        } else sab_refuse("diagnostic-bucket-full",target,child);
        return;
    }
    /* In diagnostic mode reserve before filtering metadata: a new unsupported
     * instantiation can still prove that an old same-child record is stale. */
    if(!sab_metadata(base,xs[3],&record)) {
        sab_retire(slot,0);
        if(record.repair)sab_stop(base,"typed async metadata changed before publication");
        sab_refuse("unverified-iterator-or-element",target,xs[3]);return;
    }
    if((record.repair&&(record.result&7u))||!sab_read(record.result,&record.before,8)) {
        sab_retire(slot,0);
        if(record.repair)sab_stop(base,"typed async result buffer unavailable");
        sab_refuse("unreadable-result",target,record.result);return;
    }
    if(atomic_load_explicit(&sab_diagnostic_disabled,memory_order_acquire)) {
        sab_retire(slot,0);return;
    }
    record.seq=atomic_fetch_add_explicit(&sab_sequence,1,memory_order_relaxed)+1;
    slot->record=record;
    atomic_store_explicit(&slot->resume,prefix[1],memory_order_relaxed);
    atomic_fetch_add_explicit(&sab_active,1,memory_order_relaxed);
    atomic_store_explicit(&slot->state,2,memory_order_release);
#if A2X_PLAN_CACHE_DIAGNOSTIC
    a2x_plan_cache_observe(base);
#endif
    /* After publication, use only our stack copy: a synchronous consumer can
     * retire this slot and another producer can immediately reuse it. */
    if(!sab_trace||atomic_load_explicit(&sab_diagnostic_disabled,memory_order_acquire))return;
    struct sab_line line={{0},0};sab_text(&line,"A2X ASYNC prepare");
    sab_field(&line," seq=",record.seq);sab_field(&line," native=",target);
    sab_field(&line," child=",child);sab_field(&line," parent=",record.parent);
    sab_field(&line," resume=",prefix[1]);sab_field(&line," result=",record.result);
    sab_field(&line," iterator=",record.iterator);sab_field(&line," element=",record.element);
    sab_field(&line," leaf=",record.leaf);sab_field(&line," element_optionals=",record.depth);
    sab_field(&line," before=",record.before);sab_emit(&line);
}
__attribute__((unused))
static void sab_enter_impl(uintptr_t target,const uintptr_t *xs) {
    if(!sab_enabled||!xs||!atomic_load_explicit(&sab_active,memory_order_relaxed))return;
    uintptr_t child=xs[22];if(!child)return;
    unsigned start=sab_hash(child);
    for(unsigned probe=0;probe<SAB_PROBES;probe++) {
        struct sab_slot *slot=&sab_slots[(start+probe)&(SAB_SLOTS-1u)];
        if(atomic_load_explicit(&slot->state,memory_order_acquire)!=2||
           atomic_load_explicit(&slot->child,memory_order_relaxed)!=child||
           atomic_load_explicit(&slot->resume,memory_order_relaxed)!=target)continue;
        unsigned ready=2;
        if(!atomic_compare_exchange_strong_explicit(&slot->state,&ready,3,memory_order_acquire,memory_order_relaxed))continue;
        /* The slot may have been consumed and reused before this claim. */
        if(atomic_load_explicit(&slot->child,memory_order_relaxed)!=child||
           atomic_load_explicit(&slot->resume,memory_order_relaxed)!=target) {
            atomic_store_explicit(&slot->state,2,memory_order_release);continue;
        }
        struct sab_record record=slot->record;
        if(atomic_load_explicit(&sab_diagnostic_disabled,memory_order_acquire)) {
            sab_retire(slot,1);return;
        }
        uintptr_t raw=0,prefix[2]={0,0};
        unsigned result_ok=(unsigned)sab_read(record.result,&raw,8);
        unsigned context_ok=(unsigned)sab_read(child,prefix,sizeof prefix);
        unsigned prefix_match=context_ok&&prefix[0]==record.parent&&prefix[1]==target;
        if(record.repair && (!result_ok || !prefix_match))
            sab_stop(record.base,"typed async result context changed before resume");
        uintptr_t guest=raw;
        if(record.repair && raw==2) {
            guest=1;
            /* Native next has finished writing and the exact ARM continuation
             * has not executed yet. Keep the record exclusively owned until
             * this typed result is in the guest representation. No retain or
             * release is involved: both words represent the same empty case. */
            memcpy((void *)record.result,&guest,sizeof guest);
        }
        sab_retire(slot,1);
        if(!sab_trace||atomic_load_explicit(&sab_diagnostic_disabled,memory_order_acquire))return;
        struct sab_line line={{0},0};sab_text(&line,"A2X ASYNC enter");
        sab_field(&line," seq=",record.seq);sab_field(&line," resume=",target);
        sab_field(&line," child=",child);sab_field(&line," expected_parent=",record.parent);
        sab_field(&line," prefix_parent=",prefix[0]);sab_field(&line," prefix_resume=",prefix[1]);
        sab_field(&line," context_ok=",context_ok);
        sab_field(&line," prefix_match=",prefix_match);
        sab_field(&line," result=",record.result);sab_field(&line," element=",record.element);
        sab_field(&line," element_optionals=",record.depth);
        sab_field(&line," result_ok=",result_ok);sab_field(&line," raw=",raw);
        sab_field(&line," guest=",guest);
        sab_text(&line,guest!=raw?" action=native-to-guest":" action=unchanged");sab_emit(&line);return;
    }
}
__attribute__((unused))
static void a2x_async_boundary_prepare(uintptr_t base,uintptr_t target,const uintptr_t *xs) {
    if(!sab_enabled||atomic_load_explicit(&sab_diagnostic_disabled,memory_order_acquire))return;
    uintptr_t verified=atomic_load_explicit(&sab_next,memory_order_acquire);
    if(verified&&target!=verified)return;
    sab_prepare_impl(base,target,xs);
}
__attribute__((unused))
static void a2x_async_boundary_enter(uintptr_t target,const uintptr_t *xs) {
    if(!sab_enabled||atomic_load_explicit(&sab_diagnostic_disabled,memory_order_acquire)||
       !atomic_load_explicit(&sab_active,memory_order_relaxed))return;
    sab_enter_impl(target,xs);
}
