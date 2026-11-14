#import "EAGL.h"
#ifndef A2X_GUEST_TEST
#import "angle_api.h"
#else
#define GL_GLEXT_PROTOTYPES 1
#include <GLES2/gl2ext.h>
#endif
#import <CoreVideo/CoreVideo.h>
#include <stdio.h>
#include <stdlib.h>
#include <dlfcn.h>
extern void *a2x_gles_resolve(const char *);
#ifdef A2X_GUEST_TEST
#define a2x_gles_resolve(name) dlsym(RTLD_DEFAULT, name)
#endif
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL line %d: %s (GL %#x)\n",__LINE__,#c,glGetError()); return 1; } } while (0)
static int pixel(int red, int green, int blue) {
    unsigned char p[4]; glReadPixels(1, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("read pixel %u %u %u %u expected %d %d %d\n",p[0],p[1],p[2],p[3],red,green,blue);
    return glGetError()==GL_NO_ERROR && abs(p[0]-red)<=1 && abs(p[1]-green)<=1 && abs(p[2]-blue)<=1 && p[3]==255;
}
static GLuint program(const char *fragment) {
    const char *vertex="attribute vec2 pos; void main(){gl_Position=vec4(pos,0.,1.);}";
    GLuint vs=glCreateShader(GL_VERTEX_SHADER),fs=glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(vs,1,&vertex,NULL); glCompileShader(vs);
    glShaderSource(fs,1,&fragment,NULL); glCompileShader(fs);
    GLint ok=0; glGetShaderiv(fs,GL_COMPILE_STATUS,&ok);
    if (!ok) { char error[4096];glGetShaderInfoLog(fs,sizeof error,NULL,error);fprintf(stderr,"%s\n",error);return 0; }
    GLuint p=glCreateProgram();glAttachShader(p,vs);glAttachShader(p,fs);glLinkProgram(p);
    glGetProgramiv(p,GL_LINK_STATUS,&ok);glDeleteShader(vs);glDeleteShader(fs);return ok?p:0;
}
static void quad(GLuint p) {
    const GLfloat vertices[]={-1,-1,1,-1,-1,1,1,1}; GLuint buffer;
    glUseProgram(p);glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);
    glBufferData(GL_ARRAY_BUFFER,sizeof vertices,vertices,GL_STATIC_DRAW);
    GLint location=glGetAttribLocation(p,"pos");glVertexAttribPointer(location,2,GL_FLOAT,GL_FALSE,0,0);
    glEnableVertexAttribArray(location);glDrawArrays(GL_TRIANGLE_STRIP,0,4);
    glDisableVertexAttribArray(location);glDeleteBuffers(1,&buffer);
}
int main(void) { @autoreleasepool {
#ifndef A2X_GUEST_TEST
    CHECK(a2x_angle_init());
#endif
    NSUInteger first = getenv("A2X_TEST_API") ? (NSUInteger)atoi(getenv("A2X_TEST_API")) : 2;
    for (NSUInteger api=first;api<=3;api++) {
        EAGLContext *context=[[EAGLContext alloc]initWithAPI:api];CHECK(context);
        CHECK([EAGLContext setCurrentContext:context]);
        printf("API %lu renderer %s\n",api,glGetString(GL_RENDERER));
#ifndef A2X_GUEST_TEST
        const char *(*query)(EGLDisplay,EGLint)=a2x_angle_symbol("eglQueryString");
        printf("EGL extensions %s\n",query(context.a2xDisplay,EGL_EXTENSIONS));
#endif
        GLuint fbo,rb;glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glGenRenderbuffers(1,&rb);glBindRenderbuffer(GL_RENDERBUFFER,rb);glRenderbufferStorage(GL_RENDERBUFFER,GL_RGBA8,8,8);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,rb);CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
        glViewport(0,0,8,8);
        GLuint p=program("precision mediump float;void main(){gl_FragColor=vec4(.125,.5,.875,1.);}");CHECK(p);quad(p);CHECK(pixel(32,128,223));glDeleteProgram(p);
        GLsync (*fence)(GLenum,GLbitfield)=a2x_gles_resolve("glFenceSyncAPPLE");
        GLenum (*wait)(GLsync,GLbitfield,GLuint64)=a2x_gles_resolve("glClientWaitSyncAPPLE");
        void (*get)(GLsync,GLenum,GLsizei,GLsizei*,GLint*)=a2x_gles_resolve("glGetSyncivAPPLE");
        void (*del)(GLsync)=a2x_gles_resolve("glDeleteSyncAPPLE");
        GLsync sync=fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0);CHECK(sync);
        GLenum result=wait(sync,GL_SYNC_FLUSH_COMMANDS_BIT,1000000000ULL);CHECK(result==GL_ALREADY_SIGNALED || result==GL_CONDITION_SATISFIED);
        GLint status=0;GLsizei length=0;get(sync,GL_SYNC_STATUS,1,&length,&status);CHECK(length==1 && status==GL_SIGNALED);del(sync);
        CVReturn (*create)(CFAllocatorRef,CFDictionaryRef,EAGLContext*,CFDictionaryRef,void**)=a2x_gles_resolve("CVOpenGLESTextureCacheCreate");
        CVReturn (*image)(CFAllocatorRef,const void*,CVImageBufferRef,CFDictionaryRef,GLenum,GLint,GLsizei,GLsizei,GLenum,GLenum,size_t,void**)=a2x_gles_resolve("CVOpenGLESTextureCacheCreateTextureFromImage");
        GLuint (*name)(const void*)=a2x_gles_resolve("CVOpenGLESTextureGetName");
        void (*flush)(const void*,CVOptionFlags)=a2x_gles_resolve("CVOpenGLESTextureCacheFlush");
        CVPixelBufferRef buffer=NULL;
        NSDictionary *attributes=@{(id)kCVPixelBufferIOSurfacePropertiesKey:@{}};
        CHECK(CVPixelBufferCreate(NULL,8,8,kCVPixelFormatType_32BGRA,(__bridge CFDictionaryRef)attributes,&buffer)==kCVReturnSuccess);
        CVPixelBufferLockBaseAddress(buffer,0);
        for(size_t y=0;y<8;y++){unsigned char *b=CVPixelBufferGetBaseAddress(buffer)+y*CVPixelBufferGetBytesPerRow(buffer);for(int x=0;x<8;x++){b[4*x]=13;b[4*x+1]=29;b[4*x+2]=211;b[4*x+3]=255;}}
        CVPixelBufferUnlockBaseAddress(buffer,0);
        void *cache=NULL,*texture=NULL;CHECK(create(NULL,NULL,context,NULL,&cache)==0 && cache);
        CVReturn code=image(NULL,cache,buffer,NULL,GL_TEXTURE_2D,GL_RGBA,8,8,GL_RGBA,GL_UNSIGNED_BYTE,0,&texture);
        printf("CV IOSurface texture result %d\n",code);CHECK(code==0 && texture);
        glBindFramebuffer(GL_FRAMEBUFFER,fbo);glBindTexture(GL_TEXTURE_2D,name(texture));
        p=program("precision mediump float;uniform sampler2D tex;void main(){gl_FragColor=texture2D(tex,vec2(.25,.25));}");CHECK(p);glUseProgram(p);glUniform1i(glGetUniformLocation(p,"tex"),0);quad(p);CHECK(pixel(211,29,13));glDeleteProgram(p);
        EAGLContext *shared=[[EAGLContext alloc]initWithAPI:api sharegroup:context.sharegroup];CHECK(shared);
        CHECK([EAGLContext setCurrentContext:shared]);
        GLboolean (*isTexture)(GLuint)=a2x_gles_resolve("glIsTexture");CHECK(isTexture(name(texture)));
        CHECK([EAGLContext setCurrentContext:context]);
        CFRelease(texture);flush(cache,0);CFRelease(cache);CVPixelBufferRelease(buffer);
        glDeleteFramebuffers(1,&fbo);glDeleteRenderbuffers(1,&rb);CHECK(glGetError()==GL_NO_ERROR);
        CHECK([EAGLContext setCurrentContext:nil]);CHECK(![EAGLContext currentContext]);
    }
    puts("PASS: ES2/ES3 shader rendering, EGL-backed Apple sync, IOSurface video pixels and context sharing");
    return 0;
} }
