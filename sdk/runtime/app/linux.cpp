// Linux host: the SDL window and its event loop, messages, the command line, crash logging. Stands in for main.cpp,
// splash.cpp, handover.cpp and system_info.cpp; the game is described by app::kGame.
#include <signal.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <future>
#include <string_view>
#include <thread>

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <imgui.h>
#include <backends/imgui_impl_sdl3.h>

#include "app/app.h"
#include "app/panel.h"
#include "core/input.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "gpu/capture.h"
#include "image_symbols.h"
#include "kernel/kernel.h"
#include "xdk/sound_capture.h"

namespace app {

namespace {

SDL_Window* g_window = nullptr;
std::vector<std::string> g_args;
uint32_t g_apply_event = 0;  // user events: apply the display settings, show the window
uint32_t g_open_event = 0;
uint32_t g_cursor_event = 0;  // what decides whether the cursor shows has changed
std::string g_monitor;        // the monitor setting the window was last placed by
// read by the renderer's and the game's threads, written by the window thread
std::atomic<uint32_t> g_pixels_w{0}, g_pixels_h{0};
std::atomic<uint32_t> g_desktop_w{1280}, g_desktop_h{720};
std::atomic<uint32_t> g_refresh{0};
std::atomic<uintptr_t> g_display{0};
std::atomic<bool> g_in_front{true};  // until the window first has the keyboard focus, which not every desktop gives
std::atomic<bool> g_keys[256];       // held, by Windows key code

// the connected monitors, listed on the window thread
struct Screen {
    Monitor monitor;
    SDL_DisplayID id;
    std::vector<Mode> modes;
};
std::mutex g_screens_lock;
std::vector<Screen> g_screens;

std::string Utf8(const wchar_t* text) {
    std::string out;
    for (; text && *text; text++) {
        uint32_t c = uint32_t(*text);
        if (c < 0x80) {
            out += char(c);
        } else if (c < 0x800) {
            out += char(0xC0 | (c >> 6));
            out += char(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            out += char(0xE0 | (c >> 12));
            out += char(0x80 | ((c >> 6) & 0x3F));
            out += char(0x80 | (c & 0x3F));
        } else {
            out += char(0xF0 | (c >> 18));
            out += char(0x80 | ((c >> 12) & 0x3F));
            out += char(0x80 | ((c >> 6) & 0x3F));
            out += char(0x80 | (c & 0x3F));
        }
    }
    return out;
}

// a display mode's size in pixels
Mode Pixels(const SDL_DisplayMode& mode) {
    float density = mode.pixel_density > 0 ? mode.pixel_density : 1.0f;
    return {uint32_t(float(mode.w) * density + 0.5f), uint32_t(float(mode.h) * density + 0.5f)};
}

// window thread
void ReadScreens() {
    std::vector<Screen> list;
    int count = 0;
    SDL_DisplayID* ids = SDL_GetDisplays(&count);
    for (int i = 0; ids && i < count; i++) {
        const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(ids[i]);
        if (!desktop) continue;
        const char* named = SDL_GetDisplayName(ids[i]);
        std::string name = named && *named ? named : "Display";
        // two of one make are told apart by their order
        auto taken = [&](const std::string& n) {
            return std::any_of(list.begin(), list.end(), [&](const Screen& s) { return s.monitor.device == n; });
        };
        std::string device = name;
        for (int n = 2; taken(device); n++) device = name + " #" + std::to_string(n);
        Screen s{{device, i + 1, Pixels(*desktop), ids[i] == SDL_GetPrimaryDisplay()}, ids[i], {}};
        int modes = 0;
        SDL_DisplayMode** all = SDL_GetFullscreenDisplayModes(ids[i], &modes);
        s.modes.push_back(s.monitor.desktop);
        for (int m = 0; all && m < modes; m++) {
            Mode mode = Pixels(*all[m]);
            auto same = [&](const Mode& o) { return o.width == mode.width && o.height == mode.height; };
            if (mode.width >= 640 && std::none_of(s.modes.begin(), s.modes.end(), same)) s.modes.push_back(mode);
        }
        SDL_free(all);
        list.push_back(std::move(s));
    }
    SDL_free(ids);
    std::lock_guard lock(g_screens_lock);
    g_screens = std::move(list);
}

// the window's display: its desktop size in pixels and refresh rate. Window thread
void ReadDisplay() {
    SDL_DisplayID display = g_window ? SDL_GetDisplayForWindow(g_window) : SDL_GetPrimaryDisplay();
    if (!display) display = SDL_GetPrimaryDisplay();
    g_display = display;
    if (const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(display)) {
        Mode size = Pixels(*mode);
        g_desktop_w = size.width;
        g_desktop_h = size.height;
    }
    const SDL_DisplayMode* current = SDL_GetCurrentDisplayMode(display);
    g_refresh = current && current->refresh_rate > 1 ? uint32_t(current->refresh_rate + 0.5f) : 0;
}

void ReadWindow() {
    int w = 0, h = 0;
    bool hidden = (SDL_GetWindowFlags(g_window) & SDL_WINDOW_MINIMIZED) != 0;
    if (!hidden) SDL_GetWindowSizeInPixels(g_window, &w, &h);
    g_pixels_w = uint32_t(std::max(w, 0));
    g_pixels_h = uint32_t(std::max(h, 0));
    static bool had_focus = false;
    bool focus = (SDL_GetWindowFlags(g_window) & SDL_WINDOW_INPUT_FOCUS) != 0;
    had_focus |= focus;
    g_in_front = !hidden && (focus || !had_focus);
    if (!focus)
        for (auto& key : g_keys) key = false;
}

// only when the setting changed, so a window moved to another monitor stays there
void FollowMonitorSetting() {
    std::string monitor;
    {
        std::lock_guard lock(UiLock());
        monitor = Get().monitor;
    }
    if (monitor == g_monitor) return;
    g_monitor = monitor;
    SDL_DisplayID to = SDL_DisplayID(reinterpret_cast<uintptr_t>(FindMonitor(monitor)));
    if (!to || to == SDL_GetDisplayForWindow(g_window)) return;
    SDL_SetWindowFullscreen(g_window, false);
    SDL_SyncWindow(g_window);
    SDL_SetWindowPosition(g_window, SDL_WINDOWPOS_CENTERED_DISPLAY(to), SDL_WINDOWPOS_CENTERED_DISPLAY(to));
    SDL_SyncWindow(g_window);
}

// no cursor over a game that fills the screen, except while the settings panel, which the mouse works, is open
void UpdateCursor() {
    if (Get().display_mode != DisplayMode::Windowed && !panel::IsOpen()) SDL_HideCursor();
    else SDL_ShowCursor();
}

// the Windows code of a key the game or the settings panel looks at, 0 for others: letters and digits as the keyboard
// layout has them
int WindowsKey(const SDL_KeyboardEvent& e) {
    if (e.key >= SDLK_A && e.key <= SDLK_Z) return int(e.key - SDLK_A) + 'A';
    if (e.key >= SDLK_0 && e.key <= SDLK_9) return int(e.key - SDLK_0) + '0';
    if (e.scancode >= SDL_SCANCODE_F1 && e.scancode <= SDL_SCANCODE_F12) return e.scancode - SDL_SCANCODE_F1 + 0x70;
    switch (e.scancode) {
        case SDL_SCANCODE_BACKSPACE: return 0x08;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER: return 0x0D;
        case SDL_SCANCODE_ESCAPE: return 0x1B;
        case SDL_SCANCODE_SPACE: return 0x20;
        case SDL_SCANCODE_LEFT: return 0x25;
        case SDL_SCANCODE_UP: return 0x26;
        case SDL_SCANCODE_RIGHT: return 0x27;
        case SDL_SCANCODE_DOWN: return 0x28;
        default: return 0;
    }
}

void DumpThreads();

void OnKey(const SDL_KeyboardEvent& e) {
    static int held_as[SDL_SCANCODE_COUNT] = {};  // a layout switched while a key is down must not leave it held
    if (e.scancode < 0 || e.scancode >= SDL_SCANCODE_COUNT) return;
    if (!e.down) {
        g_keys[held_as[e.scancode]] = false;
        return;
    }
    int vk = WindowsKey(e);
    if (!e.repeat) held_as[e.scancode] = vk;
    if (vk) g_keys[vk] = true;
    // the game's own handling, given as the Windows message it is written for; bit 30 marks a held key's repeat
    constexpr uint32_t kKeyDown = 0x0100;
    intptr_t result = 0;
    if (vk && kGame.message && kGame.message(g_window, kKeyDown, uintptr_t(vk), e.repeat ? 1 << 30 : 0, &result)) return;
    if (e.repeat) return;
    if (e.scancode == SDL_SCANCODE_F3) DumpThreads();
    if (e.scancode == SDL_SCANCODE_F4 && dsound::g_toggle_capture) dsound::g_toggle_capture();
}

// window thread only
void ApplyNow() {
    const Settings& s = Get();
    FollowMonitorSetting();
    ReadDisplay();
    SDL_DisplayID display = SDL_DisplayID(g_display.load());
    if (s.display_mode == DisplayMode::Windowed) {
        SDL_SetWindowFullscreen(g_window, false);
        SDL_SetWindowBordered(g_window, true);
        Mode out = Output();
        float density = SDL_GetWindowPixelDensity(g_window);
        if (density <= 0) density = 1.0f;
        SDL_SetWindowSize(g_window, int(float(out.width) / density), int(float(out.height) / density));
        SDL_SetWindowPosition(g_window, SDL_WINDOWPOS_CENTERED_DISPLAY(display), SDL_WINDOWPOS_CENTERED_DISPLAY(display));
    } else {
        // borderless is the desktop's mode; fullscreen with a resolution asks the display for that mode
        SDL_DisplayMode mode{};
        bool exclusive = s.display_mode == DisplayMode::Fullscreen && s.width && s.height &&
                         (s.width != g_desktop_w || s.height != g_desktop_h) &&
                         SDL_GetClosestFullscreenDisplayMode(display, int(s.width), int(s.height), 0.0f, true, &mode);
        SDL_SetWindowFullscreenMode(g_window, exclusive ? &mode : nullptr);
        SDL_SetWindowFullscreen(g_window, true);
    }
    SDL_SyncWindow(g_window);
    ReadWindow();
    UpdateCursor();
}

void DumpThreads() {
    // still set from the last F3: the title presents nothing, so no frame will take its state
    if (gpu::g_capture.exchange(true)) kernel::WriteState(gpu::CaptureFolder("hang_"));
    for (auto& t : kernel::Threads()) {
        if (!t->ctx) continue;
        LOGR("thread %X", t->id);
        kernel::LogGuestStack(*t->ctx, 32);
    }
}

// a fault: the guest's registers and return addresses go to the log, then the system's own handling runs (a core
// dump where the system keeps them)
void OnCrash(int sig, siginfo_t* info, void*) {
    static std::atomic<bool> entered{false};
    if (!entered.exchange(true)) {
        kernel::Thread* t = kernel::Current();
        LOGE("signal %d (%s) at address %p", sig, strsignal(sig), info ? info->si_addr : nullptr);
        if (t && t->ctx) {
            uint64_t va = info ? uint64_t(reinterpret_cast<uintptr_t>(info->si_addr)) : 0;
            uint64_t g = uint64_t(reinterpret_cast<uintptr_t>(kernel::g_base));
            LOGE("  on guest thread %X, guest address %08llX", t->id, (unsigned long long)(va - g));
            kernel::LogGuestStack(*t->ctx, 256);
        }
        logx::Flush();
    }
    signal(sig, SIG_DFL);
    raise(sig);
}

void PushEvent(uint32_t type, int code, void* data = nullptr) {
    SDL_Event e{};
    e.type = type;
    e.user.code = code;
    e.user.data1 = data;
    SDL_PushEvent(&e);
}

}  // namespace

std::filesystem::path ExeDir() {
    static const std::filesystem::path dir = [] {
        std::error_code ec;
        std::filesystem::path exe = std::filesystem::read_symlink("/proc/self/exe", ec);
        return ec ? std::filesystem::current_path() : exe.parent_path();
    }();
    return dir;
}

std::filesystem::path DataDir() {
    static const std::filesystem::path dir = [] {
        const char* data = std::getenv("RECOMPLAUNCHER_DATA");
        if (!data || !*data) return ExeDir();
        std::error_code ec;
        std::filesystem::create_directories(data, ec);
        return std::filesystem::path(data);
    }();
    return dir;
}

std::vector<std::string> Arguments() { return g_args; }

bool Launched() { return DataDir() != ExeDir(); }

std::filesystem::path BuildDir() {
    if (!Launched()) return ExeDir();
    std::error_code ec;
    std::filesystem::create_directories(DataDir() / "build", ec);
    return DataDir() / "build";
}

std::filesystem::path ShaderCacheDir() { return Launched() ? DataDir() / "cache" / "shaders" : ExeDir() / "shadercache"; }

std::wstring Wide(const std::string& utf8) {
    std::wstring out;
    for (size_t i = 0; i < utf8.size();) {
        uint8_t lead = uint8_t(utf8[i++]);
        int more = lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2 : lead >= 0xC0 ? 1 : 0;
        uint32_t c = more == 3 ? lead & 0x07 : more == 2 ? lead & 0x0F : more == 1 ? lead & 0x1F : lead;
        for (; more && i < utf8.size() && (utf8[i] & 0xC0) == 0x80; more--) c = c << 6 | (utf8[i++] & 0x3F);
        out += wchar_t(more || (c >= 0x80 && lead < 0xC0) ? '?' : c);
    }
    return out;
}

namespace {

// the value of "--name value" or "--name=value" in *value; whether --name is there
bool FindArgument(const std::string& name, std::string* value) {
    for (size_t i = 0; i < g_args.size(); i++) {
        const std::string& arg = g_args[i];
        if (arg == name) {
            if (i + 1 < g_args.size()) *value = g_args[i + 1];
            return true;
        }
        if (arg.starts_with(name + "=")) {
            *value = arg.substr(name.size() + 1);
            return true;
        }
    }
    return false;
}

}  // namespace

std::filesystem::path ArgumentPath(const std::string& name) {
    std::string value;
    FindArgument(name, &value);
    return value;
}

std::wstring Argument(const wchar_t* name) { return Wide(ArgumentPath(Utf8(name)).string()); }

bool HasArgument(const wchar_t* name) {
    std::string value;
    return FindArgument(Utf8(name), &value);
}

void Say(const std::string& line) {
    std::fputs((line + "\n").c_str(), stdout);
    std::fflush(stdout);
}

void Tell(const wchar_t* text) {
    std::string utf8 = Utf8(text);
    std::fprintf(stderr, "%s\n", utf8.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, Utf8(kGame.short_title).c_str(), utf8.c_str(), nullptr);
}

bool Ask(const wchar_t* text) {
    std::string utf8 = Utf8(text), title = Utf8(kGame.short_title);
    const SDL_MessageBoxButtonData buttons[] = {{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "No"},
                                                {0, 1, "Yes"}};
    SDL_MessageBoxData box{SDL_MESSAGEBOX_WARNING, nullptr, title.c_str(), utf8.c_str(), 2, buttons, nullptr};
    int chosen = 0;
    if (!SDL_ShowMessageBox(&box, &chosen)) {
        std::fprintf(stderr, "%s\n(No way to ask: taken as No.)\n", utf8.c_str());
        return false;
    }
    return chosen == 1;
}

int Instance() {
    for (size_t i = 0; i < g_args.size(); i++) {
        std::string_view arg = g_args[i];
        const char* n = nullptr;
        if (arg == "--instance" && i + 1 < g_args.size()) n = g_args[i + 1].c_str();
        else if (arg.starts_with("--instance=")) n = g_args[i].c_str() + 11;
        if (n) return std::clamp(std::atoi(n), 0, 8);
    }
    return 0;
}

void* Window() { return g_window; }

std::recursive_mutex& UiLock() {
    static std::recursive_mutex m;
    return m;
}

void ApplyDisplay() { PushEvent(g_apply_event, 0); }
void RefreshCursor() { PushEvent(g_cursor_event, 0); }
bool WindowInFront() { return g_in_front; }
bool KeyHeld(int vk) { return vk > 0 && vk < 256 && g_keys[vk]; }

void Quit() {
    SDL_Event e{};
    e.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&e);
}

void OpenGameWindow(bool apply) {
    std::promise<void> done;
    PushEvent(g_open_event, apply, &done);
    done.get_future().wait();
}

// no splash and no handover window here: a relaunch replaces the process, window and all
bool OpenSplash() { return false; }
void SplashFirstFrame() {}
void CloseSplash() {}
bool StartHandover() { return false; }
bool HandingOver() { return false; }
void FinishHandover() {}

Mode Desktop() { return {g_desktop_w, g_desktop_h}; }
uintptr_t MonitorId() { return g_display; }

std::vector<Monitor> Monitors() {
    std::vector<Monitor> list;
    {
        std::lock_guard lock(g_screens_lock);
        for (const Screen& s : g_screens) list.push_back(s.monitor);
    }
    if (list.empty()) list.push_back({"", 1, Desktop(), true});
    return list;
}

void* FindMonitor(const std::string& device) {
    std::lock_guard lock(g_screens_lock);
    uintptr_t primary = 0;
    for (const Screen& s : g_screens) {
        if (!device.empty() && s.monitor.device == device) return reinterpret_cast<void*>(uintptr_t(s.id));
        if (s.monitor.primary) primary = s.id;
    }
    return reinterpret_cast<void*>(primary);
}

std::vector<Mode> MonitorModes(const std::string& device) {
    std::vector<Mode> modes;
    {
        std::lock_guard lock(g_screens_lock);
        for (const Screen& s : g_screens)
            if (s.monitor.device == device || (device.empty() && s.monitor.primary)) modes = s.modes;
    }
    std::sort(modes.begin(), modes.end(), [](const Mode& a, const Mode& b) {
        return a.width != b.width ? a.width < b.width : a.height < b.height;
    });
    return modes;
}

Mode WindowPixels() { return {g_pixels_w, g_pixels_h}; }

std::vector<const char*> VulkanInstanceExtensions() {
    uint32_t count = 0;
    const char* const* names = SDL_Vulkan_GetInstanceExtensions(&count);
    return names ? std::vector<const char*>(names, names + count) : std::vector<const char*>{};
}

bool CreateVulkanSurface(void* instance, void* surface_out) {
    if (SDL_Vulkan_CreateSurface(g_window, static_cast<VkInstance>(instance), nullptr, static_cast<VkSurfaceKHR*>(surface_out)))
        return true;
    LOGE("vulkan: no surface for the window: %s", SDL_GetError());
    return false;
}

void UiNewFrame() {
    ImGuiIO& io = ImGui::GetIO();
    // the renderer's thread: the cursor is the window thread's (UpdateCursor)
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    ImGui_ImplSDL3_NewFrame();
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;  // fed by app/panel.cpp; the backend, told of none, clears it
}

void Pace(uint32_t blanks) {
    using clock = std::chrono::steady_clock;
    static clock::time_point next = clock::now();
    uint32_t cap = Get().fps_cap;
    if (cap == kFpsCapRefresh) cap = g_refresh;
    auto now = clock::now();
    // a title that asks for 30 or 20 frames a second steps its world by that
    if (blanks > 1 && (!cap || cap > 60 / blanks)) cap = 60 / blanks;
    if (!cap) {
        next = now;
        return;
    }
    auto period = std::chrono::nanoseconds(1000000000ull / cap);
    next += period;
    if (next < now - period) next = now;
    while (clock::now() + std::chrono::milliseconds(2) < next) std::this_thread::sleep_for(std::chrono::microseconds(500));
    while (clock::now() < next) std::this_thread::yield();
}

void LogSystem() {
    std::time_t now = std::time(nullptr);
    char date[32] = {};
    std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
    LOGR("%ls (%s), %s", kGame.title, IMAGE_XBE, date);
    LOGR("Path: %s", ExeDir().string().c_str());
    std::string os = "Linux", cpu = "unknown";
    std::ifstream release("/etc/os-release");
    for (std::string line; std::getline(release, line);)
        if (line.starts_with("PRETTY_NAME=")) {
            os = line.substr(12);
            std::erase(os, '"');
        }
    std::ifstream info("/proc/cpuinfo");
    for (std::string line; std::getline(info, line);)
        if (line.starts_with("model name")) {
            cpu = line.substr(line.find(':') + 2);
            break;
        }
    utsname kernel_info{};
    uname(&kernel_info);
    uint64_t memory = uint64_t(sysconf(_SC_PHYS_PAGES)) * uint64_t(sysconf(_SC_PAGESIZE));
    LOGR("System: %s, kernel %s", os.c_str(), kernel_info.release);
    LOGR("CPU: %s, %u threads; memory %.1f GB", cpu.c_str(), std::thread::hardware_concurrency(),
         double(memory) / double(1ull << 30));
    LogSettings();
}

}  // namespace app

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) app::g_args.push_back(argv[i]);
    struct sigaction crash {};
    crash.sa_sigaction = app::OnCrash;
    crash.sa_flags = SA_SIGINFO | SA_NODEFER;
    for (int sig : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) sigaction(sig, &crash, nullptr);
    signal(SIGPIPE, SIG_IGN);

    // one log a session: a relaunch into another image carries on its predecessor's
    bool relaunched = std::find(app::g_args.begin(), app::g_args.end(), "--relaunched") != app::g_args.end();
    bool prepare = app::HasArgument(L"--prepare");  // a launcher's setup step keeps its own log
    std::string log = prepare ? "prepare" : app::kGame.log;
    if (app::Instance() > 1) log += "-" + std::to_string(app::Instance());
    logx::Init((app::DataDir() / "logs").string(), log, relaunched);
    app::Load();
    if (app::kGame.init) app::kGame.init();
    if (relaunched && !logx::kVerbose) LOGR("Relaunched: %s", IMAGE_XBE);
    else app::LogSystem();

    app::GameFiles game;
    if (!app::FindGame(game)) return 2;  // told apart from the other failures
    if (prepare) {
        int code = app::PrepareOnly(game);
        logx::Flush();
        return code;
    }
    if (!app::PrepareGameCode(game)) return 1;

    SDL_SetAppMetadata(app::Utf8(app::kGame.title).c_str(), nullptr, nullptr);
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        LOGE("SDL could not open the display: %s", SDL_GetError());
        std::fprintf(stderr, "No display to open the game's window on: %s\n", SDL_GetError());
        return 1;
    }
    app::g_apply_event = SDL_RegisterEvents(3);
    app::g_open_event = app::g_apply_event + 1;
    app::g_cursor_event = app::g_apply_event + 2;
    app::ReadScreens();
    std::string title = app::Utf8(app::kGame.title);
    if (app::Instance()) title += " [" + std::to_string(app::Instance()) + "]";
    SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_RESIZABLE;
    app::g_window = SDL_CreateWindow(title.c_str(), 1280, 720, flags);
    if (!app::g_window) {
        LOGE("no window: %s", SDL_GetError());
        app::Tell(L"The game's window could not be opened. It needs a graphics driver with Vulkan.");
        return 1;
    }
    app::ApplyNow();
    SDL_ShowWindow(app::g_window);
    SDL_SyncWindow(app::g_window);
    app::ReadWindow();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    // the frame is started on the renderer's thread, where the cursor must not be touched
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NoMouseCursorChange;
    ImGui_ImplSDL3_InitForVulkan(app::g_window);
    // the settings panel feeds ImGui the controllers the game has (app/panel.cpp), so the backend reads none
    ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual, nullptr, 0);

    input::Init();
    if (app::kGame.window) app::kGame.window(app::g_window);
    std::string hdd = app::Instance() > 1 ? "hdd" + std::to_string(app::Instance()) : "hdd";
    if (!kernel::Boot(std::move(game.xbe), IMAGE_XBE, game.dir.string(), (app::DataDir() / hdd).string())) {
        app::Tell(L"The game failed to start, see the log in the logs folder.");
        return 1;
    }

    // every event but the controllers', which core/input.cpp takes on the game's threads
    for (bool running = true; running;) {
        SDL_Event e;
        if (!SDL_WaitEventTimeout(nullptr, 100)) continue;
        while (running && (SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_JOYSTICK_AXIS_MOTION - 1) == 1 ||
                           SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_EVENT_FINGER_DOWN, SDL_EVENT_LAST) == 1)) {
            {
                std::lock_guard lock(app::UiLock());
                if (ImGui::GetCurrentContext()) ImGui_ImplSDL3_ProcessEvent(&e);
            }
            if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                running = false;
            } else if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) {
                app::OnKey(e.key);
            } else if (e.type == app::g_cursor_event) {
                app::UpdateCursor();
            } else if (e.type == app::g_apply_event) {
                app::ApplyNow();
            } else if (e.type == app::g_open_event) {
                if (e.user.code) app::ApplyNow();
                SDL_ShowWindow(app::g_window);
                SDL_RaiseWindow(app::g_window);
                static_cast<std::promise<void>*>(e.user.data1)->set_value();
            } else if (e.type >= SDL_EVENT_WINDOW_FIRST && e.type <= SDL_EVENT_WINDOW_LAST) {
                app::ReadWindow();
                if (e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED) app::ReadDisplay();
            } else if (e.type >= SDL_EVENT_DISPLAY_FIRST && e.type <= SDL_EVENT_DISPLAY_LAST) {
                app::ReadScreens();
                app::ReadDisplay();
            }
        }
    }
    if (dsound::g_capture) dsound::g_toggle_capture();
    logx::Flush();
    kernel::Shutdown(0);
}
