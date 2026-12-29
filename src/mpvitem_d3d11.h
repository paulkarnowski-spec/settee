#pragma once
#include "player.h"
#include <QQuickRhiItem>
#include <QtQml/qqmlregistration.h>

// The video surface on Windows. The OpenGL one can't be HDR: Qt only makes HDR
// windows with Direct3D.
class MpvItem : public QQuickRhiItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Player *player READ player WRITE setPlayer NOTIFY playerChanged)
    Q_PROPERTY(bool hdr READ hdr WRITE setHdr NOTIFY hdrChanged) // ten bits instead of eight
public:
    explicit MpvItem(QQuickItem *parent = nullptr);
    QQuickRhiItemRenderer *createRenderer() override;
    Player *player() const { return m_player; }
    void setPlayer(Player *p);
    bool hdr() const { return m_hdr; }
    void setHdr(bool h);
signals:
    void playerChanged();
    void hdrChanged();
private:
    Player *m_player = nullptr;
    bool m_hdr = false;
};
