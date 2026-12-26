#include "Sequence.hpp"
#include "Files.hpp"
#include "StateKeys.hpp"
#include "Text.hpp"
#include <algorithm>
#include <memory>

namespace elasto {
namespace {

constexpr const char* kFileHeader = "ELASTOMER1";
constexpr const char* kBankHeader = "ELASTOMERSET1";
constexpr size_t kLongestName = 32;

std::string line(const char* key, const std::string& value) {
    return std::string(key) + '=' + value + '\n';
}

int parseIndex(std::string_view text, int count) {
    const auto value = static_cast<int>(std::clamp(parseNumber(text), -1.0f, 1000.0f));
    return value >= 0 && value < count ? value : -1;
}

} // namespace

// ----------------------------------------------------------------------------------------------------------- Sequence

std::string Sequence::cleanName(std::string_view name) {
    std::string clean;
    for (char c : trim(name)) {
        const auto code = static_cast<unsigned char>(c);
        if (code < 0xF8) // the framework uses 0xFE and 0xFF as separators, and neither occurs in UTF-8
            clean += code < 0x20 || code == 0x7F ? ' ' : c;
    }
    if (clean.size() > kLongestName) {
        size_t end = kLongestName;
        while (end > 0 && (static_cast<unsigned char>(clean[end]) & 0xC0) == 0x80) // do not cut inside a character
            --end;
        clean.resize(end);
    }
    return clean;
}

unsigned Sequence::apply(std::string_view text) {
    unsigned parts = 0;
    while (!text.empty()) {
        std::string_view value = takeUntil(text, '\n');
        const std::string_view key = trim(takeUntil(value, '='));
        value = trim(value);
        if (key == "name") {
            name = cleanName(value);
            parts |= kName;
        } else if (key == "color") {
            color = std::max(0, parseIndex(value, kSequenceColors));
            parts |= kColor;
        } else if (key == "params") {
            sound = ParamSet();
            sound.apply(value);
            parts |= kSound;
        } else if (key == "pattern") {
            steps = Pattern::parse(value);
            parts |= kStepData;
        } else if (key == "user1" || key == "user2") {
            const size_t table = key == "user1" ? 0 : 1;
            auto decoded = value.empty() ? std::optional<UserTable>(UserTable()) : UserTable::decode(value);
            if (!decoded)
                continue; // damaged: keep what is there
            tables[table] = std::move(*decoded);
            parts |= kTableA << table;
        } else if (key == "rack") {
            rack = Rack::parse(value);
        }
    }
    return parts;
}

std::string Sequence::toText(unsigned parts) const {
    std::string text;
    if ((parts & kName) != 0)
        text += line("name", name);
    if ((parts & kColor) != 0)
        text += line("color", std::to_string(color));
    if ((parts & kSound) != 0)
        text += line("params", sound.toText());
    if ((parts & kStepData) != 0)
        text += line("pattern", steps.toText());
    for (size_t t = 0; t < tables.size(); ++t)
        if ((parts & (kTableA << t)) != 0)
            text += line(t == 0 ? "user1" : "user2", tables[t].isPlain() ? "" : tables[t].encode());
    return text;
}

// ------------------------------------------------------------------------------------------------------- SequenceBank

SequenceBank::SequenceBank() {
    slots_[0].used = true;
}

void SequenceBank::select(int slot) {
    if (slot < 0 || slot >= kSequences)
        return;
    current_ = slot;
    (*this)[slot].used = true;
}

int SequenceBank::firstEmpty() const {
    const auto found = std::find_if(slots_.begin(), slots_.end(), [](const Sequence& s) { return !s.used; });
    return found == slots_.end() ? -1 : static_cast<int>(found - slots_.begin());
}

int SequenceBank::usedCount() const {
    return static_cast<int>(std::count_if(slots_.begin(), slots_.end(), [](const Sequence& s) { return s.used; }));
}

unsigned SequenceBank::usedMask() const {
    unsigned mask = 0;
    for (int slot = 0; slot < kSequences; ++slot)
        mask |= (*this)[slot].used ? 1u << slot : 0u;
    return mask;
}

std::string SequenceBank::toText() const {
    std::string text = line("current", std::to_string(current_)) + songMessage() + rackMessage();
    for (int slot = 0; slot < kSequences; ++slot)
        if ((*this)[slot].used)
            text += line("slot", std::to_string(slot)) + (*this)[slot].toText();
    return text;
}

bool SequenceBank::parse(std::string_view text) {
    auto bank = std::make_unique<SequenceBank>(); // too large for the stack of every host
    bank->slots_[0].used = false;
    int current = 0, slot = -1;
    std::string_view section = text; // the lines of the slot being read
    const auto finish = [&](const char* end) {
        if (slot < 0)
            return;
        (*bank)[slot].used = true;
        (*bank)[slot].apply(section.substr(0, static_cast<size_t>(end - section.data())));
    };
    while (!text.empty()) {
        const char* const start = text.data();
        std::string_view value = takeUntil(text, '\n');
        const std::string_view key = trim(takeUntil(value, '='));
        if (key == "current") {
            current = std::max(0, parseIndex(value, kSequences));
        } else if (key == "song") {
            bank->song = Song::parse(value);
        } else if (key == "rack") {
            bank->rack = Rack::parse(value);
        } else if (key == "slot") {
            finish(start);
            slot = parseIndex(value, kSequences);
            section = text;
        }
    }
    finish(section.data() + section.size());
    if (bank->usedCount() == 0)
        return false;
    if (!(*bank)[current].used)
        for (current = 0; !(*bank)[current].used;)
            ++current;
    bank->current_ = current;
    *this = std::move(*bank);
    return true;
}

void SequenceBank::reduceToOne() {
    Sequence kept = std::move((*this)[current_]);
    for (Sequence& s : slots_)
        s = Sequence();
    slots_[0] = std::move(kept);
    slots_[0].used = true;
    current_ = 0;
    song = Song();
    rack = Rack();
}

void SequenceBank::applyState(std::string_view key, std::string_view value) {
    // Hosts send the states in alphabetical order: "name" and "pattern" come before "sequences", the tables after it.
    Sequence& sequence = (*this)[current_];
    if (key == statekey::kSequences) {
        parse(value);
    } else if (key == statekey::kPattern) {
        reduceToOne(); // if there were more, "sequences" follows
        slots_[0].steps = Pattern::parse(value);
        slots_[0].sound = ParamSet(); // the parameters follow, but an old project does not know the newer ones
    } else if (key == statekey::kPresetName) {
        sequence.name = Sequence::cleanName(value);
    } else {
        for (int t = 0; t < kUserTables; ++t)
            if (key == statekey::kUserTables[t])
                sequence.apply("user" + std::to_string(t + 1) + '=' + std::string(value));
    }
}

std::string SequenceBank::stateValue(std::string_view key) const {
    const Sequence& sequence = (*this)[current_];
    if (key == statekey::kSequences)
        return toText();
    if (key == statekey::kPattern)
        return sequence.steps.toText();
    if (key == statekey::kPresetName)
        return sequence.name;
    for (size_t t = 0; t < kUserTables; ++t)
        if (key == statekey::kUserTables[t])
            return sequence.tables[t].isPlain() ? std::string() : sequence.tables[t].encode();
    return {};
}

std::string SequenceBank::message(int slot, unsigned parts, bool select) const {
    return line("slot", std::to_string(slot)) + (select ? line("select", "1") : "") + (*this)[slot].toText(parts);
}

std::string SequenceBank::removalMessage(int slot) {
    return line("slot", std::to_string(slot)) + line("remove", "1");
}

std::string SequenceBank::songMessage() const {
    return line("song", song.toText());
}

std::string SequenceBank::rackMessage() const {
    return line("rack", rack.toText());
}

std::string SequenceBank::refreshMessage(int slot) {
    return line("slot", std::to_string(slot));
}

SequenceBank::Change SequenceBank::applyMessage(std::string_view text) {
    Change change;
    std::string_view first = takeUntil(text, '\n');
    const std::string_view kind = takeUntil(first, '=');
    change.song = kind == "song";
    if (change.song)
        song = Song::parse(first);
    change.rack = kind == "rack";
    if (change.rack)
        rack = Rack::parse(first);
    if (kind != "slot")
        return change;
    change.slot = parseIndex(first, kSequences);
    if (change.slot < 0)
        return change;
    Sequence& sequence = (*this)[change.slot];
    std::string_view rest = text, second = takeUntil(rest, '\n');
    const std::string_view command = takeUntil(second, '=');
    if (command == "remove") {
        if (change.slot == current_) { // there is always something to play
            change.slot = -1;
            return change;
        }
        sequence = Sequence();
        change.removed = true;
        change.parts = Sequence::kEverything;
        return change;
    }
    if (command == "select") {
        change.selects = true;
        text = rest;
        select(change.slot);
    }
    sequence.used = true;
    change.parts = sequence.apply(text);
    return change;
}

// -------------------------------------------------------------------------------------------------------------- files

namespace {

bool save(const std::string& path, const std::string& text, std::string& error) {
    if (files::write(path, text))
        return true;
    error = "Could not save there";
    return false;
}

} // namespace

bool saveSequence(const Sequence& sequence, const Rack& rack, const std::string& path, std::string& error) {
    return save(path, std::string(kFileHeader) + '\n' + line("rack", rack.toText()) + sequence.toText(), error);
}

bool saveBank(const SequenceBank& bank, const std::string& path, std::string& error) {
    return save(path, std::string(kBankHeader) + '\n' + bank.toText(), error);
}

LoadedFile loadFile(const std::string& path, std::string& error) {
    constexpr size_t kMaxBytes = 16u << 20;
    LoadedFile loaded;
    const std::optional<std::string> text = files::read(path, kMaxBytes);
    if (!text) {
        error = "Could not open that file";
        return loaded;
    }
    std::string_view rest = *text;
    const std::string_view header = trim(takeUntil(rest, '\n'));
    if (header == kFileHeader) {
        Sequence sequence;
        sequence.apply(rest);
        sequence.used = true;
        loaded.sequence = std::move(sequence);
    } else if (header == kBankHeader) {
        loaded.bank = std::make_unique<SequenceBank>();
        if (!loaded.bank->parse(rest)) {
            loaded.bank.reset();
            error = "That file holds no sequences";
        }
    } else {
        error = "That isn't an Elastomer file";
    }
    return loaded;
}

} // namespace elasto
