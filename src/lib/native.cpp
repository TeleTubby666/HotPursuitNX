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

}
}
