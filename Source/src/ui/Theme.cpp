#include "Theme.hpp"

namespace elasto::ui {
namespace {

/// Order: A, B, pitch, volume, filter, effects, modulation, locks, background, panels, text.
Palette makePalette(const uint32_t (&hex)[kRoles]) {
    Palette p;
    for (size_t i = 0; i < kRoles; ++i)
        p.colors[i] = Rgb(hex[i]);
    return p;
}

} // namespace

const RoleInfo& roleInfo(Role role) {
    static constexpr RoleInfo infos[kRoles] = {
        {"oscA", "Oscillator A"},     {"oscB", "Oscillator B"}, {"pitch", "Pitch"},
        {"volume", "Volume"},         {"filter", "Filter"},     {"effects", "Effects"},
        {"modulation", "Modulation"}, {"locks", "Step locks"},  {"background", "Backdrop"},
        {"panels", "Panels"},         {"text", "Text"}};
    return infos[static_cast<size_t>(role)];
}

const std::vector<ColorScheme>& colorSchemes() {
    static const std::vector<ColorScheme> schemes = {
        {"Candy",
         makePalette({0xe0247d, 0x1f6fe5, 0xe8501a, 0x0a9466, 0x7a43e0, 0x4a5578, 0xb06400, 0xf5b800, 0xe4e7ee,
                      0xf8f9fc, 0x1c2030}),
         makePalette({0xff5ca6, 0x5aa5ff, 0xff8450, 0x35cf97, 0xa885ff, 0xa7b2d1, 0xffb34d, 0xffd23f, 0x15171e,
                      0x20232d, 0xeceef5})},
        {"Rubber",
         makePalette({0xc2255c, 0x0b7285, 0xc2410c, 0x4d7c0f, 0x6d28d9, 0x525252, 0x854d0e, 0xe0a800, 0xdfe1e0,
                      0xf4f5f4, 0x1b1f1d}),
         makePalette({0xf783ac, 0x3bc9db, 0xff922b, 0xa9e34b, 0xb197fc, 0xadb5bd, 0xffd43b, 0xffe066, 0x141615,
                      0x1f2321, 0xe9ecea})},
        {"Pool",
         makePalette({0x0077b6, 0x0a9396, 0x3a5ad9, 0x00897b, 0x5e60ce, 0x3d5a73, 0x2b7a9b, 0xff9f1c, 0xd9e8ef,
                      0xf3f9fc, 0x0f2a3a}),
         makePalette({0x4cc9f0, 0x5eead4, 0x7aa2ff, 0x2dd4bf, 0xa5a8ff, 0x9fb8cc, 0x67d5e8, 0xffb347, 0x0c1a24,
                      0x142733, 0xe3f1f8})},
        {"Bubblegum",
         makePalette({0xd6246e, 0x9d3fd1, 0xe8436a, 0xb5179e, 0x7b2cbf, 0x7a4b6c, 0xc9356f, 0x00a6a6, 0xf6dfe9,
                      0xfff5fa, 0x3a1229}),
         makePalette({0xff7ab8, 0xd8a0ff, 0xff8fa3, 0xf48fe0, 0xc9a0ff, 0xd3a8c4, 0xffa1c9, 0x5ff0e0, 0x21101a,
                      0x311a28, 0xffe9f3})},
        {"Mono",
         makePalette({0x26282e, 0x5b6070, 0x26282e, 0x26282e, 0x26282e, 0x5b6070, 0x5b6070, 0xe0312d, 0xe3e4e7,
                      0xf7f7f8, 0x17181b}),
         makePalette({0xf1f2f4, 0xa3a8b5, 0xf1f2f4, 0xf1f2f4, 0xf1f2f4, 0xa3a8b5, 0xa3a8b5, 0xff6b61, 0x121316,
                      0x1e2024, 0xeeeff2})},
        {"High contrast",
         makePalette({0xb3005e, 0x003fc4, 0xa83200, 0x005c3c, 0x4b14b8, 0x1f2a44, 0x7a3e00, 0xffc400, 0xffffff,
                      0xf2f3f6, 0x000000}),
         makePalette({0xff8cc2, 0x8cc4ff, 0xffa680, 0x6ef0bd, 0xcdb5ff, 0xd8deee, 0xffcf80, 0xffe45c, 0x000000,
                      0x121318, 0xffffff})},
    };
    return schemes;
}

Theme::Theme(const Palette& palette, bool dark) : palette_(palette), dark_(dark) {
    background = palette[Role::Background];
    panel = palette[Role::Panels];
    text = palette[Role::Text];
    const Rgb white(0xffffff), black(0x000000);
    softText = text.mixed(panel, 0.30f);
    faintText = text.mixed(panel, 0.52f);
    control = dark ? panel.mixed(white, 0.09f) : panel.mixed(white, 0.90f);
    controlHover = dark ? panel.mixed(white, 0.15f) : white;
    line = panel.mixed(text, dark ? 0.16f : 0.15f);
    display = dark ? background.mixed(black, 0.22f) : panel.mixed(text, 0.045f);
    grid = display.mixed(text, 0.11f);
    danger = Rgb(dark ? 0xff6b5e : 0xd92d20);
    shadow = dark ? 0.42f : 0.17f;
}

} // namespace elasto::ui
