#include <lib/native.h>
#include <lib/winapp.h>
#include <cstring>

namespace win32
{
namespace native
{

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

}
}
