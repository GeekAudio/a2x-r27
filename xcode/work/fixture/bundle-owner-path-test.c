#include <stdio.h>
#include "../bundle-owner-path.inc"
int main(void) {
    const struct {const char *path,*owner;} cases[]={
      {"/Apps/A.app/Contents/MacOS/A","/Apps/A.app"},
      {"/Apps/A.app/Contents/Frameworks/B.framework/Versions/A/B","/Apps/A.app/Contents/Frameworks/B.framework"},
      {"/Outer.framework/Versions/A/PlugIns/S.bundle/Contents/Frameworks/Core.framework/Versions/A/Core","/Outer.framework/Versions/A/PlugIns/S.bundle/Contents/Frameworks/Core.framework"},
      {"/Outer.framework/Versions/A/PlugIns/S.bundle/Contents/MacOS/S","/Outer.framework/Versions/A/PlugIns/S.bundle"},
      {"/Outer.framework/Frameworks/Inner.framework/Inner","/Outer.framework/Frameworks/Inner.framework"},
      {"/A.app/Contents/MacOS/nested/B.app/Contents/MacOS/B","/A.app/Contents/MacOS/nested/B.app"},
      {"/usr/bin/tool",NULL},{"/tmp/almost.frameworkish/tool",NULL}
    };
    unsigned checks=0;
    for(unsigned i=0;i<sizeof cases/sizeof *cases;i++) {
        size_t expected=cases[i].owner?strlen(cases[i].owner):0;
        size_t got=a2x_bundle_owner_length(cases[i].path,1024);
        if(got!=expected || (got && memcmp(cases[i].path,cases[i].owner,got)))return 1;
        checks++;
        if(expected) {
            if(a2x_bundle_owner_length(cases[i].path,expected)!=0)return 2;
            if(a2x_bundle_owner_length(cases[i].path,expected+1)!=expected)return 3;
            checks+=2;
        }
    }
    if(a2x_bundle_owner_length(NULL,1024) || a2x_bundle_owner_length("/A.framework/A",0))return 4;
    checks+=2;printf("bundle owner path checks=%u PASS\n",checks);return 0;
}
