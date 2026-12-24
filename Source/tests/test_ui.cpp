// Tests of the interface logic that needs no window: layout, colours, settings and editing.
#include "check.hpp"
#include "ui/Layout.hpp"
#include "ui/Session.hpp"
#include "ui/Settings.hpp"
#include <map>
#include <set>

using namespace elasto;
using namespace elasto::ui;

namespace {

/// Records what a Session tells the host.
struct FakeHost final : HostLink {
    bool bulk = false;
    int begins = 0, ends = 0;
    std::map<int, float> params;
    std::map<std::string, std::string> states;

    void hostBeginEdit(int) override { ++begins; }

    void hostSetParam(int param, float value) override { params[param] = value; }

    void hostEndEdit(int) override { ++ends; }

    void hostSetState(const char* key, const std::string& value) override { states[key] = value; }

    bool hostAcceptsBulkParams() const override { return bulk; }
};

bool overlap(const Rect& a, const Rect& b) {
    constexpr float kSlack = 0.5f;
    return a.x < b.right() - kSlack && b.x < a.right() - kSlack && a.y < b.bottom() - kSlack &&
           b.y < a.bottom() - kSlack;
}

} // namespace

TEST("Every window size shows every panel exactly once, inside the window and without overlap") {
    for (float base : {1.0f, 1.25f, 1.5f, 2.0f}) {
        for (float text : {0.8f, 1.0f, 1.3f, 1.6f}) {
            for (float w = Settings::kMinWidth; w <= 2600; w += 170) {
                for (float h = Settings::kMinHeight; h <= 1500; h += 130) {
                    std::multiset<PanelId> seen;
                    const Arrangement first = arrange(w * base, h * base, base * text, true, 0);
                    for (int page = 0; page < static_cast<int>(first.pages.size()); ++page) {
                        const Arrangement a = arrange(w * base, h * base, base * text, true, page);
                        CHECK(a.scale >= base * text * kSmallestScale - 1e-4f); // text stays readable
                        std::vector<Rect> all{a.header};
                        if (!a.tabs.empty())
                            all.push_back(a.tabs);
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
                    CHECK(seen.size() == static_cast<size_t>(kPanels));
                }
            }
        }
    }
}

TEST("Large windows show everything at once and enlarge it") {
    const Arrangement normal = arrange(1240, 856, 1, true, 0), large = arrange(2480, 1712, 1, true, 0);
    CHECK(normal.pages.size() == 1 && large.pages.size() == 1);
    CHECK_NEAR(large.scale, 2 * normal.scale, 0.01);
    CHECK(arrange(1180, 800, 1, true, 0).pages.size() == 1); // the default size
    CHECK(arrange(900, 700, 1, true, 0).pages.size() > 1);
    CHECK(arrange(900, 700, 1, true, 99).page == static_cast<int>(arrange(900, 700, 1, true, 0).pages.size()) - 1);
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
    Session session(host, nullptr);
    session.set(p_aPos, 64);
    CHECK(host.begins == 1 && host.ends == 1 && host.params[p_aPos] == 64 && session.value(p_aPos) == 64);
    session.set(p_bSemi, 6.6f);
    CHECK(session.value(p_bSemi) == 7); // snaps to semitones
    session.set(p_l1Dest, 500);
    CHECK(session.value(p_l1Dest) == ModTargets::get().count() - 1);
}

TEST("While a step is selected, edits become locks and leave the knob alone") {
    FakeHost host;
    Session session(host, nullptr);
    session.selectStep(3);
    session.set(p_aPos, 100);
    CHECK(host.params.empty() && host.begins == 0 && session.knob(p_aPos) == 0 && session.isLocked(p_aPos));
    CHECK_NEAR(session.value(p_aPos), 100, 0.01);
    session.set(p_out, 50); // cannot be locked, so it changes the knob
    CHECK(host.params[p_out] == 50);
    session.flush(10);
    CHECK(Pattern::parse(host.states["pattern"])[3].locks.has(p_aPos));
    session.clearLockOrReset(p_aPos);
    CHECK(!session.isLocked(p_aPos));
    session.selectStep(-1);
    CHECK(!session.hasLockAnywhere(p_aPos));
}

TEST("Presets arrive in one message where the host needs that, otherwise as single edits") {
    for (bool bulk : {false, true}) {
        FakeHost host;
        host.bulk = bulk;
        Session session(host, nullptr);
        session.loadFactoryPreset(findFactoryPreset("Latex Bass"));
        CHECK(session.presetName() == "Latex Bass" && host.states["name"] == "Latex Bass");
        CHECK(host.params.empty() == bulk && (host.states.count("params") == 1) == bulk && host.begins == host.ends);
        ParamSet expected, received;
        expected.apply(factoryPresets()[static_cast<size_t>(findFactoryPreset("Latex Bass"))].params);
        if (bulk)
            received.apply(host.states["params"]);
        else
            for (const auto& [param, value] : host.params)
                received[param] = value;
        for (int p = 0; p < kNumParams; ++p)
            if (p != p_tempo)
                CHECK_NEAR(received[p], expected[p], 0.001);
    }
}

TEST("The preset arrows go round in both directions") {
    FakeHost host;
    Session session(host, nullptr);
    session.stepPreset(-1);
    CHECK(session.presetName() == factoryPresets().back().name);
    session.stepPreset(1);
    CHECK(session.presetName() == factoryPresets().front().name);
}

TEST("Mutate changes the sound but not loudness, tuning or the pattern") {
    FakeHost host;
    Session session(host, nullptr);
    session.loadFactoryPreset(3);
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
    Session session(host, nullptr);
    session.set(p_aWave, 4);
    const unsigned before = session.tableRevision(kFactoryTables);
    CHECK(session.makeEditable(0) && session.value(p_aWave) == kFactoryTables);
    CHECK(session.tableRevision(kFactoryTables) != before && session.userTable(0).frames() == 16);
    CHECK(!session.makeEditable(0));
    session.flush(10);
    CHECK(UserTable::decode(host.states["user1"]).has_value());
    CHECK(host.states.count("user2") == 0);
}

TEST("Projects without the newer data still open") {
    FakeHost host;
    Session session(host, nullptr);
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
