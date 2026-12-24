#include "ElastomerPlugin.hpp"
#include "core/FlushDenormals.hpp"
#include "core/Presets.hpp"
#include "core/StateKeys.hpp"
#include <string_view>

START_NAMESPACE_DISTRHO

using namespace elasto;

namespace {

constexpr const char* kStates[] = {statekey::kPattern, statekey::kUserTables[0], statekey::kUserTables[1],
                                   statekey::kPresetName};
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

/// Called from a control thread, possibly while run() is active. Everything heavy happens here, not on the audio
/// thread.
void ElastomerPlugin::setState(const char* key, const char* value) {
    const std::string_view name(key);
    if (name == statekey::kPattern) {
        engine_.setPattern(std::make_unique<Pattern>(Pattern::parse(value)));
        return;
    }
    if (name == statekey::kAllParams) {
        ParamSet params;
        params.apply(value);
        for (int id = 0; id < kNumParams; ++id)
            engine_.setParam(id, params[id]);
        return;
    }
    for (int slot = 0; slot < kUserTables; ++slot) {
        if (name != statekey::kUserTables[slot])
            continue;
        if (*value == '\0') // a project saved before anything was drawn
            engine_.setUserTable(slot, UserTable().render());
        else if (const auto table = UserTable::decode(value))
            engine_.setUserTable(slot, table->render());
    }
}

Transport ElastomerPlugin::readTransport() const {
    const TimePosition& time = getTimePosition();
    Transport transport;
    transport.playing = time.playing;
    if (!time.bbt.valid)
        return transport;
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
