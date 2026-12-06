#include <Kotonoha/core/Log.hpp>
#include <Kotonoha/core/OpenGL.hpp>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#if !defined(__ANDROID__) && !defined(ANDROID) &&                              \
    !(defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)

#define GL_LOAD_FUNC(type, name) name = (type)SDL_GL_GetProcAddress(#name)
#define GL_LOAD_FUNC_EXT(type, name)                                           \
  name = (type)SDL_GL_GetProcAddress(#name);                                   \
  if (name == NULL) {                                                          \
    name = (type)SDL_GL_GetProcAddress(#name "EXT");                           \
  }

PFNGLCREATESHADERPROC glCreateShader = NULL;
PFNGLSHADERSOURCEPROC glShaderSource = NULL;
PFNGLCOMPILESHADERPROC glCompileShader = NULL;
PFNGLGETSHADERIVPROC glGetShaderiv = NULL;
PFNGLGETSHADERINFOLOGPROC glGetShaderInfoLog = NULL;
PFNGLDELETESHADERPROC glDeleteShader = NULL;
PFNGLCREATEPROGRAMPROC glCreateProgram = NULL;
PFNGLDELETEPROGRAMPROC glDeleteProgram = NULL;
PFNGLATTACHSHADERPROC glAttachShader = NULL;
PFNGLLINKPROGRAMPROC glLinkProgram = NULL;
PFNGLGETPROGRAMIVPROC glGetProgramiv = NULL;
PFNGLGETPROGRAMINFOLOGPROC glGetProgramInfoLog = NULL;
PFNGLGETUNIFORMLOCATIONPROC glGetUniformLocation = NULL;
PFNGLGETATTRIBLOCATIONPROC glGetAttribLocation = NULL;
PFNGLGETVERTEXATTRIBIVPROC glGetVertexAttribiv = NULL;
PFNGLGETVERTEXATTRIBPOINTERVPROC glGetVertexAttribPointerv = NULL;
PFNGLACTIVETEXTUREPROC kotonoha_glActiveTexture = NULL;
PFNGLUSEPROGRAMPROC glUseProgram = NULL;
PFNGLUNIFORM1IPROC glUniform1i = NULL;
PFNGLUNIFORM2FPROC glUniform2f = NULL;
PFNGLENABLEVERTEXATTRIBARRAYPROC glEnableVertexAttribArray = NULL;
PFNGLVERTEXATTRIBPOINTERPROC glVertexAttribPointer = NULL;
PFNGLDISABLEVERTEXATTRIBARRAYPROC glDisableVertexAttribArray = NULL;
PFNGLGENBUFFERSPROC glGenBuffers = NULL;
PFNGLBINDBUFFERPROC glBindBuffer = NULL;
PFNGLBUFFERDATAPROC glBufferData = NULL;
PFNGLDELETEBUFFERSPROC glDeleteBuffers = NULL;
PFNGLGENFRAMEBUFFERSPROC glGenFramebuffers = NULL;
PFNGLBINDFRAMEBUFFERPROC glBindFramebuffer = NULL;
PFNGLFRAMEBUFFERTEXTURE2DPROC glFramebufferTexture2D = NULL;
PFNGLCHECKFRAMEBUFFERSTATUSPROC glCheckFramebufferStatus = NULL;
PFNGLDELETEFRAMEBUFFERSPROC glDeleteFramebuffers = NULL;

static bool g_glLoaded = false;

void KotonohaOpenGLReset(void) {
  g_glLoaded = false;
  glCreateShader = NULL;
  glShaderSource = NULL;
  glCompileShader = NULL;
  glGetShaderiv = NULL;
  glGetShaderInfoLog = NULL;
  glDeleteShader = NULL;
  glCreateProgram = NULL;
  glDeleteProgram = NULL;
  glAttachShader = NULL;
  glLinkProgram = NULL;
  glGetProgramiv = NULL;
  glGetProgramInfoLog = NULL;
  glGetUniformLocation = NULL;
  glGetAttribLocation = NULL;
  glGetVertexAttribiv = NULL;
  glGetVertexAttribPointerv = NULL;
  kotonoha_glActiveTexture = NULL;
  glUseProgram = NULL;
  glUniform1i = NULL;
  glUniform2f = NULL;
  glEnableVertexAttribArray = NULL;
  glVertexAttribPointer = NULL;
  glDisableVertexAttribArray = NULL;
  glGenBuffers = NULL;
  glBindBuffer = NULL;
  glBufferData = NULL;
  glDeleteBuffers = NULL;
  glGenFramebuffers = NULL;
  glBindFramebuffer = NULL;
  glFramebufferTexture2D = NULL;
  glCheckFramebufferStatus = NULL;
  glDeleteFramebuffers = NULL;
}

bool KotonohaOpenGLIsLoaded(void) { return g_glLoaded; }

bool KotonohaOpenGLInit(void) {
  KotonohaOpenGLReset();
  if (SDL_GL_GetCurrentContext() == NULL) {
    SDL_LogError(Kotonoha::LogUpscaler,
                 "OpenGL init failed: no current SDL OpenGL context");
    return false;
  }

  GL_LOAD_FUNC(PFNGLCREATESHADERPROC, glCreateShader);
  GL_LOAD_FUNC(PFNGLSHADERSOURCEPROC, glShaderSource);
  GL_LOAD_FUNC(PFNGLCOMPILESHADERPROC, glCompileShader);
  GL_LOAD_FUNC(PFNGLGETSHADERIVPROC, glGetShaderiv);
  GL_LOAD_FUNC(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog);
  GL_LOAD_FUNC(PFNGLDELETESHADERPROC, glDeleteShader);
  GL_LOAD_FUNC(PFNGLCREATEPROGRAMPROC, glCreateProgram);
  GL_LOAD_FUNC(PFNGLDELETEPROGRAMPROC, glDeleteProgram);
  GL_LOAD_FUNC(PFNGLATTACHSHADERPROC, glAttachShader);
  GL_LOAD_FUNC(PFNGLLINKPROGRAMPROC, glLinkProgram);
  GL_LOAD_FUNC(PFNGLGETPROGRAMIVPROC, glGetProgramiv);
  GL_LOAD_FUNC(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog);
  GL_LOAD_FUNC(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation);
  GL_LOAD_FUNC(PFNGLGETATTRIBLOCATIONPROC, glGetAttribLocation);
  GL_LOAD_FUNC(PFNGLGETVERTEXATTRIBIVPROC, glGetVertexAttribiv);
  GL_LOAD_FUNC(PFNGLGETVERTEXATTRIBPOINTERVPROC, glGetVertexAttribPointerv);
  kotonoha_glActiveTexture =
      (PFNGLACTIVETEXTUREPROC)SDL_GL_GetProcAddress("glActiveTexture");
  GL_LOAD_FUNC(PFNGLUSEPROGRAMPROC, glUseProgram);
  GL_LOAD_FUNC(PFNGLUNIFORM1IPROC, glUniform1i);
  GL_LOAD_FUNC(PFNGLUNIFORM2FPROC, glUniform2f);
  GL_LOAD_FUNC(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray);
  GL_LOAD_FUNC(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer);
  GL_LOAD_FUNC(PFNGLDISABLEVERTEXATTRIBARRAYPROC, glDisableVertexAttribArray);
  GL_LOAD_FUNC(PFNGLGENBUFFERSPROC, glGenBuffers);
  GL_LOAD_FUNC(PFNGLBINDBUFFERPROC, glBindBuffer);
  GL_LOAD_FUNC(PFNGLBUFFERDATAPROC, glBufferData);
  GL_LOAD_FUNC(PFNGLDELETEBUFFERSPROC, glDeleteBuffers);
  GL_LOAD_FUNC_EXT(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers);
  GL_LOAD_FUNC_EXT(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer);
  GL_LOAD_FUNC_EXT(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D);
  GL_LOAD_FUNC_EXT(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus);
  GL_LOAD_FUNC_EXT(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers);

  if (!glCreateShader || !glShaderSource || !glCompileShader ||
      !glGetShaderiv || !glGetShaderInfoLog || !glDeleteShader ||
      !glCreateProgram || !glDeleteProgram || !glAttachShader ||
      !glLinkProgram || !glGetProgramiv || !glGetProgramInfoLog ||
      !glGetUniformLocation || !glGetAttribLocation || !glUseProgram ||
      !glGetVertexAttribiv || !glGetVertexAttribPointerv ||
      !kotonoha_glActiveTexture || !glUniform1i || !glUniform2f ||
      !glEnableVertexAttribArray || !glVertexAttribPointer ||
      !glDisableVertexAttribArray || !glGenBuffers || !glBindBuffer ||
      !glBufferData || !glDeleteBuffers || !glGenFramebuffers ||
      !glBindFramebuffer || !glFramebufferTexture2D ||
      !glCheckFramebufferStatus || !glDeleteFramebuffers) {
    SDL_LogError(Kotonoha::LogUpscaler,
                 "OpenGL init failed: one or more required GL functions are "
                 "unavailable");
    KotonohaOpenGLReset();
    return false;
  }

  g_glLoaded = true;
  return true;
}

bool KotonohaOpenGLQueryDeviceInfo(char *rendererName, int rendererNameSize,
                                   char *vendorName, int vendorNameSize,
                                   unsigned long long *totalVramKiB) {
  if (rendererName && rendererNameSize > 0)
    rendererName[0] = '\0';
  if (vendorName && vendorNameSize > 0)
    vendorName[0] = '\0';
  if (totalVramKiB)
    *totalVramKiB = 0;
  if (SDL_GL_GetCurrentContext() == NULL)
    return false;

  // MinGW's SDL_opengl.h does not expose these typedefs. Win32 uses __stdcall
  // for OpenGL entry points, so preserve that convention on 32-bit Windows;
  // every other supported target uses the platform default.
#if defined(_WIN32) && !defined(_WIN64)
#define KOTONOHA_GLAPI __stdcall
#else
#define KOTONOHA_GLAPI
#endif
  using GlGetStringFn = const unsigned char *(KOTONOHA_GLAPI *)(unsigned int);
  using GlGetIntegervFn = void(KOTONOHA_GLAPI *)(unsigned int, int *);
  auto getString = reinterpret_cast<GlGetStringFn>(
      SDL_GL_GetProcAddress("glGetString"));
  auto getIntegerv = reinterpret_cast<GlGetIntegervFn>(
      SDL_GL_GetProcAddress("glGetIntegerv"));
  if (!getString || !getIntegerv)
    return false;

  constexpr GLenum GlRenderer = 0x1F01; // GL_RENDERER
  constexpr GLenum GlVendor = 0x1F00;   // GL_VENDOR
  constexpr GLenum GlNvxTotalVram = 0x9048; // GL_GPU_MEM_INFO_TOTAL_AVAILABLE_MEM_NVX

  const char *renderer =
      reinterpret_cast<const char *>(getString(GlRenderer));
  const char *vendor = reinterpret_cast<const char *>(getString(GlVendor));
  if (renderer && rendererName && rendererNameSize > 0)
    SDL_strlcpy(rendererName, renderer,
                static_cast<std::size_t>(rendererNameSize));
  if (vendor && vendorName && vendorNameSize > 0)
    SDL_strlcpy(vendorName, vendor, static_cast<std::size_t>(vendorNameSize));

  // Querying an unsupported enum leaves GL_INVALID_ENUM in the shared
  // renderer context, so only read VRAM when the driver advertises it.
  constexpr GLenum GlExtensions = 0x1F03; // GL_EXTENSIONS
  const char *extensions =
      reinterpret_cast<const char *>(getString(GlExtensions));
  GLint kib = 0;
  if (extensions && SDL_strstr(extensions, "GL_NVX_gpu_memory_info")) {
    getIntegerv(GlNvxTotalVram, &kib);
    if (kib > 0 && totalVramKiB)
      *totalVramKiB = static_cast<unsigned long long>(kib);
  }
  return (renderer && *renderer) || (vendor && *vendor) || kib > 0;
}
#undef KOTONOHA_GLAPI

#undef GL_LOAD_FUNC
#undef GL_LOAD_FUNC_EXT

#else

static bool g_glLoaded = false;

void KotonohaOpenGLReset(void) { g_glLoaded = false; }

bool KotonohaOpenGLIsLoaded(void) { return g_glLoaded; }

bool KotonohaOpenGLInit(void) {
  g_glLoaded = true;
  return true;
}

bool KotonohaOpenGLQueryDeviceInfo(char *, int, char *, int,
                                   unsigned long long *) {
  return false;
}

#endif
