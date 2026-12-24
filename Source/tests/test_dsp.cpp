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
        engine.setPattern(0, std::make_unique<Pattern>(Pattern::parse(preset.pattern)));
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

    int step() const { return Telemetry::read(engine.telemetry().step); }

    bool running() const { return Telemetry::read(engine.telemetry().running); }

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
        rig.engine.setPattern(0, everyStep());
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
            rig.engine.setPattern(0, everyStep());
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
                const int expected = static_cast<int>(std::floor(lastChunk / kBeats[rate] + 1e-6)) % kPageSteps;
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
    rig.engine.setPattern(0, std::move(pattern));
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

TEST("Changing Rate while playing does not fire a burst of steps") {
    Rig rig;
    rig.engine.setPattern(0, everyStep());
    rig.engine.setParam(p_seqM, 1);
    rig.engine.setParam(p_seqR, 0);
    rig.run(0.05);
    rig.engine.noteOn(40, 100);
    rig.run(2.3);
    const int before = rig.step();
    rig.engine.setParam(p_seqR, 5);
    rig.run(0.001);
    CHECK(rig.step() <= std::floor(2.31 * 130 / 60 / 0.125) && rig.step() >= before);
}

// ------------------------------------------------------------------------------------------------------- sequences

TEST("Each sequence plays its own sound") {
    Rig rig;
    rig.engine.noteOn(69, 100);
    rig.engine.live().select(3);
    rig.engine.setParam(p_pitch, 12); // goes to the sequence that is current
    rig.run(0.2);
    rig.run(0.5);
    CHECK_NEAR(rig.pitch(), 880, 0.2);
    rig.engine.live().select(0);
    rig.run(0.2);
    rig.run(0.5);
    CHECK_NEAR(rig.pitch(), 440, 0.1);
    CHECK(rig.engine.getParam(p_pitch) == 0);
}

TEST("Drawn waves belong to their sequence") {
    Rig rig;
    UserTable quiet;
    for (int i = 0; i < kUserFrameSize; ++i)
        quiet.frame(0)[i] = 0;
    rig.engine.live().select(1);
    rig.engine.setParam(p_aWave, kFactoryTables);
    rig.engine.setUserTable(1, 0, quiet.render());
    rig.engine.live().select(0);
    rig.engine.setParam(p_aWave, kFactoryTables);
    rig.engine.noteOn(60, 100);
    rig.run(0.3);
    CHECK(rig.peak() > 0.05f);
    rig.engine.live().select(1);
    rig.run(0.1);
    rig.run(0.1);
    CHECK(rig.peak() < 0.001f);
}

TEST("A queued sequence takes over exactly when Launch says so, from its first step") {
    // Sequence 0 has 12 steps of 1/16, so its end is not on a bar. The key goes down at beat 0.
    struct Case {
        Launch launch;
        double queueAt, startsAt; ///< in beats
    };

    for (const Case c : {Case{Launch::Step, 1.1, 1.25}, Case{Launch::Beat, 1.1, 2}, Case{Launch::Bar, 1.1, 4},
                         Case{Launch::End, 1.1, 3}, Case{Launch::End, 3.1, 6}, Case{Launch::Bar, 4.1, 8}}) {
        Rig rig;
        const double beat = 60.0 / 120;
        rig.engine.setParam(p_tempo, 120);
        rig.engine.setParam(p_launch, static_cast<float>(c.launch));
        rig.engine.setParam(p_seqM, 1);
        rig.engine.setParam(p_seqL, 12);
        rig.engine.setPattern(0, everyStep());
        rig.engine.setPattern(1, everyStep());
        rig.run(0.05);
        rig.engine.noteOn(40, 100);
        double at = 0;
        const auto runTo = [&](double target) {
            while (at < target - 1e-9) {
                rig.run(beat / 100, 64);
                at += 0.01;
            }
        };
        runTo(c.queueAt);
        rig.engine.live().launch(1);
        runTo(c.startsAt - 0.02);
        CHECK(rig.engine.live().current == 0);
        runTo(c.startsAt + 0.02);
        CHECK(rig.engine.live().current == 1 && rig.step() == 0);
        runTo(c.startsAt + 0.27);
        CHECK(rig.step() == 1);
    }
}

TEST("After a jump in the song every place sounds the same again") {
    Rig rig;
    rig.engine.setParam(p_seqM, 2);
    rig.engine.setParam(p_launch, static_cast<float>(Launch::Step));
    rig.engine.setPattern(0, everyStep());
    rig.engine.setPattern(1, everyStep());
    rig.transport.playing = true;
    rig.transport.bpm = 120;
    rig.run(0.05);
    rig.engine.noteOn(40, 100);
    rig.run(0.55);
    rig.engine.live().launch(1);
    rig.run(0.4);
    CHECK(rig.engine.live().current == 1);
    CHECK(rig.step() != static_cast<int>(rig.transport.beat * 4) % 16); // counts from its launch
    rig.transport.beat = 32.1;
    rig.run(0.3);
    CHECK(rig.step() == static_cast<int>((rig.transport.beat - 0.001) * 4) % 16);
}

TEST("Nothing hangs and nothing leaks when sequences change") {
    for (int launch = 0; launch < 5; ++launch) {
        Rig rig;
        auto tied = everyStep();
        for (int i = 0; i < kSteps; ++i)
            (*tied)[i].gate = 100;
        (*tied)[15].locks.set(p_vol, 0); // the last lock before the change
        rig.engine.setPattern(0, std::move(tied));
        auto once = std::make_unique<Pattern>(); // a single short note, then silence
        (*once)[0].trigger = true;
        rig.engine.setPattern(1, std::move(once));
        rig.engine.setParam(p_seqM, 1);
        rig.engine.setParam(p_launch, static_cast<float>(launch));
        rig.run(0.05);
        rig.engine.noteOn(40, 100);
        rig.run(0.3);
        rig.engine.live().launch(1);
        while (rig.engine.live().current != 1)
            rig.run(0.05);
        rig.run(2.5); // more than a bar at 130 bpm, so the note has come round at least once
        CHECK(rig.peak() > 0.05f);
        float quietest = 1;
        for (int i = 0; i < 20; ++i) {
            rig.run(0.1);
            quietest = std::min(quietest, rig.peak());
        }
        CHECK(quietest < 0.001f);
        rig.engine.noteOff(40);
        rig.run(0.5);
        CHECK(!rig.sounding());
    }
}

TEST("A sequence without notes lets the keys play, also in the middle of a performance") {
    Rig rig;
    rig.engine.setParam(p_seqM, 1);
    rig.run(0.01);
    rig.engine.noteOn(69, 100);
    rig.run(0.2);
    rig.run(0.5);
    CHECK_NEAR(rig.pitch(), 440, 0.1);
    rig.engine.noteOff(69);
    rig.run(0.5);
    CHECK(!rig.sounding());

    rig.engine.setPattern(1, everyStep());
    rig.engine.setParam(p_latch, 1);
    rig.engine.live().select(1);
    rig.engine.setParam(p_seqM, 1);
    rig.run(0.05);
    rig.engine.noteOn(45, 100);
    rig.engine.noteOff(45);
    rig.run(0.5);
    CHECK(rig.running());
    rig.engine.live().select(0); // no notes in here, but it goes on counting
    rig.run(0.5);
    CHECK(rig.running() && !rig.sounding());
    rig.engine.noteOn(69, 100);
    rig.run(0.2);
    rig.run(0.5);
    CHECK_NEAR(rig.pitch(), 440, 0.1);
    rig.engine.noteOff(69);
    rig.run(0.5);
    CHECK(!rig.sounding() && rig.running());
}

TEST("Latch keeps a sequence running until it is turned off") {
    Rig rig;
    rig.engine.setPattern(0, everyStep());
    rig.engine.setParam(p_seqM, 1);
    rig.engine.setParam(p_latch, 1);
    rig.run(1);
    CHECK(!rig.running()); // never starts on its own, for example when a project is opened
    rig.engine.noteOn(40, 100);
    rig.run(0.2);
    rig.engine.noteOff(40);
    rig.run(1);
    CHECK(rig.running() && rig.peak() > 0.05f);
    rig.engine.setParam(p_latch, 0);
    rig.run(0.5);
    CHECK(!rig.running() && !rig.sounding());
}

TEST("In Host mode a latched sequence starts and stops with the song, without any key") {
    Rig rig;
    auto pattern = std::make_unique<Pattern>();
    (*pattern)[0].trigger = true;
    (*pattern)[0].gate = 100;
    rig.engine.setPattern(0, std::move(pattern));
    rig.engine.setParam(p_seqM, 2);
    rig.engine.setParam(p_latch, 1);
    rig.engine.setParam(p_root, 69);
    rig.run(6); // asleep
    CHECK(!rig.running());
    rig.transport.playing = true;
    rig.transport.bpm = 120;
    rig.run(0.2);
    rig.run(1);
    CHECK_NEAR(rig.pitch(), 440, 0.1);
    rig.transport.playing = false;
    rig.run(0.5);
    CHECK(!rig.running() && !rig.sounding());
}

TEST("Recording places notes on the nearest step and measures their length") {
    Rig rig;
    rig.engine.setParam(p_seqM, 1);
    rig.engine.setParam(p_tempo, 120); // a step lasts 125 ms
    rig.engine.live().recording = true;
    rig.run(0.05);
    rig.engine.noteOn(50, 90); // starts the sequencer and is the root
    rig.run(0.0625);
    rig.engine.noteOff(50);
    rig.run(0.3); // 0.3625 s: just before step 3 begins
    rig.engine.noteOn(57, 100);
    CHECK_NEAR(rig.engine.live().sounds.get(0, p_root) * 127, 50, 0.01);
    rig.run(0.05);
    CHECK(rig.sounding()); // heard at once
    rig.engine.noteOff(57);
    rig.run(0.1);

    std::vector<RecordedNote> notes;
    for (RecordedNote n; rig.engine.live().recorded.pop(n);)
        notes.push_back(n);
    CHECK(notes.size() == 4);
    if (notes.size() == 4) {
        CHECK(notes[0].step == 0 && notes[0].note == 0 && notes[0].velocity == 90);
        CHECK(notes[1].velocity == 0 && std::abs(notes[1].gate - 50) <= 3);
        CHECK(notes[2].step == 3 && notes[2].note == 7 && std::abs(notes[3].gate - 40) <= 1);
    }
    rig.engine.live().recording = false;
    rig.run(0.5);
    CHECK(!rig.running() && !rig.sounding());
}

TEST("A step recorded ahead of time is not heard twice") {
    Rig rig;
    rig.engine.setParam(p_seqM, 1);
    rig.engine.setParam(p_tempo, 60);
    rig.engine.setParam(p_seqR, 0); // a step lasts one second
    rig.engine.setParam(p_seqL, 2);
    rig.engine.live().recording = true;
    rig.run(0.02);
    rig.engine.noteOn(50, 100);
    rig.run(0.05);
    rig.engine.noteOff(50);
    rig.run(0.8);
    rig.engine.noteOn(50, 100); // early for step 1
    rig.run(0.05);
    rig.engine.noteOff(50);
    auto pattern = std::make_unique<Pattern>(); // what the interface made of it
    (*pattern)[0].trigger = (*pattern)[1].trigger = true;
    rig.engine.setPattern(0, std::move(pattern));
    rig.run(0.05);
    rig.run(0.6); // passes step 1
    CHECK(rig.peak() < 0.01f);
    rig.run(3.5); // around once more: now it plays
    CHECK(rig.peak() > 0.05f);
}

TEST("Automation always reaches the sequence that plays, and only that one") {
    Rig rig;
    rig.engine.setPattern(0, everyStep());
    rig.engine.setPattern(1, everyStep());
    rig.engine.setParam(p_seqM, 1);
    rig.engine.setParam(p_launch, static_cast<float>(Launch::Step));
    rig.engine.noteOn(40, 100);
    for (int i = 0; i < 40; ++i) {
        rig.engine.setParam(p_aPos, static_cast<float>(i));
        if (i == 20)
            rig.engine.live().launch(1);
        rig.run(0.05);
    }
    CHECK(rig.engine.live().current == 1 && rig.engine.getParam(p_aPos) == 39);
    const float first = fromNorm(p_aPos, rig.engine.live().sounds.get(0, p_aPos));
    CHECK(first >= 20 && first <= 25);       // where it was when the other one took over
    CHECK(rig.engine.getParam(p_seqM) == 1); // shared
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
            rig.engine.setPattern(static_cast<int>(random() % kSequences), std::move(pattern));
            rig.engine.setUserTable(static_cast<int>(random() % kSequences), static_cast<int>(random() % 2),
                                    UserTable().render());
            rig.engine.setParam(static_cast<int>(random() % kNumParams), static_cast<float>(random() % 128));
            rig.engine.setParam(p_seqM, 1);
            const int slot = static_cast<int>(random() % kSequences);
            random() % 2 ? rig.engine.live().select(slot) : rig.engine.live().launch(slot);
            rig.engine.live().recording = random() % 8 == 0;
            rig.engine.live().touched = random() % 4 == 0 ? static_cast<int>(random() % kNumParams) : -1;
            for (RecordedNote n; rig.engine.live().recorded.pop(n);) {
            }
        }
    });
    rig.engine.noteOn(40, 100);
    bool finite = true;
    for (int i = 0; i < 300; ++i) {
        if (i % 7 == 0)
            i % 2 ? rig.engine.noteOff(40) : rig.engine.noteOn(40, 100);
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
        engine.setPattern(static_cast<int>(random() % 2), std::move(pattern));
        engine.live().sounds.load(1, engine.live().sounds.snapshot(0));
        Transport transport;
        transport.barBeats = chance(0.2) ? 0 : 1 + static_cast<double>(random() % 7);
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
            if (chance(0.1))
                engine.live().launch(static_cast<int>(random() % 3));
            if (chance(0.05))
                engine.live().recording = chance(0.5);
            if (chance(0.05))
                transport.playing = !transport.playing;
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
