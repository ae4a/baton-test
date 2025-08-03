#include <memory>
#include <string>

#include "provider.h"
#include "../utils/sdl.h"

// Platform dependent audio provider implementation
class sdl_audio_provider : public audio::provider {
public:
  sdl_audio_provider(void) = default;

  ~sdl_audio_provider() = default;

  std::string test(void) const override {
    return "YUSDFJS";

  }
};

std::unique_ptr<audio::provider> audio::provider_factory::create(void) {
  return std::make_unique<sdl_audio_provider>();
}
