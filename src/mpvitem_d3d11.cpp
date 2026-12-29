#include "mpvitem_d3d11.h"
#include <mpv/render_d3d11.h>
#include <rhi/qrhi.h>
#include <rhi/qrhi_platform.h>

namespace {
class MpvRenderer : public QQuickRhiItemRenderer
{
public:
    ~MpvRenderer() override { release(); }

    void initialize(QRhiCommandBuffer *) override
    {
        // Called for every new size too; only a new device matters.
        if (m_rhi != rhi()) {
            release();
            m_rhi = rhi();
            m_failed = false;
        }
    }

    void synchronize(QQuickRhiItem *item) override { m_player = static_cast<MpvItem *>(item)->player(); }

    void render(QRhiCommandBuffer *cb) override
    {
        if (!m_ctx && !m_failed && m_player)
            create();
        if (!m_ctx)
            return;
        // mpv draws with Qt's own device context, so Qt has to flush what it
        // recorded first and assume nothing about the state afterwards.
        cb->beginExternal();
        mpv_d3d11_fbo target{reinterpret_cast<void *>(colorTexture()->nativeTexture().object)};
        int block = 0;
        mpv_render_param params[]{
            {MPV_RENDER_PARAM_D3D11_FBO, &target},
            {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &block}, // the scene graph paces us
            {MPV_RENDER_PARAM_INVALID, nullptr}};
        const int r = mpv_render_context_render(m_ctx, params);
        cb->endExternal();
        if (r < 0 && !m_complained) {
            m_complained = true;
            qWarning("mpv couldn't draw: %s", mpv_error_string(r));
        }
    }

private:
    void create()
    {
        if (rhi()->backend() != QRhi::D3D11) {
            m_failed = true;
            qWarning("mpv renderer: needs Direct3D 11, but Qt is using %s", rhi()->backendName());
            return;
        }
        m_mpv = m_player->handle();
        mpv_d3d11_init_params init{static_cast<const QRhiD3D11NativeHandles *>(rhi()->nativeHandles())->dev};
        mpv_render_param params[]{
            {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_D3D11)},
            {MPV_RENDER_PARAM_D3D11_INIT_PARAMS, &init},
            {MPV_RENDER_PARAM_INVALID, nullptr}};
        const int r = mpv_render_context_create(&m_ctx, m_mpv.get(), params);
        if (r < 0) {
            m_ctx = nullptr;
            m_failed = true;
            qWarning("mpv renderer: %s", mpv_error_string(r));
            return;
        }
        // The player outlives every renderer; the item might not.
        mpv_render_context_set_update_callback(m_ctx, [](void *p) {
            QMetaObject::invokeMethod(static_cast<Player *>(p), &Player::frameReady, Qt::QueuedConnection);
        }, m_player);
        QMetaObject::invokeMethod(m_player, [p = m_player] { p->setRenderReady(); }, Qt::QueuedConnection);
    }
    void release()
    {
        if (m_ctx)
            mpv_render_context_free(m_ctx);
        m_ctx = nullptr;
    }

    std::shared_ptr<mpv_handle> m_mpv; // keeps the core alive until we are gone
    mpv_render_context *m_ctx = nullptr;
    Player *m_player = nullptr;
    QRhi *m_rhi = nullptr;
    bool m_failed = false, m_complained = false;
};
}

MpvItem::MpvItem(QQuickItem *parent) : QQuickRhiItem(parent)
{
    setAutoRenderTarget(false); // mpv makes its own; we only need the texture
}

QQuickRhiItemRenderer *MpvItem::createRenderer() { return new MpvRenderer; }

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

void MpvItem::setHdr(bool h)
{
    if (m_hdr == h)
        return;
    m_hdr = h;
    setColorBufferFormat(h ? TextureFormat::RGB10A2 : TextureFormat::RGBA8);
    emit hdrChanged();
    update();
}
