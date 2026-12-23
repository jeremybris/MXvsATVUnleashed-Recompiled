// Hooks for default.xbe. A strong definition replaces the recompiled function at that address; [[hook]] entries of
// config/game.toml call functions defined here from the middle of one.
#include <cstring>

#include "gpu/state.h"
#include "xdk/d3d8.h"
#include "xdk/hle.h"

using namespace kernel;

// 0x16CB92 and on copies the game's video settings into globals and works out its screen copies' sizes from them. On the
// console it draws at twice the width with multisampling. The renderer here has its own render scale and MSAA, and its
// frame buffers have the size asked for, so the game is given its own setting for no multisampling at full scale.
void MxNoSupersampling(X86Context& ctx, uint8_t* base) {
    constexpr uint32_t kMultisample = 0x39E254;                           // D3DMULTISAMPLE_TYPE, also in ebx here
    constexpr uint32_t kBackBufferScaleX = 0x39E258, kBackBufferScaleY = 0x39E25C;
    constexpr uint32_t kNone = 0x11, kOne = 0x3F800000;
    ctx.ebx = kNone;
    W32(kMultisample, kNone);
    W32(kBackBufferScaleX, kOne);
    W32(kBackBufferScaleY, kOne);
}

// D3DDevice_GetVertexShaderConstant(register, data, count), which the runtime does not provide. The library's own reads
// the copy its setters keep; the runtime's setters keep theirs elsewhere, so the original returns zeros. The game reads
// its overall tint (c-63) and scales with this, and without it draws everything black.
X86_FUNC(sub_002884F0) {
    (void)base;
    kernel::Args a{ctx};
    int32_t reg = int32_t(a[0]) + 96;
    uint32_t out = a[1], count = a[2];
    const auto& constants = d3d::State().vsc;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t from = uint32_t(reg) + i;
        if (from < constants.size()) std::memcpy(HostPtr(out + i * 16), constants[from].data(), 16);
    }
    kernel::Return(ctx, 0, 3);
}

// ---- Widescreen ----------------------------------------------------------------------------------------------------
// A camera (vtable 0x364C6C) keeps the shape it draws for at +0x17C, and at +0x198 its inverse for the part of the
// screen it has (split screen); 0x1F8170, its update, makes the projection from the latter. The game gives the full
// screen ones its shape for the video mode, one of the three at 0x3FB938 (1:1, 4:3, 16:9). A camera with one of those
// follows the Recomp menu's setting; one with a shape of its own (a texture's) is left alone.
float MxFrameAspect();  // src/common/widescreen.cpp
bool MxWide();

X86_EXTERN_FUNC(__imp__sub_001F8170);
X86_FUNC(sub_001F8170) {
    constexpr uint32_t kShapes = 0x3FB938;
    static float set = 0.0f;  // what this gave a camera last
    uint32_t camera = ctx.ecx;
    auto read = [](uint32_t va) { uint32_t v = R32(va); float f; std::memcpy(&f, &v, 4); return f; };
    auto write = [](uint32_t va, float f) { uint32_t v; std::memcpy(&v, &f, 4); W32(va, v); };
    float has = read(camera + 0x17C), standard = read(kShapes + 4);
    if (has == standard || has == read(kShapes + 8) || (set && has == set)) {
        float want = MxWide() ? MxFrameAspect() : standard;
        if (want != has) {
            write(camera + 0x17C, want);
            write(camera + 0x198, read(camera + 0x198) * has / want);
        }
        set = want;
    }
    __imp__sub_001F8170(ctx, base);
}
