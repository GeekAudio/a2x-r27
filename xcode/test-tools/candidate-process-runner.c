/* Workspace-only A2X candidate test routing. This is not an installed fix.
 * Original argv, file actions, attributes, and security restrictions survive.
 * Unhandled targets use the exact original call. posix_spawnp stays libc's.
 * execve must preserve selection too: swiftc re-execs swift-driver/frontend.
 */
#include <spawn.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <mach/machine.h>
#include <sys/stat.h>
#include <libproc.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <limits.h>

static char candidate[PATH_MAX];
static int enabled;
#ifndef A2X_TEST_CANDIDATE_ROOT
#error "Define A2X_TEST_CANDIDATE_ROOT as the absolute workspace candidate directory"
#endif
static const char prefix[] = A2X_TEST_CANDIDATE_ROOT "/";

static int read_exact(int fd, void *buffer, size_t size, off_t off) {
    unsigned char *out=buffer;
    while(size) {
        ssize_t n=pread(fd,out,size,off);
        if(n<0 && errno==EINTR)continue;
        if(n<=0)return 0;
        out+=n;off+=n;size-=(size_t)n;
    }
    return 1;
}
static int classify(const char *path, int arm) {
    if(!path || path[0]!='/' || access(path,X_OK))return 0;
    int fd=open(path,O_RDONLY|O_CLOEXEC);
    if(fd<0)return 0;
    struct stat st;struct mach_header_64 h;int ok=0;
    unsigned char *commands=NULL;
    if(fstat(fd,&st) || !S_ISREG(st.st_mode) || (st.st_mode&(S_ISUID|S_ISGID)) ||
       st.st_size<(off_t)sizeof h || !read_exact(fd,&h,sizeof h,0) ||
       h.magic!=MH_MAGIC_64 || h.filetype!=MH_EXECUTE ||
       h.cputype!=(arm?CPU_TYPE_ARM64:CPU_TYPE_X86_64))goto done;
    if(!arm){ok=1;goto done;}
    if(!h.ncmds || h.ncmds>4096 || h.sizeofcmds>(1u<<20) ||
       h.sizeofcmds>(uint64_t)st.st_size-sizeof h)goto done;
    commands=malloc(h.sizeofcmds);
    if(!commands || !read_exact(fd,commands,h.sizeofcmds,sizeof h))goto done;
    size_t off=0;int platform=0;
    for(uint32_t i=0;i<h.ncmds;i++) {
        if(off>h.sizeofcmds || h.sizeofcmds-off<8)goto done;
        struct load_command *lc=(void *)(commands+off);
        if(lc->cmdsize<8 || (lc->cmdsize&7) || lc->cmdsize>h.sizeofcmds-off)goto done;
        if(lc->cmd==LC_BUILD_VERSION) {
            if(lc->cmdsize<sizeof(struct build_version_command))goto done;
            struct build_version_command *bv=(void *)lc;
            if(bv->ntools>(lc->cmdsize-sizeof *bv)/sizeof(struct build_tool_version))goto done;
            if(bv->platform!=PLATFORM_MACOS)goto done;
            platform=1;
        } else if(lc->cmd==LC_VERSION_MIN_MACOSX) {
            if(lc->cmdsize<sizeof(struct version_min_command))goto done;
            platform=1;
        } else if(lc->cmd==LC_VERSION_MIN_IPHONEOS || lc->cmd==LC_VERSION_MIN_TVOS ||
                  lc->cmd==LC_VERSION_MIN_WATCHOS)goto done;
        if(memmem(lc,lc->cmdsize,"/System/iOSSupport",18))goto done;
        off+=lc->cmdsize;
    }
    ok=platform && off==h.sizeofcmds;
done:
    free(commands);close(fd);return ok;
}

__attribute__((constructor)) static void initialize(void) {
    int saved=errno;char self[PATH_MAX];uint32_t n=sizeof self;
    const char *selected=getenv("A2X_TEST_HOST");
#ifdef A2X_LINKED_TEST_HOST
    /* Linked only into this exact workspace test executable; no env required. */
    selected=A2X_LINKED_TEST_HOST;
#endif
    if(selected && strlen(selected)<sizeof candidate &&
       !strncmp(selected,prefix,sizeof prefix-1) &&
       !_NSGetExecutablePath(self,&n) && !strcmp(selected,self) && classify(selected,0)) {
        memcpy(candidate,selected,strlen(selected)+1);enabled=1;
        char line[PATH_MAX+128];
        int length=snprintf(line,sizeof line,"[a2x-candidate-loaded] pid=%d actual=%s\n",getpid(),self);
        if(length>0)(void)write(2,line,(size_t)length<sizeof line?(size_t)length:sizeof line-1);
    }
    errno=saved;
}

static char **child_environment(char *const envp[],const char *path,char **guest,char **cf) {
    if(!envp)return NULL;
    size_t count=0;while(envp[count]) {if(count==131072)return NULL;count++;}
    size_t length=strlen(path);
    *guest=malloc(sizeof "A2X_GUEST="+length);
    *cf=malloc(sizeof "CFProcessPath="+length);
    char **copy=calloc(count+3,sizeof *copy);
    if(!*guest || !*cf || !copy){free(copy);return NULL;}
    memcpy(*guest,"A2X_GUEST=",10);memcpy(*guest+10,path,length+1);
    memcpy(*cf,"CFProcessPath=",14);memcpy(*cf+14,path,length+1);
    size_t used=0;
    for(size_t i=0;i<count;i++)
        if(strncmp(envp[i],"A2X_GUEST=",10) && strncmp(envp[i],"CFProcessPath=",14))
            copy[used++]=envp[i];
    copy[used++]=*guest;copy[used++]=*cf;copy[used]=NULL;return copy;
}

static int route_spawn(pid_t *pid,const char *path,const posix_spawn_file_actions_t *fa,
                       const posix_spawnattr_t *attr,char *const argv[],char *const envp[]) {
    int saved=errno;
    if(!enabled || !classify(path,1)) {errno=saved;return posix_spawn(pid,path,fa,attr,argv,envp);}
    char *guest=NULL,*cf=NULL;char **copy=child_environment(envp,path,&guest,&cf);
    if(!copy) {free(guest);free(cf);errno=saved;return posix_spawn(pid,path,fa,attr,argv,envp);}
    errno=saved;
    int result=posix_spawn(pid,candidate,fa,attr,argv,copy),after=errno;
    pid_t child=result==0&&pid?*pid:0;char actual[PROC_PIDPATHINFO_MAXSIZE]={0};
    if(child>0)proc_pidpath(child,actual,sizeof actual);
    char line[PATH_MAX*3+256];
    int length=snprintf(line,sizeof line,"[a2x-candidate-spawn] parent=%d child=%d result=%d guest=%s host=%s actual=%s\n",
        getpid(),child,result,path,candidate,actual);
    if(length>0)(void)write(2,line,(size_t)length<sizeof line?(size_t)length:sizeof line-1);
    free(copy);free(guest);free(cf);errno=after;return result;
}
static int route_execve(const char *path,char *const argv[],char *const envp[]) {
    int saved=errno;
    if(!enabled || !classify(path,1)){errno=saved;return execve(path,argv,envp);}
    char *guest=NULL,*cf=NULL;char **copy=child_environment(envp,path,&guest,&cf);
    if(!copy){free(guest);free(cf);errno=saved;return execve(path,argv,envp);}
    char line[PATH_MAX*2+128];
    int length=snprintf(line,sizeof line,"[a2x-candidate-exec] pid=%d guest=%s host=%s\n",getpid(),path,candidate);
    if(length>0)(void)write(2,line,(size_t)length<sizeof line?(size_t)length:sizeof line-1);
    errno=saved;
    int result=execve(candidate,argv,copy),after=errno;
    free(copy);free(guest);free(cf);errno=after;return result;
}
__attribute__((used,section("__DATA,__interpose")))
static struct {const void *replacement,*original;} interposition={route_spawn,posix_spawn};
__attribute__((used,section("__DATA,__interpose")))
static struct {const void *replacement,*original;} exec_interposition={route_execve,execve};
