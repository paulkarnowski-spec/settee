#include "mpvitem_gl.h"
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <mpv/render_gl.h>

namespace {
class MpvRenderer : public QQuickFramebufferObject::Renderer
{
public:
    ~MpvRenderer() override
    {
        if (m_ctx)
            mpv_render_context_free(m_ctx);
    }

    void synchronize(QQuickFramebufferObject *item) override
    {
        Player *player = static_cast<MpvItem *>(item)->player();
        if (m_ctx || m_failed || !player)
            return;
        m_mpv = player->handle();
        mpv_opengl_init_params gl{[](void *, const char *name) -> void * {
            return reinterpret_cast<void *>(QOpenGLContext::currentContext()->getProcAddress(name));
        }, nullptr};
        mpv_render_param params[]{
            {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
            {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
            {MPV_RENDER_PARAM_INVALID, nullptr}};
        const int r = mpv_render_context_create(&m_ctx, m_mpv.get(), params);
        if (r < 0) {
            m_failed = true;
            qWarning("mpv renderer: %s", mpv_error_string(r));
            return;
        }
        // The player outlives every renderer; the item might not.
        mpv_render_context_set_update_callback(m_ctx, [](void *p) {
            QMetaObject::invokeMethod(static_cast<Player *>(p), &Player::frameReady, Qt::QueuedConnection);
        }, player);
        QMetaObject::invokeMethod(player, [player] { player->setRenderReady(); }, Qt::QueuedConnection);
    }

    void render() override
    {
        if (!m_ctx)
            return;
        QOpenGLFramebufferObject *fbo = framebufferObject();
        mpv_opengl_fbo target{int(fbo->handle()), fbo->width(), fbo->height(), 0};
        int flip = 0, block = 0;
        mpv_render_param params[]{
            {MPV_RENDER_PARAM_OPENGL_FBO, &target},
            {MPV_RENDER_PARAM_FLIP_Y, &flip},
            {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &block}, // the scene graph paces us
            {MPV_RENDER_PARAM_INVALID, nullptr}};
        mpv_render_context_render(m_ctx, params);
    }

private:
    std::shared_ptr<mpv_handle> m_mpv; // keeps the core alive until we are gone
    mpv_render_context *m_ctx = nullptr;
    bool m_failed = false;
};
}

MpvItem::MpvItem(QQuickItem *parent) : QQuickFramebufferObject(parent) {}

QQuickFramebufferObject::Renderer *MpvItem::createRenderer() const { return new MpvRenderer; }

void MpvItem::setPlayer(Player *p)
{
    if (m_player == p)
        return;
    m_player = p;
    if (p)
        connect(p, &Player::frameReady, this, &QQuickItem::update);
    emit playerChanged();
    update();
}
