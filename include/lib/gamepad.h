#ifndef LIB_GAMEPAD_H_
#define LIB_GAMEPAD_H_

#include <lib/winapp.h>
#include <SDL3/SDL.h>


namespace win32
{

/* address of the variable of the game that is set while the pause menu is open, 0 if unknown */
extern x86::reg32 g_pauseVariable;

enum InputType
{
    InputType_Keyboard,
    InputType_Mouse,
    InputType_Gamepad
};

class Input : public GenericResource
{
public:
    virtual x86::reg32 getButtonCount() const;
    virtual x86::reg32 getAxesCount() const;
    static void poll();
};

class Keyboard : public Input
{
};

struct MouseEvent
{
    x86::reg32  offset;
    x86::reg32  data;
    x86::reg32  timeStamp;
};

class Mouse : public Input
{
public:
    static void setView(float x, float y, float w, float h, x86::reg32 width, x86::reg32 height);
    static void moveTo(float x, float y);
    static void setButton(x86::reg32 button, bool down);
    static x86::reg32 getEvents(MouseEvent* events, x86::reg32 max, bool peek);
    static void clearEvents();
};

struct GamepadState
{
    x86::reg64  buttons;
    x86::sreg16 axes[10];
    x86::reg8   hats[10];
};

class Gamepad : public Input
{
public:
    Gamepad(x86::reg32 gamepadIndex);
    ~Gamepad();

    virtual x86::reg32 getButtonCount() const;
    virtual x86::reg32 getAxesCount() const;
    x86::reg32 getHatCount() const;

    static x86::reg32 getCount();
    /* true if the game reads the gamepad in every frame (race, assignment of the controls) */
    static bool isPolled();

    GamepadState getState() const;
    static void updateKeys();
    bool hasRumble() const;
    static void rumble(Uint16 low, Uint16 high, Uint32 duration);
private:
    SDL_Joystick*   m_joystick;
    SDL_Gamepad*    m_gamepad;      /* null for a wheel or a joystick */
};

}

#endif

