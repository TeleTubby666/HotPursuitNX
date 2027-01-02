#include <lib/gamepad.h>
#include <lib/forcefeedback.h>
#include <SDL3/SDL.h>
#include <cstring>
#include <deque>


namespace win32
{

x86::reg32 g_pauseVariable = 0;
x86::reg32 g_menuTimeVariable = 0;
x86::reg32 g_menuCursorVariable = 0;
std::atomic<bool> g_readingRace(false);

static x86::reg32 s_kbPoll = 3;
static bool s_polled = false;

/* the same order for every gamepad, as in XInput */
static const SDL_GamepadAxis s_gamepadAxes[] =
{
    SDL_GAMEPAD_AXIS_LEFTX,
    SDL_GAMEPAD_AXIS_LEFTY,
    SDL_GAMEPAD_AXIS_RIGHTX,
    SDL_GAMEPAD_AXIS_RIGHTY,
    SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
    SDL_GAMEPAD_AXIS_RIGHT_TRIGGER
};
static const SDL_GamepadButton s_gamepadButtons[] =
{
    SDL_GAMEPAD_BUTTON_SOUTH,
    SDL_GAMEPAD_BUTTON_EAST,
    SDL_GAMEPAD_BUTTON_WEST,
    SDL_GAMEPAD_BUTTON_NORTH,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
    SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
    SDL_GAMEPAD_BUTTON_BACK,
    SDL_GAMEPAD_BUTTON_START,
    SDL_GAMEPAD_BUTTON_LEFT_STICK,
    SDL_GAMEPAD_BUTTON_RIGHT_STICK,
    SDL_GAMEPAD_BUTTON_GUIDE
};

static GamepadState s_state;
static Gamepad* s_gp1;

/* B and Back are Escape in the menus */
static const x86::reg64 s_escapeButtons = (1 << 1) | (1 << 6);
static const x86::reg64 s_startButton = 1 << 7;
static const Uint64 s_menuTimeout = 200;
static GamepadState s_menuState;
static x86::reg8 s_menuDirections;
static Uint64 s_menuTime = 0;
static std::atomic<bool> s_startPressed(false);

/* NFS III waits for a new assignment: what was held before is hidden until it is released */
static GamepadState s_hidden;
static bool s_assigning = false;

struct MouseAction
{
    bool        motion;
    x86::reg32  x;
    x86::reg32  y;
    x86::reg32  button;
    bool        down;
    x86::reg32  timeStamp;
};

static const x86::reg32 DIMOFS_X = 0;
static const x86::reg32 DIMOFS_Y = 4;
static const x86::reg32 DIMOFS_BUTTON0 = 12;
static const x86::reg32 s_toCorner = x86::reg32(-0x4000);
static const x86::reg32 s_maxMouseActions = 64;

static SDL_Mutex* s_mouseMutex = SDL_CreateMutex();
static std::deque<MouseAction> s_mouseActions;
static float s_viewX = 0.f;
static float s_viewY = 0.f;
static float s_viewW = 1.f;
static float s_viewH = 1.f;
static x86::reg32 s_viewWidth = 640;
static x86::reg32 s_viewHeight = 480;

void Input::poll()
{
    s_polled = s_kbPoll != 0;
    s_kbPoll = 3;
    SDL_UpdateJoysticks();
}

/* the buttons, the left stick and the D-pad are keys in the menus */
static GamepadState getHeld(const GamepadState& state)
{
    GamepadState result = state;
    for (x86::reg32 axis = 0; axis < SDL_arraysize(result.axes); ++axis)
        result.axes[axis] = axis < 2 && (state.axes[axis] < -0x2000 || state.axes[axis] > 0x2000);
    return result;
}

static void hideHeld(GamepadState& state)
{
    GamepadState held = getHeld(state);
    s_hidden.buttons &= held.buttons;
    state.buttons &= ~s_hidden.buttons;
    s_hidden.hats[0] &= held.hats[0];
    state.hats[0] &= ~s_hidden.hats[0];
    for (x86::reg32 axis = 0; axis < 2; ++axis)
    {
        s_hidden.axes[axis] &= held.axes[axis];
        if (s_hidden.axes[axis])
            state.axes[axis] = 0;
    }
}

static void pushHat(x86::reg8 hat)
{
    if (hat != s_state.hats[0])
    {
        SDL_Event event;
        event.type = SDL_EVENT_JOYSTICK_HAT_MOTION;
        event.jhat.which = 0;
        event.jhat.hat = 0;
        event.jhat.value = hat;
        SDL_PushEvent(&event);
    }
}

static void pushEscape(bool down)
{
    SDL_Event event;
    event.type = down ? SDL_EVENT_JOYSTICK_BUTTON_DOWN : SDL_EVENT_JOYSTICK_BUTTON_UP;
    event.jbutton.which = 0;
    event.jbutton.button = 6;
    event.jbutton.down = down;
    SDL_PushEvent(&event);
}

void Gamepad::updateRace(GamepadState& state, bool paused)
{
    if (!s_gp1 || !s_gp1->m_gamepad)
        return;
    if ((state.buttons & s_startButton) && !s_startPressed.exchange(true))
        pushEscape(true);
    /* the pause menu takes any button for Enter */
    if (paused)
        state.buttons &= ~s_startButton;
}

void Gamepad::updateKeys()
{
    if (s_gp1)
    {
        Force::update();
        SDL_UpdateJoysticks();
        if (s_startPressed && !(s_gp1->getState().buttons & s_startButton))
        {
            s_startPressed = false;
            pushEscape(false);
        }
        if (s_kbPoll == 0 && !isInMenu())
        {
            GamepadState state = s_gp1->getState();
            if (s_startPressed)
                state.buttons &= ~s_startButton;
            /* the new assignment must not move the menu */
            if (s_assigning)
                s_hidden = getHeld(state);
            s_assigning = false;
            hideHeld(state);
            SDL_Event event;
            for (x86::reg32 axis = 0; axis < 10; ++axis)
            {
                if (state.axes[axis] != s_state.axes[axis])
                {
                    event.type = SDL_EVENT_JOYSTICK_AXIS_MOTION;
                    event.jaxis.which = 0;
                    event.jaxis.axis = axis;
                    event.jaxis.value = state.axes[axis];
                    SDL_PushEvent(&event);
                }
            }
            for (x86::reg32 button = 0; button < 64; ++button)
            {
                x86::reg64 bMask = 1ll << button;
                if ((s_state.buttons & bMask) != (state.buttons & bMask))
                {
                    event.type = state.buttons & bMask ? SDL_EVENT_JOYSTICK_BUTTON_DOWN : SDL_EVENT_JOYSTICK_BUTTON_UP;
                    event.jbutton.which = 0;
                    event.jbutton.button = button;
                    event.jbutton.down = !!(state.buttons & bMask);
                    SDL_PushEvent(&event);
                }
            }
            pushHat(state.hats[0]);
            s_state = state;
        }
        else
        {
            SDL_Event event;
            for (x86::reg32 button = 0; button < 64; ++button)
            {
                x86::reg64 bMask = 1ll << button;
                if ((s_state.buttons & bMask))
                {
                    event.type = SDL_EVENT_JOYSTICK_BUTTON_UP;
                    event.jbutton.which = 0;
                    event.jbutton.button = button;
                    event.jbutton.down = false;
                    SDL_PushEvent(&event);
                }
            }
            /* a held direction stays pressed, the menus of NFS II SE poll now and then */
            x86::reg8 hat = isInMenu() ? 0 : s_state.hats[0] & s_gp1->getState().hats[0];
            pushHat(hat);
            memset(&s_state, 0, sizeof(s_state));
            s_state.hats[0] = hat;
            if (s_kbPoll)
                s_kbPoll--;
        }
    }
}

static x86::reg8 getDirections(const GamepadState& state, x86::reg8 held)
{
    x86::reg8 result = state.hats[0];
    if (state.axes[0] < (held & SDL_HAT_LEFT ? -0x2000 : -0x4000))
        result |= SDL_HAT_LEFT;
    if (state.axes[0] > (held & SDL_HAT_RIGHT ? 0x2000 : 0x4000))
        result |= SDL_HAT_RIGHT;
    if (state.axes[1] < (held & SDL_HAT_UP ? -0x2000 : -0x4000))
        result |= SDL_HAT_UP;
    if (state.axes[1] > (held & SDL_HAT_DOWN ? 0x2000 : 0x4000))
        result |= SDL_HAT_DOWN;
    return result;
}

bool Gamepad::isInMenu()
{
    return s_menuTime && SDL_GetTicks() - s_menuTime < s_menuTimeout;
}

bool Gamepad::updateMenu()
{
    Uint64 now = SDL_GetTicks();
    if (!s_gp1 || now - s_menuTime < 4)
        return false;
    SDL_UpdateJoysticks();
    GamepadState state = s_gp1->getState();
    x86::reg8 directions = getDirections(state, s_menuDirections);
    bool pressed = false;
    if (isInMenu())
    {
        x86::reg64 changed = state.buttons ^ s_menuState.buttons;
        pressed = (directions & ~s_menuDirections) || (state.buttons & changed & ~s_escapeButtons);
        for (x86::reg32 button = 0; button < 64; ++button)
        {
            x86::reg64 bMask = x86::reg64(1) << button;
            if (changed & s_escapeButtons & bMask)
            {
                SDL_Event event;
                event.type = state.buttons & bMask ? SDL_EVENT_JOYSTICK_BUTTON_DOWN : SDL_EVENT_JOYSTICK_BUTTON_UP;
                event.jbutton.which = 0;
                event.jbutton.button = button;
                event.jbutton.down = !!(state.buttons & bMask);
                SDL_PushEvent(&event);
            }
        }
    }
    s_menuState = state;
    s_menuDirections = directions;
    s_menuTime = now;
    return pressed;
}

static void pushMouseAction(const MouseAction& action)
{
    if (s_mouseActions.size() >= s_maxMouseActions)
        s_mouseActions.pop_front();
    s_mouseActions.push_back(action);
}

static x86::reg32 toPixel(float position, float start, float size, x86::reg32 pixels)
{
    float pixel = (position - start) / size * float(pixels);
    if (!(pixel > 0.f))
        return 0;
    return pixel < float(pixels - 1) ? x86::reg32(pixel) : pixels - 1;
}

void Mouse::setView(float x, float y, float w, float h, x86::reg32 width, x86::reg32 height)
{
    if (w <= 0.f || h <= 0.f || !width || !height)
        return;
    SDL_LockMutex(s_mouseMutex);
    s_viewX = x;
    s_viewY = y;
    s_viewW = w;
    s_viewH = h;
    s_viewWidth = width;
    s_viewHeight = height;
    SDL_UnlockMutex(s_mouseMutex);
}

void Mouse::moveTo(float x, float y)
{
    SDL_LockMutex(s_mouseMutex);
    if (!s_mouseActions.empty() && s_mouseActions.back().motion)
        s_mouseActions.pop_back();
    MouseAction action;
    action.motion = true;
    action.x = toPixel(x, s_viewX, s_viewW, s_viewWidth);
    action.y = toPixel(y, s_viewY, s_viewH, s_viewHeight);
    action.button = 0;
    action.down = false;
    action.timeStamp = x86::reg32(SDL_GetTicks());
    pushMouseAction(action);
    SDL_UnlockMutex(s_mouseMutex);
}

void Mouse::setButton(x86::reg32 button, bool down)
{
    SDL_LockMutex(s_mouseMutex);
    MouseAction action;
    action.motion = false;
    action.x = 0;
    action.y = 0;
    action.button = button;
    action.down = down;
    action.timeStamp = x86::reg32(SDL_GetTicks());
    pushMouseAction(action);
    SDL_UnlockMutex(s_mouseMutex);
}

x86::reg32 Mouse::getEvents(MouseEvent* events, x86::reg32 max, bool peek)
{
    SDL_LockMutex(s_mouseMutex);
    x86::reg32 count = 0;
    std::deque<MouseAction>::iterator it = s_mouseActions.begin();
    for (; it != s_mouseActions.end(); ++it)
    {
        if (count + (it->motion ? 4 : 1) > max)
            break;
        if (it->motion)
        {
            /* The games add up relative movements and limit the result to the screen:
             * jump into the top left corner, then move to the position. */
            events[count++] = { DIMOFS_X, s_toCorner, it->timeStamp };
            events[count++] = { DIMOFS_Y, s_toCorner, it->timeStamp };
            events[count++] = { DIMOFS_X, it->x, it->timeStamp };
            events[count++] = { DIMOFS_Y, it->y, it->timeStamp };
        }
        else
        {
            events[count++] = { DIMOFS_BUTTON0 + it->button, it->down ? 0x80u : 0x00u, it->timeStamp };
        }
    }
    if (!peek)
        s_mouseActions.erase(s_mouseActions.begin(), it);
    SDL_UnlockMutex(s_mouseMutex);
    return count;
}

void Mouse::clearEvents()
{
    SDL_LockMutex(s_mouseMutex);
    s_mouseActions.clear();
    SDL_UnlockMutex(s_mouseMutex);
}

x86::reg32 Input::getButtonCount() const
{
    return 0;
}

x86::reg32 Input::getAxesCount() const
{
    return 0;
}

Gamepad::Gamepad(x86::reg32 gamepadIndex)
    :   m_joystick(nullptr)
    ,   m_gamepad(nullptr)
{
    int count = 0;
    SDL_JoystickID *ids = SDL_GetJoysticks(&count);
    if (ids && (int)gamepadIndex < count)
    {
        m_joystick = SDL_OpenJoystick(ids[gamepadIndex]);
        if (SDL_IsGamepad(ids[gamepadIndex]))
            m_gamepad = SDL_OpenGamepad(ids[gamepadIndex]);
    }
    SDL_free(ids);
    SDL_SetJoystickEventsEnabled(false);
    if (!s_gp1)
        s_gp1 = this;
}

Gamepad::~Gamepad()
{
    if (s_gp1)
        s_gp1 = nullptr;
    SDL_CloseGamepad(m_gamepad);
    SDL_CloseJoystick(m_joystick);
}

x86::reg32 Gamepad::getCount()
{
    int count = 0;
    SDL_JoystickID *ids = SDL_GetJoysticks(&count);
    SDL_free(ids);
    return (x86::reg32)count;
}

x86::reg32 Gamepad::getButtonCount() const
{
    if (m_gamepad)
        return SDL_arraysize(s_gamepadButtons);
    return SDL_GetNumJoystickButtons(m_joystick);
}

x86::reg32 Gamepad::getAxesCount() const
{
    if (m_gamepad)
        return SDL_arraysize(s_gamepadAxes);
    return SDL_GetNumJoystickAxes(m_joystick);
}

x86::reg32 Gamepad::getHatCount() const
{
    if (m_gamepad)
        return 1;
    return SDL_GetNumJoystickHats(m_joystick);
}

bool Gamepad::hasRumble() const
{
    return SDL_GetBooleanProperty(SDL_GetJoystickProperties(m_joystick), SDL_PROP_JOYSTICK_CAP_RUMBLE_BOOLEAN, false);
}

void Gamepad::rumble(Uint16 low, Uint16 high, Uint32 duration)
{
    if (s_gp1)
        SDL_RumbleJoystick(s_gp1->m_joystick, low, high, duration);
}

static bool isKnown(x86::reg32 gamepadIndex)
{
    int count = 0;
    SDL_JoystickID *ids = SDL_GetJoysticks(&count);
    bool result = ids && gamepadIndex < x86::reg32(count) && SDL_IsGamepad(ids[gamepadIndex]);
    SDL_free(ids);
    return result;
}

void Gamepad::setDefaultControls(WinApplication* app, x86::reg32 controls)
{
    /* type (1 axis, 2 button), then the number of the button or start, end and number of the axis */
    static const x86::reg32 s_controls[] =
    {
        0x00680001, /* steer left: left stick */
        0x0098ff01, /* steer right: left stick */
        0x0314ec01, /* gas: right trigger */
        0x0214ec01, /* brake: left trigger */
        0x00000302, /* look behind: Y */
        0x00000102, /* camera: B */
        0x00000002, /* handbrake: A */
        0x00000202, /* horn: X */
        0x00000502, /* shift up: right shoulder */
        0x00000402  /* shift down: left shoulder */
    };
    if (isKnown(0))
    {
        for (x86::reg32 i = 0; i < SDL_arraysize(s_controls); ++i)
            app->getMemory<x86::reg32>(controls + 4 * i) = s_controls[i];
    }
}

void Gamepad::setDefaultControlsNFS3(WinApplication* app, x86::reg32 controls, x86::reg32 player)
{
    /* as above, the number of an axis is in the upper byte, the player in the upper 4 bits */
    static const x86::reg32 s_controls[] =
    {
        0x0080ff01, /* steer right: left stick */
        0x007f0001, /* steer left: left stick */
        0x0500ff01, /* gas: right trigger */
        0x0200ff01, /* brake: left trigger */
        0x00000002, /* handbrake: A */
        0x00000502, /* shift up: right shoulder */
        0x00000402, /* shift down: left shoulder */
        0x00000302, /* camera: Y */
        0x00000802, /* horn: left stick */
        0x00000102, /* look behind: B */
        0x00000602, /* reset the car: Back */
        0x00000202, /* spike strips: X */
        0x00000902  /* lights: right stick */
    };
    if (isKnown(player))
    {
        for (x86::reg32 i = 0; i < SDL_arraysize(s_controls); ++i)
            app->getMemory<x86::reg32>(controls + 4 * i) = s_controls[i] | (player << 28);
    }
}

void Gamepad::startAssignment()
{
    if (s_gp1)
    {
        SDL_UpdateJoysticks();
        s_hidden = getHeld(s_gp1->getState());
        s_assigning = true;
    }
}

void Gamepad::updateAssignment(GamepadState& state)
{
    if (s_assigning)
        hideHeld(state);
}

bool Gamepad::isTrigger(x86::reg32 control)
{
    x86::reg32 axis = (control >> 24) & 0xf;
    return (axis == 2 || axis == 5) && isKnown(control >> 28);
}

static const char* getLabelName(SDL_GamepadButtonLabel label)
{
    switch (label)
    {
    case SDL_GAMEPAD_BUTTON_LABEL_A:        return "A";
    case SDL_GAMEPAD_BUTTON_LABEL_B:        return "B";
    case SDL_GAMEPAD_BUTTON_LABEL_X:        return "X";
    case SDL_GAMEPAD_BUTTON_LABEL_Y:        return "Y";
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS:    return "Cross";
    case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE:   return "Circle";
    case SDL_GAMEPAD_BUTTON_LABEL_SQUARE:   return "Square";
    case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "Triangle";
    default:                                return nullptr;
    }
}

const char* Gamepad::getButtonName(x86::reg32 control)
{
    /* the buttons in the order of the game: the D-pad follows after the first 11 */
    static const char* const s_names[] =
    {
        "A", "B", "X", "Y", "LB", "RB", "Back", "Start", "LS", "RS", "Guide",
        "D-Pad Up", "D-Pad Right", "D-Pad Down", "D-Pad Left"
    };
    x86::reg32 player = control >> 28;
    if (isTrigger(control))
        return ((control >> 24) & 0xf) == 2 ? "LT" : "RT";
    x86::reg32 button = (control >> 8) & 0xfffff;
    if (button >= SDL_arraysize(s_names) || !isKnown(player))
        return nullptr;
    if (button < 4)
    {
        int count = 0;
        SDL_JoystickID *ids = SDL_GetJoysticks(&count);
        const char* name = nullptr;
        if (ids && player < x86::reg32(count))
            name = getLabelName(SDL_GetGamepadButtonLabelForType(SDL_GetGamepadTypeForID(ids[player]), s_gamepadButtons[button]));
        SDL_free(ids);
        if (name)
            return name;
    }
    return s_names[button];
}

bool Gamepad::isPolled()
{
    return s_polled;
}

GamepadState Gamepad::getMenuState() const
{
    GamepadState result = this == s_gp1 ? s_menuState : getState();
    result.buttons &= ~s_escapeButtons;
    return result;
}

GamepadState Gamepad::getState() const
{
    GamepadState result;
    memset(&result, 0, sizeof(result));
    if (m_gamepad)
    {
        for (x86::reg32 button = 0; button < SDL_arraysize(s_gamepadButtons); ++button)
        {
            result.buttons |= (SDL_GetGamepadButton(m_gamepad, s_gamepadButtons[button]) ? 1 : 0) << button;
        }
        for (x86::reg32 axis = 0; axis < SDL_arraysize(s_gamepadAxes); ++axis)
        {
            x86::sreg32 value = SDL_GetGamepadAxis(m_gamepad, s_gamepadAxes[axis]);
            /* 0 to 32767, use the whole range like the other axes */
            if (s_gamepadAxes[axis] >= SDL_GAMEPAD_AXIS_LEFT_TRIGGER)
                value = value * 65535 / 32767 - 32768;
            result.axes[axis] = value;
        }
        if (SDL_GetGamepadButton(m_gamepad, SDL_GAMEPAD_BUTTON_DPAD_UP))
            result.hats[0] |= SDL_HAT_UP;
        if (SDL_GetGamepadButton(m_gamepad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT))
            result.hats[0] |= SDL_HAT_RIGHT;
        if (SDL_GetGamepadButton(m_gamepad, SDL_GAMEPAD_BUTTON_DPAD_DOWN))
            result.hats[0] |= SDL_HAT_DOWN;
        if (SDL_GetGamepadButton(m_gamepad, SDL_GAMEPAD_BUTTON_DPAD_LEFT))
            result.hats[0] |= SDL_HAT_LEFT;
        return result;
    }
    for (x86::reg32 button = 0; button < getButtonCount(); ++button)
    {
        result.buttons |= (SDL_GetJoystickButton(m_joystick, button) ? 1 : 0) << button;
    }
    for (x86::reg32 axis = 0; axis < getAxesCount(); ++axis)
    {
        result.axes[axis] = SDL_GetJoystickAxis(m_joystick, axis);
    }
    if (getHatCount() > 0)
    {
        result.hats[0] = SDL_GetJoystickHat(m_joystick, 0);
    }
    return result;
}


}

