#ifndef DINPUT_IDIRECTINPUTEFFECT_H_
#define DINPUT_IDIRECTINPUTEFFECT_H_

#include <winapi/com.h>
#include <lib/forcefeedback.h>

namespace win32 { namespace dinput
{

struct DIENVELOPE
{
    DWORD dwSize;
    DWORD dwAttackLevel;
    DWORD dwAttackTime;
    DWORD dwFadeLevel;
    DWORD dwFadeTime;
};

struct DIEFFECT
{
    DWORD               dwSize;
    DWORD               dwFlags;
    DWORD               dwDuration;
    DWORD               dwSamplePeriod;
    DWORD               dwGain;
    DWORD               dwTriggerButton;
    DWORD               dwTriggerRepeatInterval;
    DWORD               cAxes;
    Packed<DWORD>       rgdwAxes;
    Packed<LONG>        rglDirection;
    Packed<DIENVELOPE>  lpEnvelope;
    DWORD               cbTypeSpecificParams;
    Packed<void>        lpvTypeSpecificParams;
    DWORD               dwStartDelay;
};
typedef DIEFFECT*       LPDIEFFECT;
typedef const DIEFFECT* LPCDIEFFECT;

enum DirectInputEffectParameters
{
    DIEP_DURATION           = 0x00000001,
    DIEP_GAIN               = 0x00000004,
    DIEP_TYPESPECIFICPARAMS = 0x00000100,
    DIEP_ALLPARAMS          = 0x000001ff,
    DIEP_START              = 0x20000000
};

class IDirectInputEffect : public com::IUnknown
{
public:
    IDirectInputEffect(Force* force);

    static x86::reg32 init(WinApplication* app, x86::reg32 memblockIndex, x86::reg8* memBlock);
    /* returns null for an unknown effect */
    static Force* createForce(REFGUID rguid);
    static void setForceParameters(WinApplication* app, Force* force, LPCDIEFFECT peff, DWORD dwFlags);

private:
    struct DIEFFESCAPE;
    typedef DIEFFESCAPE* LPDIEFFESCAPE;

    ULONG   ReleaseEffect(WinApplication* app, x86::CPU& cpu);
    HRESULT Initialize(WinApplication* app, x86::CPU& cpu,
                       HINSTANCE hinst, DWORD dwVersion, REFGUID rguid);
    HRESULT GetEffectGuid(WinApplication* app, x86::CPU& cpu,
                          LPGUID pguid);
    HRESULT GetParameters(WinApplication* app, x86::CPU& cpu,
                          LPDIEFFECT peff, DWORD dwFlags);
    HRESULT SetParameters(WinApplication* app, x86::CPU& cpu,
                          LPCDIEFFECT peff, DWORD dwFlags);
    HRESULT Start(WinApplication* app, x86::CPU& cpu,
                  DWORD dwIterations, DWORD dwFlags);
    HRESULT Stop(WinApplication* app, x86::CPU& cpu);
    HRESULT GetEffectStatus(WinApplication* app, x86::CPU& cpu,
                            LPDWORD pdwFlags);
    HRESULT Download(WinApplication* app, x86::CPU& cpu);
    HRESULT Unload(WinApplication* app, x86::CPU& cpu);
    HRESULT Escape(WinApplication* app, x86::CPU& cpu,
                   LPDIEFFESCAPE pesc);

private:
    static x86::reg32 s_iDirectInputEffectVtable;
};

}}

#endif /*!DINPUT_IDIRECTINPUTEFFECT_H_*/
