#include <stdio.h>
#include <dlfcn.h>
int main(void) {
    const char *paths[] = {
        "/System/Library/Frameworks/OpenGLES.framework/OpenGLES",
        "/System/iOSSupport/System/Library/Frameworks/OpenGLES.framework/OpenGLES",
        "/System/Library/Frameworks/GLKit.framework/GLKit",
        "/System/iOSSupport/System/Library/Frameworks/GLKit.framework/GLKit", 0
    };
    for (int i = 0; paths[i]; i++) {
        void *h = dlopen(paths[i], RTLD_NOW | RTLD_GLOBAL);
        printf("%s\n  loaded=%d", paths[i], h != 0);
        if (!h) printf(" error=%s", dlerror());
        putchar('\n');
    }
    const char *symbols[] = {"OBJC_CLASS_$_GLKView", "OBJC_CLASS_$_EAGLContext",
                             "kEAGLColorFormatRGBA8", 0};
    for (int i = 0; symbols[i]; i++)
        printf("%s available=%d\n", symbols[i], dlsym(RTLD_DEFAULT, symbols[i]) != 0);
    return 0;
}
