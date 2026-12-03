#include "gl_loader.h"
#include <cstdio>

#define GL_DEFINE(ret, name, args) PFN_##name name = nullptr;
GL_FUNCS(GL_DEFINE)
#undef GL_DEFINE

// WGL_ARB_create_context / WGL_ARB_pixel_format constants
#define WGL_CONTEXT_MAJOR_VERSION_ARB 0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB 0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB 0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x0001
#define WGL_DRAW_TO_WINDOW_ARB 0x2001
#define WGL_SUPPORT_OPENGL_ARB 0x2010
#define WGL_DOUBLE_BUFFER_ARB 0x2011
#define WGL_PIXEL_TYPE_ARB 0x2013
#define WGL_TYPE_RGBA_ARB 0x202B
#define WGL_COLOR_BITS_ARB 0x2014
#define WGL_DEPTH_BITS_ARB 0x2022
#define WGL_STENCIL_BITS_ARB 0x2023
#define WGL_SAMPLE_BUFFERS_ARB 0x2041
#define WGL_SAMPLES_ARB 0x2042

typedef HGLRC(WINAPI* PFN_wglCreateContextAttribsARB)(HDC, HGLRC, const int*);
typedef BOOL(WINAPI* PFN_wglChoosePixelFormatARB)(HDC, const int*, const FLOAT*, UINT, int*, UINT*);
typedef BOOL(WINAPI* PFN_wglSwapIntervalEXT)(int);

static void* getProc(const char* name) {
    void* p = (void*)wglGetProcAddress(name);
    if (p == nullptr || p == (void*)0x1 || p == (void*)0x2 || p == (void*)0x3 || p == (void*)-1) {
        static HMODULE lib = LoadLibraryA("opengl32.dll");
        p = (void*)GetProcAddress(lib, name);
    }
    return p;
}

static void setBasicPixelFormat(HDC dc) {
    PIXELFORMATDESCRIPTOR pfd = {};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    int pf = ChoosePixelFormat(dc, &pfd);
    SetPixelFormat(dc, pf, &pfd);
}

bool createGLContext(HWND hwnd, HDC& dc, HGLRC& rc, char* err, int errLen) {
    // 1) a throw-away window + legacy context, only used to fetch the WGL extension functions
    HWND dummy = CreateWindowA("STATIC", "", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleA(nullptr), nullptr);
    HDC ddc = GetDC(dummy);
    setBasicPixelFormat(ddc);
    HGLRC tmp = wglCreateContext(ddc);
    if (!tmp || !wglMakeCurrent(ddc, tmp)) { snprintf(err, errLen, "Could not create a basic OpenGL context."); return false; }
    auto wglCreateContextAttribsARB = (PFN_wglCreateContextAttribsARB)wglGetProcAddress("wglCreateContextAttribsARB");
    auto wglChoosePixelFormatARB = (PFN_wglChoosePixelFormatARB)wglGetProcAddress("wglChoosePixelFormatARB");

    // 2) pick the real pixel format (try 4x MSAA first)
    dc = GetDC(hwnd);
    int pf = 0; UINT num = 0;
    if (wglChoosePixelFormatARB) {
        int attrs[] = {WGL_DRAW_TO_WINDOW_ARB, 1, WGL_SUPPORT_OPENGL_ARB, 1, WGL_DOUBLE_BUFFER_ARB, 1,
                       WGL_PIXEL_TYPE_ARB, WGL_TYPE_RGBA_ARB, WGL_COLOR_BITS_ARB, 32, WGL_DEPTH_BITS_ARB, 24,
                       WGL_STENCIL_BITS_ARB, 8, WGL_SAMPLE_BUFFERS_ARB, 1, WGL_SAMPLES_ARB, 4, 0};
        if (!wglChoosePixelFormatARB(dc, attrs, nullptr, 1, &pf, &num) || num == 0) pf = 0;
    }
    if (pf) {
        PIXELFORMATDESCRIPTOR pfd = {};
        DescribePixelFormat(dc, pf, sizeof(pfd), &pfd);
        SetPixelFormat(dc, pf, &pfd);
    } else {
        setBasicPixelFormat(dc);
    }

    // 3) the OpenGL 3.3 core profile context
    if (!wglCreateContextAttribsARB) { snprintf(err, errLen, "WGL_ARB_create_context is not supported by this driver."); return false; }
    int ctxAttrs[] = {WGL_CONTEXT_MAJOR_VERSION_ARB, 3, WGL_CONTEXT_MINOR_VERSION_ARB, 3,
                      WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB, 0};
    rc = wglCreateContextAttribsARB(dc, nullptr, ctxAttrs);
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(tmp);
    ReleaseDC(dummy, ddc);
    DestroyWindow(dummy);
    if (!rc || !wglMakeCurrent(dc, rc)) { snprintf(err, errLen, "This GPU/driver does not support OpenGL 3.3 core profile."); return false; }

    bool ok = true;
#define GLX_LOAD(ret, name, args) name = (PFN_##name)getProc(#name); if (!name) { snprintf(err, errLen, "Missing GL function: %s", #name); ok = false; }
    GL_FUNCS(GLX_LOAD)
#undef GLX_LOAD
    if (auto swap = (PFN_wglSwapIntervalEXT)wglGetProcAddress("wglSwapIntervalEXT")) swap(1);
    return ok;
}
