#ifndef glide2x_H_
#define glide2x_H_

#include <x86.h>
#include <winapi/types.h>

namespace win32
{

class WinApplication;
class Library;

}

namespace win32 { namespace glide2x
{

extern Library* s_glide2xRegistry;

/* NFS III: the driver of the Voodoo 2 only knows modes with 16 bits, add the same resolutions with 32 bits */
void addVideoModes(WinApplication* app, x86::reg32 modes, x86::reg32 resolutions);
/* color depth of a mode in the list of resolutions, the game itself always works with 16 bits */
x86::reg32 getVideoModeDepth(x86::reg32 mode);

}}

#endif
