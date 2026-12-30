#pragma once
#include <QObject>
#include <QPointF>
#include <QElapsedTimer>
#include <QPointer>
#include <QSettings>
#include <QTimer>
#include <QVariant>

class QWindow;

// Everything the interface needs from the machine it runs on.
class App : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList places READ places NOTIFY placesChanged)
    Q_PROPERTY(QVariantList shares READ shares NOTIFY sharesChanged)
    Q_PROPERTY(QVariantList favourites READ favourites NOTIFY favouritesChanged) // { uri, title, detail, icon }
    Q_PROPERTY(QString inputMode READ inputMode NOTIFY inputModeChanged) // pad, keys, mouse
    Q_PROPERTY(QString padStyle READ padStyle NOTIFY inputModeChanged)
    Q_PROPERTY(bool bigPicture READ bigPicture CONSTANT)
    Q_PROPERTY(int settingsRevision READ settingsRevision NOTIFY settingsChanged)
public:
    App(const QString &configDir, bool bigPicture, QObject *parent = nullptr);

    QVariantList places() const { return m_places; }
    QVariantList shares() const;
    QVariantList favourites() const;
    QString inputMode() const { return m_inputMode; }
    QString padStyle() const { return m_padStyle; }
    bool bigPicture() const { return m_bigPicture; }
    int settingsRevision() const { return m_revision; }

    Q_INVOKABLE void refreshPlaces();
    // Checks the address in the background, then answers with shareChecked().
    Q_INVOKABLE void addShare(const QString &address, const QString &user, const QString &password);
    Q_INVOKABLE void removeShare(const QString &uri);
    Q_INVOKABLE bool isFavourite(const QString &uri) const;
    Q_INVOKABLE void addFavourite(const QVariantMap &place);
    Q_INVOKABLE void removeFavourite(const QString &uri);
    static QString normaliseShare(const QString &address, QString *error);

    Q_INVOKABLE QVariant setting(const QString &key, const QVariant &fallback = {}) const;
    Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);

    // Whether the mouse itself just moved. Things scrolling under a mouse that's
    // lying still also cause hover events, and must not count as pointing.
    Q_INVOKABLE bool pointing() const;

    Q_INVOKABLE QString addToSteam();
    Q_INVOKABLE void keepAwake(bool on);
    // Sleeping and shutting down the computer. Either may be refused: powerFailed() says so.
    // With SETTEE_SIMULATE_POWER set they are offered, but only written to the log.
    Q_INVOKABLE bool canSleep() const;
    Q_INVOKABLE bool canShutDown() const;
    Q_INVOKABLE void sleepComputer();
    Q_INVOKABLE void shutDownComputer();
    Q_INVOKABLE QString urlToPath(const QUrl &url) const;

    void setWindow(QWindow *w);
    void sendKey(int key, bool pressed, bool repeat);
    void setPadStyle(const QString &s);
    bool eventFilter(QObject *o, QEvent *e) override;

signals:
    void placesChanged();
    void sharesChanged();
    void favouritesChanged();
    void inputModeChanged();
    void settingsChanged();
    void powerFailed(const QString &message);
    void shareChecked(bool ok, const QString &message);
    void openRequested(const QStringList &targets);

private:
    void setInputMode(const QString &m);
    void updateCursor();

    QSettings m_settings;
    QVariantList m_places;
    QString m_inputMode = "keys", m_padStyle = "xbox";
    bool m_bigPicture, m_injecting = false, m_cursorHidden = false;
    int m_revision = 0;
    QTimer m_cursorTimer;
    QPointF m_lastMouse;
    QElapsedTimer m_moved;
    QPointer<QWindow> m_window;
};
