// Tests of parameters, presets, patterns, wavetables and files.
#include "check.hpp"
#include "core/Files.hpp"
#include "core/Handoff.hpp"
#include "core/Presets.hpp"
#include "core/Text.hpp"
#include "core/WavFile.hpp"
#include <clocale>
#include <cstring>
#include <filesystem>
#include <limits>

using namespace elasto;

namespace {

/// A file that is deleted at the end of the test.
class TemporaryFile {
public:
    explicit TemporaryFile(const char* name) : path_((std::filesystem::temp_directory_path() / name).u8string()) {}

    ~TemporaryFile() { std::filesystem::remove(std::filesystem::u8path(path_)); }

    const std::string& path() const { return path_; }

private:
    std::string path_;
};

std::string little(uint32_t value, int bytes) {
    std::string s;
    for (int i = 0; i < bytes; ++i)
        s += static_cast<char>(value >> (8 * i));
    return s;
}

std::string wavOf(int bits, int format, const std::string& data, int channels = 1) {
    const std::string fmt =
        little(format, 2) + little(channels, 2) + little(44100, 4) + little(0, 4) + little(0, 2) + little(bits, 2);
    return "RIFF" + little(36 + data.size(), 4) + "WAVEfmt " + little(16, 4) + fmt + "data" + little(data.size(), 4) +
           data;
}

std::string sine16(int samples) {
    std::string data;
    for (int i = 0; i < samples; ++i)
        data += little(static_cast<uint16_t>(static_cast<int16_t>(20000 * std::sin(6.2831853 * i / samples))), 2);
    return data;
}

} // namespace

TEST("Parameter order is frozen: it is the automation index in users' projects") {
    CHECK(kNumParams == 116);
    CHECK(p_aWave == 0 && p_mix == 12 && p_pitch == 26 && p_atk == 39 && p_base == 47 && p_drive == 57 && p_out == 80);
    CHECK(p_l1Dest == 81 && p_l2Dest == 88 && p_l3Dest == 95 && p_vDest == 102 && p_seqM == 111 && p_tempo == 115);
}

TEST("Modulation target numbers are frozen: they are stored in users' projects") {
    const ModTargets& t = ModTargets::get();
    CHECK(t.paramOf(0) == -1 && t.paramOf(-5) == -1 && t.paramOf(9999) == -1);
    CHECK(t.targetOf(p_aPos) == 1 && t.targetOf(p_pitch) == 19 && t.targetOf(p_vol) == 34);
    CHECK(t.targetOf(p_base) == 36 && t.targetOf(p_drive) == 44 && t.targetOf(p_l3Dpth) == t.count() - 1);
    CHECK(t.count() - 1 <= static_cast<int>(paramInfo(p_l1Dest).max));
}

TEST("Every parameter has complete metadata and a tooltip") {
    for (int p = 0; p < kNumParams; ++p) {
        const ParamInfo& info = paramInfo(p);
        CHECK(findParam(info.key) == p);
        CHECK(std::strlen(info.help) >= 20 && std::strlen(info.help) <= 170);
        CHECK(std::strlen(info.label) > 0 && std::strlen(info.name) > 0);
        CHECK(info.min < info.max && info.def >= info.min && info.def <= info.max);
        CHECK((info.kind == ParamKind::Choice) == (info.choices != nullptr));
        CHECK(!formatValue(p, info.min).empty() && !formatValue(p, info.max).empty() &&
              !formatValue(p, info.def).empty());
        CHECK_NEAR(fromNorm(p, toNorm(p, info.def)), info.def, 1e-4);
    }
}

TEST("Bad values are repaired instead of spreading") {
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    CHECK(sanitise(p_vol, nan) == paramInfo(p_vol).def);
    CHECK(sanitise(p_vol, inf) == paramInfo(p_vol).def);
    CHECK(sanitise(p_vol, 1e9f) == 127 && sanitise(p_vol, -1e9f) == 0);
    CHECK(sanitise(p_aWave, 3.4f) == 3);
}

TEST("Numbers are read and written the same way in every locale") {
    CHECK_NEAR(parseNumber("-12.5"), -12.5, 1e-6);
    CHECK_NEAR(parseNumber("  +3,25x"), 3.25, 1e-6);
    CHECK(parseNumber("") == 0 && parseNumber("abc") == 0);
    for (const char* name : {"C", "de_DE.UTF-8", "fr_FR.UTF-8"}) {
        std::setlocale(LC_NUMERIC, name); // silently stays unchanged if the system does not have it
        CHECK(formatNumber(1.5f, 2) == "1.50");
    }
    std::setlocale(LC_NUMERIC, "C");
}

TEST("Factory presets only use keys and targets that exist") {
    CHECK(factoryPresets().size() == 38);
    for (const FactoryPreset& preset : factoryPresets()) {
        std::string_view text = preset.params;
        while (!text.empty()) {
            std::string_view value = takeUntil(text, ';');
            const int p = findParam(takeUntil(value, '='));
            check::report(p >= 0, "known key", __FILE__, __LINE__, preset.name);
            if (p >= 0 && selectsTarget(p))
                check::report(findParam(value) >= 0 && paramInfo(findParam(value)).canModulate(), "known target",
                              __FILE__, __LINE__, preset.name);
            else if (p >= 0)
                check::report(sanitise(p, parseNumber(value)) == parseNumber(value), "value in range", __FILE__,
                              __LINE__, std::string(preset.name) + " " + paramInfo(p).key);
        }
        std::string_view steps = preset.pattern;
        while (!steps.empty()) {
            std::string_view step = takeUntil(steps, '|');
            takeUntil(step, ';');
            while (!step.empty()) {
                std::string_view lock = takeUntil(step, ';');
                const int p = findParam(takeUntil(lock, '='));
                check::report(p >= 0 && paramInfo(p).canLock(), "lockable key", __FILE__, __LINE__, preset.name);
            }
        }
    }
}

TEST("Parameter sets survive being written and read") {
    for (const FactoryPreset& preset : factoryPresets()) {
        ParamSet original, copy;
        original.apply(preset.params);
        copy.apply(original.toText());
        for (int p = 0; p < kNumParams; ++p)
            CHECK_NEAR(copy[p], original[p], 0.001);
    }
}

TEST("Damaged preset text is ignored piece by piece") {
    ParamSet params;
    params.apply(";;=;vol;vol=;nonsense=3;l1Dest=nonsense;aPos=12;bogus");
    CHECK(params[p_vol] == paramInfo(p_vol).def && params[p_aPos] == 12 && params[p_l1Dest] == 0);
}

TEST("Patterns survive being written and read") {
    Pattern pattern;
    pattern[0].trigger = true;
    pattern[0].note = -7;
    pattern[3].slide = true;
    pattern[3].rolls = 5;
    pattern[3].locks.set(p_aPos, 0.5f);
    const Pattern copy = Pattern::parse(pattern.toText());
    CHECK(copy.toText() == pattern.toText());
    CHECK(copy[0].trigger && copy[0].note == -7 && copy[3].slide && copy[3].rolls == 5 && copy[3].locks.count() == 1);
}

TEST("Damaged pattern text gives a valid pattern") {
    const Pattern p = Pattern::parse("9,999,-4,5000,x,99;vol=60;out=3;bad=1;;|,,,|||||||||||||||||1,1");
    CHECK(p[0].trigger && p[0].note == kMaxStepNote && p[0].velocity == 1 && p[0].gate == 100 &&
          p[0].rolls == kMaxRolls);
    CHECK(p[0].locks.count() == 1); // "out" cannot be locked and "bad" does not exist
    CHECK(!p[1].trigger && p[1].velocity == 100);
}

TEST("Wavetables are band-limited, without DC and closed at the end") {
    for (int t = 0; t < kFactoryTables; ++t) {
        const Wavetable& table = factoryTable(t);
        for (int level : {0, 5, kMipLevels - 1}) {
            for (int f : {0, 13, kFrames - 1}) {
                const float* const wave = table.frame(level, f);
                const int size = Wavetable::sizeAt(level);
                float sum = 0, peak = 0;
                for (int i = 0; i < size; ++i) {
                    sum += wave[i];
                    peak = std::max(peak, std::fabs(wave[i]));
                }
                CHECK(wave[size] == wave[0]);
                CHECK_NEAR(sum / size, 0, 1e-4);
                CHECK(std::isfinite(peak) && peak < 1.6f);
            }
        }
    }
}

TEST("User tables survive being stored and reject damaged data") {
    const UserTable table = UserTable::fromTable(factoryTable(4));
    const auto copy = UserTable::decode(table.encode());
    CHECK(copy && copy->frames() == table.frames());
    float worst = 0;
    for (int i = 0; copy && i < table.frames() * kUserFrameSize; ++i)
        worst = std::max(worst, std::fabs(copy->frame(0)[i] - std::clamp(table.frame(0)[i], -1.0f, 1.0f)));
    CHECK(worst < 0.0005f);
    for (const char* bad : {"", "abc", "0:AA", "99:AA", "2:AAAA", "-1:", "1:"})
        CHECK(!UserTable::decode(bad));
    std::string illegal = UserTable().encode();
    illegal[20] = '!';
    CHECK(!UserTable::decode(illegal));
}

TEST("Editing a user table does what the buttons say") {
    UserTable t;
    CHECK(t.frames() == 1 && !t.morphEnds());
    t.cycleFrameCount(0);
    t.cycleFrameCount(0);
    CHECK(t.frames() == 4);
    std::fill_n(t.frame(3), kUserFrameSize, 0.0f);
    CHECK(t.morphEnds());
    CHECK_NEAR(t.frame(1)[kUserFrameSize / 4], 2.0 / 3, 0.01);
    while (t.frames() < kFrames)
        t.cycleFrameCount(0);
    t.cycleFrameCount(5);
    CHECK(t.frames() == 1);
}

TEST("Harmonics can be edited, also down to silence and back") {
    UserTable t;
    UserFrame source;
    const auto edit = [&](const HarmonicLevels& levels) {
        std::copy_n(t.frame(0), kUserFrameSize, source.begin());
        t.setHarmonics(0, source, levels);
    };
    const auto peak = [&] { return *std::max_element(t.frame(0), t.frame(0) + kUserFrameSize); };
    HarmonicLevels levels{1, 0, 0.5f};
    edit(levels);
    CHECK_NEAR(t.harmonics(0)[2], 0.5, 0.01);
    CHECK_NEAR(t.harmonics(0)[0], 1, 0.01);
    edit({});
    CHECK(peak() == 0 && t.harmonics(0)[0] == 0);
    t.smooth(0);
    CHECK(peak() == 0); // no rounding errors at full level
    levels = {0, 1};
    edit(levels);
    CHECK_NEAR(peak(), 1, 0.01);
    CHECK_NEAR(t.harmonics(0)[1], 1, 0.01);
}

TEST("WAV files: good ones load, damaged ones are refused with a reason") {
    TemporaryFile file("elastomer_test.wav");
    std::string error;
    CHECK(files::write(file.path(), wavOf(16, 1, sine16(600))));
    const auto cycle = UserTable::fromWav(file.path(), error);
    CHECK(cycle && cycle->frames() == 1);
    if (cycle) {
        CHECK_NEAR(cycle->harmonics(0)[0], 1, 0.001);
        CHECK(cycle->harmonics(0)[1] < 0.01f);
    }
    CHECK(files::write(file.path(), wavOf(16, 1, sine16(2048 * 5))));
    const auto table = UserTable::fromWav(file.path(), error);
    CHECK(table && table->frames() == 5);

    const std::string good = wavOf(24, 1, std::string(600, '\x11'));
    for (const std::string& bad :
         {std::string(), std::string("RIFF"), good.substr(0, 30), wavOf(12, 1, sine16(99)), wavOf(16, 7, sine16(99)),
          wavOf(16, 1, sine16(99), 0), wavOf(16, 1, "ab"), std::string(200, 'x')}) {
        error.clear();
        CHECK(files::write(file.path(), bad));
        CHECK(!readWav(file.path(), error));
        CHECK(!error.empty());
    }
    CHECK(!readWav("/nowhere/at/all.wav", error));
}

TEST("Preset files keep everything, also with non-English names") {
    TemporaryFile file("elastomer t\xC3\xA9st \xE2\x99\xA5.elasto");
    PresetFile saved;
    saved.params.apply(factoryPresets()[5].params);
    saved.pattern = Pattern::parse(factoryPresets().back().pattern);
    saved.tables[1] = UserTable::fromTable(factoryTable(7));
    std::string error;
    CHECK(saved.save(file.path(), error));
    const auto loaded = PresetFile::load(file.path(), error);
    CHECK(loaded.has_value());
    if (loaded) {
        CHECK(loaded->params.toText() == saved.params.toText());
        CHECK(loaded->pattern.toText() == saved.pattern.toText());
        CHECK(loaded->tables[1].encode() == saved.tables[1].encode());
    }
    CHECK(files::baseName(file.path(), kPresetExtension) == "elastomer t\xC3\xA9st \xE2\x99\xA5");
    CHECK(files::write(file.path(), "something else"));
    CHECK(!PresetFile::load(file.path(), error) && !error.empty());
    CHECK(!saved.save("/nowhere/at/all.elasto", error) && !error.empty());
}

TEST("Handoff delivers the newest object and frees every other one") {
    static int alive = 0;

    struct Counted {
        explicit Counted(int v) : value(v) { ++alive; }

        ~Counted() { --alive; }

        int value;
    };

    {
        Handoff<Counted> box;
        auto current = std::make_unique<Counted>(0);
        CHECK(!box.collect(current));
        box.publish(std::make_unique<Counted>(1));
        box.publish(std::make_unique<Counted>(2));
        CHECK(box.collect(current) && current->value == 2);
        box.publish(std::make_unique<Counted>(3));
        CHECK(box.collect(current) && current->value == 3);
        CHECK(alive <= 3);
    }
    CHECK(alive == 0);
}

int main() {
    return check::runAll();
}
