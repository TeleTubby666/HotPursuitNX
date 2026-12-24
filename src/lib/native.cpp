#include <lib/native.h>
#include <lib/winapp.h>
#include <lib/log.h>
#include <cstring>
#include <SDL3/SDL.h>

namespace win32
{
namespace native
{

bool g_nfs2seaMenuInput = false;
std::atomic<bool> g_nfs2seaPadPressed(false);

void nfs2seaMenuPoll(WinApplication* app, x86::CPU& cpu)
{
    NFS2_USE(cpu);
    if (g_nfs2seaPadPressed.exchange(false))
        nfs2seaJoystickPress(app);
}

void nfs2seaJoystickPress(WinApplication* app)
{
    /* the tick at which the menu next looks at the joystick (0x405900, 0x405950): now */
    app->getMemory<x86::reg32>(0x4cffb4) = 0;
}

void watcomMemmove(WinApplication* app, x86::CPU& cpu)
{
    const x86::reg32 source = cpu.eax;
    const x86::reg32 destination = cpu.edx;
    const x86::reg32 count = cpu.ebx;
    if (x86::sreg32(count) > 0)
    {
        MemoryAccessor<void> to = app->getMemory<void>(destination);
        MemoryAccessor<void> from = app->getMemory<void>(source);
        memmove(&to, &from, count);
    }
    /* registers as the guest routine leaves them: ecx and esi are saved and restored by it */
    if (x86::sreg32(count) < 4 || (destination > source && destination < source + count))
    {
        /* copied backwards byte by byte */
        cpu.eax = source;
        cpu.edx = destination;
    }
    else
    {
        /* copied forwards: leading bytes up to a 4 byte aligned source, dwords, then the last bytes by index */
        const x86::reg32 lead = (4 - (source & 3)) & 3;
        const x86::reg32 tail = (count - lead) & 3;
        cpu.eax = destination + count - tail;
        cpu.edx = source + count - tail;
    }
    cpu.ebx = 0xffffffff;
    cpu.esp += 4; /* ret */
}

void nfs2seaTileTo1555(WinApplication* app, x86::CPU& cpu)
{
    const x86::reg32 header = cpu.eax;
    const x86::sreg32 width = x86::sreg16(app->getMemory<x86::reg16>(header + 4));
    const x86::sreg32 height = x86::sreg16(app->getMemory<x86::reg16>(header + 6));
    const x86::sreg32 count = width * height;
    x86::reg32 pixels = header + 0x10;
    if (count > 0)
    {
        MemoryAccessor<void> accessor = app->getMemory<void>(pixels);
        x86::reg16* pixel = static_cast<x86::reg16*>(&accessor);
        for (x86::sreg32 i = 0; i < count; ++i)
        {
            const x86::reg32 rgb565 = pixel[i];
            x86::reg32 argb1555 = ((rgb565 >> 11 & 0x1f) << 10) | ((rgb565 >> 6 & 0x1f) << 5) | (rgb565 & 0x1f);
            if (argb1555)
                argb1555 |= 0x8000;
            pixel[i] = x86::reg16(argb1555);
        }
        pixels += x86::reg32(count) * 2;
    }
    /* ebx, ecx, edx, esi, edi and ebp are saved and restored by the guest routine; eax ends past the last pixel */
    cpu.eax = pixels;
    cpu.esp += 4; /* ret */
}

void nfs2seaControllerDefaults(WinApplication* app, x86::CPU& cpu)
{
    NFS2_USE(cpu);
    /* the buttons of the joystick the game found (0 without one), as the start-up code stores them */
    if (!app->getMemory<x86::reg16>(0x510d06))
        return;
    /* player 1 controls, ten entries of four bytes: type (1 axis, 2 button, 4 key), number, then for an axis the
       direction. Steering on the left stick, then the buttons in the order of the controls menu:
       gas ZR (9), brake ZL (8), then X (2), A (0), B (1), Y (3), R (7) and L (6). */
    static const x86::reg32 s_controls[10] = {
        0x00680001, 0x0098ff01,
        0x00000902, 0x00000802, 0x00000202, 0x00000002, 0x00000102, 0x00000302, 0x00000702, 0x00000602,
    };
    for (int i = 0; i < 10; ++i)
        app->getMemory<x86::reg32>(0x510bdc + 4 * i) = s_controls[i];
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NFS2: default controls for player 1 set to the controller");
}

}
}
