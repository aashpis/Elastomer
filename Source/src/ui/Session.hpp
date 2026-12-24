/**
 * @file Session.hpp
 * @brief Everything the interface edits: parameters, pattern, step locks, user tables and presets.
 *
 * Widgets talk to the Session and never to the host. The Session decides whether an edit changes the knob or the lock
 * of the selected step, and reports changes through the HostLink.
 */
#pragma once
#include "core/Pattern.hpp"
#include "core/Presets.hpp"
#include "core/StateKeys.hpp"
#include "core/UserTable.hpp"
#include "dsp/Telemetry.hpp"
#include <array>
#include <memory>
#include <string>

namespace elasto::ui {

/// The way back to the host and the engine. Implemented by the plugin window.
class HostLink {
public:
    virtual void hostBeginEdit(int param) = 0;
    virtual void hostSetParam(int param, float value) = 0;
    virtual void hostEndEdit(int param) = 0;
    virtual void hostSetState(const char* key, const std::string& value) = 0;

    /// True if a state message may change all parameters at once, which VST3 hosts need for presets.
    virtual bool hostAcceptsBulkParams() const = 0;

protected:
    ~HostLink() = default;
};

class Session {
public:
    Session(HostLink& host, const Telemetry* telemetry);

    // ---- parameters; "current" means the lock of the selected step if there is one, otherwise the knob
    float value(int param) const; ///< current value in knob units

    float norm(int param) const { return toNorm(param, value(param)); }

    float knob(int param) const { return params_[param]; } ///< the knob, ignoring locks

    std::string text(int param) const { return formatValue(param, value(param)); }

    void beginEdit(int param);
    void edit(int param, float value); ///< between beginEdit() and endEdit()
    void endEdit(int param);
    void set(int param, float value); ///< a complete edit
    void clearLockOrReset(int param);

    // ---- what is sounding right now
    bool isSounding() const { return telemetry_ != nullptr && Telemetry::read(telemetry_->sounding); }

    float liveNorm(int param) const; ///< after locks and modulation while a note plays, otherwise like norm()

    int liveChoice(int param) const { return stepIndex(param, liveNorm(param)); }

    const Telemetry* telemetry() const { return telemetry_; }

    /// While a control is dragged, graphs follow the control instead of the modulated sound.
    void setDragging(bool dragging) { dragging_ = dragging; }

    // ---- pattern
    const Pattern& pattern() const { return pattern_; }

    Step& editStep(int index); ///< marks the pattern as changed

    int selectedStep() const { return selected_; }

    void selectStep(int index) { selected_ = index; } ///< -1 ends lock editing

    bool isEditingLocks(int param) const { return selected_ >= 0 && paramInfo(param).canLock(); }

    bool isLocked(int param) const { return isEditingLocks(param) && pattern_[selected_].locks.has(param); }

    bool hasLockAnywhere(int param) const;
    void clearPattern();

    // ---- wavetables
    const Wavetable& table(int index) const;
    unsigned tableRevision(int index) const; ///< changes whenever the table's contents change

    const UserTable& userTable(int slot) const { return userTables_[static_cast<size_t>(slot)].edited; }

    /// Gives an oscillator (0 = A, 1 = B) its own editable table, copying the one it plays. True if a copy was made.
    bool makeEditable(int oscillator);

    /// Changes a user table through `edit(UserTable&)`.
    template <class F>
    void editTable(int slot, F&& edit) {
        edit(userTables_[static_cast<size_t>(slot)].edited);
        tableChanged(slot);
    }

    // ---- presets
    const std::string& presetName() const { return presetName_; }

    void loadFactoryPreset(int index); ///< wraps around at both ends

    void stepPreset(int direction) { loadFactoryPreset(presetIndex_ + direction); }

    void mutate(); ///< moves some settings a little, at random
    bool savePreset(const std::string& path, std::string& error);
    bool openPreset(const std::string& path, std::string& error);

    // ---- from the host
    void hostChangedParam(int param, float value);
    void hostChangedState(std::string_view key, std::string_view value);

    /// Sends collected pattern and table changes. Call regularly; sends at most every 60 ms.
    void flush(double now);

private:
    struct TableSlot {
        UserTable edited;
        std::unique_ptr<Wavetable> rendered;
        unsigned revision = 1;
        bool unsent = false;
    };

    void tableChanged(int slot);
    void sendPattern();
    void applyParams(const ParamSet& params);
    void rename(const std::string& name);
    float snapped(int param, float value) const;

    HostLink& host_;
    const Telemetry* telemetry_;
    ParamSet params_;
    Pattern pattern_;
    std::array<TableSlot, kUserTables> userTables_;
    std::string presetName_ = "Init";
    int presetIndex_ = 0, selected_ = -1;
    bool patternUnsent_ = false, dragging_ = false;
    double lastSent_ = 0;
    Noise random_;
};

} // namespace elasto::ui
