#pragma once
#include "player.h"
#include <QQuickFramebufferObject>
#include <QtQml/qqmlregistration.h>

class MpvItem : public QQuickFramebufferObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Player *player READ player WRITE setPlayer NOTIFY playerChanged)
    Q_PROPERTY(bool hdr MEMBER m_hdr) // only the Direct3D version acts on it
public:
    explicit MpvItem(QQuickItem *parent = nullptr);
    Renderer *createRenderer() const override;
    Player *player() const { return m_player; }
    void setPlayer(Player *p);
signals:
    void playerChanged();
private:
    Player *m_player = nullptr;
    bool m_hdr = false;
};
