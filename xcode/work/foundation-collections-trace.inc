/* Passive bounded capture at the existing native-call diagnostic boundary. */
static unsigned char nsc_trace_enabled;
static _Atomic unsigned nsc_trace_count;
__attribute__((constructor)) static void nsc_trace_initialize(void) {
    int saved=errno;
    const char *p=getenv("A2X_COLLECTION_TRACE");
    nsc_trace_enabled=p && p[0]=='1' && !p[1];errno=saved;
}
static void nsc_trace(uintptr_t base,uintptr_t target,const void *xs,uintptr_t sp) {
    if(!nsc_trace_enabled || !target || !xs) return;
    int saved=errno;const char *name=A2X_NAD_LOOKUP(base,target);
    if(!name){errno=saved;return;}if(*name=='_')name++;
    if(strcmp(name,"NSCreateMapTable") && strcmp(name,"NSCreateMapTableWithZone") &&
       strcmp(name,"NSCreateHashTable") && strcmp(name,"NSCreateHashTableWithZone")) {errno=saved;return;}
    if(atomic_fetch_add_explicit(&nsc_trace_count,1,memory_order_relaxed)>=8){errno=saved;return;}
    struct nad_output out={0};uintptr_t regs[32]={0},words[12]={0};
    nad_literal(&out,"A2X COLLECTION ");nad_literal(&out,name);nad_field(&out," target=",target);nad_literal(&out,"\n");
    if(nad_read((uintptr_t)xs,regs,sizeof regs)) {
        nad_literal(&out,"A2X COLLECTION regs ");
        for(unsigned i=0;i<8;i++){nad_hex(&out,regs[i]);nad_literal(&out," ");}
        nad_field(&out,"lr=",regs[30]);nad_field(&out," sp=",sp);nad_literal(&out,"\n");
        for(unsigned k=0;k<2;k++)if(nad_read(regs[k],words,(k?3:6)*8)) {
            nad_literal(&out,k?"A2X COLLECTION values ":"A2X COLLECTION keys ");
            for(unsigned i=0;i<(k?3:6);i++){nad_hex(&out,words[i]);nad_literal(&out," ");}nad_literal(&out,"\n");
        }
    }
    if(nad_read(sp,words,sizeof words)) {
        nad_literal(&out,"A2X COLLECTION stack ");
        for(unsigned i=0;i<12;i++){nad_hex(&out,words[i]);nad_literal(&out," ");}nad_literal(&out,"\n");
    }
    (void)A2X_NAD_WRITE(2,out.data,out.count);errno=saved;
}
