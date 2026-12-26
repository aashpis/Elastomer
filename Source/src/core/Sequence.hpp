/**
 * @file Sequence.hpp
 * @brief A sequence with its own sound, the bank that holds sixteen of them, and their text forms.
 */
#pragma once
#include "Pattern.hpp"
#include "Presets.hpp"
#include "Rack.hpp"
#include "Song.hpp"
#include "UserTable.hpp"
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace elasto {

inline constexpr int kSequences = 16;
inline constexpr int kSequenceColors = 8;

/**
 * Everything one sequence remembers: its steps with their locks, a complete sound, and its own drawn waves.
 *
 * A preset is the same thing, so .elasto files hold exactly one Sequence.
 *
 * Text form: one "key=value" per line. Lines that are missing leave the current content alone, which makes the same
 * format useful for sending only what changed. Unknown keys are ignored.
 */
struct Sequence {
    /// What a text contained, as a set of bits.
    enum Part : unsigned {
        kName = 1u << 0,
        kColor = 1u << 1,
        kSound = 1u << 2,
        kStepData = 1u << 3,
        kTableA = 1u << 4, ///< the bit after it stands for the table of oscillator B
        kTableB = 1u << 5,
        kEverything = (1u << 6) - 1,
    };

    bool used = false; ///< false for an empty slot
    std::string name;
    int color = 0;
    ParamSet sound; ///< global parameters are included, but nobody reads them
    Pattern steps;
    std::array<UserTable, kUserTables> tables;
    std::optional<Rack> rack; ///< only in a file of a single sequence: the effects it was made with

    /// Applies the lines of `text` and returns which parts it contained.
    unsigned apply(std::string_view text);
    std::string toText(unsigned parts = kEverything) const;

    /// Makes a name safe for the text form and short enough to show.
    static std::string cleanName(std::string_view name);
};

/// The sixteen slots of an instance. Slot numbers start at zero.
class SequenceBank {
public:
    /// One used sequence without steps.
    SequenceBank();

    Sequence& operator[](int slot) { return slots_[static_cast<size_t>(slot)]; }

    const Sequence& operator[](int slot) const { return slots_[static_cast<size_t>(slot)]; }

    int current() const { return current_; }

    void select(int slot);
    int firstEmpty() const; ///< -1 if every slot is used
    int usedCount() const;
    unsigned usedMask() const; ///< bit n is set if slot n is used

    Song song; ///< the arrangement of these sequences
    Rack rack; ///< the loaded effects, which all sequences share

    std::string toText() const;

    /// Replaces everything. Returns false, without changing anything, if the text holds no sequence.
    bool parse(std::string_view text);

    /// Forgets all but the current sequence and moves that to the first slot, as projects before 1.2 had only one.
    void reduceToOne();

    // ---- project data, see StateKeys.hpp
    /// Takes over one project state. Damaged and unknown states are ignored.
    void applyState(std::string_view key, std::string_view value);
    std::string stateValue(std::string_view key) const;

    // ---- changes sent by the interface
    struct Change {
        int slot = -1;        ///< -1 if the message was not valid
        unsigned parts = 0;   ///< of Sequence::Part
        bool selects = false; ///< the slot also became the current one
        bool removed = false; ///< the slot was emptied
        bool song = false;    ///< only the arrangement changed
        bool rack = false;    ///< only the loaded effects changed
    };

    /// Message with the given parts of a slot, for applyMessage() of another bank.
    std::string message(int slot, unsigned parts, bool select = false) const;
    static std::string removalMessage(int slot);
    std::string songMessage() const;
    std::string rackMessage() const;

    /// Changes nothing, but every message makes VST3 hosts read the parameters again.
    static std::string refreshMessage(int slot);
    Change applyMessage(std::string_view text);

private:
    std::array<Sequence, kSequences> slots_;
    int current_ = 0;
};

// ---- files

inline constexpr const char* kPresetExtension = ".elasto";
inline constexpr const char* kBankExtension = ".elastoset";

/// On failure these explain in `error` what went wrong, in words for the user. `rack` holds the effects in use.
bool saveSequence(const Sequence& sequence, const Rack& rack, const std::string& path, std::string& error);
bool saveBank(const SequenceBank& bank, const std::string& path, std::string& error);

/// What a file turned out to hold.
struct LoadedFile {
    std::optional<Sequence> sequence;
    std::unique_ptr<SequenceBank> bank;
};

/// Reads either kind of file. Both members stay empty on failure.
LoadedFile loadFile(const std::string& path, std::string& error);

} // namespace elasto
