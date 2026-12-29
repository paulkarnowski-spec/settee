#define SDL_MAIN_HANDLED
#include "gamepad.h"
#include <QGuiApplication>
#include <SDL.h>

Gamepad::Gamepad(QObject *parent) : QObject(parent)
{
    SDL_SetMainReady();
    // SDL has no window of its own here, so it thinks we are always in the
    // background. poll() checks for focus instead.
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1");
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    m_ok = SDL_Init(SDL_INIT_GAMECONTROLLER) == 0;
    if (!m_ok) {
        qWarning("Controllers unavailable: %s", SDL_GetError());
        return;
    }
    m_clock.start();
    connect(&m_timer, &QTimer::timeout, this, &Gamepad::poll);
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.start(250);
}

Gamepad::~Gamepad()
{
    for (auto *p : std::as_const(m_pads))
        SDL_GameControllerClose(p);
    if (m_ok)
        SDL_Quit();
}

static int keyFor(int button)
{
    switch (button) {
    case SDL_CONTROLLER_BUTTON_A: return Qt::Key_Select;
    case SDL_CONTROLLER_BUTTON_B: return Qt::Key_Back;
    case SDL_CONTROLLER_BUTTON_X: return Qt::Key_MediaTogglePlayPause;
    case SDL_CONTROLLER_BUTTON_Y:
    case SDL_CONTROLLER_BUTTON_START: return Qt::Key_Menu;
    case SDL_CONTROLLER_BUTTON_BACK: return Qt::Key_Info;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return Qt::Key_Up;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return Qt::Key_Down;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return Qt::Key_Left;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return Qt::Key_Right;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return Qt::Key_MediaPrevious;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return Qt::Key_MediaNext;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return Qt::Key_VolumeMute;
    default: return 0;
    }
}

static bool repeats(int key)
{
    switch (key) {
    case Qt::Key_Up: case Qt::Key_Down: case Qt::Key_Left: case Qt::Key_Right:
    case Qt::Key_AudioRewind: case Qt::Key_AudioForward:
    case Qt::Key_VolumeUp: case Qt::Key_VolumeDown:
        return true;
    default:
        return false;
    }
}

void Gamepad::setHeld(int k, bool down)
{
    if (!k || down == m_held.contains(k))
        return;
    if (down)
        m_held.insert(k, {m_clock.elapsed() + 400, 0});
    else
        m_held.remove(k);
    emit key(k, down, false);
}

void Gamepad::releaseAll()
{
    const auto keys = m_held.keys();
    for (int k : keys)
        setHeld(k, false);
}

void Gamepad::axis(int a, int v)
{
    // Separate press and release thresholds stop a worn stick from chattering.
    auto pair = [&](int neg, int pos) {
        const int on = 20000, off = 12000;
        if (v < -on) setHeld(neg, true);
        else if (v > -off) setHeld(neg, false);
        if (v > on) setHeld(pos, true);
        else if (v < off) setHeld(pos, false);
    };
    auto trigger = [&](int k) {
        if (v > 14000) setHeld(k, true);
        else if (v < 8000) setHeld(k, false);
    };
    switch (a) {
    case SDL_CONTROLLER_AXIS_LEFTX: pair(Qt::Key_Left, Qt::Key_Right); break;
    case SDL_CONTROLLER_AXIS_LEFTY: pair(Qt::Key_Up, Qt::Key_Down); break;
    case SDL_CONTROLLER_AXIS_RIGHTY: pair(Qt::Key_VolumeUp, Qt::Key_VolumeDown); break;
    case SDL_CONTROLLER_AXIS_TRIGGERLEFT: trigger(Qt::Key_AudioRewind); break;
    case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: trigger(Qt::Key_AudioForward); break;
    }
}

void Gamepad::poll()
{
    const bool focused = QGuiApplication::applicationState() == Qt::ApplicationActive;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_CONTROLLERDEVICEADDED:
            if (SDL_GameController *c = SDL_GameControllerOpen(e.cdevice.which)) {
                const int id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c));
                if (m_pads.contains(id)) {
                    SDL_GameControllerClose(c);
                    break;
                }
                m_pads.insert(id, c);
                switch (SDL_GameControllerGetType(c)) {
                case SDL_CONTROLLER_TYPE_PS3: case SDL_CONTROLLER_TYPE_PS4: case SDL_CONTROLLER_TYPE_PS5:
                    emit styleChanged("playstation"); break;
                case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO:
                    emit styleChanged("nintendo"); break;
                default:
                    emit styleChanged("xbox");
                }
            }
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            if (auto *c = m_pads.take(e.cdevice.which))
                SDL_GameControllerClose(c);
            releaseAll();
            break;
        case SDL_CONTROLLERBUTTONDOWN:
            if (focused)
                setHeld(keyFor(e.cbutton.button), true);
            break;
        case SDL_CONTROLLERBUTTONUP:
            setHeld(keyFor(e.cbutton.button), false);
            break;
        case SDL_CONTROLLERAXISMOTION:
            if (focused)
                axis(e.caxis.axis, e.caxis.value);
            break;
        }
    }
    if (!focused && !m_held.isEmpty())
        releaseAll();

    const qint64 now = m_clock.elapsed();
    const auto keys = m_held.keys();
    for (int k : keys) {
        auto it = m_held.find(k);
        if (it == m_held.end() || !repeats(k) || now < it->next)
            continue;
        const int n = ++it->count;
        it->next = now + (n > 14 ? 45 : n > 5 ? 75 : 110);
        emit key(k, true, true);
    }
    const int want = m_pads.isEmpty() || !focused ? 250 : 8;
    if (m_timer.interval() != want)
        m_timer.setInterval(want);
}
