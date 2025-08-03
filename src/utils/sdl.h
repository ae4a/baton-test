#include <SDL2/SDL.h>
#include "fmt/base.h"
#include <stdexcept>

#ifndef __utils_sdl_h_
#define __utils_sdl_h_

// Temp file - bad solution - TODO remove
// Provides functionality for sdl initialization

#include <atomic>
namespace sdl_initer {
  static std::atomic_bool isInited {false};

  class sdl_initer {
  public:
    sdl_initer(void) {
      if (isInited.exchange(true)) {
        return;
      }

      if (SDL_Init(SDL_INIT_AUDIO) < 0) {
        throw std::runtime_error(fmt::format("sdl init {}", SDL_GetError()));
      }
    }     
  
  };
}

#endif // __utils_sdl_h_
