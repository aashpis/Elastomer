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

namespace {

/// A rig with an arrangement of three sequences at 120 bpm: 0 lasts 4 beats, 1 lasts 2 beats, 2 lasts 3 beats.
struct SongRig : Rig {
    explicit SongRig(const char* text, SequencerMode mode) {
        LiveState& live = engine.live();
        live.used = 0b111;
        const int lengths[] = {16, 8, 12};
        for (int slot = 0; slot < 3; ++slot) {
            live.sounds.set(slot, p_seqL, toNorm(p_seqL, static_cast<float>(lengths[slot])));
            auto pattern = everyStep(); // one unbroken note, so that its pitch can be measured
            for (int i = 0; i < kSteps; ++i) {
                (*pattern)[i].gate = 100;
                (*pattern)[i].slide = i > 0;
            }
            engine.setPattern(slot, std::move(pattern));
        }
        engine.setParam(p_tempo, 120);
        engine.setParam(p_seqM, static_cast<float>(mode));
        engine.setParam(p_song, 1);
        engine.setSong(std::make_unique<Song>(Song::parse(text)));
        transport.bpm = 120;
        run(0.02);
    }

    void beats(double count) { run(count * 0.5, 64); }

    int current() const { return engine.live().current; }

    int block() const { return Telemetry::read(engine.telemetry().songBlock); }

    void startHost(double beat) {
        transport.beat = beat;
        transport.playing = true;
    }
};

} // namespace

TEST("The arrangement plays its blocks in order, repeats and transposes them, and starts again") {
    SongRig rig("loop;0,1,0;1,2,12", SequencerMode::Key); // 4 + 4 beats
    rig.engine.noteOn(57, 127);
    for (int pass = 0; pass < 3; ++pass) {
        rig.beats(0.1);
        CHECK(rig.current() == 0 && rig.block() == 0 && rig.step() == 0);
        rig.beats(1);
        CHECK_NEAR(rig.pitch(), 220, 2);
        rig.beats(2.85);
        CHECK(rig.block() == 0 && rig.step() == 15);
        rig.beats(0.15);
        CHECK(rig.current() == 1 && rig.block() == 1 && rig.step() == 0);
        rig.beats(1);
        CHECK_NEAR(rig.pitch(), 440, 4);
        rig.beats(1);
        CHECK(rig.block() == 1 && rig.step() == 0 && Telemetry::read(rig.engine.telemetry().songRepeat) == 1);
        CHECK_NEAR(Telemetry::read(rig.engine.telemetry().songProgress), 0.525, 0.01);
        rig.beats(1.9);
    }
    rig.engine.noteOff(57);
    rig.run(0.01);
    CHECK(!rig.running() && rig.block() == -1);
}

TEST("The same sequence twice in a row starts again and takes the new transposition") {
    SongRig rig("loop;2,1,0;2,1,-12", SequencerMode::Key);
    rig.engine.noteOn(69, 127);
    rig.beats(0.5);
    rig.beats(1);
    CHECK_NEAR(rig.pitch(), 440, 4);
    rig.beats(1.6);
    CHECK(rig.block() == 1 && rig.step() == 0);
    rig.beats(1);
    CHECK_NEAR(rig.pitch(), 220, 4);
}

TEST("In Host mode the arrangement follows the song by itself, wherever playback starts or jumps to") {
    SongRig rig("once;0,1,0;1,2,0;2,1,0", SequencerMode::Host); // blocks at 0, 4 and 8, end at 11
    rig.beats(1);
    CHECK(!rig.running());
    rig.startHost(6.27); // second repeat of the second block, second step
    rig.beats(0.1);
    CHECK(rig.running() && rig.current() == 1 && rig.block() == 1 && rig.step() == 1);
    rig.beats(2);
    CHECK(rig.current() == 2 && rig.step() == 1);
    rig.transport.beat = 1.01;
    rig.beats(0.1);
    CHECK(rig.current() == 0 && rig.step() == 4);
    rig.transport.beat = 10.5;
    rig.beats(1); // over the end
    CHECK(rig.block() == -1 && rig.current() == 2);
    rig.beats(16);
    rig.beats(0.5);
    CHECK(rig.peak() == 0); // asleep, although the host still plays
    rig.transport.beat = 3.9;
    rig.beats(0.2);
    CHECK(rig.current() == 1 && rig.step() == 0 && rig.peak() > 0.05f);
    rig.transport.playing = false;
    rig.beats(0.1);
    CHECK(!rig.running());
    rig.startHost(-2); // count-in
    rig.beats(1.9);
    CHECK(rig.block() == -1);
    rig.beats(0.2);
    CHECK(rig.block() == 0 && rig.step() == 0);
}

TEST("Without Loop the arrangement stops at its end in Key mode, even with the key still down") {
    SongRig rig("once;1,1,0", SequencerMode::Key);
    rig.engine.setParam(p_latch, 1);
    rig.engine.noteOn(60, 100);
    rig.beats(1.9);
    CHECK(rig.running());
    rig.beats(0.2);
    CHECK(!rig.running());
    rig.beats(12);
    CHECK(rig.peak() < 1e-4f || !rig.sounding());
    rig.engine.noteOff(60);
    rig.engine.noteOn(60, 100); // from the start again
    rig.beats(0.1);
    CHECK(rig.running() && rig.block() == 0 && rig.step() == 0);
}

TEST("An empty slot in the arrangement is a bar of silence") {
    SongRig rig("loop;0,1,0;9,1,0;1,1,0", SequencerMode::Key);
    rig.engine.noteOn(60, 100);
    rig.beats(5);
    CHECK(rig.block() == 1 && rig.current() == 0 && rig.running() && !rig.sounding());
    rig.beats(3.1);
    CHECK(rig.block() == 2 && rig.current() == 1 && rig.step() == 0 && rig.sounding());
}

TEST("Switching the arrangement on and off while playing never bursts, hangs or gets lost") {
    SongRig rig("loop;9,4,0;1,1,0", SequencerMode::Key); // begins with a long rest
    rig.engine.setParam(p_song, 0);
    rig.engine.noteOn(60, 100);
    rig.beats(2.6);
    rig.engine.setParam(p_song, 1);
    rig.beats(5);
    CHECK(rig.block() == 0 && !rig.sounding()); // from the start
    rig.engine.setParam(p_song, 0);
    rig.beats(0.3);
    CHECK(rig.running() && rig.sounding() && rig.block() == -1);
    const int before = rig.step();
    rig.beats(0.25);
    CHECK(rig.step() == (before + 1) % 16);
    rig.engine.noteOff(60);
    rig.beats(4);
    CHECK(!rig.sounding() && !rig.running());
}

TEST("Editing the arrangement or a sequence while it plays keeps to the song position") {
    SongRig rig("loop;0,2,0;1,1,0", SequencerMode::Host);
    rig.startHost(0);
    rig.beats(6.1);
    CHECK(rig.block() == 0 && rig.step() == 8);
    rig.engine.setSong(std::make_unique<Song>(Song::parse("loop;1,1,0;2,2,0"))); // blocks at 0 and 2
    rig.beats(0.2);
    CHECK(rig.block() == 1 && rig.current() == 2 && rig.step() == 5);
    rig.engine.live().sounds.set(1, p_seqL, toNorm(p_seqL, 16)); // blocks at 0 and 4 now
    rig.beats(0.2);
    CHECK(rig.block() == 1 && rig.step() == 9);
    rig.engine.setSong(std::make_unique<Song>()); // nothing left: the sequence goes on alone
    rig.beats(0.5);
    CHECK(rig.block() == -1);
}

TEST("The Sequence parameter launches like a click, ignores empty slots and yields to the arrangement") {
    SongRig rig("loop;0,1,0;1,1,0", SequencerMode::Host);
    rig.engine.setParam(p_song, 0);
    rig.engine.setParam(p_latch, 1);
    rig.engine.setParam(p_launch, 3); // next bar
    CHECK(rig.engine.getParam(p_seqN) == 1);
    rig.engine.setParam(p_seqN, 3); // nothing runs, so at once
    rig.run(0.01);
    CHECK(rig.current() == 2 && rig.engine.getParam(p_seqN) == 3);
    rig.startHost(0);
    rig.beats(1);
    rig.engine.setParam(p_seqN, 2);
    rig.beats(1);
    CHECK(rig.current() == 2 && rig.engine.getParam(p_seqN) == 2); // reads back what was asked for
    rig.beats(2.1);
    CHECK(rig.current() == 1 && rig.step() == 0);
    rig.engine.setParam(p_seqN, 12); // empty
    rig.beats(4);
    CHECK(rig.current() == 1 && rig.engine.getParam(p_seqN) == 2);
    rig.engine.setParam(p_seqN, 1);
    rig.engine.setParam(p_seqN, 2); // changed its mind
    rig.beats(4);
    CHECK(rig.current() == 1);
    rig.engine.setParam(p_song, 1);
    rig.transport.beat = 0;
    rig.engine.setParam(p_seqN, 3);
    rig.beats(4.1);
    CHECK(rig.current() == 1 && rig.block() == 1);
}

TEST("Launch keys choose sequences and make no sound, but only when they are turned on") {
    Rig rig;
    rig.engine.live().used = 0b1011;
    rig.engine.noteOn(1, 100);
    rig.run(0.1);
    CHECK(rig.sounding() && rig.engine.live().current == 0);
    rig.engine.setParam(p_keys, 1);
    rig.engine.noteOff(1); // was a note when it went down
    rig.run(1);
    CHECK(!rig.sounding());
    rig.engine.noteOn(3, 100);
    rig.run(0.1);
    CHECK(rig.engine.live().current == 3 && !rig.sounding());
    rig.engine.noteOff(3);
    rig.engine.noteOn(2, 100); // empty slot
    rig.run(0.1);
    CHECK(rig.engine.live().current == 3);
    rig.engine.noteOn(16, 100);
    rig.run(0.1);
    CHECK(rig.sounding());
}

// ------------------------------------------------------------------------------------------------------------- master

namespace {

struct Stereo {
    std::vector<float> left, right;
};

/// Runs a signal through the master chain in chunks.
Stereo throughMaster(MasterChain& chain, const std::vector<float>& input, const ParamValues& knobs) {
    Stereo out{input, input};
    for (size_t at = 0; at + kChunk <= input.size(); at += kChunk)
        chain.process({&out.left[at], &out.right[at], kChunk}, knobs, 48000);
    return out;
}

ParamValues masterDefaults() {
    ParamValues knobs{};
    for (int p = 0; p < kNumParams; ++p)
        knobs[static_cast<size_t>(p)] = toNorm(p, paramInfo(p).def);
    return knobs;
}

std::vector<float> sine(double hz, float level, size_t samples = 48000) {
    std::vector<float> wave(samples);
    for (size_t i = 0; i < samples; ++i)
        wave[i] = level * static_cast<float>(std::sin(2 * 3.14159265358979 * hz * static_cast<double>(i) / 48000));
    return wave;
}

float loudest(const std::vector<float>& x, size_t from = 0) {
    float peak = 0;
    for (size_t i = from; i < x.size(); ++i)
        peak = std::max(peak, std::fabs(x[i]));
    return peak;
}

/// Root mean square. Unlike the highest sample, it is right for high frequencies too.
float level(const std::vector<float>& x, size_t from) {
    float sum = 0;
    for (size_t i = from; i < x.size(); ++i)
        sum += x[i] * x[i];
    return std::sqrt(sum / static_cast<float>(x.size() - from));
}

} // namespace

TEST("The master chain changes nothing at all while it is off, also after it was on") {
    MasterChain chain;
    ParamValues knobs = masterDefaults();
    knobs[p_mLowG] = knobs[p_mGain] = knobs[p_mMake] = 1;
    const std::vector<float> input = sine(90, 0.9f);
    CHECK(throughMaster(chain, input, knobs).left == input);
    knobs[p_eqOn] = knobs[p_cmpOn] = knobs[p_limOn] = 1;
    CHECK(throughMaster(chain, input, knobs).left != input);
    knobs[p_eqOn] = knobs[p_cmpOn] = knobs[p_limOn] = 0;
    throughMaster(chain, input, knobs); // fades out
    CHECK(throughMaster(chain, input, knobs).left == input);
}

TEST("The equalizer does what its curve shows") {
    for (int band = 0; band < 3; ++band)
        for (float gain : {0.0f, 1.0f})
            for (double hz : {40.0, 100.0, 700.0, 1000.0, 5000.0, 12000.0}) {
                MasterChain chain;
                ParamValues knobs = masterDefaults();
                knobs[p_eqOn] = 1;
                knobs[static_cast<size_t>(p_mLowG + 2 * band)] = gain;
                const auto at = [&](int p) { return knobs[static_cast<size_t>(p)]; };
                const Stereo out = throughMaster(chain, sine(hz, 0.05f), knobs);
                const float measured = 20 * std::log10(level(out.left, 24000) / level(sine(hz, 0.05f), 24000));
                CHECK_NEAR(measured, MasterEq::responseDb(masterEqBands(at), static_cast<float>(hz)), 0.05);
            }
}

TEST("The compressor turns down what is above the threshold, by its ratio") {
    MasterChain chain;
    ParamValues knobs = masterDefaults(); // -18 dB, 3 : 1
    knobs[p_cmpOn] = 1;
    const Stereo loud = throughMaster(chain, sine(1000, 0.5f), knobs); // -6 dB, 12 above
    CHECK_NEAR(20 * std::log10(loudest(loud.left, 24000)), -14, 0.7);
    CHECK_NEAR(chain.compressionDb(), 8, 0.7);
    chain.reset();
    const std::vector<float> quiet = sine(1000, 0.05f);
    CHECK_NEAR(loudest(throughMaster(chain, quiet, knobs).left, 24000), 0.05, 0.0005);
    knobs[p_mMix] = 0;
    chain.reset();
    CHECK_NEAR(loudest(throughMaster(chain, sine(1000, 0.5f), knobs).left, 24000), 0.5, 0.001);
}

TEST("Nothing gets past the ceiling of the limiter, and steady bass stays clean") {
    std::mt19937 random(3);
    std::vector<float> noise(48000);
    for (size_t i = 0; i < noise.size(); ++i)
        noise[i] = (static_cast<float>(random() % 20001) / 10000 - 1) * (i / 4000 % 2 == 0 ? 1.0f : 0.05f);
    for (float ceiling : {0.0f, 0.5f, 1.0f}) {
        MasterChain chain;
        ParamValues knobs = masterDefaults();
        knobs[p_limOn] = knobs[p_mGain] = 1;
        knobs[p_mCeil] = ceiling;
        CHECK(loudest(throughMaster(chain, noise, knobs).left, 480) <= dbToGain(units::ceilingDb(ceiling)) * 1.0001f);
    }
    MasterChain chain;
    ParamValues knobs = masterDefaults();
    knobs[p_limOn] = 1;
    knobs[p_mGain] = 0.5f; // +12 dB
    knobs[p_mLRel] = 0;    // the fastest release is the hardest case
    const std::vector<float> input = sine(45, 0.8f), output = throughMaster(chain, input, knobs).left;
    const float gain = loudest(output, 24000) / 0.8f;
    float error = 0;
    for (size_t i = 24000; i < input.size(); ++i)
        error = std::max(error, std::fabs(output[i] - gain * input[i]));
    CHECK(error < 0.02f);
}

// --------------------------------------------------------------------------------------------------------------- rack

namespace {

struct RackRig {
    EffectRack rack;
    ParamValues values{};
    EffectContext context;

    explicit RackRig(EffectType type) {
        rack.prepare(48000);
        load(0, type);
    }

    void load(int slot, EffectType type) {
        rack.load(slot, type);
        for (int k = 0; k < kSlotKnobs; ++k)
            set(slot, k, effectInfo(type).knobs[static_cast<size_t>(k)].def / 127);
    }

    void set(int slot, int knob, float value) { values[static_cast<size_t>(slotParam(slot, knob))] = value; }

    Stereo run(const std::vector<float>& left, const std::vector<float>& right) {
        Stereo out{left, right};
        for (size_t at = 0; at + kChunk <= left.size(); at += kChunk) {
            rack.process({&out.left[at], &out.right[at], kChunk}, values, context);
            if (context.beat >= 0)
                context.beat += kChunk * static_cast<double>(context.bpm) / (60.0 * 48000);
        }
        return out;
    }

    Stereo run(const std::vector<float>& both) { return run(both, both); }
};

/// Strength of one frequency from sample `from` on; 1 for a full-scale sine.
float strength(const std::vector<float>& x, double hz, size_t from) {
    double re = 0, im = 0;
    for (size_t i = from; i < x.size(); ++i) {
        const double turn = 2 * 3.14159265358979 * hz * static_cast<double>(i) / 48000;
        re += static_cast<double>(x[i]) * std::cos(turn);
        im += static_cast<double>(x[i]) * std::sin(turn);
    }
    return static_cast<float>(2 * std::hypot(re, im) / static_cast<double>(x.size() - from));
}

std::vector<float> whiteNoise(size_t samples, float level, unsigned seed = 5) {
    std::mt19937 random(seed);
    std::vector<float> x(samples);
    for (float& v : x)
        v = level * (static_cast<float>(random() % 20001) / 10000 - 1);
    return x;
}

} // namespace

TEST("An empty rack and a switched-off effect change nothing at all") {
    const std::vector<float> input = whiteNoise(4800, 0.8f);
    RackRig empty(EffectType::None);
    CHECK(empty.run(input).left == input);
    RackRig off(EffectType::Comb);
    off.run(input);
    off.rack.setOn(0, false);
    off.run(input); // fades out
    CHECK(off.run(input).left == input);
    off.rack.setOn(0, true);
    CHECK(off.run(input).left != input);
}

TEST("No effect explodes or falls silent for good, whatever its knobs do") {
    std::mt19937 random(11);
    const std::vector<float> noise = whiteNoise(24000, 0.9f), silence(48000 * 2, 0.0f);
    for (int t = 1; t < kEffectTypes; ++t) {
        RackRig rig(static_cast<EffectType>(t));
        for (int round = 0; round < 12; ++round) {
            for (int k = 0; k < kMixKnob; ++k)
                rig.set(0, k, round == 0 ? 0.0f : round == 1 ? 1.0f : static_cast<float>(random() % 1001) / 1000);
            rig.set(0, kMixKnob, 1);
            rig.context.bpm = round % 3 == 0 ? 20.0f : 300.0f;
            rig.context.pitch = static_cast<float>(random() % 128);
            rig.context.beat = round % 2 == 0 ? static_cast<double>(random() % 100) : -1;
            const Stereo out = rig.run(noise, whiteNoise(24000, 0.9f, 77));
            const float peak = std::max(loudest(out.left), loudest(out.right));
            CHECK(std::isfinite(level(out.left, 0)) && std::isfinite(level(out.right, 0)) && peak < 60);
            if (!(peak < 60))
                std::printf("      %s: %f\n", effectInfo(static_cast<EffectType>(t)).name, static_cast<double>(peak));
        }
        rig.load(0, static_cast<EffectType>(t)); // back to its first settings, as good as new
        rig.context = {};
        rig.run(silence);
        CHECK(level(rig.run(noise).left, 12000) > 0.02f);
    }
}

TEST("Loading, exchanging and switching effects does not click") {
    const std::vector<float> tone = sine(110, 0.5f, 9600);
    const auto biggestStep = [](const std::vector<float>& x) {
        float step = 0;
        for (size_t i = 1; i < x.size(); ++i)
            step = std::max(step, std::fabs(x[i] - x[i - 1]));
        return step;
    };
    // Effects that keep a sine a sine, so that every edge must come from the exchange.
    for (EffectType type : {EffectType::Chorus, EffectType::Phaser, EffectType::Vowel, EffectType::Widener,
                            EffectType::Reverb, EffectType::Delay, EffectType::Transient}) {
        RackRig rig(EffectType::None);
        std::vector<float> all;
        const auto play = [&] {
            const Stereo out = rig.run(tone);
            all.insert(all.end(), out.left.begin(), out.left.end());
        };
        play();
        rig.load(0, type);
        play();
        rig.rack.setOn(0, false);
        play();
        rig.rack.setOn(0, true);
        play();
        rig.load(0, EffectType::None);
        play();
        CHECK(biggestStep(all) < 0.06f); // the sine itself moves by 0.0072
        if (biggestStep(all) >= 0.06f)
            std::printf("      %s: %f\n", effectInfo(type).name, static_cast<double>(biggestStep(all)));
    }
}

TEST("The frequency shifter moves a tone up or down and leaves no mirror image") {
    for (float shift : {200.0f, -300.0f}) {
        RackRig rig(EffectType::Shifter);
        rig.set(0, 0, 0.5f + 0.5f * std::cbrt(shift / 2000));
        const Stereo out = rig.run(sine(1000, 0.5f));
        CHECK_NEAR(strength(out.left, 1000 + static_cast<double>(shift), 24000), 0.5, 0.01);
        CHECK(strength(out.left, 1000 - static_cast<double>(shift), 24000) < 0.005f);
        CHECK(strength(out.left, 1000, 24000) < 0.005f);
    }
}

TEST("The comb rings at the note that is played") {
    for (float pitch : {40.0f, 57.0f, 69.0f}) {
        RackRig rig(EffectType::Comb);
        rig.context.pitch = pitch;
        rig.set(0, 3, 0); // no spread
        rig.set(0, 7, 1);
        rig.run(std::vector<float>(480, 0.0f));
        std::vector<float> click(48000, 0.0f);
        click[0] = 1;
        const Stereo out = rig.run(click);
        const double hz = static_cast<double>(noteToHz(pitch));
        const float inTune = strength(out.left, hz, 2400);
        CHECK(inTune > strength(out.left, hz * 1.002, 2400) && inTune > strength(out.left, hz * 0.998, 2400));
    }
}

TEST("Stutter repeats the first slice of each round in time with the song") {
    RackRig rig(EffectType::Stutter); // 1/16, 4 repeats
    rig.context.beat = 0;
    rig.context.bpm = 120; // a slice is 6000 samples
    const std::vector<float> noise = whiteNoise(48000, 0.5f);
    const Stereo out = rig.run(noise);
    const auto same = [&](size_t a, size_t b) {
        float difference = 0;
        for (size_t i = 1000; i < 5000; ++i) // away from the short fades
            difference = std::max(difference, std::fabs(out.left[a + i] - noise[b + i]));
        return difference < 0.05f;
    };
    CHECK(same(0, 0) && same(6000, 0) && same(18000, 0));
    CHECK(same(24000, 24000) && same(30000, 24000) && !same(30000, 0));

    RackRig locked(EffectType::Stutter); // only while a step holds Active
    locked.context.beat = 0;
    locked.set(0, 5, 0);
    CHECK(locked.run(noise).left == noise);
    locked.set(0, 5, 1);
    const Stereo caught = locked.run(noise);
    float difference = 0;
    for (size_t i = 1000; i < 5000; ++i)
        difference = std::max(difference, std::fabs(caught.left[6000 + i] - noise[i]));
    CHECK(difference < 0.05f);
}

TEST("The widener keeps the mono sum and turns width zero into mono") {
    const std::vector<float> left = whiteNoise(24000, 0.5f, 1), right = whiteNoise(24000, 0.5f, 2);
    RackRig rig(EffectType::Widener);
    rig.set(0, 0, 1);
    rig.set(0, 1, 1);
    const Stereo wide = rig.run(left, right);
    float error = 0;
    for (size_t i = 4800; i < left.size(); ++i)
        error = std::max(error, std::fabs(wide.left[i] + wide.right[i] - left[i] - right[i]));
    CHECK(error < 1e-4f && level(wide.left, 0) > 1.2f * level(left, 0));
    rig.set(0, 0, 0);
    rig.set(0, 1, 0);
    rig.run(left, right);
    const Stereo narrow = rig.run(left, right);
    CHECK(std::equal(narrow.left.begin() + 4800, narrow.left.end(), narrow.right.begin() + 4800,
                     [](float a, float b) { return std::fabs(a - b) < 1e-3f; }));
}

TEST("The transient shaper makes hits sharper and tails longer") {
    std::vector<float> hits(48000);
    for (size_t i = 0; i < hits.size(); ++i)
        hits[i] = 0.3f * std::exp(-static_cast<float>(i % 12000) / 2500) * std::sin(static_cast<float>(i) * 0.05f);
    const auto part = [](const std::vector<float>& x, size_t from, size_t to) {
        return level(std::vector<float>(x.begin() + static_cast<long>(from), x.begin() + static_cast<long>(to)), 0);
    };
    const auto ratio = [&](float attack, float sustain) {
        RackRig rig(EffectType::Transient);
        rig.set(0, 0, attack);
        rig.set(0, 1, sustain);
        const std::vector<float> out = rig.run(hits).left;
        return part(out, 24000, 24400) / part(out, 30000, 34000);
    };
    const float plain = ratio(0.5f, 0.5f);
    CHECK(ratio(1, 0.5f) > 1.3f * plain && ratio(0, 0.5f) < 0.8f * plain && ratio(0.5f, 1) < 0.8f * plain);
}

TEST("The vowel filter speaks: an A is open, an I is closed") {
    const std::vector<float> noise = whiteNoise(48000, 0.3f);
    const auto at = [&](float vowel, double hz) {
        RackRig rig(EffectType::Vowel);
        rig.set(0, 0, vowel);
        const std::vector<float> out = rig.run(noise).left;
        float sum = 0;
        for (double f = hz * 0.95; f < hz * 1.05; f += hz * 0.01)
            sum += strength(out, f, 4800);
        return sum;
    };
    CHECK(at(0, 700) > 2 * at(0, 280) && at(0.5f, 280) > 2 * at(0.5f, 700) && at(0.5f, 2250) > 2 * at(1, 2250));
}

// ----------------------------------------------------------------------------------------------------------- sections

TEST("Sections that are off are skipped while the timing goes on") {
    SongRig rig("loop", SequencerMode::Key);
    rig.engine.setParam(p_song, 0);
    LiveState& live = rig.engine.live();
    live.sounds.set(0, p_seqL, 1); // 64 steps
    live.sounds.set(0, p_sec2, 0);
    live.sounds.set(0, p_sec4, 0);
    rig.engine.noteOn(60, 100);
    rig.beats(3.9);
    CHECK(rig.step() == 15);
    rig.beats(0.2);
    CHECK(rig.step() == 32); // section 3 follows section 1
    rig.beats(3.95);
    CHECK(rig.step() == 0);
    rig.beats(4);
    CHECK(rig.step() == 32);
    live.sounds.set(0, p_sec3, 0); // turned off while it plays
    rig.beats(0.01);
    CHECK(rig.step() == 0);
    rig.beats(0.25);
    CHECK(rig.step() == 1);
    live.sounds.set(0, p_sec2, 1);
    rig.beats(4);
    CHECK(rig.step() < 32 && rig.running());
}

TEST("Sequences keep their own length and rate, also in the arrangement") {
    SongRig rig("loop;0,1,0;1,1,0", SequencerMode::Host);
    LiveState& live = rig.engine.live();
    live.sounds.set(0, p_seqL, toNorm(p_seqL, 48));
    live.sounds.set(0, p_sec2, 0); // 32 of 48 steps
    live.sounds.set(1, p_seqL, toNorm(p_seqL, 6));
    live.sounds.set(1, p_seqR, toNorm(p_seqR, 1)); // eighths: 3 beats
    rig.startHost(0);
    rig.beats(7.9);
    CHECK(rig.block() == 0 && rig.step() == 47);
    rig.beats(0.2);
    CHECK(rig.block() == 1 && rig.step() == 0);
    rig.beats(2.8);
    CHECK(rig.block() == 1 && rig.step() == 5);
    rig.beats(0.2);
    CHECK(rig.block() == 0 && rig.step() == 0);
}

TEST("A sequence whose notes are all in skipped sections lets keys play directly") {
    Rig rig;
    auto pattern = std::make_unique<Pattern>();
    (*pattern)[20].trigger = true;
    rig.engine.setPattern(0, std::move(pattern));
    rig.engine.setParam(p_seqM, 1);
    rig.engine.setParam(p_seqL, 32);
    rig.engine.setParam(p_sec2, 0);
    rig.run(0.01);
    rig.engine.noteOn(60, 100);
    rig.run(0.05);
    CHECK(rig.sounding() && !rig.running());
}

TEST("Slot knobs belong to the sequence and can be locked, while the loaded effects are shared") {
    Rig rig;
    Rack rack;
    rack[1].type = EffectType::Widener;
    rig.engine.setRack(rack);
    LiveState& live = rig.engine.live();
    live.used = 0b11;
    live.sounds.set(0, slotParam(1, 7), 0.25f);
    live.sounds.set(1, slotParam(1, 7), 0.75f);
    auto pattern = std::make_unique<Pattern>();
    (*pattern)[0].trigger = true;
    (*pattern)[2].trigger = true;
    (*pattern)[2].locks.set(slotParam(1, 7), 1.0f);
    rig.engine.setPattern(0, std::move(pattern));
    rig.engine.setParam(p_seqM, 1);
    rig.engine.setParam(p_tempo, 120);
    rig.run(0.01);
    rig.engine.noteOn(60, 100);
    const auto heard = [&] { return Telemetry::read(live.telemetry.values[static_cast<size_t>(slotParam(1, 7))]); };
    rig.run(0.05);
    CHECK_NEAR(heard(), 0.25, 0.001);
    rig.run(0.25);
    CHECK_NEAR(heard(), 1, 0.001);
    CHECK(Telemetry::read(live.telemetry.lockedStep) == 2);
    rig.engine.noteOff(60);
    live.launch(1);
    rig.run(0.1);
    CHECK_NEAR(heard(), 0.75, 0.001);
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
            rig.engine.live().used = random() | 1;
            Rack rack;
            rack[static_cast<int>(random() % kRackSlots)] = {static_cast<EffectType>(random() % kEffectTypes),
                                                             random() % 4 != 0};
            rig.engine.setRack(rack);
            rig.engine.setSong(
                std::make_unique<Song>(Song::parse(random() % 2 ? "loop;0,1,0;3,2,5;9,1,0" : "once;1,1,1")));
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
        engine.live().used = 0b11;
        Song song;
        song.loops = chance(0.5);
        for (int i = 0; i < static_cast<int>(random() % 5); ++i)
            song.blocks.push_back({static_cast<int>(random() % 3), 1 + static_cast<int>(random() % 3),
                                   static_cast<int>(random() % 49) - 24});
        engine.setSong(std::make_unique<Song>(song));
        Rack rack;
        for (int i = 0; i < kRackSlots; ++i)
            rack[i] = {static_cast<EffectType>(random() % kEffectTypes), chance(0.8f)};
        engine.setRack(rack);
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
                engine.setParam(static_cast<int>(random() % 185) - 5, chance(0.1) ? NAN : unit() * 127);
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
