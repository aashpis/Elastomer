#include "ElastomerPlugin.hpp"
#include "core/FlushDenormals.hpp"
#include "core/StateKeys.hpp"
#include <string_view>

START_NAMESPACE_DISTRHO

using namespace elasto;

namespace {

constexpr const char* kStates[] = {statekey::kSequences, statekey::kPattern, statekey::kUserTables[0],
                                   statekey::kUserTables[1], statekey::kPresetName};
constexpr uint32_t kStateCount = sizeof kStates / sizeof kStates[0];

} // namespace

ElastomerPlugin::ElastomerPlugin() : Plugin(kNumParams, 0, kStateCount) {
    engine_.prepare(getSampleRate());
}

void ElastomerPlugin::initParameter(uint32_t index, Parameter& parameter) {
    const ParamInfo& info = paramInfo(static_cast<int>(index));
    parameter.hints = kParameterIsAutomatable | (info.isStepped() ? kParameterIsInteger : 0u);
    parameter.name = info.name;
    parameter.shortName = info.label;
    parameter.symbol = info.key;
    parameter.description = info.help;
    parameter.ranges.min = info.min;
    parameter.ranges.max = info.max;
    parameter.ranges.def = info.def;
    if (info.kind != ParamKind::Choice)
        return;
    const auto count = static_cast<uint8_t>(info.max + 1);
    auto* const values = new ParameterEnumerationValue[count]; // owned and deleted by the framework
    for (uint8_t i = 0; i < count; ++i) {
        values[i].value = static_cast<float>(i);
        values[i].label = info.choices[i];
    }
    parameter.enumValues.count = count;
    parameter.enumValues.restrictedMode = true;
    parameter.enumValues.values = values;
}

void ElastomerPlugin::initState(uint32_t index, State& state) {
    state.key = state.label = kStates[index];
    state.defaultValue = "";
}

void ElastomerPlugin::refreshBank() const {
    const LiveState& live = engine_.live();
    bank_->select(live.current.load(std::memory_order_relaxed));
    for (int slot = 0; slot < kSequences; ++slot)
        if ((*bank_)[slot].used)
            (*bank_)[slot].sound = live.sounds.snapshot(slot);
}

void ElastomerPlugin::sendToEngine(int slot, unsigned parts) {
    const Sequence& sequence = (*bank_)[slot];
    if ((parts & Sequence::kSound) != 0)
        engine_.live().sounds.load(slot, sequence.sound);
    if ((parts & Sequence::kStepData) != 0)
        engine_.setPattern(slot, std::make_unique<Pattern>(sequence.steps));
    for (int t = 0; t < kUserTables; ++t) {
        const UserTable& table = sequence.tables[static_cast<size_t>(t)];
        bool& drawn = drawn_[static_cast<size_t>(slot)][static_cast<size_t>(t)];
        if ((parts & (Sequence::kTableA << t)) == 0 || (table.isPlain() && !drawn))
            continue; // rendering takes milliseconds, and most tables were never touched
        drawn = !table.isPlain();
        engine_.setUserTable(slot, t, table.render());
    }
}

void ElastomerPlugin::sendSong() {
    engine_.setSong(std::make_unique<Song>(bank_->song));
}

/// Called from a control thread, possibly while run() is active. Everything heavy happens here, not on the audio
/// thread.
void ElastomerPlugin::setState(const char* key, const char* value) {
    const std::lock_guard<std::mutex> lock(bankMutex_);
    refreshBank();
    if (std::string_view(key) == statekey::kEditSequence) {
        const SequenceBank::Change change = bank_->applyMessage(value);
        if (change.song)
            sendSong();
        if (change.rack)
            engine_.setRack(bank_->rack);
        if (change.slot < 0)
            return;
        sendToEngine(change.slot, change.parts);
        engine_.live().used.store(bank_->usedMask(), std::memory_order_relaxed);
        if (change.selects)
            engine_.live().select(change.slot);
        return;
    }
    bank_->applyState(key, value);
    const std::string_view name(key);
    if (name == statekey::kPattern) // the first state of every project; the parameters it knows about follow
        engine_.live().sounds.resetGlobals();
    if (name == statekey::kSequences || name == statekey::kPattern) {
        for (int slot = 0; slot < kSequences; ++slot)
            sendToEngine(slot, Sequence::kEverything);
        engine_.live().used.store(bank_->usedMask(), std::memory_order_relaxed);
        engine_.live().select(bank_->current());
        sendSong();
        engine_.setRack(bank_->rack);
    } else if (name != statekey::kPresetName) {
        sendToEngine(bank_->current(), Sequence::kTableA | Sequence::kTableB);
    }
}

String ElastomerPlugin::getState(const char* key) const {
    const std::lock_guard<std::mutex> lock(bankMutex_);
    refreshBank();
    return String(bank_->stateValue(key).c_str());
}

Transport ElastomerPlugin::readTransport() const {
    const TimePosition& time = getTimePosition();
    Transport transport;
    transport.playing = time.playing;
    if (!time.bbt.valid)
        return transport;
    if (time.bbt.beatsPerBar > 0 && time.bbt.beatType > 0)
        transport.barBeats = static_cast<double>(time.bbt.beatsPerBar) * 4.0 / static_cast<double>(time.bbt.beatType);
    const double quartersPerBeat = 4.0 / (time.bbt.beatType > 0 ? static_cast<double>(time.bbt.beatType) : 4.0);
    const double tick = time.bbt.ticksPerBeat > 0 ? time.bbt.tick / time.bbt.ticksPerBeat : 0.0;
    const double beats = (time.bbt.bar - 1) * static_cast<double>(time.bbt.beatsPerBar) + (time.bbt.beat - 1) + tick;
    transport.beat = beats * quartersPerBeat;
    transport.bpm = time.bbt.beatsPerMinute;
    return transport;
}

void ElastomerPlugin::handleMidi(const MidiEvent& event) {
    enum Status : uint8_t { kNoteOff = 0x80, kNoteOn = 0x90, kController = 0xB0, kPitchBend = 0xE0 };

    enum Controller : uint8_t { kModWheel = 1, kSustain = 64, kAllSoundOff = 120, kAllNotesOff = 123 };

    if (event.size != 3)
        return; // only three-byte messages are of interest
    const uint8_t status = event.data[0] & 0xF0, first = event.data[1] & 0x7F, second = event.data[2] & 0x7F;
    switch (status) {
    case kNoteOn:
        second > 0 ? engine_.noteOn(first, second) : engine_.noteOff(first); // velocity 0 means note off
        break;
    case kNoteOff:
        engine_.noteOff(first);
        break;
    case kPitchBend:
        engine_.pitchBend(static_cast<float>((second << 7 | first) - 8192) / 8192.0f);
        break;
    case kController:
        if (first == kModWheel)
            engine_.modWheel(static_cast<float>(second) / 127.0f);
        else if (first == kSustain)
            engine_.sustainPedal(second >= 64);
        else if (first == kAllSoundOff || first == kAllNotesOff)
            engine_.allNotesOff();
        break;
    default:
        break;
    }
}

void ElastomerPlugin::run(const float**, float** outputs, uint32_t frames, const MidiEvent* events,
                          uint32_t eventCount) {
    const ScopedFlushDenormals flushDenormals;
    Transport transport = readTransport();
    uint32_t position = 0;
    const auto renderUntil = [&](uint32_t end) {
        end = std::min(end, frames);
        if (end <= position)
            return;
        engine_.process(outputs[0] + position, outputs[1] + position, static_cast<int>(end - position), transport);
        transport.beat += (end - position) * transport.bpm / (60.0 * getSampleRate());
        position = end;
    };
    for (uint32_t i = 0; i < eventCount; ++i) { // split the block at every event, so that timing is sample-accurate
        renderUntil(events[i].frame);
        handleMidi(events[i]);
    }
    renderUntil(frames);
}

Plugin* createPlugin() {
    return new ElastomerPlugin();
}

END_NAMESPACE_DISTRHO
