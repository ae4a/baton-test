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
namespace tokenizer {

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

  // Token struct
  struct token {
    std::string               text;
    std::chrono::milliseconds start, end; // Global time stamp
    float probability; // Probability of token provided by whisper
  };

  // Params that affect recognition but does not change its structure
  struct whisper_descriptor {
    bool useGPU {false};
    bool flashAttn {false};
    int  beamSize {-1}; // TODO - add descr
    bool translate {false};

    std::string language {"en"};
    std::string model = "";
  };

  // Create info for stamp tokenizer
  struct stamp_tokenizer_descriptor {
    uint threadsN {std::min(4U, (uint)std::thread::hardware_concurrency())};

    bool printSpecial {false}; // Print special tokens

    whisper_descriptor whisper;
  };

  // Tokenize provided audio data with !!wisper sample rate
  class stamp_tokenizer {
  private:
    stamp_tokenizer_descriptor descr;

    whisper_context * wCtx {nullptr};

    whisper_full_params wParams {};

  public:
    // Default constructor
    stamp_tokenizer(const stamp_tokenizer_descriptor & newDescr) :
        descr(newDescr) {
      // Validate language
      if (descr.whisper.language != "auto" &&
          whisper_lang_id(descr.whisper.language.c_str()) == -1) {
        throw std::runtime_error(std::format(
            "whisper init: invalid language: {}", descr.whisper.language));
      }

      // Fill in context params
      whisper_context_params cparams = whisper_context_default_params();

      cparams.use_gpu    = descr.whisper.useGPU;
      cparams.flash_attn = descr.whisper.flashAttn;

      // Create whisper context
      wCtx = whisper_init_from_file_with_params(descr.whisper.model.c_str(),
                                                cparams);
      if (wCtx == nullptr) {
        throw std::runtime_error("failed to init whisper");
      }

      // Fill in wisper params
      wParams = whisper_full_default_params(descr.whisper.beamSize > 1 ?
                                                WHISPER_SAMPLING_BEAM_SEARCH :
                                                WHISPER_SAMPLING_GREEDY);

      wParams.print_progress   = false;
      wParams.print_special    = descr.printSpecial;
      wParams.print_realtime   = false;
      wParams.print_timestamps = true;
      wParams.translate        = descr.whisper.translate;

      wParams.single_segment        = false;
      wParams.max_tokens            = 0; // No limit - default
      wParams.language              = descr.whisper.language.c_str();
      wParams.n_threads             = descr.threadsN;
      wParams.beam_search.beam_size = descr.whisper.beamSize;

      wParams.audio_ctx       = 0;     // Default
      wParams.tdrz_enable     = false; // Default
      wParams.temperature_inc = -1.0f; // Default

      wParams.prompt_tokens   = nullptr;
      wParams.prompt_n_tokens = 0;
    }

    // Speech recognition step
    void step(const std::vector<float> &      src,
              std::vector<token> &            dest,
              const std::chrono::milliseconds startTime) {
      if (!wCtx) { // Would get exception anyway
        return;
      }

      // Start recognition
      spdlog::debug("start recognition");
      if (whisper_full(wCtx, wParams, src.data(), src.size()) != 0) {
        spdlog::error("Failed to process data");
        return;
      }
      spdlog::debug("end recognition");

      // Collect tokens
      dest.clear();
      const int segmentsN = whisper_full_n_segments(wCtx);

      for (int i = 0; i < segmentsN; i++) {
        const int tokensN = whisper_full_n_tokens(wCtx, i);

        for (int j = 0; j < tokensN; j++) {
          const auto data = whisper_full_get_token_data(wCtx, i, j);

          dest.push_back(token {
            .text        = whisper_full_get_token_text(wCtx, i, j),
            .start       = startTime + data.t0 * std::chrono::milliseconds(10),
            .end         = startTime + data.t1 * std::chrono::milliseconds(10),
            .probability = data.p,
          });
        }
      }
    }
  };
} // namespace tokenizer
