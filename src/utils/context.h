#include <atomic>

#ifndef __utils_context_h_
#define __utils_context_h_

// Simple async context

namespace async {
  class context {
  private:
    std::atomic_bool isDone {false};

  public:
    // Default constructor and destructor
    context() {}

    ~context() {
      close();
    }

    // Remove copy/move constructor
    context(const context &) = delete;
    context & operator=(const context &) = delete;
    context(context &&) noexcept = delete;
    context & operator=(context &&) noexcept = delete;

    // Finishes the context
    void close() noexcept {
      isDone.store(true, std::memory_order_release);
    }

    // Checks if the context is done
    bool done() const noexcept {
      return isDone.load(std::memory_order_acquire);
    }
  };
} // namespace async

#endif // __utils_context_h_
