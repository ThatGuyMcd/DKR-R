// devkitPro's switch-sdl2 archive contains its OpenGL/EGL video backend
// unconditionally, so linking SDL2 for audio/input also drags in references to
// the switch-mesa EGL entry points. The Switch port never initialises SDL
// video (the VI window belongs to nxvk), so these entry points are never
// reached. The definitions keep switch-mesa out of the link, which is required:
// nxvk and switch-mesa are alternative Vulkan/GL stacks.
//
// If SDL video is ever enabled here, replace these with the real driver rather
// than making the stubs succeed.
typedef unsigned int EGLBoolean;
typedef unsigned int EGLenum;
typedef int EGLint;
typedef void* EGLDisplay;
typedef void* EGLConfig;
typedef void* EGLContext;
typedef void* EGLSurface;

EGLBoolean eglBindAPI(EGLenum api) {
    (void)api;
    return 0;
}

EGLBoolean eglChooseConfig(EGLDisplay dpy, const EGLint* attrib_list, EGLConfig* configs, EGLint config_size,
                           EGLint* num_config) {
    (void)dpy;
    (void)attrib_list;
    (void)configs;
    (void)config_size;
    if (num_config != 0)
        *num_config = 0;
    return 0;
}

EGLContext eglCreateContext(EGLDisplay dpy, EGLConfig config, EGLContext share_context, const EGLint* attrib_list) {
    (void)dpy;
    (void)config;
    (void)share_context;
    (void)attrib_list;
    return 0;
}

EGLSurface eglCreatePbufferSurface(EGLDisplay dpy, EGLConfig config, const EGLint* attrib_list) {
    (void)dpy;
    (void)config;
    (void)attrib_list;
    return 0;
}

EGLSurface eglCreateWindowSurface(EGLDisplay dpy, EGLConfig config, void* win, const EGLint* attrib_list) {
    (void)dpy;
    (void)config;
    (void)win;
    (void)attrib_list;
    return 0;
}

EGLBoolean eglDestroyContext(EGLDisplay dpy, EGLContext ctx) {
    (void)dpy;
    (void)ctx;
    return 0;
}

EGLBoolean eglDestroySurface(EGLDisplay dpy, EGLSurface surface) {
    (void)dpy;
    (void)surface;
    return 0;
}

EGLBoolean eglGetConfigAttrib(EGLDisplay dpy, EGLConfig config, EGLint attribute, EGLint* value) {
    (void)dpy;
    (void)config;
    (void)attribute;
    if (value != 0)
        *value = 0;
    return 0;
}

EGLDisplay eglGetDisplay(void* display_id) {
    (void)display_id;
    return 0;
}

EGLint eglGetError(void) {
    return 0x3001; // EGL_NOT_INITIALIZED
}

EGLDisplay eglGetPlatformDisplay(EGLenum platform, void* native_display, const void* attrib_list) {
    (void)platform;
    (void)native_display;
    (void)attrib_list;
    return 0;
}

void (*eglGetProcAddress(const char* procname))(void) {
    (void)procname;
    return 0;
}

EGLBoolean eglInitialize(EGLDisplay dpy, EGLint* major, EGLint* minor) {
    (void)dpy;
    if (major != 0)
        *major = 0;
    if (minor != 0)
        *minor = 0;
    return 0;
}

EGLBoolean eglMakeCurrent(EGLDisplay dpy, EGLSurface draw, EGLSurface read, EGLContext ctx) {
    (void)dpy;
    (void)draw;
    (void)read;
    (void)ctx;
    return 0;
}

EGLenum eglQueryAPI(void) {
    return 0;
}

const char* eglQueryString(EGLDisplay dpy, EGLint name) {
    (void)dpy;
    (void)name;
    return 0;
}

EGLBoolean eglSwapBuffers(EGLDisplay dpy, EGLSurface surface) {
    (void)dpy;
    (void)surface;
    return 0;
}

EGLBoolean eglSwapInterval(EGLDisplay dpy, EGLint interval) {
    (void)dpy;
    (void)interval;
    return 0;
}

EGLBoolean eglTerminate(EGLDisplay dpy) {
    (void)dpy;
    return 0;
}

EGLBoolean eglWaitGL(void) {
    return 0;
}

EGLBoolean eglWaitNative(EGLint engine) {
    (void)engine;
    return 0;
}
