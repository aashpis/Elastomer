#include "Engine.hpp"
#include <utility>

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

/// What a user table plays before anything was drawn.
const Wavetable& plainTable() {
    static const std::unique_ptr<const Wavetable> table = UserTable().render();
    return *table;
}

} // namespace

Engine::Engine() {
    for (Slot& slot : slots_)
        slot.pattern = std::make_unique<Pattern>();
    for (int i = 0; i < kTables; ++i) // user tables are a plain wave until something is drawn or loaded
        tables_[static_cast<size_t>(i)] = i < kFactoryTables ? &factoryTable(i) : &plainTable();
    for (int id = 0; id < kNumParams; ++id)
        knobs_[static_cast<size_t>(id)] = target(id);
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
    lastKey_ = recordedKey_ = skippedStep_ = -1;
    songWasPlaying_ = false;
    quietSamples_ = 0;
    pitchBend_ = modWheel_ = 0;
}

// ---------------------------------------------------------------------------------------------------------- parameters

void Engine::setParam(int id, float value) {
    if (id >= 0 && id < kNumParams)
        live_.sounds.set(live_.current.load(std::memory_order_relaxed), id, toNorm(id, sanitise(id, value)));
}

float Engine::getParam(int id) const {
    return id >= 0 && id < kNumParams
               ? fromNorm(id, live_.sounds.get(live_.current.load(std::memory_order_relaxed), id))
               : 0.0f;
}

void Engine::setPattern(int slot, std::unique_ptr<Pattern> pattern) {
    if (slot >= 0 && slot < kSequences && pattern)
        boxes_[static_cast<size_t>(slot)].pattern.publish(std::move(pattern));
}

void Engine::setUserTable(int slot, int oscillator, std::unique_ptr<Wavetable> table) {
    if (slot < 0 || slot >= kSequences || oscillator < 0 || oscillator >= kUserTables)
        return;
    if (!table)
        table = UserTable().render();
    boxes_[static_cast<size_t>(slot)].tables[static_cast<size_t>(oscillator)].publish(std::move(table));
}

void Engine::collectPublished() {
    for (size_t i = 0; i < kSequences; ++i) {
        const bool plays = static_cast<int>(i) == playing_;
        if (boxes_[i].pattern.collect(slots_[i].pattern) && plays)
            firstTrigger_ = pattern().firstTrigger();
        for (size_t t = 0; t < kUserTables; ++t)
            if (boxes_[i].tables[t].collect(slots_[i].tables[t]) && plays)
                tables_[kFactoryTables + t] = slots_[i].tables[t].get();
    }
}

void Engine::followSelection() {
    const int queued = live_.queued.load(std::memory_order_relaxed);
    if (queued != LiveState::kNone && !sequencer_.isRunning()) // nothing to wait for
        live_.select(queued);
    const int current = live_.current.load(std::memory_order_relaxed);
    if (current == playing_)
        return;
    playing_ = current;
    const Slot& slot = slots_[static_cast<size_t>(playing_)];
    firstTrigger_ = slot.pattern->firstTrigger();
    for (size_t t = 0; t < kUserTables; ++t)
        tables_[kFactoryTables + t] = slot.tables[t] ? slot.tables[t].get() : &plainTable();
    for (int id = 0; id < kNumParams; ++id) // another sound, not a knob movement: no gliding
        knobs_[static_cast<size_t>(id)] = target(id);
    sequencer_.forgetLocks();
    skippedStep_ = -1;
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
    return step >= 0 && sequencerMode() != SequencerMode::Off ? &pattern()[step].locks : nullptr;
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

int Engine::rootNote() const {
    if (!isRecording() && !held_.empty())
        return held_.newest();
    return lastKey_ >= 0 ? lastKey_ : targetChoice(p_root);
}

void Engine::noteOn(int note, int velocity) {
    followSelection();
    followPlayStyle();
    note = std::clamp(note, 0, 127);
    velocity = std::clamp(velocity, 1, 127);
    const bool first = held_.empty();
    held_.press(note);
    if (!isStepped()) {
        lastKey_ = note;
        directNoteOn(note, velocity, first);
        return;
    }
    if (!sequencer_.isRunning()) {
        lastKey_ = note;
        sequencer_.start();
    }
    if (isRecording()) {
        recordNoteOn(note, velocity);
    } else {
        lastKey_ = note;
        lastVelocity_ = velocity;
    }
}

void Engine::noteOff(int note) {
    followSelection();
    followPlayStyle();
    held_.lift(note);
    if (!isStepped())
        directNoteOff(note);
    else if (isRecording())
        recordNoteOff(note);
    if (sequencer_.isRunning() && held_.empty() && !isLatched())
        stopSequencer();
}

void Engine::directNoteOn(int note, int velocity, bool first) {
    lastVelocity_ = velocity;
    const VoiceMode mode = voiceMode();
    if (mode == VoiceMode::Poly)
        startVoice(pickPolyVoice(), note, velocity, false, !first);
    else
        startVoice(0, note, velocity, mode == VoiceMode::Legato && !first && voices_[0].isActive(), !first);
}

void Engine::directNoteOff(int note) {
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

void Engine::stopSequencer() {
    sequencer_.stop();
    releaseAll();
    skippedStep_ = -1;
}

// ----------------------------------------------------------------------------------------------------------- recording

void Engine::recordNoteOn(int note, int velocity) {
    recordNoteOff(recordedKey_);                            // one voice: a new key ends the last one
    if (!std::exchange(rootChosen_, true) && !hasNotes()) { // the first note of a new sequence is its root
        lastKey_ = note;
        live_.sounds.set(playing_, p_root, toNorm(p_root, static_cast<float>(note)));
    }
    recordedKey_ = note;
    recordedAt_ = sequencer_.nearestStep(sequencerSettings());
    recordedSince_ = 0;
    skippedStep_ = recordedAt_.ahead ? recordedAt_.step : -1;
    startVoice(0, note, velocity, false, false);
    live_.recorded.push({playing_, recordedAt_.step, note - rootNote(), velocity, 0});
}

void Engine::recordNoteOff(int note) {
    if (note < 0 || note != recordedKey_)
        return;
    recordedKey_ = -1;
    voices_[0].release();
    const double stepSeconds =
        Sequencer::stepBeats(targetChoice(p_seqR)) * 60.0 / static_cast<double>(std::max(1.0f, bpm_));
    const int gate = std::clamp(static_cast<int>(recordedSince_ / stepSeconds * 100), 5, 100);
    live_.recorded.push({playing_, recordedAt_.step, 0, 0, gate});
}

void Engine::sustainPedal(bool down) {
    held_.setPedal(down);
    if (down || isStepped())
        return;
    for (Voice& v : voices_)
        if (held_.isSustained(v.note()) && !held_.contains(v.note()))
            v.release();
    held_.clearSustained();
}

void Engine::allNotesOff() {
    held_.clear();
    recordedKey_ = -1;
    stopSequencer();
}

void Engine::releaseAll() {
    for (Voice& v : voices_)
        v.release();
}

bool Engine::anyVoiceActive() const {
    return std::any_of(voices_.begin(), voices_.end(), [](const Voice& v) { return v.isActive(); });
}

void Engine::followPlayStyle() {
    const bool stepped = isStepped();
    if (stepped != wasStepped_) { // the other way of playing would never release these notes
        wasStepped_ = stepped;
        releaseAll();
        if (sequencerMode() == SequencerMode::Off)
            sequencer_.clear();
        else if (stepped && !held_.empty() && !sequencer_.isRunning())
            sequencer_.start();
    }
    const VoiceMode mode = voiceMode();
    if ((mode == VoiceMode::Poly) != (lastVoiceMode_ == VoiceMode::Poly) && !stepped)
        releaseAll();
    lastVoiceMode_ = mode;

    if (!isRecording()) {
        recordedKey_ = -1;
        rootChosen_ = false;
    }
    if (sequencer_.isRunning() && (sequencerMode() == SequencerMode::Off || (held_.empty() && !isLatched())))
        stopSequencer(); // Latch or recording was turned off
}

void Engine::followSong(const Transport& transport) {
    const bool host = sequencerMode() == SequencerMode::Host;
    if (transport.playing && !songWasPlaying_ && host && held_.empty())
        lastKey_ = -1; // every pass through the song begins with the same root
    if (!transport.playing && songWasPlaying_ && held_.empty() && sequencer_.isRunning())
        stopSequencer();
    songWasPlaying_ = transport.playing;
    if (host && transport.playing && isLatched() && !sequencer_.isRunning())
        sequencer_.start();
}

void Engine::sequencerNote(const Step& step, int index) {
    if (std::exchange(skippedStep_, skippedStep_ == index ? -1 : skippedStep_) == index || recordedKey_ >= 0)
        return; // the player is louder than the pattern
    const int note = std::clamp(rootNote() + step.note, 0, 127);
    const int played = isRecording() ? 127 : lastVelocity_;
    startVoice(0, note, std::max(1, step.velocity * played / 127), step.slide && voices_[0].isActive(), step.slide);
}

void Engine::sequencerRelease() {
    if (recordedKey_ < 0)
        voices_[0].release();
}

// --------------------------------------------------------------------------------------------------------------- audio

VoiceContext Engine::contextFor(int voice) {
    return {knobs_,
            voice == 0 ? activeLocks() : nullptr,
            tables_,
            sampleRate_,
            bpm_,
            pitchBend_,
            modWheel_,
            lfoClock_,
            voice == lead_,
            live_.touched.load(std::memory_order_relaxed),
            live_.touchedValue.load(std::memory_order_relaxed)};
}

void Engine::process(float* left, float* right, int samples, const Transport& transport) {
    if (samples <= 0)
        return;
    collectPublished();
    followSelection();
    followPlayStyle();
    followSong(transport);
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
        recordedSince_ += chunk.samples / static_cast<double>(sampleRate_);
        now.beat += chunk.samples * static_cast<double>(bpm_) / (60.0 * static_cast<double>(sampleRate_));
    }

    const bool audible = playing || std::max(peakOf(left, samples), peakOf(right, samples)) > kInaudible;
    quietSamples_ = audible ? 0 : quietSamples_ + samples;
    publish(block, false);
}

Sequencer::Settings Engine::sequencerSettings() const {
    Sequencer::Settings settings;
    settings.mode = sequencerMode();
    settings.rate = targetChoice(p_seqR);
    settings.length = std::clamp(targetChoice(p_seqL), 1, kSteps);
    settings.swing = target(p_seqS);
    return settings;
}

void Engine::runSequencer(int samples, const Transport& transport) {
    Sequencer::Settings settings = sequencerSettings();
    sequencer_.follow(settings, transport);

    const int queued = live_.queued.load(std::memory_order_relaxed);
    const auto launch = static_cast<Launch>(targetChoice(p_launch));
    if (queued != LiveState::kNone && sequencer_.isDue(launch, settings)) {
        live_.select(queued);
        followSelection();
        sequencer_.relaunch(launch, settings, pattern());
        followPlayStyle();
        settings = sequencerSettings();
    }
    const double beats = samples * static_cast<double>(bpm_) / (60.0 * static_cast<double>(sampleRate_));
    sequencer_.advance(settings, pattern(), beats, *this);
}

void Engine::renderChunk(const StereoChunk& out, const Transport& transport) {
    updateKnobs(out.samples);
    runSequencer(out.samples, transport);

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
        Telemetry::write(live_.telemetry.values[id], lead.values()[id]);
    for (int i = 0; i < kLfos; ++i)
        Telemetry::write(live_.telemetry.lfos[static_cast<size_t>(i)], lead.lfo(i));

    const float fall = std::exp(-static_cast<float>(block.samples) / (kPeakFall * sampleRate_));
    peakLeft_ = std::max(peakOf(block.left, block.samples), peakLeft_ * fall);
    peakRight_ = std::max(peakOf(block.right, block.samples), peakRight_ * fall);
    Telemetry::write(live_.telemetry.peakLeft, peakLeft_);
    Telemetry::write(live_.telemetry.peakRight, peakRight_);
    Telemetry::write(live_.telemetry.level, lead.level());
    Telemetry::write(live_.telemetry.bpm, bpm_);
    Telemetry::write(live_.telemetry.step, sequencer_.step());
    Telemetry::write(live_.telemetry.running, sequencer_.isRunning());
    Telemetry::write(live_.telemetry.sounding, anyVoiceActive());

    silentScopeSamples_ = asleep ? std::min(silentScopeSamples_ + block.samples, 2 * Telemetry::kScopeSize) : 0;
    if (silentScopeSamples_ == 2 * Telemetry::kScopeSize)
        return;
    for (int i = 0; i < block.samples; ++i) {
        Telemetry::write(live_.telemetry.scope[static_cast<size_t>(scopeHead_)],
                         0.5f * (block.left[i] + block.right[i]));
        scopeHead_ = (scopeHead_ + 1) & (Telemetry::kScopeSize - 1);
    }
    Telemetry::write(live_.telemetry.scopeHead, scopeHead_);
}

} // namespace elasto
