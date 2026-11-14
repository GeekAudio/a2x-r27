/* Read a short code window from this process's loaded, UUID-verified cache
   image. The Apple image is never written or replaced. */
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <uuid/uuid.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
    if (argc != 2) return 1;
    const char *path="/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/CarbonCore.framework/Versions/A/CarbonCore";
    if (!dlopen(path,RTLD_NOW|RTLD_LOCAL)) { puts(dlerror()); return 2; }
    for (unsigned i=0;i<_dyld_image_count();i++) {
        if (strcmp(_dyld_get_image_name(i),path)) continue;
        const struct mach_header_64 *header=(const void*)_dyld_get_image_header(i);
        const struct load_command *cmd=(const void*)(header+1); char identity[37]="";
        for(unsigned j=0;j<header->ncmds;j++){
            if(cmd->cmd==LC_UUID) uuid_unparse_upper(((const struct uuid_command*)cmd)->uuid,identity);
            cmd=(const void*)((const char*)cmd+cmd->cmdsize);
        }
        printf("CarbonCore UUID %s base %p\n",identity,header);
        if(strcmp(identity,"85DABF45-4157-3311-8AE0-43DCC9BD0C0B")) return 3;
        FILE *out=fopen(argv[1],"wb");if(!out)return 4;
        const unsigned char *code=(const unsigned char*)header+0x4bdc;
        size_t n=fwrite(code,1,96,out);fclose(out);return n==96?0:5;
    }
    return 6;
}
