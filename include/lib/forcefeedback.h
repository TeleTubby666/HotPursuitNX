#ifndef LIB_FORCEFEEDBACK_H_
#define LIB_FORCEFEEDBACK_H_

#include <lib/winapp.h>


namespace win32
{

enum ForceType
{
    ForceType_Constant,
    ForceType_Ramp,
    ForceType_Periodic,
    ForceType_Sine,         /* the engine of NFS III, NFS II SE has none */
    ForceType_Condition
};

struct ForceParameters
{
    x86::reg32  gain;           /* 0 to 10000 */
    x86::reg32  duration;       /* ms, 0 if endless */
    x86::sreg32 start;          /* -10000 to 10000 */
    x86::sreg32 end;
    x86::reg32  period;         /* ms */
};

/* Force feedback effect of a game, played by the rumble motors of the gamepad. */
class Force : public GenericResource
{
public:
    Force(ForceType type);
    ~Force();

    ForceType getType() const { return m_type; }
    ForceParameters getParameters() const;
    void setParameters(const ForceParameters& parameters);
    void start(x86::reg32 iterations);
    void stop();
    bool isPlaying() const;

    static void stopAll();
    static void setPaused(bool paused);
    static void setEnabled(bool enabled);
    static void setGain(x86::reg32 gain);
    static void update();
private:
    float getLevel(Uint64 now) const;
private:
    const ForceType     m_type;
    ForceParameters     m_parameters;
    bool                m_playing;
    Uint64              m_startTime;
    Uint64              m_endTime;
};

}

#endif
