#pragma once
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#include "app/game_info.h"

// the host side: window, settings
namespace app {

enum class DisplayMode : uint32_t { Fullscreen, Borderless, Windowed };
inline constexpr uint32_t kFpsCapRefresh = 1;  // fps_cap: the monitor's refresh rate

// what draws the frame
enum class Renderer : uint32_t { D3D11, D3D12, Vulkan };
inline const char* RendererName(Renderer r) {
    if (r == Renderer::D3D11) return "Direct3D 11";
    return r == Renderer::Vulkan ? "Vulkan" : "Direct3D 12";
}
Renderer DefaultRenderer();  // Vulkan on Wine and Proton, Direct3D 12 where it runs, else Direct3D 11

// the HDR sliders in nits: lowest, highest and a step (local change, MX Unleashed port)
struct NitsRange {
    uint32_t lo, hi, step;
};
inline constexpr NitsRange kPaperWhiteRange{80, 500, 10};
inline constexpr NitsRange kPeakRange{400, 4000, 50};

struct Settings {
    std::string monitor;  // a Monitor::device, empty for the primary
    DisplayMode display_mode = DisplayMode::Borderless;
    uint32_t width = 0, height = 0;  // 0 is the desktop mode
    uint32_t render_percent = 100;   // of the output height
    uint32_t fps_cap = 60;           // 0 unlimited, kFpsCapRefresh the monitor's refresh rate
    uint32_t colour_blind = 0;       // 0 off, 1 protanopia, 2 deuteranopia, 3 tritanopia
    bool vsync = true;
    bool hdr_output = true;          // HDR10 on a display with Windows HDR on
    uint32_t hdr_paper_white = 0;    // nits of HDR OUTPUT's midtones and panel, 0 Windows' SDR brightness
    uint32_t hdr_peak = 0;           // nits of its brightest highlights, 0 the display's own peak
    uint32_t msaa = 0;               // samples a pixel, 0 off
    uint32_t aniso = 0;              // 0 off
    Renderer renderer = DefaultRenderer();  // one that fails to start, or loses the GPU, gives way to the others
    bool custom_textures = true;     // images in textures\replacement\ beside the exe replace the game's
    bool dump_textures = false;      // each texture once into textures\dumps\ beside the exe
    uint32_t texture_dump_format = 0;  // 0 PNG, 1 DDS
    bool async_shaders = true;         // draws wait for new shaders off the render thread, settings file only
    bool pause_on_focus_loss = true;   // the game and its sound stop while the window is in the background
    uint32_t audio_output = 0;         // audio::kOutputAuto, Stereo, Surround or Mono
    std::string join_ip;                   // co-op: a host past the LAN the system link search also asks
};

Settings& Get();
void Load();
void Save();
void LogSettings();  // every setting, as the settings file has them
void LogSystem();    // the machine and the settings, at a run's start
void RefreshCursor();  // any thread: when what decides whether it shows has changed (local change, MX Unleashed port)
void ApplyDisplay();  // any thread
struct Mode {
    uint32_t width, height;
};
Mode Desktop();
Mode Output();
Mode CachedOutput();  // Output, cheap enough to ask every frame
struct Monitor {
    std::string device;  // \\.\DISPLAY1
    int number;          // Windows' own number for it
    Mode desktop;
    bool primary;
};
std::vector<Monitor> Monitors();               // the connected ones in number order, never empty
void* FindMonitor(const std::string& device);  // HMONITOR, the primary for empty or an unplugged one
float RenderScale(uint32_t guest_height);
// the output is 3:2 or wider: the console reports a widescreen TV and the frame is shown 16:9, else 4:3 as on a 4:3 TV
bool Widescreen();
// any thread: the shape the frame is shown at, GameInfo::frame_aspect, else the console's 16:9 or 4:3
float FrameAspect();

std::filesystem::path ExeDir();
// local change (MX Unleashed port): launcher support (RecompLauncher). Without RECOMPLAUNCHER_DATA and the --game and
// --prepare arguments everything is where and as it was.
// Where the game writes its settings, saves, logs and caches: the folder a launcher names in RECOMPLAUNCHER_DATA,
// else the exe's own folder.
std::filesystem::path DataDir();
bool Launched();                         // DataDir is a launcher's
std::filesystem::path BuildDir();        // <exe>.dll and its stamp: build in a launcher's data folder, else beside the exe
std::filesystem::path ShaderCacheDir();  // cache\shaders in a launcher's data folder, else shadercache beside the exe
// the value of "--name value" or "--name=value" on the command line, empty without; and whether --name is there
std::wstring Argument(const wchar_t* name);
bool HasArgument(const wchar_t* name);
void Say(const std::string& line);  // a UTF-8 line on standard output, for the launcher that runs --prepare
void Tell(const wchar_t* text);     // a message the player must see: a box
bool Ask(const wchar_t* text);      // a warning the player answers Yes or No to, No the default
#ifndef _WIN32
// Linux: the window is SDL's, which the Vulkan renderer and the shared code reach through these (app/linux.cpp)
std::vector<const char*> VulkanInstanceExtensions();
bool CreateVulkanSurface(void* instance, void* surface_out);  // VkInstance, VkSurfaceKHR*
Mode WindowPixels();                                          // the window's drawable size, 0 x 0 while minimized
bool WindowInFront();                                         // shown, not minimized and with the keyboard focus
std::vector<Mode> MonitorModes(const std::string& device);    // what a Monitor::device can show
void UiNewFrame();                                            // ImGui's platform frame
bool KeyHeld(int vk);                                         // by its Windows code, held while the window has the focus
std::vector<std::string> Arguments();                         // the command line after the program
std::wstring Wide(const std::string& utf8);
std::filesystem::path ArgumentPath(const std::string& name);   // Argument, byte for byte
#endif
// the game in assets (game_files.cpp): its folder and this executable's xbe, from the extracted files or a disc
// image (.iso), which it mounts as D:; false after telling the player what is missing
struct GameFiles {
    std::filesystem::path dir;
    std::vector<uint8_t> xbe;
};
bool FindGame(GameFiles& game);
std::string Sha1(const std::vector<uint8_t>& data);  // lower case hex
// the recompiled code, <exe>.dll, built from the game in assets when missing or out of date (game_code.cpp) and
// loaded; false after telling the player why the game cannot start, or when they chose not to start it yet
bool PrepareGameCode(const GameFiles& game);
// local change (MX Unleashed port): --prepare, a launcher's setup step. Builds the same code with no window and no
// questions, saying "progress <0 to 1> <text>" lines as it goes; returns the process's exit code, 0 when built.
int PrepareOnly(const GameFiles& game);
int Instance();  // --instance N on the command line, 0 without: a second copy on this PC for system link tests
void* Window();  // HWND; SDL_Window* on Linux
void Quit();     // any thread: closes the game window, which ends the game
// boot splash: GameInfo::splash .bmp or .png beside the exe, up before the game window
bool OpenSplash();        // window thread, at launch; false without one, and the game window opens at once
void SplashFirstFrame();  // the game's first Swap: waits out the splash's minimum, then opens the game window
void CloseSplash();       // window thread
void OpenGameWindow(bool apply = true);  // any thread but the window thread's; returns once the window is up
// relaunched: the previous instance keeps its window up until this one has shown its first frames (handover.cpp)
bool StartHandover();   // window thread, at launch; true: the game window starts hidden
bool HandingOver();
void FinishHandover();  // any thread but the window thread's: opens the game window, lets the old instance go

// held around ImGui: the window thread's messages and the renderer's frame
std::recursive_mutex& UiLock();

// sleeps out the rest of the frame for the fps cap
// local change (MX Unleashed port): blanks, the vertical blanks at 60 Hz the title asks each swap to last; two or more
// hold whatever the cap is
void Pace(uint32_t blanks = 1);
void WaitForFocus();  // the title's thread, before a present: pause_on_focus_loss

}  // namespace app
