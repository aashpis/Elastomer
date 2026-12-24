// Elastomer - band-limited wavetable storage, factory table synthesis and user tables.
#pragma once
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace elasto {
static constexpr int kFrames = 32, kTopSize = 2048, kLevels = 11, kFactoryTables = 20, kUserSize = 512;

// Mip level L keeps (1024 >> L) harmonics. Every level is stored with at least 4 samples per top harmonic.
inline int levelHarm(int L) { return 1024 >> L; }
inline int levelSize(int L) { int s = levelHarm(L) * 4; return s > kTopSize ? kTopSize : s < 64 ? 64 : s; }

struct Wavetable {
    std::array<std::vector<float>, kLevels> level;    // [frame * (size+1)]
    int size[kLevels];
    const float* frame(int L, int f) const { return level[L].data() + f * (size[L] + 1); }
    void build(const std::vector<std::array<float, kTopSize>>& frames);
};

struct TableBank {                                     // factory set, built once per process
    std::vector<std::unique_ptr<Wavetable>> t;
    static const TableBank& get();
};

// User table: up to kFrames frames of 512 samples (the DigiPRO single-cycle size).
struct UserTable {
    int frames = 1;
    std::vector<float> data = std::vector<float>(kFrames * kUserSize, 0.0f);
    UserTable();
    float* frame(int f) { return data.data() + f * kUserSize; }
    const float* frame(int f) const { return data.data() + f * kUserSize; }
    std::string encode() const;
    bool decode(const char* s);
    std::unique_ptr<Wavetable> render() const;
    void fromFactory(int table);
    bool loadWav(const char* path, std::string& err);
    void normalise(int f);
};

FILE* openUtf8(const char* path, const char* mode);   // plugin hosts hand us UTF-8 paths on every platform
void fft(std::complex<float>* a, int n, bool inverse);
} // namespace elasto
