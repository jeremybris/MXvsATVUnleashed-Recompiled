// The game's cheats as switches that can be turned off again (the CHEATS page, src/common/cheats_menu.cpp).
//
// What can be unlocked is an item of 0x40 bytes: its name, its flags at +0x3A (4: locked) and the bike, track, rider or
// gear it stands for at +0x3C. Entering a code cleared "locked" on the items of the cheat (0x1075B0), for good: the save
// game holds the same flag. Here the items that only a cheat has opened are remembered. They are locked again when it is
// turned off, and while a save is written or read, so that a save holds what the player has earned and nothing else.
#include <algorithm>
#include <iterator>
#include <set>
#include <utility>
#include <vector>

#include "common/cheats.h"
#include "core/log.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using namespace kernel;

X86_EXTERN_FUNC(sub_000BAB40);

namespace {

constexpr uint32_t kItems = 0x3F2920;         // the store of items: lists, single items and a list of them all
constexpr uint32_t kTracks = 0x3F76A4;        // the events, each with a list of its tracks
constexpr uint32_t kGame = 0x3F7678;          // +0x2604: everything counts as unlocked
constexpr uint32_t kProfiles = 0x39D9A4;      // +0x3AC: the player's profile, +0x150 of which are the store points
constexpr uint32_t kListSize = 0x20;          // a list: +4 how many, +0xC the items
constexpr uint32_t kItemSize = 0x40;
constexpr uint32_t kPointsGiven = 1000000, kMostPoints = 999999999;
constexpr uint8_t kLocked = 4;

uint8_t& Flags(uint32_t item) { return *static_cast<uint8_t*>(HostPtr(item + 0x3A)); }

template <class Do>
void EachOf(uint32_t list, Do&& act) {
    uint32_t count = R32(list + 4), items = R32(list + 0xC);
    for (uint32_t i = 0; items && i < count; i++)
        if (uint32_t item = R32(items + i * 4)) act(item);
}

// what a cheat has opened now
std::set<uint32_t> g_opened;        // items the player has not earned
bool g_everything = false;          // the game's own switch for all of them
uint32_t g_paid = 0;                // the profile with the cheat's points in it
uint32_t g_applied = 0;             // the cheats in effect, a bit each
uint32_t g_known = 0;               // how many items there were
bool g_applying = false;
int g_held_back = 0;                // Earned, nested

uint32_t Profile() {
    uint32_t profiles = R32(kProfiles);
    return profiles ? R32(profiles + 0x3AC) : 0;
}

uint32_t KnownItems() {
    uint32_t items = R32(kItems);
    return items ? R32(items + 0x784) : 0;
}

void SetEverything(bool on) {
    if (uint32_t game = R32(kGame)) W32(game + 0x2604, on);
}

// every item once: the list of them all, and the tracks, which are kept apart
std::vector<uint32_t> AllItems() {
    std::set<uint32_t> all;
    auto add = [&](uint32_t item) { all.insert(item); };
    uint32_t store = R32(kItems);
    for (uint32_t i = 0, items = R32(store + 0x78C); items && i < R32(store + 0x784); i++)
        if (uint32_t item = R32(items + i * 4)) add(item);
    if (uint32_t tracks = R32(kTracks)) {
        EachOf(tracks, [&](uint32_t event) {
            add(event);
            if (uint32_t what = R32(event + 0x3C)) EachOf(what + 0x14, add);
        });
    }
    return {all.begin(), all.end()};
}

// the game's own unlocking of tracks, by their kind: a text of the game's, 0 for all
void OpenTracks(X86Context& ctx, uint8_t* base, uint32_t kind) {
    if (!R32(kTracks)) return;
    X86Context saved = ctx;
    ctx.esp -= 8;
    W32(ctx.esp, 0);
    W32(ctx.esp + 4, kind);
    ctx.ecx = R32(kTracks);
    sub_000BAB40(ctx, base);
    ctx = saved;
}

// what 0x1075B0 does for a code
void Open(X86Context& ctx, uint8_t* base, MxCheat cheat) {
    uint32_t store = R32(kItems);
    auto open = [](uint32_t item) { Flags(item) &= uint8_t(~kLocked); };
    auto lists = [&](uint32_t first, uint32_t count) {
        for (uint32_t i = 0; i < count; i++) EachOf(store + first + i * kListSize, open);
    };
    auto first_of = [&](uint32_t list) {
        uint32_t items = R32(store + list + 0xC);
        if (R32(store + list + 4) && items && R32(items)) open(R32(items));
    };
    switch (cheat) {
        case kCheatEverything: break;  // the switch, in Apply
        case kCheat50cc: open(store + 0x1E4), first_of(0x6C4); break;
        case kCheat500cc: open(store + 0x1E4 + 3 * kItemSize), first_of(0x724); break;
        case kCheatAtvs: lists(0x744, 1); break;
        case kCheatBikes: lists(0x6C4, 4); break;
        case kCheatMachines: lists(0x5A4, 9); break;
        case kCheatTracks: OpenTracks(ctx, base, 0), first_of(0x5E4); break;
        case kCheatSupercross: OpenTracks(ctx, base, 0x33E948); break;  // "SX"
        case kCheatNational: OpenTracks(ctx, base, 0x3512E0); break;    // "NAT"
        case kCheatFreestyle: OpenTracks(ctx, base, 0x351314); break;   // "FS"
        case kCheatOpenClass: OpenTracks(ctx, base, 0x3512F4); break;   // "MC"
        case kCheatProPhysics: open(store + 0x324), open(store + 0x3A4); break;
        case kCheatProRiders: lists(0x104, 3), lists(0x1C4, 1); break;
        case kCheatGear: lists(0x44, 5); break;
        case kCheatChallenges: lists(0x764, 1); break;
        case kCheatPoints:
        case kMxCheats: break;
    }
}

// All that cheats have opened is closed. The points spent beyond the player's own are not asked back
void Close() {
    for (uint32_t item : g_opened) Flags(item) |= kLocked;
    g_opened.clear();
    if (g_everything) SetEverything(false);
    g_everything = false;
    if (g_paid && g_paid == Profile()) {
        uint32_t points = R32(g_paid + 0x150);
        W32(g_paid + 0x150, points - std::min(points, kPointsGiven));
    }
    g_paid = 0;
}

void Apply(X86Context& ctx, uint8_t* base, uint32_t cheats) {
    g_applying = true;
    Close();
    std::vector<uint32_t> locked;
    for (uint32_t item : AllItems())
        if (Flags(item) & kLocked) locked.push_back(item);
    for (int i = 0; i < kMxCheats; i++)
        if (cheats >> i & 1) Open(ctx, base, MxCheat(i));
    for (uint32_t item : locked)
        if (!(Flags(item) & kLocked)) g_opened.insert(item);
    if (cheats >> kCheatEverything & 1) {
        g_everything = true;
        SetEverything(true);
    }
    if (cheats >> kCheatPoints & 1) {
        if ((g_paid = Profile())) W32(g_paid + 0x150, std::min(R32(g_paid + 0x150) + kPointsGiven, kMostPoints));
    }
    if (cheats != g_applied || !g_opened.empty())
        LOGI("cheats: %04X on, %zu of %zu locked items opened", cheats, g_opened.size(), locked.size());
    g_applied = cheats;
    g_known = KnownItems();
    g_applying = false;
}

// while it lives the game sees only what the player has earned
class Earned {
public:
    Earned() {
        if (g_held_back++) return;
        for (uint32_t item : g_opened) Flags(item) |= kLocked;
        if (g_everything) SetEverything(false);
        if (g_paid) {
            points_ = R32(g_paid + 0x150);
            W32(g_paid + 0x150, points_ - std::min(points_, kPointsGiven));
        }
    }
    ~Earned() {
        if (--g_held_back) return;
        for (uint32_t item : g_opened) Flags(item) &= uint8_t(~kLocked);
        if (g_everything) SetEverything(true);
        if (g_paid) W32(g_paid + 0x150, points_);
    }
    Earned(const Earned&) = delete;
    Earned& operator=(const Earned&) = delete;

private:
    uint32_t points_ = 0;
};

// the game has unlocked an item: from now on it is the player's
void Won(uint32_t item) {
    if (!g_applying && !g_held_back) g_opened.erase(item);
}

// a function that sets all the items anew, from a save or as for a new player: the cheats come off before and on after
using Guest = void (*)(X86Context& __restrict, uint8_t*);
void Renew(X86Context& ctx, uint8_t* base, Guest original) {
    static int depth = 0;
    if (!depth++) Close();
    original(ctx, base);
    if (--depth || !R32(kItems)) return;
    X86Context saved = ctx;
    Apply(ctx, base, g_applied);
    ctx = saved;
}

}  // namespace

// from the hook that shows each finished frame (src/game/recomp_menu.cpp): takes up a changed switch, and items that the
// game has only now read in
void MxApplyCheats(X86Context& ctx, uint8_t* base) {
    uint32_t cheats = MxCheatsOn(), known = KnownItems();
    if (!known || (cheats == g_applied && (!cheats || known == g_known))) {
        // another player's profile gets the points too
        if (!known || !(cheats >> kCheatPoints & 1) || Profile() == g_paid) return;
    }
    X86Context saved = ctx;
    Apply(ctx, base, cheats);
    ctx = saved;
}

// ---- saves ----------------------------------------------------------------------------------------------------------

X86_EXTERN_FUNC(__imp__sub_000B4100);
X86_FUNC(sub_000B4100) {  // this: a profile, written to a save game's memory
    Earned earned;
    __imp__sub_000B4100(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_000B43B0);
X86_FUNC(sub_000B43B0) { Renew(ctx, base, __imp__sub_000B43B0); }  // read from one

X86_EXTERN_FUNC(__imp__sub_000B3D70);
X86_FUNC(sub_000B3D70) { Renew(ctx, base, __imp__sub_000B3D70); }  // a profile made new

X86_EXTERN_FUNC(__imp__sub_0008DCD0);
X86_FUNC(sub_0008DCD0) { Renew(ctx, base, __imp__sub_0008DCD0); }  // all items as for a new player

// the share of the items unlocked, for the statistics and the rewards given at a part of them
X86_EXTERN_FUNC(__imp__sub_0008D4F0);
X86_FUNC(sub_0008D4F0) {
    Earned earned;
    __imp__sub_0008D4F0(ctx, base);
}

// ---- the game's own unlocking ---------------------------------------------------------------------------------------

X86_EXTERN_FUNC(__imp__sub_0008BB20);
X86_FUNC(sub_0008BB20) {  // this: an item; locked or not
    if (!R32(ctx.esp + 4)) Won(ctx.ecx);
    __imp__sub_0008BB20(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_0008BC30);
X86_FUNC(sub_0008BC30) {  // this: what an item stands for, with the item at +8; locked or not
    if (!R32(ctx.esp + 4)) Won(R32(ctx.ecx + 8));
    __imp__sub_0008BC30(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_0008C930);
X86_FUNC(sub_0008C930) {  // this: a list of items; locked or not
    if (!R32(ctx.esp + 4)) EachOf(ctx.ecx, Won);
    __imp__sub_0008C930(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_0008BFF0);
X86_FUNC(sub_0008BFF0) {  // this: a challenge, now won, with its item at +0x30
    Won(R32(ctx.ecx + 0x30));
    __imp__sub_0008BFF0(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_0008DAC0);
X86_FUNC(sub_0008DAC0) {  // this: the store; a bike class, with its first bike
    uint32_t bikes = ctx.ecx, which = R32(ctx.esp + 4);
    if (which < 4) Won(bikes + 0x1E4 + which * kItemSize);
    __imp__sub_0008DAC0(ctx, base);
}
