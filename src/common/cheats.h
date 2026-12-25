#pragma once
#include <cstdint>

// The game's own cheats, by the names in its ui\CheatCodes.txt
enum MxCheat {
    kCheatEverything,
    kCheat500cc,
    kCheat50cc,
    kCheatAtvs,
    kCheatBikes,
    kCheatMachines,
    kCheatTracks,
    kCheatFreestyle,
    kCheatOpenClass,  // "Machines Challenge Tracks"
    kCheatNational,
    kCheatProPhysics,
    kCheatProRiders,
    kCheatSupercross,
    kCheatPoints,
    kCheatGear,
    kCheatChallenges,
    kMxCheats,
};

constexpr char kCheatsPage[] = "CHEATS";

extern bool g_mx_cheats[kMxCheats];

uint32_t MxCheatsOn();   // a bit for each cheat, any thread
void MxOpenCheats();     // the settings panel at its cheats, any thread
void MxAddCheatsPage();  // in GameInfo::init
