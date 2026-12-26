/**
 * @file Session.hpp
 * @brief Everything the interface edits: sequences with their sounds and steps, step locks, drawn waves and presets.
 *
 * Widgets talk to the Session and never to the host. The Session decides whether an edit changes the knob, the lock of
 * the selected step or the recording, keeps the undo history, and reports changes through the HostLink.
 *
 * The interface always shows the sequence that plays. When the engine moves on to another one, update() follows.
 */
#pragma once
#include "UndoHistory.hpp"
#include "core/Sequence.hpp"
#include "core/StateKeys.hpp"
#include "core/ValueText.hpp"
#include "dsp/LiveState.hpp"
#include <array>
#include <memory>
#include <optional>
#include <string>

namespace elasto::ui {

/// The way back to the host and the engine. Implemented by the plugin window.
class HostLink {
public:
    virtual void hostBeginEdit(int param) = 0;
    virtual void hostSetParam(int param, float value) = 0;
    virtual void hostEndEdit(int param) = 0;
    virtual void hostSetState(const char* key, const std::string& value) = 0;

protected:
    ~HostLink() = default;
};

/// Where a preset goes.
enum class LoadInto {
    Current,   ///< replaces the current sequence
    NewSlot,   ///< becomes a sequence of its own in the first empty slot
    KeepSteps, ///< only its sound is used, for the steps that are already there
};

class Session {
public:
    /// @param live shared with the engine; without one the session works on its own, as in tests
    Session(HostLink& host, LiveState* live);

    // ---- parameters; "current" means the lock of the selected step if there is one, while recording what is being
    // recorded or was recorded for the playing step, and otherwise the knob
    float value(int param) const; ///< current value in knob units

    /// Name, unit and help of a parameter. For the knob of a slot these come from the loaded effect.
    const ParamInfo& info(int param) const;

    float norm(int param) const { return toNorm(param, value(param)); }

    float knob(int param) const { return sound_[param]; } ///< the knob, ignoring locks

    std::string text(int param) const;

    /// Full name, for lists where the surroundings do not tell what it belongs to.
    std::string fullName(int param) const;

    /// Reads what was typed for a parameter. Set the result with set().
    TypedValue parse(int param, std::string_view text) const;
    std::string describeRange(int param) const;

    void beginEdit(int param);
    void edit(int param, float value); ///< between beginEdit() and endEdit()
    void endEdit(int param);
    void set(int param, float value); ///< a complete edit
    void clearLockOrReset(int param);

    // ---- what is sounding right now
    bool isSounding() const { return Telemetry::read(live_.telemetry.sounding); }

    float liveNorm(int param) const; ///< after locks and modulation while a note plays, otherwise like norm()

    int liveChoice(int param) const { return stepIndex(param, liveNorm(param)); }

    const Telemetry* telemetry() const { return &live_.telemetry; }

    /// While a control is dragged, graphs follow the control instead of the modulated sound.
    void setDragging(bool dragging) { dragging_ = dragging; }

    // ---- sequences
    const SequenceBank& bank() const { return bank_; }

    int shown() const { return bank_.current(); } ///< the sequence that plays and is edited

    int queued() const { return live_.queued.load(std::memory_order_relaxed); } ///< or LiveState::kNone

    bool isRunning() const { return Telemetry::read(live_.telemetry.running); }

    /// Plays a used slot, at the moment set by Launch if another one is running.
    void launch(int slot);

    /// Creates a sequence with the current sound and no steps in an empty slot, and launches it.
    void addSequence(int slot);

    /// Copies the shown sequence into the first empty slot. Returns the slot, or -1 if all are used.
    int duplicateSequence();
    void removeSequence(int slot); ///< the shown one cannot be removed
    void renameSequence(const std::string& name);
    void colorSequence(int color);
    void copySequence();

    bool canPaste() const { return clipboard_.has_value(); }

    void pasteSequence(); ///< over the shown one

    /// Gives every other sequence the sound and drawn waves of the shown one. Their steps and timing stay.
    void copySoundToAll();

    // ---- arrangement
    const Song& song() const { return bank_.song; }

    /// Changes the arrangement through `edit(Song&)`.
    template <class F>
    void editSong(F&& edit) {
        history_.remember(shown(), bank_.song);
        edit(bank_.song);
        songChanged_ = true;
    }

    /// Puts a sequence into the arrangement, at the end or before block `at`. False if it is full.
    bool addBlock(int slot, int at = -1);

    bool isArranged() const { return knob(p_song) > 0.5f; } ///< the arrangement decides which sequence plays

    /// Hands control to the arrangement or takes it back. Turns the sequencer on if needed.
    void setArranged(bool on);

    float knobOf(int slot, int param) const { return fromNorm(param, live_.sounds.get(slot, param)); }

    double sequenceBeats(int slot) const; ///< length of one pass in quarter notes

    // ---- effect slots; the effects are shared, the knobs belong to each sequence
    const Rack& rack() const { return bank_.rack; }

    /// Puts an effect into a slot and gives every sequence its usual settings. Locks of the slot are removed.
    void loadEffect(int slot, EffectType type);
    void switchEffect(int slot, bool on);

    /// Exchanges two slots with all their knobs and locks.
    void swapEffects(int a, int b);

    /// True if a sound was made with effects that would not be loaded with it, because others are in use.
    bool missesEffects(const Sequence& preset) const { return preset.rack && !(*preset.rack == rack()); }

    // ---- steps of the shown sequence
    const Pattern& pattern() const { return shownSequence().steps; }

    int length() const { return static_cast<int>(sound_[p_seqL]); } ///< the last step that can play

    /// The steps that a sequence plays.
    StepOrder stepOrder(int slot) const { return live_.sounds.stepOrder(slot); }

    StepOrder stepOrder() const;

    /// Turns a section of sixteen steps on or off. Lengthens the sequence if the section lies beyond its end.
    void setSection(int page, bool on);

    Step& editStep(int index); ///< marks the steps as changed

    int selectedStep() const { return selected_; }

    void selectStep(int index) { selected_ = index; } ///< -1 ends lock editing

    bool isEditingLocks(int param) const { return selected_ >= 0 && paramInfo(param).canLock(); }

    bool isLocked(int param) const { return isEditingLocks(param) && pattern()[selected_].locks.has(param); }

    /// True if the current value is a lock: of the selected step, or of the playing one while recording.
    bool showsLock(int param) const { return isLocked(param) || recorded(param).has_value(); }

    bool hasLockAnywhere(int param) const;
    void clearPattern();

    /// Repeats the steps behind themselves, up to 64.
    void doubleLength();

    void copyStep(int index) { stepClipboard_ = pattern()[index]; }

    bool canPasteStep() const { return stepClipboard_.has_value(); }

    void pasteStep(int index);

    /// Locks every setting of a step, so that it keeps this sound whatever happens to the knobs.
    void lockWholeSound(int index, const ParamSet& sound);

    void turnSequencerOn(); ///< lets keys run the steps, unless the sequencer is on already

    // ---- recording
    bool isRecording() const { return live_.recording.load(std::memory_order_relaxed); }

    void setRecording(bool on);

    // ---- wavetables
    const Wavetable& table(int index) const;
    unsigned tableRevision(int index) const; ///< changes whenever the table's contents change

    const UserTable& userTable(int slot) const { return shownSequence().tables[static_cast<size_t>(slot)]; }

    /// Gives an oscillator (0 = A, 1 = B) its own editable table, copying the one it plays. True if a copy was made.
    bool makeEditable(int oscillator);

    /// Changes a user table through `edit(UserTable&)`.
    template <class F>
    void editTable(int slot, F&& edit) {
        beforeChange(shown());
        edit(bank_[shown()].tables[static_cast<size_t>(slot)]);
        tableChanged(slot);
    }

    // ---- presets
    std::string presetName() const; ///< name of the shown sequence, "Init" if it has none

    /// A built-in preset, ready for load(). Wraps around at both ends.
    static Sequence factorySequence(int index);

    int presetIndex() const; ///< of the shown sequence, or -1 if it is not a built-in one

    /// True if loading would put existing steps at risk, so the user should choose what happens.
    bool mustAskBeforeLoading() const { return !browsing_ && !pattern().isEmpty(); }

    /// Loads a preset. While the user goes on browsing, further presets take the same way without a question.
    void load(const Sequence& preset, LoadInto where);

    /// Loads over the sequence in `slot`, for a bank without empty slots.
    void loadOver(const Sequence& preset, int slot);

    /// Goes on as decided before, or replaces the current sequence if it has no steps.
    void loadAgain(const Sequence& preset) { load(preset, browsing_ ? *browsing_ : LoadInto::Current); }

    void loadBank(const SequenceBank& bank);
    void mutate(); ///< moves some settings a little, at random
    bool saveSequenceTo(const std::string& path, std::string& error);
    bool saveBankTo(const std::string& path, std::string& error);

    // ---- undo
    /// Call at the start of every click, menu choice or scroll: what follows is undone together.
    void beginGesture() { history_.beginStep(); }

    bool canUndo() const { return history_.canUndo(); }

    bool canRedo() const { return history_.canRedo(); }

    void undo() { travel(history_.undo(captured())); }

    void redo() { travel(history_.redo(captured())); }

    // ---- from the host
    void hostChangedParam(int param, float value);
    void hostChangedState(std::string_view key, std::string_view value);

    /**
     * Follows the engine, stores what was recorded and sends collected changes, at most every 60 ms. Call regularly.
     * @return true if another sequence is shown now, so that anything being dragged must be let go
     */
    bool update(double now);

    /// Sends everything that is still waiting.
    void flush();

private:
    const Sequence& shownSequence() const { return bank_[bank_.current()]; }

    std::optional<float> recorded(int param) const; ///< normalised; what recording has written for now

    /// Applies `change(Sequence&)` to the sound and steps of every used sequence.
    template <class F>
    void changeEverySequence(F&& change);
    void sendRack();

    /// Loads the effects a preset brings along if that is possible. Otherwise fits it to the present ones.
    void fitEffects(Sequence& preset, int slot);

    void beforeChange(int slot); ///< remembers a sequence for undo and ends preset browsing

    void markChanged(int slot, unsigned parts) { unsent_[static_cast<size_t>(slot)] |= parts; }

    void sendSequence(int slot, unsigned parts, bool select);
    void tellHostSlot(int slot); ///< lets the host record which sequence was chosen
    void informHost();           ///< makes the host read the knobs of the sequence that plays now
    void applySound(int slot, const ParamSet& sound);
    void show(int slot); ///< after the engine switched
    void tableChanged(int slot);
    void storeRecording();
    void recordLock(int param, float norm);
    float snapped(int param, float value) const;

    UndoHistory::Capture captured();
    void travel(const UndoHistory::Step* step);

    HostLink& host_;
    std::unique_ptr<LiveState> ownLive_; ///< only if none was given
    LiveState& live_;
    std::unique_ptr<SequenceBank> storage_ = std::make_unique<SequenceBank>(); ///< half a megabyte
    SequenceBank& bank_ = *storage_; ///< its sounds are only up to date where noted; the LiveState has the truth
    ParamSet sound_;                 ///< knobs of the shown sequence and the global ones
    std::array<unsigned, kSequences> unsent_{}; ///< Sequence::Part bits of each slot
    UndoHistory history_;
    std::optional<Sequence> clipboard_;
    std::optional<Step> stepClipboard_;

    struct RenderedTable {
        std::unique_ptr<Wavetable> table;
        unsigned revision = 1;
        bool outdated = true;
    };

    mutable std::array<RenderedTable, kUserTables> rendered_;

    std::optional<LoadInto> browsing_; ///< how the last preset was loaded, until something else is edited
    int browsedSlot_ = -1;
    int selected_ = -1, edited_ = -1, recordedStep_ = -1;
    bool dragging_ = false, loading_ = false, hostOutdated_ = false, songChanged_ = false;
    double lastSent_ = 0;
    Noise random_;
};

} // namespace elasto::ui
