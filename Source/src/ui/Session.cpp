#include "Session.hpp"
#include "core/Files.hpp"
#include "dsp/Sequencer.hpp"
#include <algorithm>
#include <chrono>
#include <utility>

namespace elasto::ui {
namespace {

constexpr float kSequencerKey = 1;                  ///< value of p_seqM that runs the steps while a key is held
constexpr int kTiming[] = {p_seqR, p_seqL, p_seqS}; ///< belong to the steps rather than to the sound

std::string withExtension(const std::string& path, const std::string& extension) {
    const bool has = path.size() >= extension.size() &&
                     path.compare(path.size() - extension.size(), extension.size(), extension) == 0;
    return has ? path : path + extension;
}

/// `sound` with the step timing of `timing`.
ParamSet withTiming(ParamSet sound, const ParamSet& timing) {
    for (int p : kTiming)
        sound[p] = timing[p];
    return sound;
}

} // namespace

Session::Session(HostLink& host, LiveState* live)
    : host_(host), ownLive_(live == nullptr ? std::make_unique<LiveState>() : nullptr),
      live_(live != nullptr ? *live : *ownLive_),
      random_(static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count())) {
    show(live_.current.load(std::memory_order_relaxed));
}

// ---------------------------------------------------------------------------------------------------------- parameters

float Session::value(int param) const {
    return isLocked(param) ? fromNorm(param, pattern()[selected_].locks.at(param)) : sound_[param];
}

float Session::snapped(int param, float value) const {
    if (param == p_bSemi) // continuous for modulation, but nobody wants to dial in 7.03 semitones
        value = std::floor(value + 0.5f);
    if (selectsTarget(param))
        value = std::min(value, static_cast<float>(ModTargets::get().count() - 1));
    return sanitise(param, value);
}

void Session::beginEdit(int param) {
    if (hostOutdated_) // Live answers the start of an edit with the value it knows
        informHost();
    edited_ = param;
    if (!isGlobalParam(param))
        beforeChange(shown());
    if (!isEditingLocks(param))
        host_.hostBeginEdit(param);
}

void Session::edit(int param, float value) {
    value = snapped(param, value);
    if (isEditingLocks(param)) {
        editStep(selected_).locks.set(param, toNorm(param, value));
        return;
    }
    if (isRecording() && isRunning() && paramInfo(param).canLock()) {
        recordLock(param, toNorm(param, value));
        return;
    }
    sound_[param] = value;
    host_.hostSetParam(param, value);
}

void Session::endEdit(int param) {
    edited_ = -1;
    live_.touched.store(LiveState::kNone, std::memory_order_relaxed);
    if (!isEditingLocks(param))
        host_.hostEndEdit(param);
}

void Session::set(int param, float value) {
    beginEdit(param);
    edit(param, value);
    endEdit(param);
}

void Session::clearLockOrReset(int param) {
    if (isLocked(param))
        editStep(selected_).locks.remove(param);
    else
        set(param, paramInfo(param).def);
}

float Session::liveNorm(int param) const {
    return isSounding() && !dragging_ ? Telemetry::read(live_.telemetry.values[static_cast<size_t>(param)])
                                      : norm(param);
}

// ---------------------------------------------------------------------------------------------------- changes and undo

void Session::beforeChange(int slot) {
    if (!loading_)
        browsing_.reset();
    if (!history_.needs(slot))
        return;
    Sequence content = bank_[slot];
    content.sound = live_.sounds.snapshot(slot);
    history_.remember(shown(), slot, std::move(content));
}

UndoHistory::Capture Session::captured() {
    return [this](const UndoHistory::Step& like) {
        UndoHistory::Step now;
        now.current = shown();
        for (const auto& saved : like.sequences) {
            now.sequences.push_back({saved.slot, bank_[saved.slot]});
            now.sequences.back().content.sound = live_.sounds.snapshot(saved.slot);
        }
        if (like.song)
            now.song = bank_.song;
        return now;
    };
}

void Session::travel(const UndoHistory::Step* step) {
    if (step == nullptr)
        return;
    browsing_.reset();
    selected_ = -1;
    if (step->song) {
        bank_.song = *step->song;
        songChanged_ = true;
    }
    if (step->sequences.empty()) // only the arrangement changed: go on playing whatever plays
        return;
    for (const auto& saved : step->sequences) {
        bank_[saved.slot] = saved.content;
        unsent_[static_cast<size_t>(saved.slot)] = 0;
        if (saved.content.used)
            sendSequence(saved.slot, Sequence::kEverything, false);
    }
    if (bank_[step->current].used)
        sendSequence(step->current, 0, true);
    for (const auto& saved : step->sequences) // only now: the current one cannot be removed
        if (!saved.content.used)
            host_.hostSetState(statekey::kEditSequence, SequenceBank::removalMessage(saved.slot));
    show(step->current);
}

void Session::sendSequence(int slot, unsigned parts, bool select) {
    if ((parts & Sequence::kSound) != 0) // written directly too, so that show() finds it without waiting for the host
        live_.sounds.load(slot, bank_[slot].sound);
    unsent_[static_cast<size_t>(slot)] &= ~parts;
    host_.hostSetState(statekey::kEditSequence, bank_.message(slot, parts, select));
    if (select)
        live_.select(slot);
}

void Session::applySound(int slot, const ParamSet& sound) {
    bank_[slot].sound = sound;
    // One message instead of a hundred edits: VST3 hosts, Live above all, handle those badly. Selecting the sequence
    // again makes the host re-read the values.
    sendSequence(slot, Sequence::kSound, slot == shown());
    if (slot == shown())
        sound_ = live_.sounds.snapshot(slot);
}

void Session::show(int slot) {
    bank_.select(slot);
    sound_ = live_.sounds.snapshot(slot);
    selected_ = -1;
    recordedStep_ = -1;
    if (slot != browsedSlot_)
        browsing_.reset();
    for (RenderedTable& r : rendered_) {
        r.outdated = true;
        ++r.revision;
    }
}

// ----------------------------------------------------------------------------------------------------------- sequences

void Session::launch(int slot) {
    if (!bank_[slot].used)
        return;
    flush();
    if (slot == shown() || !isRunning()) {
        sendSequence(slot, 0, true);
        show(slot);
    } else {
        if (isArranged()) // playing by hand, until the arrangement is turned on again
            setArranged(false);
        live_.launch(slot);
    }
    tellHostSlot(slot);
}

/// As a complete edit, so that Live records it as automation of the Sequence parameter.
void Session::tellHostSlot(int slot) {
    if (hostOutdated_)
        informHost();
    host_.hostBeginEdit(p_seqN);
    host_.hostSetParam(p_seqN, static_cast<float>(slot + 1));
    host_.hostEndEdit(p_seqN);
}

// --------------------------------------------------------------------------------------------------------- arrangement

bool Session::addBlock(int slot, int at) {
    if (song().isFull())
        return false;
    editSong([&](Song& song) {
        const auto place = at < 0 ? song.blocks.end() : song.blocks.begin() + at;
        song.blocks.insert(place, SongBlock{slot, 1, 0});
    });
    return true;
}

void Session::setArranged(bool on) {
    if (on) {
        setRecording(false); // recording is about a single sequence
        turnSequencerOn();
    }
    const float value = on ? 1.0f : 0.0f;
    live_.sounds.set(shown(), p_song, value); // at once: a launch that follows must not be overruled
    set(p_song, value);
}

double Session::sequenceBeats(int slot) const {
    constexpr double kEmptySlot = 4;
    return bank_[slot].used ? knobOf(slot, p_seqL) * Sequencer::stepBeats(static_cast<int>(knobOf(slot, p_seqR)))
                            : kEmptySlot;
}

void Session::addSequence(int slot) {
    beforeChange(slot);
    Sequence fresh;
    fresh.used = true;
    fresh.sound = live_.sounds.snapshot(shown());
    fresh.tables = shownSequence().tables;
    fresh.color = slot % kSequenceColors;
    bank_[slot] = std::move(fresh);
    sendSequence(slot, Sequence::kEverything, false);
    launch(slot);
}

int Session::duplicateSequence() {
    const int slot = bank_.firstEmpty();
    if (slot < 0)
        return slot;
    beforeChange(slot);
    bank_[slot] = shownSequence();
    bank_[slot].sound = live_.sounds.snapshot(shown());
    sendSequence(slot, Sequence::kEverything, false);
    launch(slot);
    return slot;
}

void Session::removeSequence(int slot) {
    if (slot == shown() || !bank_[slot].used)
        return;
    beforeChange(slot);
    if (queued() == slot)
        live_.queued.store(LiveState::kNone, std::memory_order_relaxed);
    bank_[slot] = Sequence();
    unsent_[static_cast<size_t>(slot)] = 0;
    host_.hostSetState(statekey::kEditSequence, SequenceBank::removalMessage(slot));
}

void Session::renameSequence(const std::string& name) {
    beforeChange(shown());
    bank_[shown()].name = Sequence::cleanName(name);
    markChanged(shown(), Sequence::kName);
}

void Session::colorSequence(int color) {
    beforeChange(shown());
    bank_[shown()].color = std::clamp(color, 0, kSequenceColors - 1);
    markChanged(shown(), Sequence::kColor);
}

void Session::copySequence() {
    clipboard_ = shownSequence();
    clipboard_->sound = live_.sounds.snapshot(shown());
}

void Session::pasteSequence() {
    if (!clipboard_)
        return;
    beforeChange(shown());
    bank_[shown()] = *clipboard_;
    sendSequence(shown(), Sequence::kEverything, true);
    show(shown());
}

void Session::copySoundToAll() {
    const ParamSet sound = live_.sounds.snapshot(shown());
    for (int slot = 0; slot < kSequences; ++slot) {
        if (slot == shown() || !bank_[slot].used)
            continue;
        beforeChange(slot);
        bank_[slot].sound = withTiming(sound, live_.sounds.snapshot(slot));
        bank_[slot].tables = shownSequence().tables;
        sendSequence(slot, Sequence::kSound | Sequence::kTableA | Sequence::kTableB, false);
    }
}

// --------------------------------------------------------------------------------------------------------------- steps

Step& Session::editStep(int index) {
    beforeChange(shown());
    markChanged(shown(), Sequence::kStepData);
    return bank_[shown()].steps[index];
}

bool Session::hasLockAnywhere(int param) const {
    for (int i = 0; i < length(); ++i)
        if (pattern()[i].locks.has(param))
            return true;
    return false;
}

void Session::clearPattern() {
    beforeChange(shown());
    bank_[shown()].steps = Pattern();
    selected_ = -1;
    markChanged(shown(), Sequence::kStepData);
}

void Session::doubleLength() {
    const int from = length(), to = std::min(2 * from, kSteps);
    for (int i = from; i < to; ++i)
        editStep(i) = pattern()[i - from];
    set(p_seqL, static_cast<float>(to));
}

void Session::pasteStep(int index) {
    if (stepClipboard_)
        editStep(index) = *stepClipboard_;
}

void Session::lockWholeSound(int index, const ParamSet& sound) {
    Step& step = editStep(index);
    for (int p = 0; p < kNumParams; ++p)
        if (paramInfo(p).canLock())
            step.locks.set(p, toNorm(p, sound[p]));
}

// ----------------------------------------------------------------------------------------------------------- recording

void Session::turnSequencerOn() {
    if (sound_[p_seqM] < 0.5f)
        set(p_seqM, kSequencerKey);
}

void Session::setRecording(bool on) {
    if (on) {
        selected_ = -1;
        if (isArranged())
            setArranged(false);
        turnSequencerOn();
        history_.beginStep(); // one take is undone as a whole
    }
    live_.recording.store(on, std::memory_order_relaxed);
}

void Session::recordLock(int param, float norm) {
    live_.touchedValue.store(norm, std::memory_order_relaxed);
    live_.touched.store(param, std::memory_order_relaxed);
    recordedStep_ = Telemetry::read(live_.telemetry.step);
    if (recordedStep_ >= 0)
        editStep(recordedStep_).locks.set(param, norm);
}

void Session::storeRecording() {
    RecordedNote note;
    while (live_.recorded.pop(note)) {
        beforeChange(note.slot);
        Step& step = bank_[note.slot].steps[note.step];
        if (note.velocity > 0) {
            step.trigger = true;
            step.note = std::clamp(note.note, -kMaxStepNote, kMaxStepNote);
            step.velocity = note.velocity;
            step.slide = false;
            step.rolls = 1;
        } else {
            step.gate = note.gate;
        }
        markChanged(note.slot, Sequence::kStepData);
    }
    // A knob that is held still goes on writing its value into every step that passes.
    const int touched = live_.touched.load(std::memory_order_relaxed);
    if (touched != LiveState::kNone && isRecording() && Telemetry::read(live_.telemetry.step) != recordedStep_)
        recordLock(touched, live_.touchedValue.load(std::memory_order_relaxed));
}

// ---------------------------------------------------------------------------------------------------------- wavetables

const Wavetable& Session::table(int index) const {
    if (index < kFactoryTables)
        return factoryTable(index);
    const auto oscillator = static_cast<size_t>(index - kFactoryTables);
    RenderedTable& r = rendered_[oscillator];
    if (std::exchange(r.outdated, false) || !r.table) // only when somebody looks at it
        r.table = shownSequence().tables[oscillator].render();
    return *r.table;
}

unsigned Session::tableRevision(int index) const {
    return index < kFactoryTables ? 0 : rendered_[static_cast<size_t>(index - kFactoryTables)].revision;
}

void Session::tableChanged(int slot) {
    RenderedTable& r = rendered_[static_cast<size_t>(slot)];
    r.outdated = true;
    ++r.revision;
    markChanged(shown(), Sequence::kTableA << slot);
}

bool Session::makeEditable(int oscillator) {
    const int param = oscillator == 0 ? p_aWave : p_bWave, own = kFactoryTables + oscillator;
    const int playing = static_cast<int>(value(param));
    if (playing == own)
        return false;
    editTable(oscillator, [&](UserTable& t) {
        t = playing < kFactoryTables ? UserTable::fromTable(factoryTable(playing))
                                     : UserTable(userTable(playing - kFactoryTables));
    });
    set(param, static_cast<float>(own));
    return true;
}

// ------------------------------------------------------------------------------------------------------------- presets

std::string Session::presetName() const {
    const std::string& name = shownSequence().name;
    return name.empty() ? "Init" : name;
}

int Session::presetIndex() const {
    return findFactoryPreset(presetName());
}

Sequence Session::factorySequence(int index) {
    const auto& presets = factoryPresets();
    const auto count = static_cast<int>(presets.size());
    const FactoryPreset& preset = presets[static_cast<size_t>(((index % count) + count) % count)];
    Sequence sequence;
    sequence.used = true;
    sequence.name = preset.name;
    sequence.sound.apply(preset.params);
    sequence.steps = Pattern::parse(preset.pattern);
    return sequence;
}

void Session::load(const Sequence& preset, LoadInto where) {
    if (where == LoadInto::NewSlot && !browsing_) { // further presets go to the slot of the first one
        const int slot = bank_.firstEmpty();
        if (slot >= 0)
            return loadOver(preset, slot);
        where = LoadInto::Current;
    }
    if (where != LoadInto::KeepSteps)
        return loadOver(preset, shown());

    loading_ = true;
    beforeChange(shown());
    Sequence& sequence = bank_[shown()];
    sequence.tables = preset.tables;
    sequence.name = preset.name;
    sequence.sound = withTiming(preset.sound, sound_);
    sendSequence(shown(), Sequence::kEverything & ~Sequence::kColor, true);
    show(shown());
    loading_ = false;
    browsing_ = LoadInto::KeepSteps;
    browsedSlot_ = shown();
}

void Session::loadOver(const Sequence& preset, int slot) {
    const bool isNew = !bank_[slot].used || slot != shown();
    const std::optional<LoadInto> way = isNew ? LoadInto::NewSlot : browsing_;
    loading_ = true;
    flush();
    beforeChange(slot);
    const int color = bank_[slot].used ? bank_[slot].color : slot % kSequenceColors;
    bank_[slot] = preset;
    bank_[slot].used = true;
    bank_[slot].color = color;
    sendSequence(slot, Sequence::kEverything, true);
    show(slot);
    if (!preset.steps.isEmpty())
        turnSequencerOn();
    loading_ = false;
    browsing_ = way ? way : LoadInto::Current;
    browsedSlot_ = slot;
}

void Session::loadBank(const SequenceBank& bank) {
    for (int slot = 0; slot < kSequences; ++slot)
        beforeChange(slot);
    history_.remember(shown(), bank_.song);
    bank_ = bank;
    unsent_ = {};
    songChanged_ = true;
    for (int slot = 0; slot < kSequences; ++slot)
        if (bank_[slot].used)
            sendSequence(slot, Sequence::kEverything, false);
    sendSequence(bank_.current(), 0, true);
    for (int slot = 0; slot < kSequences; ++slot)
        if (!bank_[slot].used)
            host_.hostSetState(statekey::kEditSequence, SequenceBank::removalMessage(slot));
    show(bank_.current());
}

void Session::mutate() {
    // Loudness, tuning, playing style and sends stay put: a mutation should surprise, not startle.
    static constexpr int kUntouched[] = {p_vol, p_out,  p_bend, p_seqR, p_seqL, p_seqS,  p_voice, p_squash, p_clip,
                                         p_pan, p_fine, p_dSnd, p_rMix, p_atk,  p_vSens, p_width, p_pitch,  p_bSemi};
    static constexpr int kCharacter[] = {p_aMode, p_bMode, p_body, p_l1Wave, p_l2Wave, p_l3Wave};
    const auto isIn = [](const auto& list, int param) {
        return std::find(std::begin(list), std::end(list), param) != std::end(list);
    };
    const auto chance = [this](float probability) { return std::fabs(random_()) < probability; };
    const auto pick = [this](int count) {
        return static_cast<float>(
            std::min(static_cast<int>(std::fabs(random_()) * static_cast<float>(count)), count - 1));
    };

    beforeChange(shown());
    ParamSet sound = sound_;
    for (int p = 0; p < kNumParams; ++p) {
        const ParamInfo& info = paramInfo(p);
        if (isGlobalParam(p) || isIn(kUntouched, p) || selectsTarget(p))
            continue;
        if (p == p_aWave || p == p_bWave) {
            if (chance(0.35f))
                sound[p] = pick(kFactoryTables);
        } else if (info.kind == ParamKind::Choice) {
            if (isIn(kCharacter, p) && chance(0.2f))
                sound[p] = pick(static_cast<int>(info.max) + 1);
        } else if (chance(0.45f)) {
            const float x = random_(); // cubed, so that small moves are far more likely than big ones
            sound[p] = sanitise(p, sound[p] + x * x * x * 0.34f * (info.max - info.min));
        }
    }
    applySound(shown(), sound);
}

bool Session::saveSequenceTo(const std::string& path, std::string& error) {
    const std::string target = withExtension(path, kPresetExtension);
    beforeChange(shown());
    Sequence& sequence = bank_[shown()];
    sequence.sound = live_.sounds.snapshot(shown());
    sequence.name = Sequence::cleanName(files::baseName(target, kPresetExtension));
    markChanged(shown(), Sequence::kName);
    return saveSequence(sequence, target, error);
}

bool Session::saveBankTo(const std::string& path, std::string& error) {
    for (int slot = 0; slot < kSequences; ++slot)
        bank_[slot].sound = live_.sounds.snapshot(slot);
    return saveBank(bank_, withExtension(path, kBankExtension), error);
}

// ------------------------------------------------------------------------------------------------- host and regular
// work

void Session::hostChangedParam(int param, float) {
    // The value passed may be old: hosts do not notice when the engine moves on to another sequence.
    if (param >= 0 && param < kNumParams && param != edited_ && param != p_seqN)
        sound_[param] = fromNorm(param, live_.sounds.get(shown(), param));
}

void Session::hostChangedState(std::string_view key, std::string_view value) {
    bank_.applyState(key, value);
    unsent_ = {}; // meant for the old project
    songChanged_ = false;
    history_.clear();
    show(bank_.current());
}

bool Session::update(double now) {
    constexpr double kInterval = 0.06; // seconds; fast enough to hear a wave change while drawing it
    const int playing = live_.current.load(std::memory_order_relaxed);
    const bool moved = playing != shown();
    storeRecording();
    if (moved) {
        flush();
        show(playing);
        hostOutdated_ = true;
    }
    if (hostOutdated_ && !isRunning()) // not while playing: it makes the host read all values again
        informHost();
    if (now - lastSent_ >= kInterval) {
        flush();
        lastSent_ = now;
    }
    return moved;
}

void Session::informHost() {
    hostOutdated_ = false;
    host_.hostSetState(statekey::kEditSequence, SequenceBank::refreshMessage(shown()));
}

void Session::flush() {
    if (std::exchange(songChanged_, false))
        host_.hostSetState(statekey::kEditSequence, bank_.songMessage());
    for (int slot = 0; slot < kSequences; ++slot)
        if (const unsigned parts = unsent_[static_cast<size_t>(slot)]; parts != 0)
            sendSequence(slot, parts, false);
}

} // namespace elasto::ui
