#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#define LOAD(h, name) __typeof__(&name) p_##name = dlsym(h, #name); if (!p_##name) { puts(dlerror()); return 2; }
int main(int argc, char **argv) {
    if (argc != 3) return 1;
    void *g = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!g) { puts(dlerror()); return 2; }
    void *e = dlopen(argv[2], RTLD_NOW | RTLD_LOCAL);
    if (!e) { puts(dlerror()); return 2; }
    LOAD(e, eglGetProcAddress); LOAD(e, eglInitialize); LOAD(e, eglChooseConfig);
    LOAD(e, eglCreateContext); LOAD(e, eglCreatePbufferSurface); LOAD(e, eglMakeCurrent);
    LOAD(e, eglGetError); LOAD(e, eglDestroyContext); LOAD(e, eglDestroySurface);
    LOAD(g, glGetString); LOAD(g, glClearColor); LOAD(g, glClear); LOAD(g, glReadPixels); LOAD(g, glGetError);
    PFNEGLGETPLATFORMDISPLAYEXTPROC get = (void *)p_eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLint attrs[] = { EGL_PLATFORM_ANGLE_TYPE_ANGLE, EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE,
                      EGL_PLATFORM_ANGLE_DEVICE_TYPE_ANGLE, EGL_PLATFORM_ANGLE_DEVICE_TYPE_HARDWARE_ANGLE, EGL_NONE };
    EGLDisplay display = get(EGL_PLATFORM_ANGLE_ANGLE, EGL_DEFAULT_DISPLAY, attrs);
    EGLint major, minor;
    if (!p_eglInitialize(display, &major, &minor)) { printf("eglInitialize failed %#x\n", p_eglGetError()); return 3; }
    EGLConfig cfg; EGLint n;
    EGLint ca[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT | EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                   EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE };
    if (!p_eglChooseConfig(display, ca, &cfg, 1, &n) || !n) return 4;
    EGLint ctxattrs[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
    EGLContext ctx = p_eglCreateContext(display, cfg, EGL_NO_CONTEXT, ctxattrs);
    EGLint sa[] = { EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE };
    EGLSurface s = p_eglCreatePbufferSurface(display, cfg, sa);
    if (ctx == EGL_NO_CONTEXT || s == EGL_NO_SURFACE || !p_eglMakeCurrent(display, s, s, ctx)) {
        printf("context failed %#x\n", p_eglGetError()); return 5;
    }
    printf("EGL %d.%d\nGL %s\nRenderer %s\n", major, minor, p_glGetString(GL_VERSION), p_glGetString(GL_RENDERER));
    p_glClearColor(.25f, .5f, .75f, 1.f); p_glClear(GL_COLOR_BUFFER_BIT);
    unsigned char pixel[4]; p_glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    GLenum err = p_glGetError();
    printf("pixel %u %u %u %u, error %#x\n", pixel[0], pixel[1], pixel[2], pixel[3], err);
    int ok = !err && abs(pixel[0]-64)<=1 && abs(pixel[1]-128)<=1 && abs(pixel[2]-191)<=1 && pixel[3]==255;
    p_eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    p_eglDestroySurface(display, s); p_eglDestroyContext(display, ctx);
    return ok ? 0 : 6;
}
