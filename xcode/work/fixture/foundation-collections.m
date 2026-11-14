#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>
typedef struct {NSUInteger key;int references;} Item;
static unsigned hashes,equals,retains,releases;
static NSUInteger mh(NSMapTable *t,const void *p){(void)t;hashes++;return ((const Item*)p)->key;}
static BOOL me(NSMapTable *t,const void *a,const void *b){(void)t;equals++;return ((const Item*)a)->key==((const Item*)b)->key;}
static void mr(NSMapTable *t,const void *p){(void)t;retains++;((Item*)p)->references++;}
static void ml(NSMapTable *t,void *p){(void)t;releases++;((Item*)p)->references--;}
static NSString *md(NSMapTable *t,const void *p){(void)t;(void)p;return @"item";}
static NSUInteger hh(NSHashTable *t,const void *p){return mh((void*)t,p);}
static BOOL he(NSHashTable *t,const void *a,const void *b){return me((void*)t,a,b);}
static void hr(NSHashTable *t,const void *p){mr((void*)t,p);}
static void hl(NSHashTable *t,void *p){ml((void*)t,p);}
static NSString *hd(NSHashTable *t,const void *p){return md((void*)t,p);}
#define CHECK(x) do {checks++;if(!(x)){fprintf(stderr,"failed line %d\n",__LINE__);return 1;}}while(0)
int main(int argc,char **argv){@autoreleasepool {
    unsigned checks=0;int selected=argc>1?atoi(argv[1]):-1;
    for(int mode=0;mode<3;mode++)for(int zone=0;zone<2;zone++) {
        if(selected>=0 && selected!=mode*2+zone)continue;
        Item a={42,0},b={42,0},v1={123,0},v2={456,0};
        NSMapTableKeyCallBacks k=mode==1?(NSMapTableKeyCallBacks){mh,me,mr,ml,md,(void*)-1}:NSNonOwnedPointerMapKeyCallBacks;
        NSMapTableValueCallBacks v=mode?(NSMapTableValueCallBacks){mr,ml,md}:NSNonOwnedPointerMapValueCallBacks;
        NSMapTableKeyCallBacks kcopy=k;NSMapTableValueCallBacks vcopy=v;
        NSMapTable *t=zone?NSCreateMapTableWithZone(k,v,4,NULL):NSCreateMapTable(k,v,4);
        CHECK(t);CHECK(NSCountMapTable(t)==0);NSMapInsert(t,&a,&v1);CHECK(NSMapGet(t,&a)==&v1);
        CHECK(NSCountMapTable(t)==1);if(mode==1)CHECK(NSMapGet(t,&b)==&v1);
        NSMapInsert(t,&a,&v2);CHECK(NSMapGet(t,&a)==&v2);CHECK(v1.references==0);
        NSMapRemove(t,mode==1?&b:&a);CHECK(NSCountMapTable(t)==0);
        NSFreeMapTable(t);CHECK(a.references==0 && v2.references==0);
        CHECK(!memcmp(&k,&kcopy,sizeof k) && !memcmp(&v,&vcopy,sizeof v));
    }
    if(selected<0)for(int mode=0;mode<2;mode++)for(int zone=0;zone<2;zone++) {
        Item a={42,0},b={42,0};
        NSHashTableCallBacks k=mode?(NSHashTableCallBacks){hh,he,hr,hl,hd}:NSNonOwnedPointerHashCallBacks,copy=k;
        NSHashTable *t=zone?NSCreateHashTableWithZone(k,4,NULL):NSCreateHashTable(k,4);
        CHECK(t);CHECK(NSCountHashTable(t)==0);NSHashInsert(t,&a);CHECK(NSHashGet(t,mode?&b:&a)==&a);
        CHECK(NSCountHashTable(t)==1);NSHashRemove(t,mode?&b:&a);CHECK(NSCountHashTable(t)==0);
        NSFreeHashTable(t);CHECK(a.references==0);CHECK(!memcmp(&k,&copy,sizeof k));
    }
    CHECK(retains==releases);if(selected<0){CHECK(hashes>0);CHECK(equals>0);CHECK(retains>0);}
    printf("Foundation collections checks=%u retains=%u releases=%u hash=%u equal=%u PASS\n",checks,retains,releases,hashes,equals);
    return 0;
}}
