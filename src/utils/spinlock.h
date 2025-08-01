#include <atomic>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <thread>

#include <sys/types.h>

#ifndef __utils_spinlock_h_
#define __utils_spinlock_h_

// Spinlock implementation

namespace async {
  constexpr static size_t DeadLockLimit = 1000000;

  // Spinlock - shared and common in one class
  class spinlock {
  private:
    std::atomic_int32_t
        UsersCounter; // If it is in a shared lock state: number of readers
                      // If it is in a common lock state: -1
  public:
    // Default constructor function.
    spinlock(bool DoLock = false) : UsersCounter(DoLock ? -1 : 0) {}

    // Forbidding copy and move
    spinlock(const spinlock &) = delete;
    spinlock & operator=(const spinlock &) = delete;
    spinlock(spinlock &&) noexcept = delete;
    spinlock & operator=(spinlock &&) noexcept = delete;

    // Pause
    static void pause(void) noexcept {
#if defined(_M_IX86) || defined(_M_X64)
      // Use pause instruction
      _mm_pause();
#else
      // Emulate waiting be performing simple maths 256 times
      for (volatile uint i {0}; i < 0x100;) {
        i += 1;
      }
#endif
    }

    // Long pause
    static void longPause(void) noexcept {
      pause();
      pause();
      pause();
      pause();

      pause();
      pause();
      pause();
      pause();

      pause();
      pause();
      pause();
      pause();

      pause();
      pause();
      pause();
      pause();
    }

    // Try to lock as writer
    bool try_lock(void) {
      int CompareValue = 0; // Need for compare_exchange (wtf stl)

      return UsersCounter.compare_exchange_weak(
          CompareValue, -1, std::memory_order_acquire);
    }

    // Lock as writer
    void lock(void) {
      int CompareValue = 0; // Need for compare_exchange (wtf stl)

      if (!UsersCounter.compare_exchange_weak(
              CompareValue, -1, std::memory_order_acquire)) {
        std::uint32_t RndVal {(uint32_t)((std::ptrdiff_t)this >> 4)};
        uint          Counter = 0; // DEBUG

        // Wait
        do {
          do {
            CompareValue = 0;
            std::this_thread::yield();
            longPause();

            /* Dynamic pauses amount - [0; 16) */
            for (uint i {RndVal & 0xF}; i > 0; i--) {
              pause();
            }

            /* Check flag is false now */
            if (UsersCounter.load(std::memory_order_relaxed) == 0) {
              break;
            }

            /* Update random value (constants from MSVC++ STL) */
            RndVal *= 0x343FD;
            RndVal += 0x269EC3;
            Counter++;                                  // DEBUG
            if (Counter > DeadLockLimit) {              // DEBUG
              throw std::runtime_error {"Deadlock :/"}; // DEBUG
            }
          } while (true);
        } while (!UsersCounter.compare_exchange_weak(
            CompareValue, -1, std::memory_order_acquire));
      }
    } // End of 'spinlock::lock' function

    // Unlock as writer
    void unlock(void) noexcept {
      // DEBUG
      // if (UsersCounter.load(std::memory_order_relaxed) > 0)
      //   throw std::runtime_error {"Spinlock is currently used by reader but
      //   tries to unlock as writer."};
      UsersCounter.store(0, std::memory_order_release); // Very unsafe but ok
    } // End of 'unlock' function

    // Lock as reader
    void lock_shared(void) {
      int CurValue = UsersCounter.load(std::memory_order_relaxed);

      if (CurValue == -1 ||
          (CurValue != -1 &&
           !UsersCounter.compare_exchange_weak(
               CurValue, CurValue + 1, std::memory_order_acquire))) {
        std::uint32_t RndVal {(uint32_t)((ptrdiff_t)this >> 4)};
        uint          Counter = 0; // DEBUG

        // Wait
        do {
          do {
            std::this_thread::yield();
            longPause();

            /* Dynamic pauses amount - [0; 16) */
            for (uint i {RndVal & 0xF}; i > 0; i--) {
              pause();
            }

            /* Check flag is false now */
            if ((CurValue = UsersCounter.load(std::memory_order_relaxed)) !=
                -1) {
              break;
            }

            /* Update random value (constants from MSVC++ STL) */
            RndVal *= 0x343FD;
            RndVal += 0x269EC3;

            // DEBUG
            Counter++;                                  // DEBUG
            if (Counter > DeadLockLimit) {              // DEBUG
              throw std::runtime_error {"Deadlock :/"}; // DEBUG
            }
          } while (true);
        } while (!UsersCounter.compare_exchange_weak(
            CurValue, CurValue + 1, std::memory_order_acquire));
      }
    }

    // Try to lock as reader
    bool try_lock_shared(void) {
      if (int CurValue = UsersCounter.load(std::memory_order_relaxed);
          CurValue != -1) {
        return UsersCounter.compare_exchange_weak(
            CurValue, CurValue + 1, std::memory_order_acquire);
      }
      return false;
    }

    // Reader unlock
    void unlock_shared(void) {
      // DEBUG check
      if (UsersCounter.load(std::memory_order_relaxed) == -1) {
        throw std::runtime_error {
          "Spinlock is currently used by writer but tries to unlock as "
          "reader."};
      }
      UsersCounter.fetch_sub(1, std::memory_order_release);
    }
  };
} // namespace async

#endif // __utils_spinlock_h_
