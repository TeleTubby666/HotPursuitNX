#include <winapi/dinput/idirectinputeffect.h>
#include <winapi/wrapper.h>


namespace win32 { namespace dinput
{

x86::reg32 IDirectInputEffect::s_iDirectInputEffectVtable = 0;

enum DirectInputEffectStatus
{
    DIEGES_PLAYING          = 0x00000001
};

struct DICONSTANTFORCE
{
    LONG lMagnitude;
};

struct DIRAMPFORCE
{
    LONG lStart;
    LONG lEnd;
};

struct DIPERIODIC
{
    DWORD dwMagnitude;
    LONG lOffset;
    DWORD dwPhase;
    DWORD dwPeriod;
};

DEFINE_GUID(IID_IDirectInputEffect,	0xE7E1F7C0,0x88D2,0x11D0,0x9A,0xD0,0x00,0xA0,0xC9,0xA0,0x6E,0x35);
DEFINE_GUID(GUID_ConstantForce,	0x13541C20,0x8E33,0x11D0,0x9A,0xD0,0x00,0xA0,0xC9,0xA0,0x6E,0x35);
DEFINE_GUID(GUID_RampForce,	0x13541C21,0x8E33,0x11D0,0x9A,0xD0,0x00,0xA0,0xC9,0xA0,0x6E,0x35);
DEFINE_GUID(GUID_Square,	0x13541C22,0x8E33,0x11D0,0x9A,0xD0,0x00,0xA0,0xC9,0xA0,0x6E,0x35);
DEFINE_GUID(GUID_Sine,	0x13541C23,0x8E33,0x11D0,0x9A,0xD0,0x00,0xA0,0xC9,0xA0,0x6E,0x35);
DEFINE_GUID(GUID_Triangle,	0x13541C24,0x8E33,0x11D0,0x9A,0xD0,0x00,0xA0,0xC9,0xA0,0x6E,0x35);
DEFINE_GUID(GUID_SawtoothUp,	0x13541C25,0x8E33,0x11D0,0x9A,0xD0,0x00,0xA0,0xC9,0xA0,0x6E,0x35);
DEFINE_GUID(GUID_SawtoothDown,	0x13541C26,0x8E33,0x11D0,0x9A,0xD0,0x00,0xA0,0xC9,0xA0,0x6E,0x35);
DEFINE_GUID(GUID_Spring,	0x13541C27,0x8E33,0x11D0,0x9A,0xD0,0x00,0xA0,0xC9,0xA0,0x6E,0x35);
DEFINE_GUID(GUID_Damper,	0x13541C28,0x8E33,0x11D0,0x9A,0xD0,0x00,0xA0,0xC9,0xA0,0x6E,0x35);
DEFINE_GUID(GUID_Inertia,	0x13541C29,0x8E33,0x11D0,0x9A,0xD0,0x00,0xA0,0xC9,0xA0,0x6E,0x35);
DEFINE_GUID(GUID_Friction,	0x13541C2A,0x8E33,0x11D0,0x9A,0xD0,0x00,0xA0,0xC9,0xA0,0x6E,0x35);

IDirectInputEffect::IDirectInputEffect(Force* force)
    :   IUnknown(IID_IDirectInputEffect)
{
    m_vtable = s_iDirectInputEffectVtable;
    m_resource = force;
}

Force* IDirectInputEffect::createForce(REFGUID rguid)
{
    if (*rguid == GUID_ConstantForce)
    {
        return new Force(ForceType_Constant);
    }
    else if (*rguid == GUID_RampForce)
    {
        return new Force(ForceType_Ramp);
    }
    else if (*rguid == GUID_Sine)
    {
        return new Force(ForceType_Sine);
    }
    else if (*rguid == GUID_Square || *rguid == GUID_Triangle
          || *rguid == GUID_SawtoothUp || *rguid == GUID_SawtoothDown)
    {
        return new Force(ForceType_Periodic);
    }
    else if (*rguid == GUID_Spring || *rguid == GUID_Damper || *rguid == GUID_Inertia || *rguid == GUID_Friction)
    {
        return new Force(ForceType_Condition);
    }
    return nullptr;
}

void IDirectInputEffect::setForceParameters(WinApplication* app, Force* force, LPCDIEFFECT peff, DWORD dwFlags)
{
    ForceParameters parameters = force->getParameters();
    if (dwFlags & DIEP_DURATION)
    {
        /* microseconds, 0xffffffff is endless */
        parameters.duration = peff->dwDuration == 0xffffffff ? 0 : peff->dwDuration / 1000;
    }
    if (dwFlags & DIEP_GAIN)
    {
        parameters.gain = peff->dwGain;
    }
    if ((dwFlags & DIEP_TYPESPECIFICPARAMS) && peff->lpvTypeSpecificParams)
    {
        switch (force->getType())
        {
        case ForceType_Constant:
            {
                NFS2_ASSERT(peff->cbTypeSpecificParams == sizeof(DICONSTANTFORCE));
                DICONSTANTFORCE constant = app->getMemory<DICONSTANTFORCE>(peff->lpvTypeSpecificParams);
                parameters.start = constant.lMagnitude;
            }
            break;
        case ForceType_Ramp:
            {
                NFS2_ASSERT(peff->cbTypeSpecificParams == sizeof(DIRAMPFORCE));
                DIRAMPFORCE ramp = app->getMemory<DIRAMPFORCE>(peff->lpvTypeSpecificParams);
                parameters.start = ramp.lStart;
                parameters.end = ramp.lEnd;
            }
            break;
        case ForceType_Periodic:
        case ForceType_Sine:
            {
                NFS2_ASSERT(peff->cbTypeSpecificParams == sizeof(DIPERIODIC));
                DIPERIODIC periodic = app->getMemory<DIPERIODIC>(peff->lpvTypeSpecificParams);
                parameters.start = periodic.dwMagnitude;
                parameters.period = periodic.dwPeriod / 1000;
            }
            break;
        case ForceType_Condition:
            break;
        }
    }
    force->setParameters(parameters);
}

ULONG IDirectInputEffect::ReleaseEffect(WinApplication* app, x86::CPU& cpu)
{
    Force* force = dynamic_cast<Force*>(m_resource);
    ULONG result = Release(app, cpu);
    if (!result)
        app->freeResource(force->getResourceIndex());
    return result;
}

HRESULT IDirectInputEffect::Initialize(WinApplication* app, x86::CPU& cpu,
                                       HINSTANCE hinst, DWORD dwVersion, REFGUID rguid)
{
    NFS2_USE(app);
    NFS2_USE(cpu);
    NFS2_USE(hinst);
    NFS2_USE(dwVersion);
    NFS2_USE(rguid);
    NFS2_ASSERT(false);
    return 1;
}

HRESULT IDirectInputEffect::GetEffectGuid(WinApplication* app, x86::CPU& cpu,
                                          LPGUID pguid)
{
    NFS2_USE(app);
    NFS2_USE(cpu);
    NFS2_USE(pguid);
    NFS2_ASSERT(false);
    return 1;
}

HRESULT IDirectInputEffect::GetParameters(WinApplication* app, x86::CPU& cpu,
                                          LPDIEFFECT peff, DWORD dwFlags)
{
    NFS2_USE(app);
    NFS2_USE(cpu);
    NFS2_USE(peff);
    NFS2_USE(dwFlags);
    NFS2_ASSERT(false);
    return 1;
}

HRESULT IDirectInputEffect::SetParameters(WinApplication* app, x86::CPU& cpu,
                                          LPCDIEFFECT peff, DWORD dwFlags)
{
    NFS2_USE(cpu);
    Force* force = dynamic_cast<Force*>(m_resource);
    setForceParameters(app, force, peff, dwFlags);
    if (dwFlags & DIEP_START)
        force->start(1);
    return 0;
}

HRESULT IDirectInputEffect::Start(WinApplication* app, x86::CPU& cpu,
                                  DWORD dwIterations, DWORD dwFlags)
{
    NFS2_USE(app);
    NFS2_USE(cpu);
    /* DIES_SOLO would turn off the engine after a crash */
    NFS2_USE(dwFlags);
    dynamic_cast<Force*>(m_resource)->start(dwIterations);
    return 0;
}

HRESULT IDirectInputEffect::Stop(WinApplication* app, x86::CPU& cpu)
{
    NFS2_USE(app);
    NFS2_USE(cpu);
    dynamic_cast<Force*>(m_resource)->stop();
    return 0;
}

HRESULT IDirectInputEffect::GetEffectStatus(WinApplication* app, x86::CPU& cpu,
                                            LPDWORD pdwFlags)
{
    NFS2_USE(app);
    NFS2_USE(cpu);
    *pdwFlags = dynamic_cast<Force*>(m_resource)->isPlaying() ? DIEGES_PLAYING : 0;
    return 0;
}

HRESULT IDirectInputEffect::Download(WinApplication* app, x86::CPU& cpu)
{
    NFS2_USE(app);
    NFS2_USE(cpu);
    return 0;
}

HRESULT IDirectInputEffect::Unload(WinApplication* app, x86::CPU& cpu)
{
    NFS2_USE(app);
    NFS2_USE(cpu);
    dynamic_cast<Force*>(m_resource)->stop();
    return 0;
}

HRESULT IDirectInputEffect::Escape(WinApplication* app, x86::CPU& cpu,
                                   LPDIEFFESCAPE pesc)
{
    NFS2_USE(app);
    NFS2_USE(cpu);
    NFS2_USE(pesc);
    NFS2_ASSERT(false);
    return 1;
}

x86::reg32 IDirectInputEffect::init(WinApplication *app, x86::reg32 memblockIndex, x86::reg8* memBlock)
{
    x86::reg32* vtable = reinterpret_cast<x86::reg32*>(memBlock);
    app->registerMethod(0x40008a, {"ReleaseEffect", &Wrapper<decltype(&IDirectInputEffect::ReleaseEffect), &IDirectInputEffect::ReleaseEffect>::stdcall});
    app->registerMethod(0x40008b, {"Initialize", &Wrapper<decltype(&IDirectInputEffect::Initialize), &IDirectInputEffect::Initialize>::stdcall});
    app->registerMethod(0x40008c, {"GetEffectGuid", &Wrapper<decltype(&IDirectInputEffect::GetEffectGuid), &IDirectInputEffect::GetEffectGuid>::stdcall});
    app->registerMethod(0x40008d, {"GetParameters", &Wrapper<decltype(&IDirectInputEffect::GetParameters), &IDirectInputEffect::GetParameters>::stdcall});
    app->registerMethod(0x40008e, {"SetParameters", &Wrapper<decltype(&IDirectInputEffect::SetParameters), &IDirectInputEffect::SetParameters>::stdcall});
    app->registerMethod(0x40008f, {"Start", &Wrapper<decltype(&IDirectInputEffect::Start), &IDirectInputEffect::Start>::stdcall});
    app->registerMethod(0x400090, {"Stop", &Wrapper<decltype(&IDirectInputEffect::Stop), &IDirectInputEffect::Stop>::stdcall});
    app->registerMethod(0x400091, {"GetEffectStatus", &Wrapper<decltype(&IDirectInputEffect::GetEffectStatus), &IDirectInputEffect::GetEffectStatus>::stdcall});
    app->registerMethod(0x400092, {"Download", &Wrapper<decltype(&IDirectInputEffect::Download), &IDirectInputEffect::Download>::stdcall});
    app->registerMethod(0x400093, {"Unload", &Wrapper<decltype(&IDirectInputEffect::Unload), &IDirectInputEffect::Unload>::stdcall});
    app->registerMethod(0x400094, {"Escape", &Wrapper<decltype(&IDirectInputEffect::Escape), &IDirectInputEffect::Escape>::stdcall});

    s_iDirectInputEffectVtable = memblockIndex;
    vtable[0] = 0x400000;    // IUnknown_QueryInterface
    vtable[1] = 0x400001;    // IUnknown_AddRef
    vtable[2] = 0x40008a;    // IDirectInputEffect_ReleaseEffect
    vtable[3] = 0x40008b;    // IDirectInputEffect_Initialize
    vtable[4] = 0x40008c;    // IDirectInputEffect_GetEffectGuid
    vtable[5] = 0x40008d;    // IDirectInputEffect_GetParameters
    vtable[6] = 0x40008e;    // IDirectInputEffect_SetParameters
    vtable[7] = 0x40008f;    // IDirectInputEffect_Start
    vtable[8] = 0x400090;    // IDirectInputEffect_Stop
    vtable[9] = 0x400091;    // IDirectInputEffect_GetEffectStatus
    vtable[10] = 0x400092;    // IDirectInputEffect_Download
    vtable[11] = 0x400093;    // IDirectInputEffect_Unload
    vtable[12] = 0x400094;    // IDirectInputEffect_Escape
    return 13 * sizeof(x86::reg32);
}

}}
