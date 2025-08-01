#include <string>

#ifndef __audio_provider_h_
#define __audio_provider_h_

namespace audio {
  class provider {
  public:
    // Constructures
    provider()          = default;
    virtual ~provider() = default;

    provider(const provider & other) = delete;

    // Other functions

    virtual std::string Test(void) const = 0;
  };

  provider * CreateProvider(void);

} // namespace audio

#endif // __audio_provider_h_
