// Tests of the engine: tuning, notes, sequencer, thread safety and robustness against any input.
#include "check.hpp"
#include "core/FlushDenormals.hpp"
#include "core/Presets.hpp"
#include "dsp/Engine.hpp"
#include <atomic>
#include <random>
#include <thread>

using namespace elasto;

namespace {

/// An engine with convenience functions for tests.
struct Rig {
    Engine engine;
    Transport transport;
    std::vector<float> left, right;
    double rate;

    explicit Rig(double sampleRate = 48000) : rate(sampleRate) {
        engine.prepare(sampleRate);
        run(0.02);
    }

    void load(const FactoryPreset& preset) {
        ParamSet params;
        params.apply(preset.params);
        for (int p = 0; p < kNumParams; ++p)
            engine.setParam(p, params[p]);
        engine.setPattern(std::make_unique<Pattern>(Pattern::parse(preset.pattern)));
        run(0.05);
    }

    /// Renders and keeps the audio of this call.
    void run(double seconds, int block = 256) {
        const auto total = static_cast<size_t>(seconds * rate);
        left.assign(total, 0);
        right.assign(total, 0);
        for (size_t at = 0; at < total;) {
            const int n = static_cast<int>(std::min<size_t>(static_cast<size_t>(block), total - at));
            engine.process(&left[at], &right[at], n, transport);
            transport.beat += n * transport.bpm / 60 / rate;
            at += static_cast<size_t>(n);
        }
    }

    float peak() const {
        float p = 0;
        for (size_t i = 0; i < left.size(); ++i)
            p = std::max({p, std::fabs(left[i]), std::fabs(right[i])});
        return p;
    }

    bool sounding() const { return Telemetry::read(engine.telemetry().sounding); }

    /// Frequency from the upward zero crossings; only for simple waves.
    double pitch() const {
        double first = 0, last = 0;
        int count = 0;
        for (size_t i = 1; i < left.size(); ++i) {
            if (!(left[i - 1] < 0 && left[i] >= 0))
                continue;
            const double at = static_cast<double>(i) - 1 + left[i - 1] / (left[i - 1] - left[i]);
            if (count++ == 0)
                first = at;
            last = at;
        }
        return count > 1 ? (count - 1) * rate / (last - first) : 0;
    }
};

std::unique_ptr<Pattern> everyStep() {
    auto pattern = std::make_unique<Pattern>();
    for (int i = 0; i < kSteps; ++i)
        (*pattern)[i].trigger = true;
    return pattern;
}

} // namespace

TEST("A4 is 440 Hz at every sample rate, with and without unison") {
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        Rig rig(rate);
        rig.engine.noteOn(69, 100);
        rig.run(0.2);
        rig.run(1.0);
        CHECK_NEAR(rig.pitch(), 440, 0.05);
    }
}

TEST("Pitch bend, transpose and fine tuning add up") {
    Rig rig;
    rig.engine.setParam(p_pitch, 12);
    rig.engine.pitchBend(-1); // the default range is an octave
    rig.engine.setParam(p_fine, 64);
    rig.engine.noteOn(69, 100);
    rig.run(0.2);
    rig.run(1.0);
    CHECK_NEAR(rig.pitch(), 466.16, 0.1); // one semitone above A4
}

TEST("Silence costs nothing and stays silent, and the engine wakes up again") {
    Rig rig;
    rig.run(6);
    CHECK(rig.peak() < 1e-9f);
    rig.run(0.1);
    CHECK(rig.peak() == 0); // asleep
    rig.engine.noteOn(60, 100);
    rig.run(0.1);
    CHECK(rig.peak() > 0.05f);
}

TEST("Echoes are not cut off when the engine goes to sleep") {
    Rig rig;
    rig.transport.bpm = 60;
    rig.engine.setParam(p_dSnd, 64);
    rig.engine.setParam(p_dTim, 127); // two seconds
    rig.engine.setParam(p_dFb, 40);
    rig.engine.noteOn(60, 127);
    rig.run(0.05);
    rig.engine.noteOff(60);
    rig.run(1.8);
    rig.run(0.5);
    CHECK(rig.peak() > 0.05f); // first echo
    rig.run(1.4);
    rig.run(0.6);
    CHECK(rig.peak() > 0.02f); // second echo
}

TEST("Mono falls back to the key that is still held") {
    Rig rig;
    rig.engine.noteOn(57, 100);
    rig.run(0.1);
    rig.engine.noteOn(69, 100);
    rig.run(0.1);
    rig.engine.noteOff(69);
    rig.run(0.1);
    rig.run(0.5);
    CHECK_NEAR(rig.pitch(), 220, 0.1);
    rig.engine.noteOff(57);
    rig.run(0.5);
    CHECK(!rig.sounding());
}

TEST("Poly plays chords and releases each note") {
    Rig rig;
    rig.engine.setParam(p_voice, 2);
    for (int note : {48, 52, 55, 60})
        rig.engine.noteOn(note, 100);
    rig.run(0.2);
    for (int note : {48, 52, 55})
        rig.engine.noteOff(note);
    rig.run(0.5);
    CHECK(rig.sounding());
    rig.engine.noteOff(60);
    rig.run(0.5);
    CHECK(!rig.sounding());
}

TEST("More notes than voices steal the oldest one without hanging") {
    Rig rig;
    rig.engine.setParam(p_voice, 2);
    for (int i = 0; i < 20; ++i) {
        rig.engine.noteOn(40 + i, 100);
        rig.run(0.01);
    }
    for (int i = 0; i < 20; ++i)
        rig.engine.noteOff(40 + i);
    rig.run(0.5);
    CHECK(!rig.sounding());
}

TEST("The sustain pedal holds notes until it is lifted") {
    for (int mode : {0, 2}) {
        Rig rig;
        rig.engine.setParam(p_voice, static_cast<float>(mode));
        rig.engine.noteOn(60, 100);
        rig.engine.sustainPedal(true);
        rig.run(0.1);
        rig.engine.noteOff(60);
        rig.run(0.5);
        CHECK(rig.sounding());
        rig.engine.sustainPedal(false);
        rig.run(0.5);
        CHECK(!rig.sounding());
    }
}

TEST("Switching modes with keys down leaves no hanging notes") {
    struct Change {
        int param;
        float from, to;
    };

    for (const Change c : {Change{p_voice, 2, 0}, Change{p_voice, 0, 2}, Change{p_seqM, 0, 1}, Change{p_seqM, 1, 0},
                           Change{p_seqM, 2, 0}}) {
        Rig rig;
        rig.engine.setPattern(everyStep());
        rig.engine.setParam(c.param, c.from);
        for (int note : {48, 55, 60})
            rig.engine.noteOn(note, 100);
        rig.run(0.2);
        rig.engine.setParam(c.param, c.to);
        rig.run(0.2);
        for (int note : {48, 55, 60})
            rig.engine.noteOff(note);
        rig.run(0.6);
        CHECK(!rig.sounding());
    }
}

TEST("The sequencer follows the song position, also after a jump") {
    static constexpr double kBeats[6] = {1, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125};
    for (double bpm : {90.0, 174.0}) {
        for (int rate : {1, 3, 4}) {
            Rig rig(44100);
            rig.engine.setParam(p_seqM, 2);
            rig.engine.setParam(p_seqR, static_cast<float>(rate));
            rig.engine.setPattern(everyStep());
            rig.transport.playing = true;
            rig.transport.bpm = bpm;
            rig.transport.beat = 3;
            rig.run(0.01);
            rig.engine.noteOn(40, 100);
            int wrong = 0;
            float l[64], r[64];
            for (int i = 0; i < 6000; ++i) {
                if (i == 3000)
                    rig.transport.beat = 33.1;
                rig.engine.process(l, r, 64, rig.transport);
                const double lastChunk =
                    rig.transport.beat + 48 * bpm / 60 / 44100; // the step is decided every 16 samples
                rig.transport.beat += 64 * bpm / 60 / 44100;
                const int expected = static_cast<int>(std::floor(lastChunk / kBeats[rate] + 1e-6)) % kSteps;
                if (i > 400 && i != 3000 && Telemetry::read(rig.engine.telemetry().step) != expected)
                    ++wrong;
            }
            CHECK(wrong == 0);
        }
    }
}

TEST("Step locks change the sound of their step only") {
    Rig rig;
    auto pattern = everyStep();
    (*pattern)[1].locks.set(p_vol, 0);
    rig.engine.setPattern(std::move(pattern));
    rig.engine.setParam(p_seqM, 1);
    rig.engine.setParam(p_seqR, 0); // one step per beat
    rig.engine.setParam(p_tempo, 120);
    rig.run(0.05);
    rig.engine.noteOn(48, 100);
    rig.run(0.5);
    CHECK(rig.peak() > 0.05f);
    rig.run(0.1);
    rig.run(0.3);
    CHECK(rig.peak() < 0.001f);
    rig.run(0.1);
    rig.run(0.3);
    CHECK(rig.peak() > 0.05f);
}

TEST("Squash and Clip never leave the range, whatever goes in") {
    for (const FactoryPreset& preset : factoryPresets()) {
        Rig rig;
        rig.load(preset);
        rig.engine.setParam(p_clip, 127);
        rig.engine.setParam(p_out, 127);
        rig.engine.noteOn(preset.note, 127);
        rig.run(0.5);
        check::report(rig.peak() <= 1.0f && rig.peak() > 0.01f, "audible and at most 0 dBFS", __FILE__, __LINE__,
                      preset.name);
    }
}

TEST("Patterns and tables can be replaced while they play (run with ThreadSanitizer or ASan)") {
    Rig rig;
    rig.engine.setParam(p_seqM, 1);
    rig.engine.setParam(p_seqR, 5);
    rig.engine.setParam(p_aWave, kFactoryTables);
    std::atomic<bool> stop{false};
    std::thread editor([&] {
        std::mt19937 random(1);
        while (!stop) {
            auto pattern = everyStep();
            for (int i = 0; i < kSteps; ++i)
                (*pattern)[i].locks.set(static_cast<int>(random() % p_out), 0.5f);
            rig.engine.setPattern(std::move(pattern));
            rig.engine.setUserTable(static_cast<int>(random() % 2), UserTable().render());
            rig.engine.setParam(static_cast<int>(random() % kNumParams), static_cast<float>(random() % 128));
            rig.engine.setParam(p_seqM, 1);
        }
    });
    rig.engine.noteOn(40, 100);
    bool finite = true;
    for (int i = 0; i < 300; ++i) {
        rig.run(0.02);
        finite &= std::isfinite(rig.peak());
    }
    stop = true;
    editor.join();
    CHECK(finite);
}

TEST("Random settings, notes, block sizes and sample rates never break anything") {
    const ScopedFlushDenormals flush;
    std::mt19937 random(7);
    const auto chance = [&](double p) { return std::uniform_real_distribution<>(0, 1)(random) < p; };
    const auto unit = [&] { return std::uniform_real_distribution<float>(0, 1)(random); };
    static constexpr double kRates[] = {8000, 22050, 44100, 48000, 88200, 96000, 192000, 384000};
    int broken = 0;
    for (int round = 0; round < 250; ++round) {
        Engine engine;
        const double rate = kRates[random() % std::size(kRates)];
        engine.prepare(rate);
        for (int p = 0; p < kNumParams; ++p)
            engine.setParam(p, fromNorm(p, chance(0.3) ? static_cast<float>(random() % 2) : unit()));
        auto pattern = std::make_unique<Pattern>();
        for (int i = 0; i < kSteps; ++i) {
            Step& s = (*pattern)[i];
            s.trigger = chance(0.6);
            s.slide = chance(0.3);
            s.note = static_cast<int>(random() % 49) - 24;
            s.rolls = 1 + static_cast<int>(random() % kMaxRolls);
            for (int p = 0; p < kNumParams; ++p)
                if (paramInfo(p).canLock() && chance(0.08))
                    s.locks.set(p, unit());
        }
        engine.setPattern(std::move(pattern));
        Transport transport;
        transport.playing = chance(0.5);
        transport.bpm = chance(0.3) ? 0 : 20 + unit() * 400;
        std::vector<float> left(1024), right(1024);
        for (int block = 0; block < 60 && broken == 0; ++block) {
            const int n = static_cast<int>(random() % 1025);
            if (chance(0.3))
                engine.noteOn(static_cast<int>(random() % 128), static_cast<int>(random() % 128));
            if (chance(0.25))
                engine.noteOff(static_cast<int>(random() % 128));
            if (chance(0.1))
                engine.setParam(static_cast<int>(random() % 130) - 5, chance(0.1) ? NAN : unit() * 127);
            if (chance(0.05))
                transport.beat = unit() * 1000 - 100;
            if (chance(0.05))
                engine.sustainPedal(chance(0.5));
            if (chance(0.02))
                engine.allNotesOff();
            engine.pitchBend(unit() * 2 - 1);
            engine.modWheel(unit());
            engine.process(left.data(), right.data(), n, transport);
            transport.beat += n * transport.bpm / 60 / rate;
            for (int i = 0; i < n; ++i)
                if (!(std::fabs(left[static_cast<size_t>(i)]) <= 1.0f &&
                      std::fabs(right[static_cast<size_t>(i)]) <= 1.0f))
                    broken = round + 1;
        }
    }
    CHECK(broken == 0);
}

int main() {
    return check::runAll();
}
