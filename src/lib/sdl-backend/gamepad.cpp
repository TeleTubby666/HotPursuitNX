#include <lib/gamepad.h>
#include <SDL3/SDL.h>
#include <cstddef>
#include <cstring>
#include <deque>
#include <mutex>


namespace win32
{

static x86::reg32 s_kbPoll = 3;

static GamepadState s_state;
static Gamepad* s_gp1;

void Input::poll()
{
    s_kbPoll = 3;
    SDL_UpdateJoysticks();
}

void Gamepad::updateKeys()
{
    if (s_gp1)
    {
        SDL_UpdateJoysticks();
        if (s_kbPoll == 0)
        {
            GamepadState state = s_gp1->getState();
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
            memset(&s_state, 0, sizeof(s_state));
            s_kbPoll--;
        }
    }
}

/*
 * The games read relative mouse movements and add them up to the position of the cursor they draw, limited to
 * the screen. To keep that cursor under the pointer of the desktop, each movement is reported as a jump into
 * the top left corner followed by the distance from there.
 */
namespace
{
    struct MouseAction
    {
        bool        motion;
        x86::reg32  x, y;
        x86::reg32  button;
        bool        down;
        x86::reg32  timeStamp;
    };

    const x86::reg32 s_motionEvents = 4;
    const x86::reg32 s_toCorner = x86::reg32(-0x4000);
    const size_t s_maxActions = 64;

    std::mutex s_mouseLock;
    std::deque<MouseAction> s_mouseActions;
    float s_viewX = 0.f, s_viewY = 0.f, s_viewW = 1.f, s_viewH = 1.f;
    x86::reg32 s_viewWidth = 640, s_viewHeight = 480;

    x86::reg32 toPixel(float position, float start, float size, x86::reg32 pixels)
    {
        const float pixel = (position - start) / size * float(pixels);
        if (!(pixel > 0.f))
            return 0;
        return pixel < float(pixels - 1) ? x86::reg32(pixel) : pixels - 1;
    }

    void addAction(const MouseAction& action)
    {
        /* nobody reads the mouse, for instance during a race */
        if (s_mouseActions.size() >= s_maxActions)
            s_mouseActions.pop_front();
        s_mouseActions.push_back(action);
    }
}

void Mouse::setView(float x, float y, float w, float h, x86::reg32 width, x86::reg32 height)
{
    if (w <= 0.f || h <= 0.f || !width || !height)
        return;
    std::lock_guard<std::mutex> lock(s_mouseLock);
    s_viewX = x;
    s_viewY = y;
    s_viewW = w;
    s_viewH = h;
    s_viewWidth = width;
    s_viewHeight = height;
}

void Mouse::moveTo(float x, float y)
{
    std::lock_guard<std::mutex> lock(s_mouseLock);
    if (!s_mouseActions.empty() && s_mouseActions.back().motion)
        s_mouseActions.pop_back();
    addAction({ true, toPixel(x, s_viewX, s_viewW, s_viewWidth), toPixel(y, s_viewY, s_viewH, s_viewHeight),
                0, false, x86::reg32(SDL_GetTicks()) });
}

void Mouse::setButton(x86::reg32 button, bool down)
{
    std::lock_guard<std::mutex> lock(s_mouseLock);
    addAction({ false, 0, 0, button, down, x86::reg32(SDL_GetTicks()) });
}

x86::reg32 Mouse::takeEvents(Event* events, x86::reg32 count, bool peek)
{
    std::lock_guard<std::mutex> lock(s_mouseLock);
    x86::reg32 used = 0;
    size_t action = 0;
    for (; action < s_mouseActions.size(); ++action)
    {
        const MouseAction& a = s_mouseActions[action];
        /* a movement stays in one piece, otherwise the cursor would show up in the corner */
        if (used + (a.motion ? s_motionEvents : 1) > count)
            break;
        if (a.motion)
        {
            events[used++] = { 0, s_toCorner, a.timeStamp };
            events[used++] = { 4, s_toCorner, a.timeStamp };
            events[used++] = { 0, a.x, a.timeStamp };
            events[used++] = { 4, a.y, a.timeStamp };
        }
        else
            events[used++] = { 12 + a.button, a.down ? 0x80u : 0u, a.timeStamp };
    }
    if (!peek)
        s_mouseActions.erase(s_mouseActions.begin(), s_mouseActions.begin() + std::ptrdiff_t(action));
    return used;
}

void Mouse::clearEvents()
{
    std::lock_guard<std::mutex> lock(s_mouseLock);
    s_mouseActions.clear();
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
{
    int count = 0;
    SDL_JoystickID *ids = SDL_GetJoysticks(&count);
    if (ids && (int)gamepadIndex < count)
        m_joystick = SDL_OpenJoystick(ids[gamepadIndex]);
    SDL_free(ids);
    SDL_SetJoystickEventsEnabled(false);
    if (!s_gp1)
        s_gp1 = this;
}

Gamepad::~Gamepad()
{
    if (s_gp1)
        s_gp1 = nullptr;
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
    return SDL_GetNumJoystickButtons(m_joystick);
}

x86::reg32 Gamepad::getAxesCount() const
{
    return SDL_GetNumJoystickAxes(m_joystick);
}

GamepadState Gamepad::getState() const
{
    GamepadState result;
    memset(&result, 0, sizeof(result));
    for (x86::reg32 button = 0; button < getButtonCount(); ++button)
    {
        result.buttons |= (SDL_GetJoystickButton(m_joystick, button) ? 1 : 0) << button;
    }
    for (x86::reg32 axis = 0; axis < getAxesCount(); ++axis)
    {
        result.axes[axis] = SDL_GetJoystickAxis(m_joystick, axis);
    }
    return result;
}


}

