#include "Dialog.hpp"
#include "Controls.hpp"
#include <utility>

namespace elasto::ui {
namespace {

constexpr float kWidth = 400, kPadding = 18, kGap = 8;
constexpr float kButtonHeight = 32, kInputHeight = 34, kChipHeight = 25;
constexpr int kChipColumns = 5;
constexpr float kBodyHeight = 62; ///< room for three lines
constexpr const char* kBackspace = "Back";

} // namespace

void Dialog::open(Question question, Answer answer) {
    question_ = std::move(question);
    answer_ = std::move(answer);
    problem_.clear();
    untouched_ = question_.replaces;
    open_ = true;
}

const std::vector<std::string>& Dialog::chips() const {
    static const std::vector<std::string> kKeypad{"1", "2", "3", "4", "5", "6",       "7",
                                                  "8", "9", "0", ".", "-", kBackspace};
    return question_.keypad ? kKeypad : question_.suggestions;
}

Dialog::Places Dialog::places(const Rect& window) const {
    const auto chipRows = (static_cast<int>(chips().size()) + kChipColumns - 1) / kChipColumns;
    const auto buttonCount = static_cast<int>(question_.buttons.size());
    const bool stacked = !question_.input; // long answers get a line each
    float height = 2 * kPadding + 24 + (question_.body.empty() ? 0 : kBodyHeight);
    height += question_.input ? kInputHeight + kGap : 0;
    height += static_cast<float>(chipRows) * (kChipHeight + 5) + (chipRows > 0 ? kGap : 0);
    height += stacked ? static_cast<float>(buttonCount) * (kButtonHeight + 6) : kButtonHeight;

    Places p;
    const float width = std::min(kWidth, window.w - 20);
    p.box = {window.centre().x - width / 2, window.centre().y - height / 2, width, height};
    Rect area = p.box.inset(kPadding);
    area.takeTop(24 + (question_.body.empty() ? 0 : kBodyHeight));
    if (question_.input)
        p.input = area.takeTop(kInputHeight, kGap);
    if (chipRows > 0) {
        const Rect grid = area.takeTop(static_cast<float>(chipRows) * (kChipHeight + 5), kGap);
        for (int i = 0; i < static_cast<int>(chips().size()); ++i)
            p.suggestions.push_back(grid.row(i / kChipColumns, chipRows, 5).column(i % kChipColumns, kChipColumns, 5));
    }
    for (int i = 0; i < buttonCount; ++i)
        p.buttons.push_back(stacked ? area.takeTop(kButtonHeight, 6) : area.column(i, buttonCount, 6));
    return p;
}

void Dialog::draw(Canvas& canvas, const Rect& window, Point mouse) const {
    const Theme& theme = canvas.theme();
    const Places p = places(window);
    canvas.fill(window.inset(-1), 0, Rgb(0x000000), theme.isDark() ? 0.5f : 0.28f);
    canvas.shadow({p.box.x, p.box.y + 4, p.box.w, p.box.h}, 15, 2.4f);
    canvas.fill(p.box, 12, theme.panel);
    const Rect area = p.box.inset(kPadding);
    canvas.text(area.x, area.y + 7, question_.title, {Font::Bold, 17, theme.text});
    if (!question_.body.empty())
        canvas.paragraph(area.x, area.y + 25, area.w, problem_.empty() ? question_.body : problem_,
                         {Font::Regular, 14, problem_.empty() ? theme.softText : theme.danger});

    if (question_.input) {
        canvas.fill(p.input, 6, theme.display);
        canvas.outline(p.input, 6, problem_.empty() ? theme.role(Role::OscA) : theme.danger, 1.5f);
        const Rect line = p.input.inset(10, 0);
        if (untouched_ && !question_.input->empty()) { // marked, because typing replaces it
            const float width = std::min(line.w, canvas.textWidth(*question_.input, Font::Bold, 15));
            canvas.fill({line.x - 3, line.centre().y - 11, width + 6, 22}, 4, theme.role(Role::OscA), 0.28f);
        }
        canvas.textIn(line, *question_.input + (untouched_ ? "" : "|"), {Font::Bold, 15, theme.text});
    }
    for (size_t i = 0; i < p.suggestions.size(); ++i) {
        const Rect& r = p.suggestions[i];
        Widget::DrawState state;
        state.hovered = r.contains(mouse);
        drawControlFace(canvas, r, state);
        canvas.textIn(r.inset(4, 0), chips()[i], {Font::Regular, 13, theme.text, Align::Centre});
    }
    for (size_t i = 0; i < p.buttons.size(); ++i) {
        const Rect& r = p.buttons[i];
        const bool over = r.contains(mouse);
        const Rgb accent = theme.role(Role::OscA);
        Widget::DrawState state;
        state.hovered = over;
        if (i == 0) {
            canvas.shadow(r, 6, over ? 1.5f : 1.0f);
            canvas.fill(r, 6, over ? accent.mixed(Rgb(0xffffff), 0.12f) : accent);
        } else {
            drawControlFace(canvas, r, state);
        }
        canvas.textIn(r.inset(6, 0), question_.buttons[i],
                      {Font::Bold, 14, i == 0 ? readableOn(accent) : theme.text, Align::Centre});
    }
}

void Dialog::click(Point at, const Rect& window) {
    const Places p = places(window);
    for (size_t i = 0; i < p.suggestions.size(); ++i)
        if (p.suggestions[i].contains(at)) {
            const std::string chip = chips()[i];
            if (question_.keypad)
                return chip == kBackspace ? erase() : type(chip);
            question_.input = chip;
            untouched_ = false;
            problem_.clear();
            return;
        }
    for (size_t i = 0; i < p.buttons.size(); ++i)
        if (p.buttons[i].contains(at))
            return answer(static_cast<int>(i));
    if (!p.box.contains(at))
        close();
}

void Dialog::type(const std::string& characters) {
    constexpr size_t kLongest = 32;
    if (!question_.input)
        return;
    if (std::exchange(untouched_, false))
        question_.input->clear();
    problem_.clear();
    if (question_.input->size() + characters.size() <= kLongest)
        *question_.input += characters;
}

void Dialog::erase() {
    if (!question_.input)
        return;
    std::string& text = *question_.input;
    problem_.clear();
    if (std::exchange(untouched_, false))
        return text.clear();
    while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) // rest of a UTF-8 character
        text.pop_back();
    if (!text.empty())
        text.pop_back();
}

void Dialog::answer(int button) {
    if (!open_)
        return;
    if (button == 0 && question_.check) {
        problem_ = question_.check(question_.input.value_or(""));
        if (!problem_.empty())
            return;
    }
    close();
    const Answer callback = std::move(answer_); // it may open the next dialog
    callback(button, question_.input.value_or(""));
}

} // namespace elasto::ui
