// The shape of the picture: the WIDESCREEN row of the settings panel. The frame is shown at it (GameInfo::frame_aspect)
// and the game's cameras are widened to it (src/game/hooks.cpp), so a wider picture shows more of the track, undistorted.
#include <algorithm>
#include <cstdint>

#include "app/app.h"
#include "app/panel.h"
#include "cheats.h"

uint32_t g_mx_widescreen = 0;  // settings.toml, widescreen: 0 the output's own shape, 1 off (4:3), 2 16:9
bool g_mx_skip_intro = true;   // settings.toml, skip_intro: starts at the safety notice, without the logo videos

namespace {

constexpr float kStandard = 4.0f / 3.0f;
const char* const kNames[] = {"FIT TO SCREEN", "OFF (4:3)", "ON (16:9)"};

void DrawRow() {
    g_mx_widescreen = std::min(g_mx_widescreen, 2u);
    if (int step = app::panel::OptionRow("WIDESCREEN", kNames[g_mx_widescreen])) {
        g_mx_widescreen = uint32_t(app::panel::Wrap(int(g_mx_widescreen), step, 3));
        app::Save();
    }
}

void DrawIntroRow() {
    if (app::panel::OptionRow("SKIP INTRO VIDEOS", g_mx_skip_intro ? "ON" : "OFF")) {
        g_mx_skip_intro = !g_mx_skip_intro;
        app::Save();
    }
}

}  // namespace

bool MxSkipIntro() { return g_mx_skip_intro; }

// any thread. Never narrower than the game's own 4:3, which its menus are laid out for
float MxFrameAspect() {
    if (g_mx_widescreen == 1) return kStandard;
    if (g_mx_widescreen == 2) return 16.0f / 9.0f;
    app::Mode out = app::CachedOutput();
    return out.height ? std::clamp(float(out.width) / float(out.height), kStandard, 32.0f / 9.0f) : kStandard;
}

bool MxWide() { return MxFrameAspect() > kStandard * 1.01f; }

// GameInfo::init
void MxInit() {
    app::panel::AddRows({"RESOLUTION", DrawRow, [] { g_mx_widescreen = 0; }});
    app::panel::AddRows({"AUDIO MODE", DrawIntroRow, [] { g_mx_skip_intro = true; }});
    MxAddCheatsPage();
    // the game's own colours: black, steel, white, and the orange of a selected entry
    app::panel::Colors c;
    c.background = {0.03f, 0.05f, 0.09f, 0.95f};
    c.border = {0.72f, 0.75f, 0.79f, 1.0f};
    c.line = {0.72f, 0.75f, 0.79f, 0.45f};
    c.text = {0.90f, 0.92f, 0.95f, 1.0f};
    c.heading = {1.0f, 0.60f, 0.16f, 1.0f};
    c.selected = {0.60f, 0.29f, 0.03f, 1.0f};
    c.tab = {0.05f, 0.14f, 0.30f, 1.0f};
    c.tab_hovered = {0.09f, 0.24f, 0.50f, 1.0f};
    c.button = {0.05f, 0.18f, 0.40f, 1.0f};
    c.button_hovered = {0.09f, 0.30f, 0.62f, 1.0f};
    app::panel::SetColors(c);
}
