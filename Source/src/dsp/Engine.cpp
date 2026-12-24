#include "Engine.hpp"

namespace elasto {
namespace {

constexpr float kKnobSmoothing = 0.004f; ///< seconds
constexpr float kInaudible = 1e-6f;      ///< -120 dB
constexpr float kLongestTail = 4.6f;     ///< seconds of silence after which no echo can follow any more
constexpr float kPeakFall = 0.25f;       ///< seconds

float peakOf(const float* x, int samples) {
    float peak = 0;
    for (int i = 0; i < samples; ++i)
        peak = std::max(peak, std::fabs(x[i]));
    return peak;
}

} // namespace

Engine::Engine() {
    for (int id = 0; id < kNumParams; ++id) {
        const float value = toNorm(id, paramInfo(id).def);
        targets_[static_cast<size_t>(id)].store(value, std::memory_order_relaxed);
        knobs_[static_cast<size_t>(id)] = value;
    }
    for (int i = 0; i < kTables; ++i) // user slots play a plain wave until something is drawn or loaded
        tables_[static_cast<size_t>(i)] = &factoryTable(i < kFactoryTables ? i : 0);
    prepare(sampleRate_);
}

void Engine::prepare(double sampleRate) {
    sampleRate_ = static_cast<float>(sampleRate);
    effects_.prepare(sampleRate_);
    reset();
}

void Engine::reset() {
    for (int i = 0; i < kVoices; ++i) {
        voices_[static_cast<size_t>(i)] = Voice();
        voices_[static_cast<size_t>(i)].seed(i);
    }
    held_.clear();
    sequencer_.clear();
    effects_.reset();
    for (Decimator& d : decimators_)
        d.reset();
    lead_ = 0;
    quietSamples_ = 0;
    pitchBend_ = modWheel_ = 0;
}

// ---------------------------------------------------------------------------------------------------------- parameters

void Engine::setParam(int id, float value) {
    if (id < 0 || id >= kNumParams)
        return;
    targets_[static_cast<size_t>(id)].store(toNorm(id, sanitise(id, value)), std::memory_order_relaxed);
}

float Engine::getParam(int id) const {
    return id >= 0 && id < kNumParams ? fromNorm(id, target(id)) : 0.0f;
}

void Engine::setUserTable(int slot, std::unique_ptr<Wavetable> table) {
    if (slot >= 0 && slot < kUserTables && table)
        tableBoxes_[static_cast<size_t>(slot)].publish(std::move(table));
}

void Engine::collectPublished() {
    patternBox_.collect(pattern_);
    for (size_t slot = 0; slot < kUserTables; ++slot)
        if (tableBoxes_[slot].collect(userTables_[slot]))
            tables_[kFactoryTables + slot] = userTables_[slot].get();
}

void Engine::updateKnobs(int samples) {
    if (knobsSettled_)
        return;
    const float amount = smoothingCoeff(kKnobSmoothing, sampleRate_, static_cast<float>(samples));
    bool settled = true;
    for (int id = 0; id < kNumParams; ++id) {
        float& knob = knobs_[static_cast<size_t>(id)];
        const float goal = target(id), distance = goal - knob;
        const bool arrives = paramInfo(id).isStepped() || std::fabs(distance) * (1 - amount) < 1e-5f;
        knob = arrives ? goal : knob + distance * amount;
        settled &= arrives;
    }
    knobsSettled_ = settled;
}

const LockRow* Engine::activeLocks() const {
    // Looked up every time instead of being remembered: the pattern can be replaced between two chunks.
    const int step = sequencer_.lockedStep();
    return step >= 0 && sequencerMode() != SequencerMode::Off ? &(*pattern_)[step].locks : nullptr;
}

int Engine::currentChoice(int id) const {
    const LockRow* const locks = activeLocks();
    return stepIndex(id, locks != nullptr && locks->has(id) ? locks->at(id) : target(id));
}

// --------------------------------------------------------------------------------------------------------------- notes

void Engine::startVoice(int index, int note, int velocity, bool legato, bool overlapping) {
    enum Glide { kGlideOff, kGlideLegato, kGlideAlways };

    Voice& voice = voices_[static_cast<size_t>(index)];
    const int glide = currentChoice(p_portM);

    NoteStart start;
    start.note = note;
    start.velocity = static_cast<float>(velocity) / 127.0f;
    start.glide = voice.hasPlayed() && (glide == kGlideAlways || (glide == kGlideLegato && (overlapping || legato)));
    start.glideFrom = voices_[static_cast<size_t>(lead_)].pitch();
    start.resetPhase = currentChoice(p_phase) == 1;

    voice.setAge(++voiceCounter_);
    lead_ = index;
    if (legato && voice.isActive())
        voice.continueWith(start);
    else
        voice.start(start);
}

int Engine::pickPolyVoice() const {
    int best = 0;
    const auto rank = [this](int i) { // lower is better: free, then releasing, then the oldest
        const Voice& v = voices_[static_cast<size_t>(i)];
        return !v.isActive() ? 0 : v.isReleased() ? 1 : 2;
    };
    for (int i = 1; i < kVoices; ++i) {
        const int a = rank(i), b = rank(best);
        const bool older = voices_[static_cast<size_t>(i)].age() < voices_[static_cast<size_t>(best)].age();
        if (a < b || (a == b && a > 0 && older))
            best = i;
    }
    return best;
}

void Engine::noteOn(int note, int velocity) {
    followModeChanges();
    note = std::clamp(note, 0, 127);
    velocity = std::clamp(velocity, 1, 127);
    const bool first = held_.empty();
    held_.press(note);
    lastVelocity_ = velocity;

    if (sequencerMode() != SequencerMode::Off) {
        if (first)
            sequencer_.start();
        return;
    }
    const VoiceMode mode = voiceMode();
    if (mode == VoiceMode::Poly)
        startVoice(pickPolyVoice(), note, velocity, false, !first);
    else
        startVoice(0, note, velocity, mode == VoiceMode::Legato && !first && voices_[0].isActive(), !first);
}

void Engine::noteOff(int note) {
    followModeChanges();
    held_.lift(note);
    if (sequencerMode() != SequencerMode::Off) {
        if (held_.empty()) {
            sequencer_.stop();
            voices_[0].release();
        }
        return;
    }
    if (held_.pedal()) {
        held_.sustain(note);
        return;
    }
    const VoiceMode mode = voiceMode();
    if (mode != VoiceMode::Poly && !held_.empty()) {
        if (voices_[0].note() == note) // fall back to the key that is still down
            startVoice(0, held_.newest(), lastVelocity_, mode == VoiceMode::Legato, true);
        return;
    }
    for (Voice& v : voices_)
        if (mode != VoiceMode::Poly || v.note() == note)
            v.release();
}

void Engine::sustainPedal(bool down) {
    held_.setPedal(down);
    if (down)
        return;
    for (Voice& v : voices_)
        if (held_.isSustained(v.note()) && !held_.contains(v.note()))
            v.release();
    held_.clearSustained();
}

void Engine::allNotesOff() {
    held_.clear();
    sequencer_.stop();
    releaseAll();
}

void Engine::releaseAll() {
    for (Voice& v : voices_)
        v.release();
}

bool Engine::anyVoiceActive() const {
    return std::any_of(voices_.begin(), voices_.end(), [](const Voice& v) { return v.isActive(); });
}

/// Notes that the new mode would never release must not hang.
void Engine::followModeChanges() {
    const SequencerMode sequencer = sequencerMode();
    const bool wasOn = lastSequencerMode_ != SequencerMode::Off, isOn = sequencer != SequencerMode::Off;
    lastSequencerMode_ = sequencer;
    if (wasOn != isOn) {
        releaseAll();
        sequencer_.clear();
        if (isOn && !held_.empty())
            sequencer_.start();
    }
    const VoiceMode mode = voiceMode();
    if ((mode == VoiceMode::Poly) != (lastVoiceMode_ == VoiceMode::Poly))
        releaseAll();
    lastVoiceMode_ = mode;
}

void Engine::sequencerNote(const Step& step) {
    if (held_.empty())
        return;
    const int note = std::clamp(held_.newest() + step.note, 0, 127);
    const int velocity = std::max(1, step.velocity * lastVelocity_ / 127);
    startVoice(0, note, velocity, step.slide && voices_[0].isActive(), step.slide);
}

// --------------------------------------------------------------------------------------------------------------- audio

VoiceContext Engine::contextFor(int voice) {
    return {knobs_,        voice == 0 ? activeLocks() : nullptr,
            tables_,       sampleRate_,
            bpm_,          pitchBend_,
            modWheel_,     lfoClock_,
            voice == lead_};
}

void Engine::process(float* left, float* right, int samples, const Transport& transport) {
    if (samples <= 0)
        return;
    collectPublished();
    followModeChanges();
    bpm_ = transport.bpm > 1 ? static_cast<float>(transport.bpm) : getParam(p_tempo);
    const StereoChunk block{left, right, samples};

    const bool playing = sequencer_.isRunning() || anyVoiceActive();
    if (!playing && static_cast<float>(quietSamples_) > kLongestTail * sampleRate_) {
        sleep(block);
        publish(block, true);
        return;
    }

    knobsSettled_ = false; // targets may have moved since the last block
    Transport now = transport;
    for (int start = 0; start < samples;) {
        const StereoChunk chunk{left + start, right + start, std::min(kChunk, samples - start)};
        renderChunk(chunk, now);
        start += chunk.samples;
        now.beat += chunk.samples * static_cast<double>(bpm_) / (60.0 * static_cast<double>(sampleRate_));
    }

    const bool audible = playing || std::max(peakOf(left, samples), peakOf(right, samples)) > kInaudible;
    quietSamples_ = audible ? 0 : quietSamples_ + samples;
    publish(block, false);
}

void Engine::renderChunk(const StereoChunk& out, const Transport& transport) {
    updateKnobs(out.samples);

    if (sequencer_.isRunning()) {
        const auto knob = [this](int id) { return knobs_[static_cast<size_t>(id)]; };
        Sequencer::Settings settings;
        settings.mode = sequencerMode();
        settings.rate = stepIndex(p_seqR, knob(p_seqR));
        settings.length = std::clamp(stepIndex(p_seqL, knob(p_seqL)), 1, kSteps);
        settings.swing = knob(p_seqS);
        const double beats = out.samples * static_cast<double>(bpm_) / (60.0 * static_cast<double>(sampleRate_));
        sequencer_.advance(settings, *pattern_, beats, transport, *this);
    }

    float left[kVoiceChunk] = {}, right[kVoiceChunk] = {};
    for (int i = 0; i < kVoices; ++i) {
        Voice& voice = voices_[static_cast<size_t>(i)];
        if (voice.isActive())
            voice.render(contextFor(i), left, right, out.samples);
        else if (i == lead_)
            voice.runSilently(contextFor(i), static_cast<float>(out.samples) / sampleRate_);
    }
    decimators_[0].process(left, out.left, out.samples);
    decimators_[1].process(right, out.right, out.samples);

    const Voice& lead = voices_[static_cast<size_t>(lead_)];
    effects_.process(out, lead.values(), lead.pitch(), bpm_, units::volumeDb(target(p_out)));

    // A single bad sample would otherwise echo through the delay and reverb for ever.
    if (!std::isfinite(out.left[out.samples - 1] + out.right[out.samples - 1])) {
        effects_.reset();
        std::fill_n(out.left, out.samples, 0.0f);
        std::fill_n(out.right, out.samples, 0.0f);
    }
}

/// Nothing sounds and nothing can echo any more: keep the free-running LFOs in time and output silence.
void Engine::sleep(const StereoChunk& out) {
    for (int id = 0; id < kNumParams; ++id)
        knobs_[static_cast<size_t>(id)] = target(id);
    voices_[static_cast<size_t>(lead_)].runSilently(contextFor(lead_), static_cast<float>(out.samples) / sampleRate_);
    std::fill_n(out.left, out.samples, 0.0f);
    std::fill_n(out.right, out.samples, 0.0f);
}

/// Copies what the interface shows. While asleep the scope only needs clearing once.
void Engine::publish(const StereoChunk& block, bool asleep) {
    const Voice& lead = voices_[static_cast<size_t>(lead_)];
    for (size_t id = 0; id < kNumParams; ++id)
        Telemetry::write(telemetry_.values[id], lead.values()[id]);
    for (int i = 0; i < kLfos; ++i)
        Telemetry::write(telemetry_.lfos[static_cast<size_t>(i)], lead.lfo(i));

    const float fall = std::exp(-static_cast<float>(block.samples) / (kPeakFall * sampleRate_));
    peakLeft_ = std::max(peakOf(block.left, block.samples), peakLeft_ * fall);
    peakRight_ = std::max(peakOf(block.right, block.samples), peakRight_ * fall);
    Telemetry::write(telemetry_.peakLeft, peakLeft_);
    Telemetry::write(telemetry_.peakRight, peakRight_);
    Telemetry::write(telemetry_.level, lead.level());
    Telemetry::write(telemetry_.bpm, bpm_);
    Telemetry::write(telemetry_.step, sequencer_.step());
    Telemetry::write(telemetry_.sounding, anyVoiceActive());

    silentScopeSamples_ = asleep ? std::min(silentScopeSamples_ + block.samples, 2 * Telemetry::kScopeSize) : 0;
    if (silentScopeSamples_ == 2 * Telemetry::kScopeSize)
        return;
    for (int i = 0; i < block.samples; ++i) {
        Telemetry::write(telemetry_.scope[static_cast<size_t>(scopeHead_)], 0.5f * (block.left[i] + block.right[i]));
        scopeHead_ = (scopeHead_ + 1) & (Telemetry::kScopeSize - 1);
    }
    Telemetry::write(telemetry_.scopeHead, scopeHead_);
}

} // namespace elasto
