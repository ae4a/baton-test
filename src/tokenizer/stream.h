#include <chrono>
#include <exception>
#include <stdexcept>
#include <string>
#include <thread>

#include "audio/capture.h"
#include "utils/context.h"
#include <pocketsphinx.h>
#include <spdlog/common.h>
#include <spdlog/spdlog.h>
#include <sys/types.h>
#include <whisper.h>

// Contains speech recognition wrapper via audio stream

// Main namespace
namespace decoder {
  // Exception codes enum
  enum struct error_code : int {
    Unknown, // Default
    FileNotFound,
    InvalidFileStructure,
  };

  // Custom exception type
  class error : public std::exception {
  public:
    error_code code;

    error(error_code code) : code {code} {}

    const char * what() const noexcept {
      return "no imp yet";
    }
  };

  // Descriptor
  struct stream_decoder_descriptor {
    uint threadsN {std::min(4U, (uint)std::thread::hardware_concurrency())};
    uint stepMs {3000};    // In ms
    uint lengthMs {10000}; // In ms
    uint keepMs {200};     // In ms

    bool useGPU {false};
    bool flashAttn {false};
    int  beamSize {-1};         // TODO - add descr
    bool printSpecial {false};  // Print special tokens
    bool useTimestamps {false}; // TODO add true case
    bool translate {false};

    std::string language {"en"};
    std::string model = "";
  };

  // Decodes sound stream
  class stream_decoder {
  private:
    stream_decoder_descriptor descr;

    audio::async_capture & audio;

    uint samplesStep; // How many samples I collect before starting recognition
    uint samplesLength;
    uint samplesKeep;
    uint samples30s;

    // Audio data buffers
    std::vector<float>         pcmf32;
    std::vector<float>         pcmf32Old;
    std::vector<float>         pcmf32New; // Fill by calling audio.get
    std::vector<whisper_token> promptTokens;

    whisper_context * wCtx {nullptr};

  public:
    // Default constructor
    stream_decoder(audio::async_capture &            audio,
                   const stream_decoder_descriptor & newDescr) :
        descr(newDescr), audio(audio) {
      // Validate descriptor values
      descr.keepMs = std::min(descr.keepMs, descr.stepMs); // Lower than step
      descr.lengthMs =
          std::max(descr.lengthMs, descr.stepMs); // Higher than step

      // The same values but measured in samples
      samplesStep   = (descr.stepMs * WHISPER_SAMPLE_RATE) / 1000;
      samplesLength = (descr.lengthMs * WHISPER_SAMPLE_RATE) / 1000;
      samplesKeep   = (descr.keepMs * WHISPER_SAMPLE_RATE) / 1000;
      samples30s = 30 * WHISPER_SAMPLE_RATE; // Because there is hard constraint
                                             // on block size of 30s

      // Validate language
      if (descr.language != "auto" &&
          whisper_lang_id(descr.language.c_str()) == -1) {
        throw std::runtime_error(
            std::format("whisper init: invalid language: {}", descr.language));
      }

      // Fill in context params
      whisper_context_params cparams = whisper_context_default_params();

      cparams.use_gpu    = descr.useGPU;
      cparams.flash_attn = descr.flashAttn;

      // Create whisper context
      wCtx = whisper_init_from_file_with_params(descr.model.c_str(), cparams);
      if (wCtx == nullptr) {
        throw std::runtime_error("failed to init whisper");
      }

      // Create buffers
      pcmf32.resize(samples30s, 0);
      pcmf32New.resize(samples30s, 0);
    }

    // Speech recognition step
    void step(const async::context & ctx) {
      if (!wCtx) {
        return;
      }

      spdlog::info("3.0");

      // Collect samples
      while (true) {
        if (ctx.done()) {
          return;
        }

        // Get new audio
        audio.get(pcmf32New, descr.stepMs);

        // Check if i got too much
        if ((int)pcmf32New.size() > 2 * samplesStep) {
          spdlog::warn("cannot precess data fast enough");
          audio.clear();
          continue;
        }

        // spdlog::debug(std::format("capturing {:6} of {:6}", pcmf32New.size(),
        // samplesStep)); Check if I got enought to precess
        if ((int)pcmf32New.size() >= samplesStep) {
          audio.clear();
          break;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(
            10)); // Audio callback is called every 20-40 ms
      }

      spdlog::info("3.1");

      const int samplesNew  = pcmf32New.size();
      const int samplesTake = std::min(
          (int)pcmf32Old.size(),
          std::max(0, (int)samplesKeep + (int)samplesLength - samplesNew));

      pcmf32.resize(samplesNew + samplesTake);

      memcpy(&pcmf32[0],
             &pcmf32Old[pcmf32Old.size() - 1 - samplesTake],
             samplesTake * 4);
      memcpy(&pcmf32[samplesTake], &pcmf32New[0], samplesNew * 4);

      pcmf32Old = pcmf32;

      spdlog::info("3.2");
      // Run recognition
      {
        // Setup params
        whisper_full_params wparams = whisper_full_default_params(
            descr.beamSize > 1 ? WHISPER_SAMPLING_BEAM_SEARCH :
                                 WHISPER_SAMPLING_GREEDY);

        wparams.print_progress   = false;
        wparams.print_special    = descr.printSpecial;
        wparams.print_realtime   = false;
        wparams.print_timestamps = descr.useTimestamps;
        wparams.translate        = descr.translate;

        wparams.single_segment        = false;
        wparams.max_tokens            = 0; // No limit - default
        wparams.language              = descr.language.c_str();
        wparams.n_threads             = descr.threadsN;
        wparams.beam_search.beam_size = descr.beamSize;

        wparams.audio_ctx       = 0;     // Default
        wparams.tdrz_enable     = false; // Default
        wparams.temperature_inc = -1.0f; // Default

        wparams.prompt_tokens   = nullptr;
        wparams.prompt_n_tokens = 0;

        spdlog::info("start recognition");
        // Request itself
        if (whisper_full(wCtx, wparams, pcmf32.data(), pcmf32.size()) != 0) {
          spdlog::error("Failed to process data");
          return;
        }
      }

      spdlog::info("3.3");

      // Print result
      {
        const int segmentsN = whisper_full_n_segments(wCtx);

        for (int i = 0; i < segmentsN; i++) {
          const char * text = whisper_full_get_segment_text(wCtx, i);

          if (!descr.useTimestamps) {
            spdlog::info(std::format("text: {}", text));
          } else {
            const std::chrono::duration t0 = whisper_full_get_segment_t0(wCtx,
                                                                         i) *
                std::chrono::milliseconds(10),
                                        t1 = whisper_full_get_segment_t1(wCtx,
                                                                         i) *
                std::chrono::milliseconds(10);

            spdlog::info(std::format(
                "[{} :: {}] - {} {}",
                t0,
                t1,
                text,
                whisper_full_get_segment_speaker_turn_next(wCtx, i) ?
                    "[SPEACKER_TURN]" :
                    ""));
          }
        }
      }

      spdlog::info("3.4");
    }
  };
} // namespace decoder
