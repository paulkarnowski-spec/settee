#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QTimer>

typedef struct _SDL_GameController SDL_GameController;

// Turns controller input into ordinary key events, so the interface has a
// single input path for pads, keyboards and TV remotes.
class Gamepad : public QObject
{
    Q_OBJECT
public:
    explicit Gamepad(QObject *parent = nullptr);
    ~Gamepad() override;

signals:
    void key(int qtKey, bool pressed, bool repeat);
    void styleChanged(const QString &style); // "xbox", "playstation" or "nintendo"

private:
    struct Held { qint64 next; int count; };
    void poll();
    void setHeld(int key, bool down);
    void axis(int axis, int value);
    void releaseAll();

    QTimer m_timer;
    QElapsedTimer m_clock;
    QHash<int, SDL_GameController *> m_pads;
    QHash<int, Held> m_held;
    bool m_ok = false;
};
