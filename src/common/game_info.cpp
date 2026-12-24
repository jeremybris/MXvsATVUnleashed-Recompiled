#include "app/app.h"
#include "app/panel.h"

void MxPadInput(int port, input::Pad& pad);  // pad_input.cpp
void MxInit();                               // widescreen.cpp
void MxPanelPad(input::Pad& pad);            // pad_input.cpp
float MxFrameAspect();
extern uint32_t g_mx_widescreen;
extern bool g_mx_skip_intro;

// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"MX vs. ATV Unleashed",               // window and splash
    .short_title = L"MX vs. ATV Unleashed",       // message boxes
    .name = L"MXvsATV",                      // window classes, crash dumps, handover event
    .log = "mxvsatv",                        // log file prefix
    .settings = "settings.toml",          // settings file beside the exe
    .splash = L"splash",                  // optional splash.png or splash.bmp beside the exe
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xbe with its folders beside it.",
    .images = {{"default.xbe", "MXvsATV"}},  // each recompiled xbe and its exe, for title launches
    .options = {{"widescreen", nullptr, &g_mx_widescreen},  // game settings kept in the settings file
                {"skip_intro", &g_mx_skip_intro, nullptr}},
    .load = nullptr,                      // reads more from the settings file's toml::table
    .save = nullptr,                      // writes more into it
    .init = MxInit,                       // after the settings load, before the window and boot
    .loaded = nullptr,                    // image in memory, before its entry point runs
    .window = nullptr,                    // the game window is up
    .message = app::panel::Message,       // window messages first; true takes one
    .ui = app::panel::Draw,               // ImGui drawing each frame, the settings panel on F10
    .pad = MxPadInput,                    // keyboard as port 0, scripted pad (pad_input.cpp)
    .rumble = nullptr,                    // changes a rumble before it is set
    .frame_aspect = MxFrameAspect,        // the shape the frame is shown at
    .panel_pad = MxPanelPad,              // the scripted pad works the settings panel too
};
