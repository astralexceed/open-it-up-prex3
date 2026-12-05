// Windows only offers OpenGL 1.1 directly, so the rest is looked up once the context exists.

#include <SDL.h>

#include "render/gl.h"

#define PIU_DEFINE(type, name) type piu_##name = nullptr;
PIU_GL_FUNCTIONS(PIU_DEFINE)
PIU_GL_OPTIONAL_FUNCTIONS(PIU_DEFINE)

namespace piu {
namespace {
bool framebuffers = false;
}  // namespace

bool load_gl_functions() {
  bool ok = true;
#define PIU_LOAD(type, name)                                   \
  piu_##name = reinterpret_cast<type>(SDL_GL_GetProcAddress(#name)); \
  ok = ok && piu_##name != nullptr;
  PIU_GL_FUNCTIONS(PIU_LOAD)
  bool optional = true;
#define PIU_LOAD_OPTIONAL(type, name)                                \
  piu_##name = reinterpret_cast<type>(SDL_GL_GetProcAddress(#name)); \
  optional = optional && piu_##name != nullptr;
  PIU_GL_OPTIONAL_FUNCTIONS(PIU_LOAD_OPTIONAL)
  framebuffers = optional;
  return ok;
}

bool gl_framebuffers_available() { return framebuffers; }

}  // namespace piu
