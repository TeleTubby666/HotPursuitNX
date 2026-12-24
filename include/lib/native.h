#ifndef NFS2_LIB_NATIVE_H_
#define NFS2_LIB_NATIVE_H_
#include <x86.h>
#include <atomic>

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

/* runs when NFS II SE 3Dfx 0x4090b0 returns. That routine sets the default controls (the "Standard" button of the
   controls menu, and a missing config.dat): keyboard keys for player 1 as well. With a controller, player 1 gets
   controller defaults instead. Does not do the ret. */
void nfs2seaControllerDefaults(WinApplication* app, x86::CPU& cpu);

/* NFS II SE 3Dfx menus look at the joystick only every 30 or 40 timer ticks (about a quarter of a second, the key
   repeat of the menus), and take what is held at that moment: a short press in between was lost. Set by the
   NFS II SE 3Dfx main; then the DirectInput joystick calls nfs2seaJoystickPress at every new press, which lets the
   menu look at the joystick right away. */
extern bool g_nfs2seaMenuInput;
void nfs2seaJoystickPress(WinApplication* app);

/* set by the window's event handling at every new controller press (a button, the D-pad, a new direction of the
   left stick). The dialogs (yes/no) read the joystick only when they look at it, so the DirectInput side never sees
   a press in between: nfs2seaMenuPoll runs when 0x405a20 returns, which every menu loop calls before it decides
   whether to look at the joystick, and lets it look right away. */
extern std::atomic<bool> g_nfs2seaPadPressed;
void nfs2seaMenuPoll(WinApplication* app, x86::CPU& cpu);

}
}

#endif
