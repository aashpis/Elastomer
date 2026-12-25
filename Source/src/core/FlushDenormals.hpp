/**
 * @file FlushDenormals.hpp
 * @brief Scope guard that makes the CPU treat denormal floats as zero.
 */
#pragma once
#include <cstdint>
#if defined(__SSE__) || defined(_M_X64)
#include <xmmintrin.h>
#define ELASTO_FLUSH_SSE 1
#elif defined(__aarch64__)
#define ELASTO_FLUSH_ARM 1
#endif

namespace elasto {

/// Decaying filters and reverbs end in denormals, which are up to 100x slower. Restores the host's mode on exit.
class ScopedFlushDenormals {
public:
    ScopedFlushDenormals() {
#if ELASTO_FLUSH_SSE
        saved_ = _mm_getcsr();
        _mm_setcsr(static_cast<unsigned>(saved_) | 0x8040u); // FTZ | DAZ
#elif ELASTO_FLUSH_ARM
        asm volatile("mrs %0, fpcr" : "=r"(saved_));
        asm volatile("msr fpcr, %0" : : "r"(saved_ | (uint64_t{1} << 24))); // FZ
#endif
    }

    ~ScopedFlushDenormals() {
#if ELASTO_FLUSH_SSE
        _mm_setcsr(static_cast<unsigned>(saved_));
#elif ELASTO_FLUSH_ARM
        asm volatile("msr fpcr, %0" : : "r"(saved_));
#endif
    }

    ScopedFlushDenormals(const ScopedFlushDenormals&) = delete;
    ScopedFlushDenormals& operator=(const ScopedFlushDenormals&) = delete;

private:
    [[maybe_unused]] uint64_t saved_ = 0;
};

} // namespace elasto
