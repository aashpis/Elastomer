// Tests of the interface logic that needs no window: layout, colours, settings and editing.
#include "check.hpp"
#include "ui/Layout.hpp"
#include "ui/NoteKeys.hpp"
#include "ui/Session.hpp"
#include "ui/Settings.hpp"
#include <map>
#include <set>

using namespace elasto;
using namespace elasto::ui;

namespace {

/// Records what a Session tells the host.
struct FakeHost final : HostLink {
    int begins = 0, ends = 0;
    std::map<int, float> params;
    std::map<std::string, std::string> states;
    LiveState live;    ///< what the engine would share
    SequenceBank bank; ///< what the plugin would save

    void hostBeginEdit(int) override { ++begins; }

    void hostSetParam(int param, float value) override {
        params[param] = value;
        live.sounds.set(live.current, param, toNorm(param, sanitise(param, value)));
    }

    void hostEndEdit(int) override { ++ends; }

    void hostSetState(const char* key, const std::string& value) override {
        states[key] = value;
        if (std::string(key) != statekey::kEditSequence)
            return;
        bank.select(live.current);
        const auto change = bank.applyMessage(value);
        if ((change.parts & Sequence::kSound) != 0)
            live.sounds.load(change.slot, bank[change.slot].sound);
        if (change.selects)
            live.select(change.slot);
    }
};

bool overlap(const Rect& a, const Rect& b) {
    constexpr float kSlack = 0.5f;
    return a.x < b.right() - kSlack && b.x < a.right() - kSlack && a.y < b.bottom() - kSlack &&
           b.y < a.bottom() - kSlack;
}

} // namespace

TEST("Every window size shows every panel, inside the window and without overlap") {
    for (float base : {1.0f, 1.25f, 1.5f, 2.0f}) {
        for (float text : {0.8f, 1.0f, 1.3f, 1.6f}) {
            for (float w = Settings::kMinWidth; w <= 2600; w += 170) {
                for (float h = Settings::kMinHeight; h <= 1500; h += 130) {
                    std::multiset<PanelId> seen;
                    for (Screen screen : {Screen::Sound, Screen::Effects, Screen::Song}) {
                        const Arrangement first = arrange(w * base, h * base, base * text, true, screen, 0);
                        for (int page = 0; page < static_cast<int>(first.pages.size()); ++page) {
                            const Arrangement a = arrange(w * base, h * base, base * text, true, screen, page);
                            CHECK(a.scale >= base * text * kSmallestScale - 1e-4f); // text stays readable
                            std::vector<Rect> all{a.header};
                            if (!a.tabs.empty())
                                all.push_back(a.tabs);
                            CHECK(a.screens.empty() == (a.header.w >= kSwitchInHeaderFrom)); // the switch never jumps
                            if (!a.screens.empty())
                                all.push_back(a.screens);
                            if (!a.keyboard.empty())
                                all.push_back(a.keyboard);
                            for (const PanelSlot& slot : a.panels) {
                                seen.insert(slot.id);
                                all.push_back(slot.bounds);
                            }
                            for (size_t i = 0; i < all.size(); ++i) {
                                CHECK(all[i].x >= 0 && all[i].y >= 0 && all[i].right() <= a.window.w + 2 &&
                                      all[i].bottom() <= a.window.h + 3);
                                for (size_t j = i + 1; j < all.size(); ++j)
                                    CHECK(!overlap(all[i], all[j]));
                            }
                        }
                    }
                    CHECK(std::set<PanelId>(seen.begin(), seen.end()).size() == static_cast<size_t>(kPanels));
                    for (PanelId id : seen) // the built-in effects may also be on the sound screen
                        CHECK(seen.count(id) == 1 || (id == PanelId::Effects && seen.count(id) == 2));
                }
            }
        }
    }
}

TEST("Large windows show everything at once and enlarge it") {
    const Arrangement normal = arrange(1240, 856, 1, true, Screen::Sound, 0),
                      large = arrange(2480, 1712, 1, true, Screen::Sound, 0);
    CHECK(normal.pages.size() == 1 && large.pages.size() == 1);
    CHECK_NEAR(large.scale, 2 * normal.scale, 0.01);
    CHECK(arrange(1180, 800, 1, true, Screen::Sound, 0).pages.size() == 1); // the default size
    CHECK(arrange(900, 700, 1, true, Screen::Sound, 0).pages.size() > 1);
    CHECK(arrange(900, 700, 1, true, Screen::Sound, 99).page ==
          static_cast<int>(arrange(900, 700, 1, true, Screen::Sound, 0).pages.size()) - 1);
}

TEST("Colours convert without loss") {
    for (uint32_t hex : {0x000000u, 0xffffffu, 0x808080u, 0xe0247du, 0x1f6fe5u, 0x00ff00u, 0x123456u}) {
        const Rgb c(hex), back = Rgb::fromHsv(c.toHsv());
        CHECK(std::abs(c.r - back.r) <= 1 && std::abs(c.g - back.g) <= 1 && std::abs(c.b - back.b) <= 1);
        CHECK(Rgb::fromHex(c.toHex()) == c);
    }
    CHECK(!Rgb::fromHex("#12345") && !Rgb::fromHex("#12345g") && !Rgb::fromHex(""));
}

TEST("Built-in colour schemes are readable in both modes") {
    for (const ColorScheme& scheme : colorSchemes()) {
        for (bool dark : {false, true}) {
            const Theme t(dark ? scheme.dark : scheme.light, dark);
            const std::string where = std::string(scheme.name) + (dark ? " dark" : " light");
            check::report(contrast(t.text, t.panel) >= 9, "text", __FILE__, __LINE__, where);
            check::report(contrast(t.softText, t.panel) >= 4.5f, "labels", __FILE__, __LINE__, where);
            check::report(contrast(t.text, t.control) >= 7, "controls", __FILE__, __LINE__, where);
            for (Role role :
                 {Role::OscA, Role::OscB, Role::Pitch, Role::Volume, Role::Filter, Role::Effects, Role::Modulation}) {
                check::report(contrast(t.role(role), t.panel) >= 3, roleInfo(role).label, __FILE__, __LINE__, where);
                check::report(contrast(readableOn(t.role(role)), t.role(role)) >= 2.8f, "text on accent", __FILE__,
                              __LINE__, where);
            }
        }
    }
}

TEST("Settings survive being written, and damage is repaired") {
    Settings s;
    s.dark = true;
    s.textSize = 130;
    s.tooltips = false;
    s.width = 1500;
    s.night[Role::Filter] = Rgb(0x112233);
    const Settings copy = Settings::parse(s.toText());
    CHECK(copy.toText() == s.toText());
    CHECK(copy.dark && !copy.tooltips && copy.night[Role::Filter] == Rgb(0x112233));

    const Settings repaired =
        Settings::parse("textSize=99999\nwidth=-5\n\nlight.oscA=pink\nnonsense\n=\nfuture=1\ndark");
    CHECK(repaired.textSize == Settings::kMaxTextSize && repaired.width == Settings::kMinWidth && !repaired.dark);
    CHECK(repaired.light[Role::OscA] == Settings().light[Role::OscA]);
}

TEST("Turning a knob reaches the host as one complete edit") {
    FakeHost host;
    Session session(host, &host.live);
    session.set(p_aPos, 64);
    CHECK(host.begins == 1 && host.ends == 1 && host.params[p_aPos] == 64 && session.value(p_aPos) == 64);
    session.set(p_bSemi, 6.6f);
    CHECK(session.value(p_bSemi) == 7); // snaps to semitones
    session.set(p_l1Dest, 500);
    CHECK(session.value(p_l1Dest) == ModTargets::get().count() - 1);
}

TEST("While a step is selected, edits become locks and leave the knob alone") {
    FakeHost host;
    Session session(host, &host.live);
    session.selectStep(3);
    session.set(p_aPos, 100);
    CHECK(host.params.empty() && host.begins == 0 && session.knob(p_aPos) == 0 && session.isLocked(p_aPos));
    CHECK_NEAR(session.value(p_aPos), 100, 0.01);
    session.set(p_vSens, 50); // cannot be locked, so it changes the knob
    CHECK(host.params[p_vSens] == 50);
    session.update(10);
    CHECK(host.bank[0].steps[3].locks.has(p_aPos));
    session.clearLockOrReset(p_aPos);
    CHECK(!session.isLocked(p_aPos));
    session.selectStep(-1);
    CHECK(!session.hasLockAnywhere(p_aPos));
}

TEST("A preset arrives in one message, complete, and leaves the tempo alone") {
    FakeHost host;
    Session session(host, &host.live);
    session.set(p_tempo, 90);
    host.params.clear();
    const int index = findFactoryPreset("Latex Bass");
    session.loadAgain(Session::factorySequence(index));
    CHECK(session.presetName() == "Latex Bass" && host.bank[0].name == "Latex Bass" && session.presetIndex() == index);
    CHECK(host.params.empty());
    ParamSet expected;
    expected.apply(factoryPresets()[static_cast<size_t>(index)].params);
    for (int p = 0; p < kNumParams; ++p) {
        CHECK_NEAR(session.knob(p), p == p_tempo ? 90 : expected[p], 0.001);
        CHECK_NEAR(fromNorm(p, host.live.sounds.get(0, p)), session.knob(p), 0.001);
    }
}

TEST("Existing steps are only put at risk after a question, and browsing asks once") {
    FakeHost host;
    Session session(host, &host.live);
    CHECK(!session.mustAskBeforeLoading());
    session.loadAgain(Session::factorySequence(3));
    CHECK(!session.mustAskBeforeLoading());
    session.beginGesture();
    session.editStep(2).trigger = true;
    CHECK(session.mustAskBeforeLoading());

    session.load(Session::factorySequence(5), LoadInto::NewSlot);
    CHECK(session.shown() == 1 && session.bank()[0].steps[2].trigger && session.bank()[1].steps.isEmpty());
    CHECK(!session.mustAskBeforeLoading());
    session.loadAgain(Session::factorySequence(findFactoryPreset("One Voice Kit"))); // the next one takes the same slot
    CHECK(session.shown() == 1 && session.bank().usedCount() == 2 && !session.mustAskBeforeLoading());
    CHECK(session.knob(p_seqM) == 1); // its steps can be heard
    session.set(p_aPos, 99);
    CHECK(session.mustAskBeforeLoading()); // now it is the user's own

    session.launch(0);
    CHECK(session.shown() == 0 && session.mustAskBeforeLoading());
    const float length = session.knob(p_seqL);
    session.load(Session::factorySequence(findFactoryPreset("One Voice Kit")), LoadInto::KeepSteps);
    CHECK(session.pattern()[2].trigger && !session.pattern()[0].trigger && session.knob(p_seqL) == length);
    CHECK(!session.mustAskBeforeLoading());
}

TEST("Every sequence keeps its own sound") {
    FakeHost host;
    Session session(host, &host.live);
    session.set(p_aPos, 10);
    session.addSequence(4);
    CHECK(session.shown() == 4 && session.knob(p_aPos) == 10); // starts with the sound it was made from
    session.set(p_aPos, 70);
    session.set(p_tempo, 77);
    session.launch(0);
    CHECK(session.knob(p_aPos) == 10 && session.knob(p_tempo) == 77); // the tempo is shared
    session.launch(4);
    CHECK(session.knob(p_aPos) == 70);
    session.copySoundToAll();
    session.launch(0);
    CHECK(session.knob(p_aPos) == 70);
}

TEST("The interface follows the engine to another sequence, and tells the host once playback stops") {
    FakeHost host;
    Session session(host, &host.live);
    session.addSequence(1);
    session.set(p_aPos, 33);
    session.launch(0);
    session.selectStep(3);
    host.live.telemetry.running = true;
    session.launch(1);
    CHECK(session.shown() == 0 && session.queued() == 1); // waits for its turn
    CHECK(!session.update(1));
    host.live.select(1); // the engine: now
    host.states.clear();
    CHECK(session.update(2));
    CHECK(session.shown() == 1 && session.knob(p_aPos) == 33 && session.selectedStep() == -1);
    CHECK(host.states.empty());
    host.live.telemetry.running = false;
    session.update(3);
    CHECK(host.states.count(statekey::kEditSequence) == 1);
}

TEST("Undo and redo bring back sounds, steps, new and deleted sequences") {
    FakeHost host;
    Session session(host, &host.live);
    session.beginGesture();
    session.set(p_aPos, 50);
    session.beginGesture();
    session.editStep(1).trigger = true;
    session.editStep(2).trigger = true; // the same drag
    session.beginGesture();
    session.addSequence(1);
    session.beginGesture();
    session.launch(0);
    session.removeSequence(1);
    CHECK(!session.bank()[1].used && !host.bank[1].used);

    session.undo();
    CHECK(session.bank()[1].used && host.bank[1].used);
    session.undo();
    CHECK(!session.bank()[1].used && !host.bank[1].used && session.shown() == 0 && session.pattern()[2].trigger);
    session.undo();
    CHECK(session.pattern().isEmpty() && host.bank[0].steps.isEmpty() && session.knob(p_aPos) == 50);
    session.undo();
    CHECK(session.knob(p_aPos) == 0 && !session.canUndo());
    CHECK_NEAR(fromNorm(p_aPos, host.live.sounds.get(0, p_aPos)), 0, 0.001);
    for (int i = 0; i < 4; ++i)
        session.redo();
    CHECK(!session.canRedo() && session.knob(p_aPos) == 50 && session.pattern()[1].trigger && !session.bank()[1].used);
    session.redo();
    session.undo();
    session.beginGesture();
    session.set(p_vol, 90);
    CHECK(!session.canRedo());
}

TEST("Recording turns keys into steps and knob moves into locks") {
    FakeHost host;
    Session session(host, &host.live);
    session.setRecording(true);
    CHECK(session.knob(p_seqM) == 1);
    host.live.recorded.push({0, 5, 7, 101, 0});
    host.live.recorded.push({0, 5, 0, 0, 80});
    session.update(1);
    CHECK(session.pattern()[5].trigger && session.pattern()[5].note == 7 && session.pattern()[5].velocity == 101);
    CHECK(session.pattern()[5].gate == 80);

    host.live.telemetry.running = true;
    host.live.telemetry.step = 6;
    session.beginGesture();
    session.beginEdit(p_base);
    session.edit(p_base, 64);
    CHECK(host.live.touched == p_base && session.knob(p_base) == paramInfo(p_base).def);
    host.live.telemetry.step = 7; // the knob is held into the next step
    session.update(2);
    session.endEdit(p_base);
    host.live.telemetry.step = 8;
    session.update(3);
    CHECK(session.pattern()[6].locks.has(p_base) && session.pattern()[7].locks.has(p_base));
    CHECK(!session.pattern()[8].locks.has(p_base) && host.live.touched == LiveState::kNone);
    session.setRecording(false);
    CHECK(host.bank[0].steps[7].locks.has(p_base));
}

TEST("Step tools: whole sounds, copies and longer sequences") {
    FakeHost host;
    Session session(host, &host.live);
    session.lockWholeSound(4, Session::factorySequence(findFactoryPreset("Pressure Kick")).sound);
    session.selectStep(4);
    CHECK(session.isLocked(p_aWave) && session.isLocked(p_rMix) && session.isLocked(p_l1Dest));
    session.selectStep(-1);
    session.copyStep(4);
    session.pasteStep(9);
    CHECK(session.pattern()[9].locks.count() == session.pattern()[4].locks.count());
    session.doubleLength();
    CHECK(session.length() == 32 && session.pattern()[25].locks.count() > 50 &&
          session.pattern()[40].locks.count() == 0);
    session.doubleLength();
    session.doubleLength();
    CHECK(session.length() == 64);
}

TEST("A full bank refuses further sequences instead of overwriting one") {
    FakeHost host;
    Session session(host, &host.live);
    for (int slot = 1; slot < kSequences; ++slot)
        session.addSequence(slot);
    CHECK(session.duplicateSequence() == -1 && session.bank().usedCount() == kSequences);
    session.loadOver(Session::factorySequence(4), 9);
    CHECK(session.shown() == 9 && session.presetName() == factoryPresets()[4].name);
    session.removeSequence(9);
    CHECK(session.bank()[9].used); // the shown one stays
}

TEST("Mutate changes the sound but not loudness, tuning or the pattern") {
    FakeHost host;
    Session session(host, &host.live);
    session.loadAgain(Session::factorySequence(3));
    ParamSet before;
    for (int p = 0; p < kNumParams; ++p)
        before[p] = session.knob(p);
    for (int i = 0; i < 20; ++i)
        session.mutate();
    int changed = 0;
    for (int p = 0; p < kNumParams; ++p)
        changed += session.knob(p) != before[p];
    CHECK(changed > 15);
    for (int p : {p_vol, p_out, p_pitch, p_fine, p_tempo, p_seqM, p_voice})
        CHECK(session.knob(p) == before[p]);
    CHECK(session.knob(p_aWave) < kFactoryTables); // never a user slot
}

TEST("Drawing on a factory table works on a copy") {
    FakeHost host;
    Session session(host, &host.live);
    session.set(p_aWave, 4);
    const unsigned before = session.tableRevision(kFactoryTables);
    CHECK(session.makeEditable(0) && session.value(p_aWave) == kFactoryTables);
    CHECK(session.tableRevision(kFactoryTables) != before && session.userTable(0).frames() == 16);
    CHECK(!session.makeEditable(0));
    session.update(10);
    CHECK(host.bank[0].tables[0].frames() == 16 && host.bank[0].tables[1].isPlain());
    session.addSequence(1);
    session.editTable(0, [](UserTable& t) { t = UserTable(); });
    session.launch(0);
    CHECK(session.userTable(0).frames() == 16); // drawn waves belong to their sequence
}

TEST("The arrangement is edited, sent to the engine, undone and saved") {
    FakeHost host;
    Session session(host, &host.live);
    session.addSequence(1);
    session.beginGesture();
    CHECK(session.addBlock(0) && session.addBlock(1));
    session.beginGesture();
    session.editSong([](Song& song) { song.blocks[1].repeats = 8; });
    session.flush();
    CHECK(host.bank.song.blocks.size() == 2 && host.bank.song.blocks[1].repeats == 8);
    session.undo();
    session.flush();
    CHECK(session.song().blocks[1].repeats == 1 && host.bank.song == session.song() && session.shown() == 1);
    session.undo();
    CHECK(session.song().blocks.empty());
    session.redo();
    session.redo();
    CHECK(session.song().blocks[1].repeats == 8);
    for (int i = 0; i < 100; ++i)
        session.addBlock(1);
    CHECK(session.song().isFull() && !session.addBlock(1));

    const std::string path = "song_test.elastoset";
    std::string error;
    CHECK(session.saveBankTo(path, error));
    const LoadedFile file = loadFile(path, error);
    CHECK(file.bank && file.bank->song == session.song());
    std::remove(path.c_str());
    session.beginGesture();
    session.loadBank(SequenceBank());
    session.flush();
    CHECK(session.song().blocks.empty() && host.bank.song.blocks.empty());
    session.undo();
    session.flush();
    CHECK(session.song().isFull() && host.bank.song.isFull());
}

TEST("Playing by hand takes over from the arrangement, and so does recording") {
    FakeHost host;
    Session session(host, &host.live);
    session.addSequence(1);
    session.addBlock(0);
    session.setArranged(true);
    CHECK(host.params[p_song] == 1 && host.params[p_seqM] == 1);
    session.launch(0); // nothing runs: only shows it
    CHECK(session.isArranged() && host.params[p_seqN] == 1);
    host.live.telemetry.running = true;
    session.launch(1);
    CHECK(!session.isArranged() && host.live.queued == 1 && host.params[p_seqN] == 2);
    session.setArranged(true);
    session.setRecording(true);
    CHECK(!session.isArranged() && session.isRecording());
    session.setArranged(true);
    CHECK(session.isArranged() && !session.isRecording());
}

TEST("Projects without the newer data still open") {
    FakeHost host;
    Session session(host, &host.live);
    session.hostChangedState("pattern", "");
    session.hostChangedState("user1", "");
    session.hostChangedState("user1", "damaged");
    session.hostChangedState("name", "");
    session.hostChangedState("something new", "1");
    session.hostChangedParam(-1, 3);
    session.hostChangedParam(5000, 3);
    session.hostChangedParam(p_vol, NAN);
    CHECK(session.presetName() == "Init" && session.knob(p_vol) == paramInfo(p_vol).def);
}

int main() {
    return check::runAll();
}

TEST("While recording, knobs show what is being recorded and what was recorded") {
    FakeHost host;
    Session session(host, &host.live);
    session.set(p_base, 40);
    host.live.recording = true;
    host.live.telemetry.running = true;
    CHECK_NEAR(session.value(p_base), 40, 0.01);
    CHECK(!session.showsLock(p_base));

    host.live.touchedValue = toNorm(p_base, 100); // the user holds the knob
    host.live.touched = p_base;
    CHECK_NEAR(session.value(p_base), 100, 0.05);
    CHECK(session.showsLock(p_base));

    host.live.touched = -1; // let go: the playing step decides
    session.editStep(3).locks.set(p_base, toNorm(p_base, 90));
    host.live.telemetry.lockedStep = 3;
    CHECK_NEAR(session.value(p_base), 90, 0.05);
    host.live.telemetry.lockedStep = 4;
    CHECK_NEAR(session.value(p_base), 40, 0.05);
    host.live.recording = false;
    host.live.telemetry.lockedStep = 3;
    CHECK_NEAR(session.value(p_base), 40, 0.05); // the knob belongs to the sound again
}

TEST("Loaded effects name the knobs of their slot, belong to all sequences and can be undone") {
    FakeHost host;
    Session session(host, &host.live);
    session.addSequence(1);
    session.flush();
    host.live.select(0);
    session.flush();
    CHECK(session.info(slotParam(0, 0)).name == paramInfo(slotParam(0, 0)).name);

    session.beginGesture();
    session.loadEffect(0, EffectType::Comb);
    session.flush();
    CHECK(host.bank.rack[0].type == EffectType::Comb);
    const EffectInfo& comb = effectInfo(EffectType::Comb);
    for (int slot : {0, 1})
        CHECK_NEAR(session.knobOf(slot, slotParam(0, kMixKnob)), comb.knobs[kMixKnob].def, 0.05);
    CHECK(std::string(session.info(slotParam(0, 0)).label) == comb.knobs[0].label);

    session.beginGesture();
    session.set(slotParam(0, 0), 99);
    session.editStep(2).locks.set(slotParam(0, 1), 0.25f);
    session.flush();
    session.beginGesture();
    session.swapEffects(0, 2);
    session.flush();
    CHECK(session.rack()[0].type == EffectType::None && session.rack()[2].type == EffectType::Comb);
    CHECK_NEAR(session.value(slotParam(2, 0)), 99, 0.05);
    CHECK_NEAR(session.pattern()[2].locks.at(slotParam(2, 1)), 0.25, 0.001);
    CHECK(!session.pattern()[2].locks.has(slotParam(0, 1)));

    session.undo();
    session.flush();
    CHECK(host.bank.rack[0].type == EffectType::Comb && host.bank.rack[2].type == EffectType::None);
    CHECK_NEAR(session.value(slotParam(0, 0)), 99, 0.05);
    session.undo();
    session.undo();
    session.flush();
    CHECK(host.bank.rack.isEmpty());
}

TEST("A preset leaves the loaded effects alone unless it can bring its own") {
    FakeHost host;
    Session session(host, &host.live);
    Sequence preset = Session::factorySequence(3);
    preset.rack.emplace();
    (*preset.rack)[1] = {EffectType::Phaser, true};
    preset.sound[slotParam(1, 0)] = 77;

    session.load(preset, LoadInto::Current); // nothing is loaded yet
    session.flush();
    CHECK(host.bank.rack[1].type == EffectType::Phaser);
    CHECK_NEAR(session.value(slotParam(1, 0)), 77, 0.05);

    session.addSequence(1);
    session.flush();
    (*preset.rack)[1] = {EffectType::Vowel, true};
    preset.sound[slotParam(1, 0)] = 11;
    CHECK(session.missesEffects(preset));
    session.load(preset, LoadInto::Current); // now the other sequence would lose its effect
    session.flush();
    CHECK(host.bank.rack[1].type == EffectType::Phaser);
    CHECK_NEAR(session.value(slotParam(1, 0)), 77, 0.05);
}

TEST("Sections are switched on their own and reach the length they need") {
    FakeHost host;
    Session session(host, &host.live);
    CHECK(session.length() == 16);
    session.setSection(3, true); // beyond the end: only this one is wanted
    CHECK(session.length() == 64 && session.stepOrder().count() == 32);
    CHECK(session.stepOrder().reaches(3) && !session.stepOrder().reaches(1) && !session.stepOrder().reaches(2));
    session.setSection(1, true);
    CHECK(session.stepOrder().count() == 48 && session.stepOrder().at(32) == 48);
    session.setSection(3, false);
    CHECK(session.stepOrder().count() == 32 && session.length() == 64);
    CHECK(session.stepOrder().plays(16) && !session.stepOrder().plays(32));
}

TEST("Typed values are checked against the range of what the knob controls") {
    FakeHost host;
    Session session(host, &host.live);
    session.loadEffect(0, EffectType::Delay);
    for (int p = 0; p < kNumParams; ++p) { // whatever is shown can be typed back
        const TypedValue typed = session.parse(p, session.text(p));
        CHECK(selectsTarget(p) || typed.ok);
        if (typed.ok && session.info(p).unit != ParamUnit::Named) // names lead to the middle of their range
            CHECK(std::fabs(session.norm(p) - toNorm(p, typed.value)) < 0.02f);
    }
    const TypedValue wrong = session.parse(p_tempo, "900");
    CHECK(!wrong.ok && wrong.problem.find("60 to 200") != std::string::npos);
    CHECK(!session.parse(p_base, "banana").ok && !session.parse(p_seqL, "7.5").ok && !session.parse(p_seqL, "65").ok);
}

TEST("The computer keyboard plays notes and never leaves one hanging") {
    std::map<int, int> sounding;
    NoteKeys keys([&](int note, int velocity) {
        if (velocity > 0)
            ++sounding[note];
        else
            sounding.erase(note);
    });
    CHECK(keys.press('a') && keys.press('a') && keys.press('w')); // the second press is a repeat
    CHECK(sounding.size() == 2 && sounding[60] == 1 && sounding[61] == 1);
    CHECK(keys.letterFor(60) == 'A' && keys.letterFor(59) == 0);
    keys.press('x'); // up an octave while the keys are held
    CHECK(!keys.takeMessage().empty() && keys.takeMessage().empty());
    keys.press('D'); // Caps Lock
    CHECK(sounding.count(76) == 1 && keys.isDown(76));
    CHECK(keys.release('a') && keys.release('w') && keys.release('d') && !keys.release('d'));
    CHECK(sounding.empty());
    CHECK(!keys.press('q') && !keys.press(27) && !keys.press(0xE001));
    for (int i = 0; i < 12; ++i)
        keys.press('x');
    keys.press('a');
    keys.press(';');
    CHECK(sounding.size() == 2 && sounding.rbegin()->first <= 127);
    keys.releaseAll();
    CHECK(sounding.empty());
}
