#ifndef LIB_GAMEPAD_H_
#define LIB_GAMEPAD_H_

#include <lib/winapp.h>
#include <SDL3/SDL.h>


namespace win32
{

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

class Mouse : public Input
{
public:
    /* buffered data as DirectInput reports it */
    struct Event
    {
        x86::reg32 offset;  /* 0: x axis, 4: y axis, 12 + n: button n */
        x86::reg32 data;
        x86::reg32 timeStamp;
    };

    /* the part of the window (0..1) that shows the picture of the game, and the size of that picture */
    static void setView(float x, float y, float w, float h, x86::reg32 width, x86::reg32 height);
    /* the pointer of the desktop, as a position in the window (0..1) */
    static void moveTo(float x, float y);
    static void setButton(x86::reg32 button, bool down);

    static x86::reg32 takeEvents(Event* events, x86::reg32 count, bool peek);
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

    static x86::reg32 getCount();

    GamepadState getState() const;
    static void updateKeys();
private:
    SDL_Joystick* m_joystick;
};

}

#endif

