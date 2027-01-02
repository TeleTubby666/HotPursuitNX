#include <lib/forcefeedback.h>
#include <lib/gamepad.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>


namespace win32
{

static SDL_Mutex* s_forceMutex = SDL_CreateMutex();
static std::vector<Force*> s_forces;
static bool s_paused = false;
static bool s_enabled = true;
static float s_gain = 1.f;
static float s_level = 0.f;
static float s_engine = 0.f;
static Uint64 s_lastRumble = 0;

Force::Force(ForceType type)
    :   m_type(type)
    ,   m_parameters()
    ,   m_playing(false)
    ,   m_startTime(0)
    ,   m_endTime(0)
{
    m_parameters.gain = 10000;
    SDL_LockMutex(s_forceMutex);
    s_forces.push_back(this);
    SDL_UnlockMutex(s_forceMutex);
}

Force::~Force()
{
    SDL_LockMutex(s_forceMutex);
    s_forces.erase(std::find(s_forces.begin(), s_forces.end(), this));
    SDL_UnlockMutex(s_forceMutex);
}

ForceParameters Force::getParameters() const
{
    SDL_LockMutex(s_forceMutex);
    ForceParameters result = m_parameters;
    SDL_UnlockMutex(s_forceMutex);
    return result;
}

void Force::setParameters(const ForceParameters& parameters)
{
    SDL_LockMutex(s_forceMutex);
    m_parameters = parameters;
    /* a new duration also counts for an effect that is already playing */
    if (m_playing && m_parameters.duration)
        m_endTime = m_startTime + m_parameters.duration;
    SDL_UnlockMutex(s_forceMutex);
}

void Force::start(x86::reg32 iterations)
{
    SDL_LockMutex(s_forceMutex);
    m_playing = true;
    m_startTime = SDL_GetTicks();
    m_endTime = 0;
    if (m_parameters.duration && iterations != 0xffffffff)
        m_endTime = m_startTime + Uint64(m_parameters.duration) * std::max<x86::reg32>(iterations, 1);
    SDL_UnlockMutex(s_forceMutex);
}

void Force::stop()
{
    SDL_LockMutex(s_forceMutex);
    m_playing = false;
    SDL_UnlockMutex(s_forceMutex);
}

bool Force::isPlaying() const
{
    SDL_LockMutex(s_forceMutex);
    bool result = m_playing && (!m_endTime || SDL_GetTicks() < m_endTime);
    SDL_UnlockMutex(s_forceMutex);
    return result;
}

void Force::stopAll()
{
    SDL_LockMutex(s_forceMutex);
    for (std::vector<Force*>::iterator it = s_forces.begin(); it != s_forces.end(); ++it)
        (*it)->m_playing = false;
    SDL_UnlockMutex(s_forceMutex);
}

void Force::setPaused(bool paused)
{
    SDL_LockMutex(s_forceMutex);
    s_paused = paused;
    SDL_UnlockMutex(s_forceMutex);
}

void Force::setEnabled(bool enabled)
{
    SDL_LockMutex(s_forceMutex);
    s_enabled = enabled;
    SDL_UnlockMutex(s_forceMutex);
}

void Force::setGain(x86::reg32 gain)
{
    SDL_LockMutex(s_forceMutex);
    s_gain = float(std::min<x86::reg32>(gain, 10000)) / 10000.f;
    SDL_UnlockMutex(s_forceMutex);
}

float Force::getLevel(Uint64 now) const
{
    float level = std::abs(float(m_parameters.start));
    switch (m_type)
    {
    case ForceType_Constant:
        break;
    case ForceType_Ramp:
        if (m_endTime > m_startTime)
            level += (std::abs(float(m_parameters.end)) - level) * float(now - m_startTime) / float(m_endTime - m_startTime);
        break;
    case ForceType_Periodic:
    case ForceType_Sine:
        if (m_parameters.period > 20)
        {
            /* The games shorten the period with the revs of the engine (100 ms to 33 ms).
             * The motors have no frequency, they get stronger instead. */
            float revs = (100.f - float(m_parameters.period)) / 67.f;
            level *= 0.36f + 0.6f * std::min(std::max(revs, 0.f), 1.f);
        }
        break;
    case ForceType_Condition:
        /* resistance of a steering wheel */
        return 0.f;
    }
    return std::min(level / 10000.f * float(m_parameters.gain) / 10000.f, 1.f);
}

void Force::update()
{
    SDL_LockMutex(s_forceMutex);
    Uint64 now = SDL_GetTicks();
    float level = 0.f;
    float engine = 0.f;
    for (std::vector<Force*>::iterator it = s_forces.begin(); it != s_forces.end(); ++it)
    {
        if ((*it)->m_endTime && now >= (*it)->m_endTime)
            (*it)->m_playing = false;
        if ((*it)->m_playing && !s_paused && s_enabled)
        {
            float& result = (*it)->m_type == ForceType_Sine ? engine : level;
            result = std::max(result, (*it)->getLevel(now));
        }
    }
    level *= s_gain;
    engine *= s_gain;
    bool changed = std::abs(level - s_level) > 0.03f || (level == 0.f) != (s_level == 0.f)
                || std::abs(engine - s_engine) > 0.03f || (engine == 0.f) != (s_engine == 0.f);
    bool active = level > 0.f || engine > 0.f;
    if (changed || (active && now - s_lastRumble >= 150))
    {
        s_level = level;
        s_engine = engine;
        s_lastRumble = now;
        /* most forces are a few percent of the maximum, too weak for the motors */
        float strength = std::sqrt(level) * 65535.f;
        /* The engine never stops. It is only a light hum of the small motor,
         * so that the road and the crashes stand out. */
        float hum = std::sqrt(engine) * 0.35f * 65535.f;
        Gamepad::rumble(Uint16(strength), Uint16(std::max(strength, hum)), active ? 250 : 0);
    }
    SDL_UnlockMutex(s_forceMutex);
}

}
