// "Recomp" in the game's own menus: an entry in the main menu's Options and in the pause menus, which opens the port's
// settings (the runtime's panel, with this game's widescreen row from src/common/game_info.cpp added to it).
//
// The game builds its pages from text files: a .lyr lists a page's components and what they are, a .lyt says where they
// go. Both are read by one function, so the new entry is written into the text on its way in. An entry's name is
// also the page it leads to; the hook on the pages' accept function opens the panel instead for this one. Its label
// is a text id the game has no text for, which the hook on the text lookup answers.
//
// "Quit Game" beside it in the pause menus works the same way. It asks for a second press, as the race would be lost. The
// main menu has none: its panel holds eight entries, and it takes no input with a ninth.
//
// "Cheat Codes" in Options is the game's own entry. It opens the panel's page of switches in place of the keypad for codes.
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "app/panel.h"
#include "common/cheats.h"
#include "core/log.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

#ifndef _WIN32
#include <strings.h>
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#endif

using namespace kernel;

bool MxSkipIntro();  // src/common/widescreen.cpp
void MxApplyCheats(X86Context& ctx, uint8_t* base);  // src/game/cheats.cpp

namespace {

constexpr char kName[] = "Recomp";       // the entry, as the page files name it
constexpr char kTextId[] = "STR_RECOMP";
constexpr char kLabel[] = "RECOMP";      // as the player sees it
constexpr char kQuitName[] = "Quit Game";
constexpr char kQuitTextId[] = "STR_QUIT_GAME";
constexpr char kQuitLabel[] = "QUIT GAME";
constexpr char kCheatsName[] = "Cheat Codes";
constexpr char kCheatsTextId[] = "STR_OPTIONS_CHEAT_CODES";
constexpr char kQuitAgain[] = "PRESS AGAIN";
constexpr auto kQuitWait = std::chrono::seconds(4);  // for the second press
constexpr int kRowPitch = 25;            // between two rows of a pause menu

const char* Str(uint32_t va) { return static_cast<const char*>(HostPtr(va)); }

uint32_t GuestString(const char* text) {
    uint32_t va = mem::AllocSystem(uint32_t(std::strlen(text)) + 1);
    std::memcpy(HostPtr(va), text, std::strlen(text) + 1);
    return va;
}

// ---- the page files -------------------------------------------------------------------------------------------------

// one page file: "[section]" lines, "key = value" lines and ";" comments
struct Page {
    std::vector<std::string> lines;

    explicit Page(const std::string& text) {
        size_t at = 0;
        while (at < text.size()) {
            size_t end = text.find('\n', at);
            if (end == std::string::npos) end = text.size();
            std::string line = text.substr(at, end - at);
            while (!line.empty() && line.back() == '\r') line.pop_back();
            lines.push_back(line);
            at = end + 1;
        }
    }

    std::string Text() const {
        std::string out;
        for (const std::string& line : lines) out += line + "\r\n";
        return out;
    }

    // the lines after a section's heading, up to the next one; first == last without it
    struct Range {
        size_t first, last;
    };
    Range Section(const std::string& name) const {
        for (size_t i = 0; i < lines.size(); i++) {
            if (lines[i].rfind("[" + name + "]", 0) != 0) continue;
            size_t end = i + 1;
            while (end < lines.size() && lines[end].rfind('[', 0) != 0) end++;
            return {i + 1, end};
        }
        return {0, 0};
    }

    static std::string Trim(std::string s) {
        size_t a = s.find_first_not_of(" \t\""), b = s.find_last_not_of(" \t\"");
        return a == std::string::npos ? "" : s.substr(a, b - a + 1);
    }
    static bool Split(const std::string& line, std::string& key, std::string& value) {
        size_t eq = line.find('=');
        if (eq == std::string::npos || line[0] == ';') return false;
        key = Trim(line.substr(0, eq));
        value = Trim(line.substr(eq + 1));
        return true;
    }

    // the line of a key, or of a key with this value; lines.size() without one
    size_t Find(Range r, const char* key, const char* value = nullptr) const {
        std::string k, v;
        for (size_t i = r.first; i < r.last; i++)
            if (Split(lines[i], k, v) && !_stricmp(k.c_str(), key) && (!value || v == value)) return i;
        return lines.size();
    }
    std::string Value(Range r, const char* key) const {
        std::string k, v;
        size_t i = Find(r, key);
        return i < lines.size() && Split(lines[i], k, v) ? v : "";
    }
    void Set(const std::string& section, const char* key, const std::string& value) {
        size_t i = Find(Section(section), key);
        if (i < lines.size()) lines[i] = std::string(key) + " = " + value;
    }

    // a section again under another name, at the end
    void Copy(const std::string& from, const std::string& to) {
        Range r = Section(from);
        std::vector<std::string> body(lines.begin() + ptrdiff_t(r.first), lines.begin() + ptrdiff_t(r.last));
        lines.push_back("");
        lines.push_back("[" + to + "]");
        for (const std::string& line : body)
            if (line.rfind(';', 0) != 0) lines.push_back(line);
    }

    bool InsertComponent(const std::string& section, const char* before, const std::string& name) {
        size_t i = Find(Section(section), "Component", before);
        if (i == lines.size()) return false;
        lines.insert(lines.begin() + ptrdiff_t(i), "Component = \"" + name + "\"");
        return true;
    }
};

// The bars behind a page's entries are part of its panel, which has eight: the ninth is drawn by a component of its own,
// in the panel's material, which is loaded with it and drawn before the text
void AddBar(Page& page, const char* material) {
    Page::Range root = page.Section("Root");
    page.lines.insert(page.lines.begin() + ptrdiff_t(root.last), "Component = \"Ninth bkg\"");
    for (const std::string& line : {std::string(), std::string("[Ninth bkg]"), std::string("Type = UIIconComponent"),
                                    std::string("Material = ") + material, std::string("Color = 140,140,140,255")})
        page.lines.push_back(line);
}

void PlaceBar(Page& page, const char* x, int y, int width) {
    for (const std::string& line : {std::string(), std::string("[Ninth bkg]"), std::string("Type = UIIconComponent"),
                                    std::string("Horizontal_Justification = Left"), std::string("X = ") + x,
                                    "Y = " + std::to_string(y), "Width = " + std::to_string(width),
                                    std::string("Height = 21")})
        page.lines.push_back(line);
}

constexpr int kListPitch = 27;  // between two rows of Options

// MXOptions.lyr, a plain list: one more entry above Credits, with its looks
bool EditOptions(Page& page) {
    if (!page.InsertComponent("Menu", "Credits", kName)) return false;
    page.Copy("Credits", kName);
    page.Set(kName, "TextID", kTextId);
    AddBar(page, "flash_Options_Slider");
    return true;
}

// MXOptions.lyt: it takes the place of Credits, which moves down a row
bool EditOptionsPlaces(Page& page) {
    std::string y = page.Value(page.Section("Credits"), "Y");
    if (y.empty()) return false;
    page.Copy("Credits", kName);
    int below = std::atoi(y.c_str()) + kListPitch;
    page.Set("Credits", "Y", std::to_string(below));
    PlaceBar(page, "94.5", below + 1, 168);
    return true;
}

// a pause menu's .lyr: a row between the two columns and Quit. The cursor's way through the entries is written out as
// nodes, "N<i> = up, down, left, right" with its entry in "E<i>"; Quit has one below each column, and so gets Recomp.
// Pair: Recomp is only below the first column, and Quit Game below the second
template <bool Pair>
bool EditPauseEntries(Page& page) {
    if (!page.InsertComponent("Menu", "Quit", kName)) return false;
    if (Pair && !page.InsertComponent("Menu", "Quit", kQuitName)) return false;
    Page::Range menu = page.Section("Menu");
    int count = std::atoi(page.Value(menu, "N").c_str());
    if (count <= 0 || count > 32) return false;
    struct Node {
        std::string way[4];
        std::string entry;
    };
    std::vector<Node> nodes(size_t(count) + 1);  // from 1
    for (int i = 1; i <= count; i++) {
        std::string way = page.Value(menu, ("N" + std::to_string(i)).c_str()) + ",";
        for (std::string& to : nodes[size_t(i)].way) {
            size_t comma = way.find(',');
            if (comma == std::string::npos) return false;
            to = Page::Trim(way.substr(0, comma));
            way.erase(0, comma + 1);
        }
        nodes[size_t(i)].entry = page.Value(menu, ("E" + std::to_string(i)).c_str());
    }
    int column = 0;
    for (int quit = 1; quit <= count; quit++) {
        if (nodes[size_t(quit)].entry != "Quit") continue;
        int above = std::atoi(nodes[size_t(quit)].way[0].c_str());
        if (above < 1 || above > count) return false;
        std::string added = std::to_string(nodes.size());
        std::string beside = !Pair ? "*" : std::to_string(int(nodes.size()) + (column ? -1 : 1));
        nodes.push_back({{std::to_string(above), std::to_string(quit), beside, beside}, Pair && column ? kQuitName : kName});
        column++;
        nodes[size_t(above)].way[1] = added;
        nodes[size_t(quit)].way[0] = added;
    }
    if (Pair && column != 2) return false;
    // the node lines again, in place of the old ones
    size_t at = page.Find(menu, "N");
    std::string key, value;
    for (size_t i = menu.last; i-- > menu.first;) {
        if (!Page::Split(page.lines[i], key, value) || key.empty() || (key[0] != 'N' && key[0] != 'E')) continue;
        if (key.find_first_not_of("0123456789", 1) == std::string::npos) page.lines.erase(page.lines.begin() + ptrdiff_t(i));
    }
    std::vector<std::string> out{"N = " + std::to_string(nodes.size() - 1)};
    for (size_t i = 1; i < nodes.size(); i++) {
        const Node& n = nodes[i];
        out.push_back("N" + std::to_string(i) + " = \"" + n.way[0] + ", " + n.way[1] + ", " + n.way[2] + ", " + n.way[3] + "\"");
        out.push_back("E" + std::to_string(i) + " = \"" + n.entry + "\"");
    }
    page.lines.insert(page.lines.begin() + ptrdiff_t(at), out.begin(), out.end());

    page.Copy("Quit", kName);
    page.Set(kName, "TextID", kTextId);
    if (Pair) {
        page.Copy("Quit", kQuitName);
        page.Set(kQuitName, "TextID", kQuitTextId);
    }
    // the grey bars behind them
    std::string bar = page.Value(page.Section("Background"), "Component");
    for (const char* name : {kName, kQuitName}) {
        if (bar.empty() || (name == kQuitName && !Pair)) break;
        page.InsertComponent("Background", bar.c_str(), std::string(name) + " bkg");
        page.Copy(bar, std::string(name) + " bkg");
    }
    return true;
}

// the first section with this ending whose row is the top one (Y 0) and which is not `but`: the entries of a pause menu
// without an ending, its bars with " bkg"
std::string FirstRow(const Page& page, const std::string& but, const std::string& ending) {
    for (const std::string& line : page.lines) {
        size_t end = line.find(']');
        if (line.empty() || line[0] != '[' || end == std::string::npos) continue;
        std::string name = line.substr(1, end - 1);
        bool bar = name.size() > 4 && name.compare(name.size() - 4, 4, " bkg") == 0;
        if (name == but || bar == ending.empty()) continue;
        if (page.Value(page.Section(name), "Y") == "0" && !page.Value(page.Section(name), "X").empty()) return name;
    }
    return "";
}

// a pause menu's .lyt: Recomp takes Quit's place and Quit moves down a row
template <bool Pair>
bool EditPausePlaces(Page& page) {
    Page::Range quit = page.Section("Quit");
    std::string y = page.Value(quit, "Y");
    if (y.empty()) return false;
    std::string below = std::to_string(std::atoi(y.c_str()) + kRowPitch);
    if (Pair) {  // as the entries at the top of the two columns, and their bars
        std::string second = FirstRow(page, "Resume", "");
        std::string bar = FirstRow(page, "", " bkg"), second_bar = FirstRow(page, bar, " bkg");
        if (second.empty() || bar.empty() || second_bar.empty()) return false;
        for (const auto& [from, to] : {std::pair<std::string, std::string>{"Resume", kName}, {second, kQuitName},
                                       {bar, std::string(kName) + " bkg"}, {second_bar, std::string(kQuitName) + " bkg"}}) {
            page.Copy(from, to);
            page.Set(to, "Y", y);
        }
    } else {
        page.Copy("Quit", kName);
    }
    page.Set("Quit", "Y", below);
    std::string bar;
    for (int i = 1; i <= 16; i++) {
        std::string name = "Menu " + std::to_string(i) + " bkg";
        if (page.Value(page.Section(name), "Y") != y) continue;
        if (bar.empty() && !Pair) page.Copy(name, std::string(kName) + " bkg");
        bar = name;
        page.Set(name, "Y", below);
    }
    // the wide cursor of a wide Quit
    size_t map = page.Find(page.Section("Menu"), "CursorMap", "Quit,Cursor Quit");
    if (map < page.lines.size() && !Pair)
        page.lines.insert(page.lines.begin() + ptrdiff_t(map) + 1, std::string("CursorMap = \"") + kName + ",Cursor Quit\"");
    return true;
}

// FrontEnd.pag, the front end's pages: each logo video of the start is a page, and the safety notice after them another.
// The game asks for the first by name, so that one shows the notice's picture instead of its video and goes on to the
// notice at once. The notice's own page must be passed through: its class has the menus' sounds and materials loaded.
bool EditIntro(Page& page) {
    const char* const first = "THQ Splash";
    const char* const notice = "Safety Screen";
    if (page.Value(page.Section(first), "NextPage").empty()) return false;
    for (const char* key : {"MainLayer", "Layer"}) {
        std::string value = page.Value(page.Section(notice), key);
        if (value.empty() || page.Value(page.Section(first), key).empty()) return false;
        page.Set(first, key, value);
    }
    page.Set(first, "NextPage", std::string("\"") + notice + "\"");
    page.lines.insert(page.lines.begin() + ptrdiff_t(page.Section(first).first), "MaxWaitTime = 0.0");
    return true;
}

using Edit = bool (*)(Page&);

Edit EditFor(const char* path) {
    const char* name = std::strrchr(path, '\\');
    name = name ? name + 1 : path;
    const char* dot = std::strrchr(name, '.');
    if (!dot) return nullptr;
    if (!_stricmp(name, "FrontEnd.pag")) return MxSkipIntro() ? EditIntro : nullptr;
    bool components = !_stricmp(dot, ".lyr"), places = !_stricmp(dot, ".lyt");
    if (!_strnicmp(name, "MXOptions.", 10)) return components ? EditOptions : places ? EditOptionsPlaces : nullptr;
    if (_strnicmp(name, "PauseMain", 9) || (!components && !places)) return nullptr;
    // these have two columns, the others one that leaves no room for both
    for (const char* two : {"Activity.", "Ghost.", "Multiplayer.", "Single."})
        if (!_strnicmp(name + 9, two, std::strlen(two))) return components ? EditPauseEntries<true> : EditPausePlaces<true>;
    return components ? EditPauseEntries<false> : EditPausePlaces<false>;
}

constexpr uint32_t kRoom = 0x1000;  // for what an edit adds

}  // namespace

// 0x158010 reads a text file into memory and parses it. At 0x158168 eax is the file's size, about to be allocated, and
// at 0x15818D the text is in at ebp with its size at esp+0x10. The path is the function's first argument in both.
void MxPageFileSize(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (EditFor(Str(R32(ctx.esp + 0x41C)))) ctx.eax += kRoom;
}

void MxPageFileText(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (R32(ctx.esp + 0x428)) return;  // parsed from memory, not from a file
    const char* path = Str(R32(ctx.esp + 0x41C));
    Edit edit = EditFor(path);
    if (!edit) return;
    uint32_t size = R32(ctx.esp + 0x10);
    Page page(std::string(Str(ctx.ebp), size));
    if (!edit(page)) {
        LOGE("recomp menu: %s is not laid out as expected, left as it is", path);
        return;
    }
    std::string text = page.Text();
    if (text.size() > size + kRoom) {
        LOGE("recomp menu: no room for the port's entry in %s", path);
        return;
    }
    LOGI("recomp menu: %s edited", path);
    std::memcpy(HostPtr(ctx.ebp), text.data(), text.size());
    W32(ctx.esp + 0x10, uint32_t(text.size()));
}

// ---- its label ------------------------------------------------------------------------------------------------------
// A text table: +0x14 the hash of its ids, +0x18 its texts, 0x1C bytes each (+0 the longest it gets, +4 the text). An id
// is looked up once and its index kept, so the entry needs an index of its own: it takes that of a text the game
// ships and never shows.

X86_EXTERN_FUNC(__imp__sub_00066AD0);
X86_EXTERN_FUNC(__imp__sub_000449C0);

namespace {

struct Label {
    const char* id;
    const char* text;
    const char* unused;  // the text whose index it takes
};
constexpr Label kLabels[] = {{kTextId, kLabel, "STR_OPTIONS_VIDEOS"},       // the front end's table
                             {kTextId, kLabel, "STR_PAUSE_ACTIVITY_MENU"},  // a race's
                             {kQuitTextId, kQuitLabel, "STR_PAUSE_EVENT_OPTIONS_OPTION_1"},
                            {kCheatsTextId, kCheatsPage, kCheatsTextId}};  // the game's own, reworded
constexpr uint32_t kLabelRoom = 32;

// the lookup: this: the hash, then the id and where its index goes; pops 8
bool Lookup(X86Context& ctx, uint8_t* base, uint32_t hash, uint32_t id, uint32_t out) {
    ctx.esp -= 12;
    W32(ctx.esp, 0);
    W32(ctx.esp + 4, id);
    W32(ctx.esp + 8, out);
    ctx.ecx = hash;
    __imp__sub_000449C0(ctx, base);
    return ctx.eax != 0;
}

uint32_t g_quit_table = 0, g_quit_row = 0;  // where the game keeps Quit Game's label

// in guest memory: the ids looked up and the texts shown
struct GuestLabels {
    uint32_t unused[std::size(kLabels)], text[std::size(kLabels)];
    GuestLabels() {
        for (size_t i = 0; i < std::size(kLabels); i++) {
            unused[i] = GuestString(kLabels[i].unused);
            text[i] = mem::AllocSystem(kLabelRoom);
            std::strcpy(static_cast<char*>(HostPtr(text[i])), kLabels[i].text);
        }
    }
};
const GuestLabels& Labels() {
    static const GuestLabels labels;
    return labels;
}

}  // namespace

X86_EXTERN_FUNC(__imp__sub_00066860);
X86_FUNC(sub_00066860) {  // reads a table's texts for the language
    static const uint32_t index = mem::AllocSystem(4);
    uint32_t table = ctx.ecx;
    __imp__sub_00066860(ctx, base);
    X86Context saved = ctx;
    for (size_t i = 0; i < std::size(kLabels); i++) {
        if (!Lookup(ctx, base, R32(table + 0x14), Labels().unused[i], index)) continue;
        uint32_t text = R32(table + 0x18) + R32(index) * 0x1C;
        W16(text, uint16_t(kLabelRoom));
        W32(text + 4, Labels().text[i]);
        if (!std::strcmp(kLabels[i].id, kQuitTextId)) g_quit_table = table, g_quit_row = R32(index);
    }
    ctx = saved;
}

X86_FUNC(sub_000449C0) {
    const char* id = Str(R32(ctx.esp + 4));
    if (std::strcmp(id, kTextId) && std::strcmp(id, kQuitTextId)) {
        __imp__sub_000449C0(ctx, base);
        return;
    }
    uint32_t hash = ctx.ecx, out = R32(ctx.esp + 8);
    bool found = false;
    for (size_t i = 0; i < std::size(kLabels) && !found; i++)
        found = !std::strcmp(id, kLabels[i].id) && Lookup(ctx, base, hash, Labels().unused[i], out);
    kernel::Return(ctx, found, 2);
}

// ---- choosing it ----------------------------------------------------------------------------------------------------

X86_EXTERN_FUNC(sub_000BD000);
X86_EXTERN_FUNC(__imp__sub_000DF860);

namespace {

// the page's sound for an accepted entry: 0xBD000(sound, 0, 0)
void PlayAccept(X86Context& ctx, uint8_t* base, uint32_t page) {
    uint32_t esp = ctx.esp;
    ctx.esp = esp - 16;
    W32(ctx.esp, R32(esp));
    W32(ctx.esp + 4, R32(page + 0x15C));
    W32(ctx.esp + 8, 0);
    W32(ctx.esp + 12, 0);
    ctx.ecx = R32(0x3F7818);
    sub_000BD000(ctx, base);
    ctx.esp = esp;
}

using Clock = std::chrono::steady_clock;
Clock::time_point g_quit_asked{};
bool g_quit_asking = false;

// through the game's own setter (this: the table; the row and its new text; pops 8), which has the entry drawn again. The
// race's table goes with the race, and the text is then put right for the next one
void ShowQuit(X86Context& ctx, uint8_t* base, const char* text) {
    static const uint32_t again = GuestString(kQuitAgain), label = GuestString(kQuitLabel);
    for (size_t i = 0; i < std::size(kLabels); i++) {
        if (std::strcmp(kLabels[i].id, kQuitTextId)) continue;
        uint32_t rows = g_quit_table ? R32(g_quit_table + 0x18) : 0;
        if (rows && rows < 0x08000000 && R32(rows + g_quit_row * 0x1C + 4) == Labels().text[i]) {
            uint32_t ecx = ctx.ecx;
            ctx.esp -= 12;
            W32(ctx.esp, 0);
            W32(ctx.esp + 4, g_quit_row);
            W32(ctx.esp + 8, text == kQuitAgain ? again : label);
            ctx.ecx = g_quit_table;
            __imp__sub_00066AD0(ctx, base);
            ctx.ecx = ecx;
        } else {
            std::strcpy(static_cast<char*>(HostPtr(Labels().text[i])), text);
        }
    }
}

void AcceptQuit(X86Context& ctx, uint8_t* base) {
    if (g_quit_asking && Clock::now() - g_quit_asked < kQuitWait) {
        g_quit_asking = false;
        LOGR("quit from the pause menu");
        app::panel::QuitGame();
        return;
    }
    g_quit_asking = true;
    g_quit_asked = Clock::now();
    ShowQuit(ctx, base, kQuitAgain);
}

}  // namespace

// 0x2137B0 (this: the display): shows the finished frame, in menus and while paused too. The question is taken back after
// a while, and the cheats are kept as they are switched
X86_EXTERN_FUNC(__imp__sub_002137B0);
X86_FUNC(sub_002137B0) {
    MxApplyCheats(ctx, base);
    if (g_quit_asking && Clock::now() - g_quit_asked >= kQuitWait) {
        g_quit_asking = false;
        ShowQuit(ctx, base, kQuitLabel);
    }
    __imp__sub_002137B0(ctx, base);
}

// 0xDF860 (this: a page, one argument): an entry was accepted. Plays the page's sound and starts its way out to the page
// the entry names. +0x17C is the page's list: +0x78 its entries, +0x94 the selected one, whose name is at +0x50
X86_FUNC(sub_000DF860) {
    uint32_t page = ctx.ecx, list = R32(page + 0x17C);
    uint32_t entry = list ? R32(R32(list + 0x78) + R32(list + 0x94) * 4) : 0;
    const char* name = entry ? Str(R32(entry + 0x50)) : "";
    bool recomp = !std::strcmp(name, kName), quit = !std::strcmp(name, kQuitName);
    bool cheats = !std::strcmp(name, kCheatsName);
    if (!recomp && !quit && !cheats) {
        __imp__sub_000DF860(ctx, base);
        return;
    }
    PlayAccept(ctx, base, page);
    if (quit) {
        AcceptQuit(ctx, base);
    } else {
        LOGI("recomp menu: %s opened from the game", name);
        if (cheats) MxOpenCheats();
        else app::panel::OpenPage(nullptr);
    }
    kernel::Return(ctx, 0, 1);
}
