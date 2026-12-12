// Creates the OpenGL 3.3 context and loads the OpenGL functions declared in gl_loader.h.
#include "gl_loader.h"
#include <cstdio>

// ------------------------------------------------------------------ the function variables
// (they start empty and are filled in by loadAllFunctions)
PFN_glGenBuffers glGenBuffers = nullptr;
PFN_glDeleteBuffers glDeleteBuffers = nullptr;
PFN_glBindBuffer glBindBuffer = nullptr;
PFN_glBufferData glBufferData = nullptr;
PFN_glBufferSubData glBufferSubData = nullptr;

PFN_glGenVertexArrays glGenVertexArrays = nullptr;
PFN_glDeleteVertexArrays glDeleteVertexArrays = nullptr;
PFN_glBindVertexArray glBindVertexArray = nullptr;
PFN_glEnableVertexAttribArray glEnableVertexAttribArray = nullptr;
PFN_glVertexAttribPointer glVertexAttribPointer = nullptr;

PFN_glCreateShader glCreateShader = nullptr;
PFN_glDeleteShader glDeleteShader = nullptr;
PFN_glShaderSource glShaderSource = nullptr;
PFN_glCompileShader glCompileShader = nullptr;
PFN_glGetShaderiv glGetShaderiv = nullptr;
PFN_glGetShaderInfoLog glGetShaderInfoLog = nullptr;
PFN_glCreateProgram glCreateProgram = nullptr;
PFN_glDeleteProgram glDeleteProgram = nullptr;
PFN_glAttachShader glAttachShader = nullptr;
PFN_glLinkProgram glLinkProgram = nullptr;
PFN_glGetProgramiv glGetProgramiv = nullptr;
PFN_glGetProgramInfoLog glGetProgramInfoLog = nullptr;
PFN_glUseProgram glUseProgram = nullptr;

PFN_glGetUniformLocation glGetUniformLocation = nullptr;
PFN_glUniform1i glUniform1i = nullptr;
PFN_glUniform1f glUniform1f = nullptr;
PFN_glUniform2f glUniform2f = nullptr;
PFN_glUniform3f glUniform3f = nullptr;
PFN_glUniformMatrix4fv glUniformMatrix4fv = nullptr;

PFN_glActiveTexture glActiveTexture = nullptr;
PFN_glGenerateMipmap glGenerateMipmap = nullptr;

// ------------------------------------------------------------------ WGL extension constants
// WGL is the Windows part of OpenGL. These values come from the WGL_ARB_create_context and
// WGL_ARB_pixel_format extensions.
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

typedef HGLRC (WINAPI* PFN_wglCreateContextAttribsARB)(HDC, HGLRC, const int*);
typedef BOOL (WINAPI* PFN_wglChoosePixelFormatARB)(HDC, const int*, const FLOAT*, UINT, int*, UINT*);
typedef BOOL (WINAPI* PFN_wglSwapIntervalEXT)(int);

// ------------------------------------------------------------------ loading functions

// Looks up an OpenGL function by name. New functions come from the driver (wglGetProcAddress);
// old OpenGL 1.1 ones come from opengl32.dll. Some drivers return 1, 2, 3 or -1 instead of
// nullptr when a function is missing, so we treat those values as "not found" too.
static void* findFunction(const char* name) {
    void* function = (void*)wglGetProcAddress(name);

    bool notFound = function == nullptr || function == (void*)0x1 || function == (void*)0x2 ||
                    function == (void*)0x3 || function == (void*)-1;
    if (notFound) {
        static HMODULE openglDll = LoadLibraryA("opengl32.dll");
        function = (void*)GetProcAddress(openglDll, name);
    }
    return function;
}

// Used while loading: remembers whether every function was found.
static bool allFunctionsFound;
static char* errorMessage;
static int errorMessageSize;

static void* loadFunction(const char* name) {
    void* function = findFunction(name);
    if (function == nullptr) {
        snprintf(errorMessage, errorMessageSize, "Missing GL function: %s", name);
        allFunctionsFound = false;
    }
    return function;
}

static bool loadAllFunctions(char* err, int errLen) {
    allFunctionsFound = true;
    errorMessage = err;
    errorMessageSize = errLen;

    glGenBuffers = (PFN_glGenBuffers)loadFunction("glGenBuffers");
    glDeleteBuffers = (PFN_glDeleteBuffers)loadFunction("glDeleteBuffers");
    glBindBuffer = (PFN_glBindBuffer)loadFunction("glBindBuffer");
    glBufferData = (PFN_glBufferData)loadFunction("glBufferData");
    glBufferSubData = (PFN_glBufferSubData)loadFunction("glBufferSubData");

    glGenVertexArrays = (PFN_glGenVertexArrays)loadFunction("glGenVertexArrays");
    glDeleteVertexArrays = (PFN_glDeleteVertexArrays)loadFunction("glDeleteVertexArrays");
    glBindVertexArray = (PFN_glBindVertexArray)loadFunction("glBindVertexArray");
    glEnableVertexAttribArray = (PFN_glEnableVertexAttribArray)loadFunction("glEnableVertexAttribArray");
    glVertexAttribPointer = (PFN_glVertexAttribPointer)loadFunction("glVertexAttribPointer");

    glCreateShader = (PFN_glCreateShader)loadFunction("glCreateShader");
    glDeleteShader = (PFN_glDeleteShader)loadFunction("glDeleteShader");
    glShaderSource = (PFN_glShaderSource)loadFunction("glShaderSource");
    glCompileShader = (PFN_glCompileShader)loadFunction("glCompileShader");
    glGetShaderiv = (PFN_glGetShaderiv)loadFunction("glGetShaderiv");
    glGetShaderInfoLog = (PFN_glGetShaderInfoLog)loadFunction("glGetShaderInfoLog");
    glCreateProgram = (PFN_glCreateProgram)loadFunction("glCreateProgram");
    glDeleteProgram = (PFN_glDeleteProgram)loadFunction("glDeleteProgram");
    glAttachShader = (PFN_glAttachShader)loadFunction("glAttachShader");
    glLinkProgram = (PFN_glLinkProgram)loadFunction("glLinkProgram");
    glGetProgramiv = (PFN_glGetProgramiv)loadFunction("glGetProgramiv");
    glGetProgramInfoLog = (PFN_glGetProgramInfoLog)loadFunction("glGetProgramInfoLog");
    glUseProgram = (PFN_glUseProgram)loadFunction("glUseProgram");

    glGetUniformLocation = (PFN_glGetUniformLocation)loadFunction("glGetUniformLocation");
    glUniform1i = (PFN_glUniform1i)loadFunction("glUniform1i");
    glUniform1f = (PFN_glUniform1f)loadFunction("glUniform1f");
    glUniform2f = (PFN_glUniform2f)loadFunction("glUniform2f");
    glUniform3f = (PFN_glUniform3f)loadFunction("glUniform3f");
    glUniformMatrix4fv = (PFN_glUniformMatrix4fv)loadFunction("glUniformMatrix4fv");

    glActiveTexture = (PFN_glActiveTexture)loadFunction("glActiveTexture");
    glGenerateMipmap = (PFN_glGenerateMipmap)loadFunction("glGenerateMipmap");

    return allFunctionsFound;
}

// ------------------------------------------------------------------ creating the context

// Picks a simple pixel format: 32-bit colour, 24-bit depth buffer, double buffering.
static void setBasicPixelFormat(HDC dc) {
    PIXELFORMATDESCRIPTOR format = {};
    format.nSize = sizeof(format);
    format.nVersion = 1;
    format.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    format.iPixelType = PFD_TYPE_RGBA;
    format.cColorBits = 32;
    format.cDepthBits = 24;
    format.cStencilBits = 8;
    int formatNumber = ChoosePixelFormat(dc, &format);
    SetPixelFormat(dc, formatNumber, &format);
}

bool createGLContext(HWND hwnd, HDC& dc, HGLRC& rc, char* err, int errLen) {
    // Step 1: Windows can only give us the functions for creating a modern context once some
    //         OpenGL context exists. So we make a temporary hidden window with an old-style
    //         context just to fetch those functions.
    HWND tempWindow = CreateWindowA("STATIC", "", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleA(nullptr), nullptr);
    HDC tempDC = GetDC(tempWindow);
    setBasicPixelFormat(tempDC);
    HGLRC tempContext = wglCreateContext(tempDC);
    if (!tempContext || !wglMakeCurrent(tempDC, tempContext)) {
        snprintf(err, errLen, "Could not create a basic OpenGL context.");
        return false;
    }
    PFN_wglCreateContextAttribsARB wglCreateContextAttribsARB =
        (PFN_wglCreateContextAttribsARB)wglGetProcAddress("wglCreateContextAttribsARB");
    PFN_wglChoosePixelFormatARB wglChoosePixelFormatARB =
        (PFN_wglChoosePixelFormatARB)wglGetProcAddress("wglChoosePixelFormatARB");

    // Step 2: choose the pixel format of the real window, asking for 4x anti-aliasing first.
    dc = GetDC(hwnd);
    int formatNumber = 0;
    UINT formatsFound = 0;
    if (wglChoosePixelFormatARB) {
        int wanted[] = {
            WGL_DRAW_TO_WINDOW_ARB, 1,
            WGL_SUPPORT_OPENGL_ARB, 1,
            WGL_DOUBLE_BUFFER_ARB, 1,
            WGL_PIXEL_TYPE_ARB, WGL_TYPE_RGBA_ARB,
            WGL_COLOR_BITS_ARB, 32,
            WGL_DEPTH_BITS_ARB, 24,
            WGL_STENCIL_BITS_ARB, 8,
            WGL_SAMPLE_BUFFERS_ARB, 1,
            WGL_SAMPLES_ARB, 4,          // 4x anti-aliasing
            0,                           // end of the list
        };
        bool ok = wglChoosePixelFormatARB(dc, wanted, nullptr, 1, &formatNumber, &formatsFound);
        if (!ok || formatsFound == 0) formatNumber = 0;
    }
    if (formatNumber != 0) {
        PIXELFORMATDESCRIPTOR format = {};
        DescribePixelFormat(dc, formatNumber, sizeof(format), &format);
        SetPixelFormat(dc, formatNumber, &format);
    } else {
        setBasicPixelFormat(dc);   // no anti-aliasing available
    }

    // Step 3: create the real OpenGL 3.3 core profile context and delete the temporary one.
    if (!wglCreateContextAttribsARB) {
        snprintf(err, errLen, "WGL_ARB_create_context is not supported by this driver.");
        return false;
    }
    int contextSettings[] = {
        WGL_CONTEXT_MAJOR_VERSION_ARB, 3,
        WGL_CONTEXT_MINOR_VERSION_ARB, 3,
        WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
        0,
    };
    rc = wglCreateContextAttribsARB(dc, nullptr, contextSettings);

    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(tempContext);
    ReleaseDC(tempWindow, tempDC);
    DestroyWindow(tempWindow);

    if (!rc || !wglMakeCurrent(dc, rc)) {
        snprintf(err, errLen, "This GPU/driver does not support OpenGL 3.3 core profile.");
        return false;
    }

    // Step 4: load all the OpenGL functions we use.
    bool ok = loadAllFunctions(err, errLen);

    // turn on V-sync (wait for the screen refresh) if the driver allows it
    PFN_wglSwapIntervalEXT wglSwapIntervalEXT = (PFN_wglSwapIntervalEXT)wglGetProcAddress("wglSwapIntervalEXT");
    if (wglSwapIntervalEXT) wglSwapIntervalEXT(1);

    return ok;
}
