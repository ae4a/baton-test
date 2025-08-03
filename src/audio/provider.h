#include <memory>
#include <string>

#ifndef __audio_provider_h_
#define __audio_provider_h_

namespace audio {
  class provider {
  public:
    // Constructures
    provider() = default;
    virtual ~provider() = default;

    // Other functions
    virtual std::string test(void) const = 0;
  };

  class provider_factory {
  public:
    static std::unique_ptr<provider> create(void);
  };

} // namespace audio

#endif // __audio_provider_h_
