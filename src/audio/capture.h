#include <atomic>
#include <cstdio>
#include <cstring>
#include <format>
#include <mutex>
#include <stdexcept>
#include <vector>

#include "utils/spinlock.h"
#include <fmt/base.h>
#include <pocketsphinx/prim_type.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_audio.h>
#include <SDL2/SDL_error.h>
#include <SDL2/SDL_hints.h>
#include <SDL2/SDL_stdinc.h>
#include <spdlog/spdlog.h>
#include <sys/types.h>

#ifndef __audio_capture_h_
#define __audio_capture_h_

// Audio capture using SDL2 audio
// Generally got from whisper example

namespace audio {
  // Captures audio via SDL2 callback
  class async_capture {
  private:
    SDL_AudioDeviceID inputDeviceId {0}; // Id of capturing audio device

    size_t bufSize {0};    // Default audio buffer size in ms
    size_t sampleRate {0}; // Samples per second

    // Mutex flags
    std::atomic_bool        isRunning;
    mutable async::spinlock mutex;

    // Buffer
    std::vector<float> buf;
    size_t             bufPos {0}, bufLen {0};

  public:
    // Default constructor
    // bufSize is later use in get function
    async_capture(size_t bufSize) : bufSize(bufSize) {
      isRunning.store(false, std::memory_order_release);
    }

    ~async_capture() {
      spdlog::debug("close audio device");
      if (!inputDeviceId) {
        SDL_CloseAudioDevice(inputDeviceId);
      }
    }

    // Inits SDL, setups callback
    void init(size_t newSampleRate, size_t captureDeviceId = -1) {
      SDL_LogSetPriority(SDL_LOG_CATEGORY_APPLICATION, SDL_LOG_PRIORITY_INFO);

      // SDL init
      if (SDL_Init(SDL_INIT_AUDIO) < 0) {
        throw std::runtime_error(std::format("sdl init {}", SDL_GetError()));
      }
      spdlog::info("SDL inited");

      // Set resampling quality/speed to medium
      SDL_SetHintWithPriority(
          SDL_HINT_AUDIO_RESAMPLING_MODE, "medium", SDL_HINT_OVERRIDE);

      // List audio devices that can capture audio
      {
        size_t devicesN = SDL_GetNumAudioDevices(SDL_TRUE);
        spdlog::debug("Available capture devices:");
        for (size_t i = 0; i < devicesN; i++) {
          spdlog::debug(std::format(
              " - device #{}: {}", i, SDL_GetAudioDeviceName(i, SDL_TRUE)));
        }
      }

      // Filling in specification for device
      SDL_AudioSpec specRequested, specOptained;
      SDL_zero(specRequested);
      SDL_zero(specOptained);

      spdlog::debug(std::format("requested sample rate: {}", newSampleRate));
      specRequested.freq     = newSampleRate;
      specRequested.format   = AUDIO_F32; // Data is array of floats
      specRequested.channels = 1;
      specRequested.samples  = 1'024;
      specRequested.userdata = this;
      specRequested.callback = [](void * userdata, uint8_t * stream, int size) {
        ((async_capture *)userdata)->callback(stream, size);
      };

      // Get name if it is specific
      const char * deviceName = nullptr;
      if (captureDeviceId >= 0) { // Open specific device
        deviceName = SDL_GetAudioDeviceName(captureDeviceId, SDL_TRUE);
      }

      // Open device capture
      inputDeviceId = SDL_OpenAudioDevice(
          deviceName, SDL_TRUE, &specRequested, &specOptained, 0);
      if (!inputDeviceId) {
        throw std::runtime_error(
            std::format("open audio device {}", std::string(deviceName)));
      }
      spdlog::info(std::format("opened audio device id {}", inputDeviceId));

      // Adjust data based on obtained spec
      sampleRate = specOptained.freq;
      buf.resize((sampleRate * bufSize) / 1'000);
      spdlog::debug(std::format("obtained sample rate: {}", sampleRate));
    }

    // Starts capturing
    // Needs about 130ms to turn on
    void resume() {
      if (!inputDeviceId) {
        spdlog::warn("resume: no opened audio device");
        return;
      }

      if (isRunning.load(std::memory_order_acquire)) {
        spdlog::warn("resume: capture already running");
        return;
      }

      SDL_PauseAudioDevice(inputDeviceId, 0);
      isRunning.store(true, std::memory_order_release);
      spdlog::info("resume audio capture");
    }

    // Stops capturing
    void pause() {
      if (!inputDeviceId) {
        spdlog::warn("pause: no opened audio device");
        return;
      }

      if (!isRunning.load(std::memory_order_acquire)) {
        spdlog::warn("pause: capture is not running");
        return;
      }

      SDL_PauseAudioDevice(inputDeviceId, 1);
      isRunning.store(false, std::memory_order_release);
      spdlog::info("pause audio capture");
    }

  private:
    // SDL callback
    // While running is called every 20-40 ms
    void callback(uint8_t * stream, int size) {
      if (!isRunning.load(std::memory_order_acquire)) {
        return;
      }

      constexpr size_t sampleSize = 4; // Size of float
      // Get number of samples
      size_t samplesN = size / sampleSize;

      // Shrink to the size we can store and shift to take the last part
      samplesN = std::min(samplesN, buf.size());
      stream += size - samplesN * sampleSize;

      // Copy the data
      {
        std::lock_guard lock(mutex);

        // Slice if is overflown
        if (bufPos + samplesN > buf.size()) {
          size_t firstN = buf.size() - bufPos;

          // spdlog::debug(std::format("{} {} ")
          memcpy(&buf[bufPos], stream, firstN * sampleSize);
          memcpy(&buf[0],
                 stream + firstN * sampleSize,
                 (samplesN - firstN) * sampleSize);
        } else {
          memcpy(&buf[bufPos], stream, samplesN * sampleSize);
        }

        // Update position
        bufPos = (bufPos + samplesN) % buf.size();
        bufLen = std::min(bufLen + samplesN, buf.size());
      }
    }

  public:
    // Puts some ms into the dest vector
    // Passing dest as an arguments allows to use the same mem
    // ms <= 0 means I want all the buffer
    void get(std::vector<float> & dest, size_t ms = 0) const {
      if (!inputDeviceId) {
        spdlog::error("capture get: no opened audio device");
        return;
      }
      if (!isRunning.load(std::memory_order_acquire)) {
        spdlog::error("capture get: capture is not running");
        return;
      }

      // Clear prev data
      dest.clear(); // Does not change capability

      // Copy itself
      {
        std::lock_guard lock(mutex);

        constexpr size_t sampleSize = 4; // Size of float

        // Compute the number of sample to pass
        if (ms <= 0) {
          ms = bufSize;
        }

        size_t samplesN =
            std::min((ms * sampleRate) / 1'000,
                     bufLen); // Take min of what I want and what I can

        dest.resize(samplesN);

        // Compute start pos - step back from bufPos and wrap it to buf size
        size_t startPos = (bufPos - samplesN + buf.size()) % buf.size();

        if (startPos + samplesN > buf.size()) {
          memcpy(
              &dest[0], &buf[startPos], (buf.size() - startPos) * sampleSize);
          memcpy(&dest[dest.size()],
                 &buf[0],
                 (samplesN - dest.size()) * sampleSize);
        } else {
          memcpy(&dest[0], &buf[startPos], samplesN * sampleSize);
        }
      }
    }

    void clear() {
      if (!inputDeviceId) {
        spdlog::warn("capture clear: no opened audio device");
        return;
      }
      if (!isRunning.load(std::memory_order_acquire)) {
        spdlog::warn("capture clear: capture is not running");
        return;
      }

      // Reset position and len
      {
        std::lock_guard lock(mutex);

        bufPos = 0;
        bufLen = 0;
      }
    }
  };
} // namespace audio

#endif // __audio_capture_h_
