#include "Layout.hpp"

namespace elasto::ui {
namespace {

constexpr float kMargin = 8, kGap = 8;
constexpr float kHeaderHeight = 40, kTabHeight = 28, kKeyboardHeight = 40;

struct Cell {
    PanelId id;
    float minWidth;
    float share; ///< part of the spare width this panel receives
};

struct Row {
    float minHeight;
    std::vector<Cell> cells;
};

struct Page {
    const char* title;
    std::vector<Row> rows;
};

using Plan = std::vector<Page>;

const Row kOscillators{210, {{PanelId::OscA, 420, 3}, {PanelId::Mix, 306, 1}, {PanelId::OscB, 420, 3}}};
const Row kShapers{198, {{PanelId::Pitch, 376, 1}, {PanelId::Volume, 376, 1}, {PanelId::Filter, 376, 1}}};
const Row kEffects{96, {{PanelId::Effects, 1130, 1}}};
const Row kSequences{46, {{PanelId::Sequences, 1130, 1}}};
const Row kNarrowSequences{104, {{PanelId::Sequences, 460, 1}}}; ///< slots in two rows, controls below them
const Row kMotion{178, {{PanelId::Lfos, 470, 2}, {PanelId::Steps, 540, 3}, {PanelId::Pad, 140, 1}}};

/// A page with a single panel.
Page only(const char* title, PanelId id, float minWidth, float minHeight = 180) {
    return {title, {{minHeight, {{id, minWidth, 1}}}}};
}

/// All plans, from the one that shows most to the one that needs least space.
const std::vector<Plan>& plans() {
    static const Row kThreeShapers{212,
                                   {{PanelId::Pitch, 256, 1}, {PanelId::Volume, 256, 1}, {PanelId::Filter, 256, 1}}};
    static const Row kLfosAndPad{176, {{PanelId::Lfos, 470, 3}, {PanelId::Pad, 150, 1}}};
    static const Row kSteps{172, {{PanelId::Steps, 560, 1}}};

    static const Plan kEverything{{"All", {kOscillators, kShapers, kEffects, kSequences, kMotion}}};
    static const Plan kTwoPages{
        {"Sound",
         {{212, {{PanelId::OscA, 380, 1}, {PanelId::OscB, 380, 1}}}, {104, {{PanelId::Mix, 760, 1}}}, kThreeShapers}},
        {"Effects and sequences",
         {{176, {{PanelId::Effects, 760, 1}}}, kLfosAndPad, {78, {{PanelId::Sequences, 760, 1}}}, kSteps}}};
    static const Plan kFivePages{
        {"Oscillators", {{212, {{PanelId::OscA, 300, 3}, {PanelId::Mix, 250, 1}, {PanelId::OscB, 300, 3}}}}},
        {"Pitch, volume, filter", {kThreeShapers}},
        only("Effects", PanelId::Effects, 760, 176),
        {"Motion", {kLfosAndPad}},
        {"Sequences", {kNarrowSequences, kSteps}}};
    static const Plan kTenPages{only("Osc A", PanelId::OscA, 300),
                                only("Osc B", PanelId::OscB, 300),
                                only("Mix", PanelId::Mix, 250),
                                only("Pitch", PanelId::Pitch, 256),
                                only("Volume", PanelId::Volume, 256),
                                only("Filter", PanelId::Filter, 256),
                                only("Effects", PanelId::Effects, 300),
                                only("LFOs", PanelId::Lfos, 450),
                                {"Steps", {kNarrowSequences, {172, {{PanelId::Steps, 480, 1}}}}},
                                only("Pad", PanelId::Pad, 140, 160)};
    static const std::vector<Plan> kList{kEverything, kTwoPages, kFivePages, kTenPages};
    return kList;
}

float minWidth(const Row& row) {
    float sum = kGap * static_cast<float>(row.cells.size() - 1);
    for (const Cell& cell : row.cells)
        sum += cell.minWidth;
    return sum;
}

float minHeight(const Page& page) {
    float sum = kGap * static_cast<float>(page.rows.size() - 1);
    for (const Row& row : page.rows)
        sum += row.minHeight;
    return sum;
}

bool fits(const Plan& plan, const Rect& body) {
    for (const Page& page : plan) {
        if (minHeight(page) > body.h)
            return false;
        for (const Row& row : page.rows)
            if (minWidth(row) > body.w)
                return false;
    }
    return true;
}

void placeRow(const Row& row, Rect area, std::vector<PanelSlot>& out) {
    float shares = 0;
    for (const Cell& cell : row.cells)
        shares += cell.share;
    const float spare = std::max(0.0f, area.w - minWidth(row));
    for (const Cell& cell : row.cells)
        out.push_back({cell.id, area.takeLeft(cell.minWidth + spare * cell.share / shares, kGap)});
}

void placePage(const Page& page, Rect area, std::vector<PanelSlot>& out) {
    const float spare = std::max(0.0f, area.h - minHeight(page)), total = minHeight(page);
    for (const Row& row : page.rows)
        placeRow(row, area.takeTop(row.minHeight * (1 + spare / total), kGap), out);
}

struct Frame {
    Rect header, tabs, keyboard, body;
};

Frame makeFrame(const Rect& window, bool tabs, bool keyboard) {
    Frame f;
    Rect area = window.inset(kMargin);
    f.header = area.takeTop(kHeaderHeight, kGap);
    if (tabs)
        f.tabs = area.takeTop(kTabHeight, kGap);
    if (keyboard)
        f.keyboard = area.takeBottom(kKeyboardHeight, kGap);
    f.body = area;
    return f;
}

} // namespace

Arrangement arrange(float width, float height, float baseScale, bool wantKeyboard, int page) {
    Arrangement a;
    const float fullHeight = wantKeyboard ? kFullHeight : kFullHeight - kKeyboardHeight - kGap;
    const float fit = std::min(width / (kFullWidth * baseScale), height / (fullHeight * baseScale));
    a.scale = baseScale * std::clamp(fit, kSmallestScale, 3.0f);
    a.window = {0, 0, width / a.scale, height / a.scale};

    // The last plan is used even if it does not fit: some of it is better than nothing.
    const auto& list = plans();
    const Plan* plan = &list.back();
    Frame frame = makeFrame(a.window, true, false);
    for (size_t i = 0; i < list.size() * 2; ++i) {
        const Plan& candidate = list[i / 2];
        const bool keyboard = wantKeyboard && i % 2 == 0;
        const Frame trial = makeFrame(a.window, candidate.size() > 1, keyboard);
        constexpr float kTolerance = 2; // rounding of the window size
        if (fits(candidate, {0, 0, trial.body.w + kTolerance, trial.body.h + kTolerance})) {
            plan = &candidate;
            frame = trial;
            break;
        }
    }
    a.header = frame.header;
    a.tabs = frame.tabs;
    a.keyboard = frame.keyboard;
    for (const Page& p : *plan)
        a.pages.emplace_back(p.title);
    a.page = std::clamp(page, 0, static_cast<int>(plan->size()) - 1);
    placePage((*plan)[static_cast<size_t>(a.page)], frame.body, a.panels);
    return a;
}

} // namespace elasto::ui
