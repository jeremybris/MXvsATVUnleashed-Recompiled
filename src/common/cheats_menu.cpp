// The CHEATS page of the settings panel, which the game's Cheat Codes entry opens (src/game/recomp_menu.cpp): the game's
// sixteen cheats as switches, all off by default. What they do is in src/game/cheats.cpp.
#include "cheats.h"

#include <algorithm>
#include <iterator>

#include "app/app.h"
#include "app/panel.h"

bool g_mx_cheats[kMxCheats] = {};  // settings.toml, cheat_...

namespace {

struct Row {
    MxCheat cheat;
    const char* label;
};
constexpr Row kUnlocks[] = {{kCheatEverything, "EVERYTHING"}, {kCheatChallenges, "ALL CHALLENGES"},
                            {kCheatProRiders, "PRO RIDERS"},  {kCheatGear, "ALL GEAR"},
                            {kCheatProPhysics, "PRO PHYSICS"}, {kCheatPoints, "1,000,000 STORE POINTS"}};
constexpr Row kMachines[] = {{kCheatMachines, "ALL MACHINES"},
                             {kCheatBikes, "ALL BIKES"},
                             {kCheatAtvs, "ALL ATVS"},
                             {kCheat50cc, "50CC BIKE CLASS"},
                             {kCheat500cc, "500CC BIKE CLASS"}};
constexpr Row kTracks[] = {{kCheatTracks, "ALL TRACKS"},
                           {kCheatSupercross, "SUPERCROSS TRACKS"},
                           {kCheatNational, "NATIONAL TRACKS"},
                           {kCheatFreestyle, "FREESTYLE TRACKS"},
                           {kCheatOpenClass, "OPEN CLASS TRACKS"}};
static_assert(std::size(kUnlocks) + std::size(kMachines) + std::size(kTracks) == kMxCheats);

template <size_t N>
void DrawRows(const char* title, const Row (&rows)[N]) {
    app::panel::Section(title);
    for (const Row& row : rows) {
        bool& on = g_mx_cheats[row.cheat];
        if (!app::panel::OptionRow(row.label, on ? "ON" : "OFF")) continue;
        on = !on;
        app::Save();
    }
}

void DrawPage() {
    DrawRows("GENERAL", kUnlocks);
    DrawRows("MACHINES", kMachines);
    DrawRows("TRACKS", kTracks);
}

void AllOff() {
    std::fill(std::begin(g_mx_cheats), std::end(g_mx_cheats), false);
    app::Save();
}

}  // namespace

uint32_t MxCheatsOn() {
    uint32_t on = 0;
    for (int i = 0; i < kMxCheats; i++) on |= uint32_t(g_mx_cheats[i]) << i;
    return on;
}

void MxOpenCheats() { app::panel::OpenPage(kCheatsPage); }

void MxAddCheatsPage() { app::panel::AddTab({kCheatsPage, DrawPage, AllOff}); }
