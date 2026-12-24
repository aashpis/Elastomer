#include "Session.hpp"
#include "core/Files.hpp"
#include <chrono>
#include <utility>

namespace elasto::ui {

Session::Session(HostLink& host, const Telemetry* telemetry)
    : host_(host), telemetry_(telemetry),
      random_(static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count())) {
    for (TableSlot& slot : userTables_)
        slot.rendered = slot.edited.render();
}

// ---------------------------------------------------------------------------------------------------------- parameters

float Session::value(int param) const {
    return isLocked(param) ? fromNorm(param, pattern_[selected_].locks.at(param)) : params_[param];
}

float Session::snapped(int param, float value) const {
    if (param == p_bSemi) // continuous for modulation, but nobody wants to dial in 7.03 semitones
        value = std::floor(value + 0.5f);
    if (selectsTarget(param))
        value = std::min(value, static_cast<float>(ModTargets::get().count() - 1));
    return sanitise(param, value);
}

void Session::beginEdit(int param) {
    if (!isEditingLocks(param))
        host_.hostBeginEdit(param);
}

void Session::edit(int param, float value) {
    value = snapped(param, value);
    if (isEditingLocks(param)) {
        editStep(selected_).locks.set(param, toNorm(param, value));
        return;
    }
    params_[param] = value;
    host_.hostSetParam(param, value);
}

void Session::endEdit(int param) {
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
    return isSounding() && !dragging_ ? Telemetry::read(telemetry_->values[static_cast<size_t>(param)]) : norm(param);
}

// ------------------------------------------------------------------------------------------------------------- pattern

Step& Session::editStep(int index) {
    patternUnsent_ = true;
    return pattern_[index];
}

bool Session::hasLockAnywhere(int param) const {
    for (int i = 0; i < kSteps; ++i)
        if (pattern_[i].locks.has(param))
            return true;
    return false;
}

void Session::clearPattern() {
    pattern_ = Pattern();
    selected_ = -1;
    patternUnsent_ = true;
}

void Session::sendPattern() {
    host_.hostSetState(statekey::kPattern, pattern_.toText());
    patternUnsent_ = false;
}

// ---------------------------------------------------------------------------------------------------------- wavetables

const Wavetable& Session::table(int index) const {
    return index < kFactoryTables ? factoryTable(index)
                                  : *userTables_[static_cast<size_t>(index - kFactoryTables)].rendered;
}

unsigned Session::tableRevision(int index) const {
    return index < kFactoryTables ? 0 : userTables_[static_cast<size_t>(index - kFactoryTables)].revision;
}

void Session::tableChanged(int slot) {
    TableSlot& s = userTables_[static_cast<size_t>(slot)];
    s.rendered = s.edited.render();
    ++s.revision;
    s.unsent = true;
}

bool Session::makeEditable(int oscillator) {
    const int param = oscillator == 0 ? p_aWave : p_bWave, own = kFactoryTables + oscillator;
    const int playing = static_cast<int>(value(param));
    if (playing == own)
        return false;
    editTable(oscillator, [&](UserTable& t) {
        t = playing < kFactoryTables ? UserTable::fromTable(factoryTable(playing))
                                     : userTable(playing - kFactoryTables);
    });
    set(param, static_cast<float>(own));
    return true;
}

// ------------------------------------------------------------------------------------------------------------- presets

void Session::applyParams(const ParamSet& params) {
    // Loading a preset touches about 100 parameters. VST3 hosts, Live above all, handle that badly as single edits,
    // so there the whole set goes to the engine as one message and the host re-reads the values afterwards.
    if (host_.hostAcceptsBulkParams()) {
        params_ = params;
        host_.hostSetState(statekey::kAllParams, params_.toText());
        return;
    }
    for (int p = 0; p < kNumParams; ++p)
        if (params[p] != params_[p])
            set(p, params[p]);
}

void Session::rename(const std::string& name) {
    presetName_ = name;
    host_.hostSetState(statekey::kPresetName, name);
}

void Session::loadFactoryPreset(int index) {
    const auto& presets = factoryPresets();
    const auto count = static_cast<int>(presets.size());
    presetIndex_ = ((index % count) + count) % count;
    const FactoryPreset& preset = presets[static_cast<size_t>(presetIndex_)];
    ParamSet params;
    params[p_tempo] = params_[p_tempo];
    params.apply(preset.params);
    selected_ = -1;
    pattern_ = Pattern::parse(preset.pattern);
    sendPattern();
    applyParams(params);
    rename(preset.name);
}

void Session::mutate() {
    // Loudness, tuning, playing style and sends stay put: a mutation should surprise, not startle.
    static constexpr int kUntouched[] = {p_vol,  p_out,  p_tempo, p_bend,   p_seqM,  p_seqR, p_seqL, p_seqS,
                                         p_padX, p_padY, p_voice, p_squash, p_clip,  p_pan,  p_fine, p_dSnd,
                                         p_rMix, p_atk,  p_vSens, p_width,  p_pitch, p_bSemi};
    static constexpr int kCharacter[] = {p_aMode, p_bMode, p_body, p_l1Wave, p_l2Wave, p_l3Wave};
    const auto isIn = [](const auto& list, int param) {
        return std::find(std::begin(list), std::end(list), param) != std::end(list);
    };
    const auto chance = [this](float probability) { return std::fabs(random_()) < probability; };
    const auto pick = [this](int count) {
        return static_cast<float>(
            std::min(static_cast<int>(std::fabs(random_()) * static_cast<float>(count)), count - 1));
    };

    ParamSet params = params_;
    for (int p = 0; p < kNumParams; ++p) {
        const ParamInfo& info = paramInfo(p);
        if (isIn(kUntouched, p) || selectsTarget(p))
            continue;
        if (p == p_aWave || p == p_bWave) {
            if (chance(0.35f))
                params[p] = pick(kFactoryTables);
        } else if (info.kind == ParamKind::Choice) {
            if (isIn(kCharacter, p) && chance(0.2f))
                params[p] = pick(static_cast<int>(info.max) + 1);
        } else if (chance(0.45f)) {
            const float x = random_(); // cubed, so that small moves are far more likely than big ones
            params[p] = sanitise(p, params[p] + x * x * x * 0.34f * (info.max - info.min));
        }
    }
    const int selected = std::exchange(selected_, -1);
    applyParams(params);
    selected_ = selected;
}

bool Session::savePreset(const std::string& path, std::string& error) {
    std::string target = path;
    const std::string extension = kPresetExtension;
    if (target.size() < extension.size() ||
        target.compare(target.size() - extension.size(), extension.size(), extension) != 0)
        target += extension;
    PresetFile file;
    file.params = params_;
    file.pattern = pattern_;
    for (size_t i = 0; i < kUserTables; ++i)
        file.tables[i] = userTables_[i].edited;
    if (!file.save(target, error))
        return false;
    rename(files::baseName(target, extension));
    return true;
}

bool Session::openPreset(const std::string& path, std::string& error) {
    const auto file = PresetFile::load(path, error);
    if (!file)
        return false;
    selected_ = -1;
    pattern_ = file->pattern;
    sendPattern();
    for (int slot = 0; slot < kUserTables; ++slot)
        editTable(slot, [&](UserTable& t) { t = file->tables[static_cast<size_t>(slot)]; });
    ParamSet params = file->params;
    params[p_tempo] = params_[p_tempo];
    applyParams(params);
    rename(files::baseName(path, kPresetExtension));
    return true;
}

// ---------------------------------------------------------------------------------------------------------- host input

void Session::hostChangedParam(int param, float value) {
    if (param >= 0 && param < kNumParams)
        params_[param] = sanitise(param, value);
}

void Session::hostChangedState(std::string_view key, std::string_view value) {
    if (key == statekey::kPattern) {
        if (!patternUnsent_) // our own newer edit is about to replace it anyway
            pattern_ = Pattern::parse(value);
        return;
    }
    if (key == statekey::kPresetName) {
        presetName_ = value.empty() ? "Init" : std::string(value);
        presetIndex_ = std::max(0, findFactoryPreset(presetName_));
        return;
    }
    for (int slot = 0; slot < kUserTables; ++slot) {
        if (key != statekey::kUserTables[slot])
            continue;
        const auto table = value.empty() ? std::optional<UserTable>(UserTable()) : UserTable::decode(value);
        if (!table)
            return;
        editTable(slot, [&](UserTable& t) { t = *table; });
        userTables_[static_cast<size_t>(slot)].unsent = false; // the engine already has it
    }
}

void Session::flush(double now) {
    constexpr double kInterval = 0.06; // seconds; fast enough to hear a wave change while drawing it
    if (now - lastSent_ < kInterval)
        return;
    if (patternUnsent_) {
        sendPattern();
        lastSent_ = now;
    }
    for (size_t slot = 0; slot < kUserTables; ++slot) {
        if (!userTables_[slot].unsent)
            continue;
        host_.hostSetState(statekey::kUserTables[slot], userTables_[slot].edited.encode());
        userTables_[slot].unsent = false;
        lastSent_ = now;
    }
}

} // namespace elasto::ui
