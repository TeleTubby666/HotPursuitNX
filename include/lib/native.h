#ifndef NFS2_LIB_NATIVE_H_
#define NFS2_LIB_NATIVE_H_
#include <x86.h>

namespace win32
{
class WinApplication;

/* host implementations of guest functions that are hot and slow when translated (see NATIVE_FUNCTIONS in the
   disassemble_*.py scripts). Each one leaves the registers as the guest code would and does the final ret. */
namespace native
{

/* Watcom memmove (NFS II SE 0x48347c): eax = source, edx = destination, ebx = byte count */
void watcomMemmove(WinApplication* app, x86::CPU& cpu);

/* NFS II SE 3Dfx 0x426960: turns a 16 bit picture (header: width at +4, height at +6, pixels from +0x10) from
   RGB 565 into ARGB 1555 in place, black transparent. The menus run it on 300 tiles of 32x32 for every full-screen
   picture they hand to Glide, often several per frame. */
void nfs2seaTileTo1555(WinApplication* app, x86::CPU& cpu);

}
}

#endif
