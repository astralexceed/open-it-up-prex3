// Chooses the OpenGL headers of each platform.

#pragma once

// The same OpenGL ES 2 subset works on every platform; only the headers differ.
#if defined(__EMSCRIPTEN__)
#include <GLES2/gl2.h>
namespace piu {
inline bool gl_framebuffers_available() { return true; }
}  // namespace piu
#elif defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
// The CRT mode draws into a texture. macOS's OpenGL 2.1 has always had it as an extension.
#define glBindFramebuffer glBindFramebufferEXT
#define glBindRenderbuffer glBindRenderbufferEXT
#define glCheckFramebufferStatus glCheckFramebufferStatusEXT
#define glFramebufferRenderbuffer glFramebufferRenderbufferEXT
#define glFramebufferTexture2D glFramebufferTexture2DEXT
#define glGenFramebuffers glGenFramebuffersEXT
#define glGenRenderbuffers glGenRenderbuffersEXT
#define glRenderbufferStorage glRenderbufferStorageEXT
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER GL_FRAMEBUFFER_EXT
#define GL_RENDERBUFFER GL_RENDERBUFFER_EXT
#define GL_COLOR_ATTACHMENT0 GL_COLOR_ATTACHMENT0_EXT
#define GL_DEPTH_ATTACHMENT GL_DEPTH_ATTACHMENT_EXT
#define GL_FRAMEBUFFER_COMPLETE GL_FRAMEBUFFER_COMPLETE_EXT
#endif
#ifndef GL_DEPTH_COMPONENT16
#define GL_DEPTH_COMPONENT16 0x81A5
#endif
namespace piu {
inline bool gl_framebuffers_available() { return true; }
}  // namespace piu
#elif defined(_WIN32)
#include <SDL_opengl.h>
#define PIU_GL_FUNCTIONS(X)                                  \
  X(PFNGLATTACHSHADERPROC, glAttachShader)                   \
  X(PFNGLBINDBUFFERPROC, glBindBuffer)                       \
  X(PFNGLBUFFERDATAPROC, glBufferData)                       \
  X(PFNGLCOMPILESHADERPROC, glCompileShader)                 \
  X(PFNGLCREATEPROGRAMPROC, glCreateProgram)                 \
  X(PFNGLCREATESHADERPROC, glCreateShader)                   \
  X(PFNGLDELETESHADERPROC, glDeleteShader)                   \
  X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, glDisableVertexAttribArray) \
  X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray)   \
  X(PFNGLGENBUFFERSPROC, glGenBuffers)                       \
  X(PFNGLGETATTRIBLOCATIONPROC, glGetAttribLocation)         \
  X(PFNGLGETPROGRAMIVPROC, glGetProgramiv)                   \
  X(PFNGLGETSHADERIVPROC, glGetShaderiv)                     \
  X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation)       \
  X(PFNGLLINKPROGRAMPROC, glLinkProgram)                     \
  X(PFNGLSHADERSOURCEPROC, glShaderSource)                   \
  X(PFNGLUNIFORM1FPROC, glUniform1f)                         \
  X(PFNGLUNIFORM4FPROC, glUniform4f)                         \
  X(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv)           \
  X(PFNGLUSEPROGRAMPROC, glUseProgram)                       \
  X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer)
#define PIU_DECLARE(type, name) extern type piu_##name;
// Only the CRT mode needs these; without them it draws as 4:3.
#define PIU_GL_OPTIONAL_FUNCTIONS(X)                                \
  X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer)                    \
  X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer)                  \
  X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus)      \
  X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer)    \
  X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D)          \
  X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers)                    \
  X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers)                  \
  X(PFNGLRENDERBUFFERSTORAGEPROC, glRenderbufferStorage)            \
  X(PFNGLUNIFORM2FPROC, glUniform2f)
PIU_GL_FUNCTIONS(PIU_DECLARE)
PIU_GL_OPTIONAL_FUNCTIONS(PIU_DECLARE)
#undef PIU_DECLARE
#define glAttachShader piu_glAttachShader
#define glBindBuffer piu_glBindBuffer
#define glBufferData piu_glBufferData
#define glCompileShader piu_glCompileShader
#define glCreateProgram piu_glCreateProgram
#define glCreateShader piu_glCreateShader
#define glDeleteShader piu_glDeleteShader
#define glDisableVertexAttribArray piu_glDisableVertexAttribArray
#define glEnableVertexAttribArray piu_glEnableVertexAttribArray
#define glGenBuffers piu_glGenBuffers
#define glGetAttribLocation piu_glGetAttribLocation
#define glGetProgramiv piu_glGetProgramiv
#define glGetShaderiv piu_glGetShaderiv
#define glGetUniformLocation piu_glGetUniformLocation
#define glLinkProgram piu_glLinkProgram
#define glShaderSource piu_glShaderSource
#define glUniform1f piu_glUniform1f
#define glUniform4f piu_glUniform4f
#define glUniformMatrix4fv piu_glUniformMatrix4fv
#define glUseProgram piu_glUseProgram
#define glVertexAttribPointer piu_glVertexAttribPointer
#define glBindFramebuffer piu_glBindFramebuffer
#define glBindRenderbuffer piu_glBindRenderbuffer
#define glCheckFramebufferStatus piu_glCheckFramebufferStatus
#define glFramebufferRenderbuffer piu_glFramebufferRenderbuffer
#define glFramebufferTexture2D piu_glFramebufferTexture2D
#define glGenFramebuffers piu_glGenFramebuffers
#define glGenRenderbuffers piu_glGenRenderbuffers
#define glRenderbufferStorage piu_glRenderbufferStorage
#define glUniform2f piu_glUniform2f
namespace piu {
// Looks up the OpenGL functions; call it once the context exists.
bool load_gl_functions();
// Whether the CRT mode can draw into a texture.
bool gl_framebuffers_available();
}  // namespace piu
#else
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>
namespace piu {
inline bool gl_framebuffers_available() { return true; }
}  // namespace piu
#endif
