#include <chrono>
#include <format>
#include <thread>

#include "audio/capture.h"
#include "audio/provider.h"
#include "tokenizer/stream.h"
#include "utils/context.h"
#include <pocketsphinx.h>
#include <SDL2/SDL_events.h>
#include <spdlog/common.h>
#include <spdlog/spdlog.h>
#include <whisper.h>

int main(void) {
  /*
  ps_config_t *config = ps_config_init(NULL);
  ps_default_search_args(config);
  std::cout << "CGSG forever!!!\n";
  spdlog::debug("SSS");
  spdlog::info("SSS");
  spdlog::warn("SSS");
  spdlog::error("SSS");
  */

  // decoder::soundfile_decoder d("bin/audio/test.wav");
  spdlog::set_level(spdlog::level::debug);

  async::context ctx;

  // Simple event poller
  auto poller = new std::thread([&ctx]() {
    SDL_Event e;

    spdlog::debug("AAAAA");

    while (true) {
      SDL_PollEvent(&e);
      switch (e.type) {
      case SDL_QUIT:
        ctx.close();
        return;
      default:
        break;
      }
    }
  });

  spdlog::info("1");

  std::unique_ptr audioProvider = audio::provider_factory::create();
  spdlog::info(audioProvider->test());

  audio::async_capture audio {100000};
  audio.init(WHISPER_SAMPLE_RATE, 0);

  std::vector<float> buf; // Audio buffer

  // Avarage buffer for smoothness
  std::vector<float> avarageBuf(5);
  size_t             avaragePos = 0;
  float              avarage = 0;

  spdlog::info("2");

  // Whisper
  decoder::stream_decoder dec(audio,
                              decoder::stream_decoder_descriptor {
                                .stepMs = 1200,
                                .useGPU = true,
                                .printSpecial = true,
                                .useTimestamps = true,
                                .model {"./assets/models/ggml-tiny.en.bin"},
                              });

  audio.resume();

  spdlog::info("3");

  while (!ctx.done()) {
    dec.step(ctx);
  }

  spdlog::info("4");

  // Avarage sound volume example
  audio.resume();
  size_t counter = 0;
  while (!ctx.done()) {
    audio.get(buf, 100);
    float sum = 0;
    // Search for avarage
    for (size_t i = 0; i < buf.size(); i++) {
      sum += buf[i];
    }
    float localAvarage = sum / buf.size();
    if (buf.size() == 0) {
      localAvarage = 0;
    }

    // Smooth avarage
    avarage -= avarageBuf[avaragePos];
    avarageBuf[avaragePos] = localAvarage / avarageBuf.size();
    avarage += avarageBuf[avaragePos];
    avaragePos = (avaragePos + 1) % avarageBuf.size();

    spdlog::debug(std::format("{:6} :: {:5} | {:11.6f} | {:11.6f}",
                              counter,
                              buf.size(),
                              sum,
                              avarage));
    counter++;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }

  spdlog::info("5");

  audio.pause();

  poller->join();
  return 0;
}
