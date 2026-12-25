// SPDX-License-Identifier: GPL-3.0-or-later

#include "views/components/liquid_glass.h"

#include "views/components/continuous_rectangle.h"

#include <QElapsedTimer>
#include <QMatrix4x4>
#include <QMetaObject>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QQuickWindow>
#include <QResource>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGRendererInterface>
#include <QSGTexture>
#include <QSGTextureProvider>

#include <private/qquickitem_p.h>
#include <private/qsgdefaultrendercontext_p.h>
#include <rhi/qrhi.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>

namespace niratan::ui {

namespace {

// Lengths are in the item's units, so the glass looks the same at every
// display scale. One texel of the clear strip covers a square of one unit, of
// the soft strip two and of the wide one, which tells how bright the picture
// is around a point, sixteen. A coarse surface doubles the first two.
constexpr double kClearTexel = 1.0;
constexpr double kSoftTexel = 2.0;
constexpr double kWideTexel = 16.0;
constexpr float kWidePace = 0.75F;
constexpr float kWideSigma = 1.8F;
// Room around the surface for the shadow it casts.
constexpr double kShadowRoom = 24.0;
constexpr float kPressReach = 30.0F;

// See the uniform block of liquid_glass.frag.
struct GlassStyle {
    float band;
    float shift;
    float zoom;
    float dispersion;
    float softness;
    float sigma;
    float saturation;
    float dark_limit;
    float light_limit;
    float dark_peak;
    float light_peak;
    float dark_tint;
    float light_tint;
    float glint;
    float shade;
    float rim_frost;

    static GlassStyle between(const GlassStyle& from, const GlassStyle& to, float share);
};

GlassStyle GlassStyle::between(const GlassStyle& from, const GlassStyle& to, float share) {
    const auto mix = [&](float GlassStyle::* value) {
        return std::lerp(from.*value, to.*value, share);
    };
    return {
        .band = mix(&GlassStyle::band),
        .shift = mix(&GlassStyle::shift),
        .zoom = mix(&GlassStyle::zoom),
        .dispersion = mix(&GlassStyle::dispersion),
        .softness = mix(&GlassStyle::softness),
        .sigma = mix(&GlassStyle::sigma),
        .saturation = mix(&GlassStyle::saturation),
        .dark_limit = mix(&GlassStyle::dark_limit),
        .light_limit = mix(&GlassStyle::light_limit),
        .dark_peak = mix(&GlassStyle::dark_peak),
        .light_peak = mix(&GlassStyle::light_peak),
        .dark_tint = mix(&GlassStyle::dark_tint),
        .light_tint = mix(&GlassStyle::light_tint),
        .glint = mix(&GlassStyle::glint),
        .shade = mix(&GlassStyle::shade),
        .rim_frost = mix(&GlassStyle::rim_frost),
    };
}

// The two ends of the scale and its middle.
constexpr GlassStyle kClear = {28.0F, 52.0F, 0.0F,  0.024F, 0.40F, 1.4F,  1.12F, 0.38F,
                               0.44F, 0.42F, 0.30F, 0.06F,  0.10F, 0.80F, 0.18F, 0.0F};
constexpr GlassStyle kMiddle = {26.0F, 48.0F, 0.0F,  0.018F, 0.85F, 3.2F,  1.25F, 0.36F,
                                0.42F, 0.37F, 0.25F, 0.14F,  0.20F, 0.70F, 0.17F, 0.12F};
constexpr GlassStyle kTinted = {22.0F, 40.0F, 0.0F,  0.010F, 1.0F,  10.0F, 1.35F, 0.26F,
                                0.26F, 0.26F, 0.16F, 0.42F,  0.50F, 0.60F, 0.14F, 0.85F};

GlassStyle glass_style(double tinting, bool drop, bool coarse) {
    const auto at = static_cast<float>(2.0 * std::clamp(tinting, 0.0, 1.0));
    GlassStyle style = at < 1.0F ? GlassStyle::between(kClear, kMiddle, at)
                                 : GlassStyle::between(kMiddle, kTinted, at - 1.0F);
    if (drop) {
        // Curved from edge to edge and magnifying, like a drop of water.
        style.band = 46.0F;
        style.zoom = 0.20F;
        style.dispersion *= 1.6F;
        style.glint *= 1.35F;
        style.shade *= 1.6F;
    }
    if (coarse) {
        style.softness = 1.0F;
    }
    return style;
}

QShader load_shader(const char* name) {
    const QResource resource(QStringLiteral(":/niratan/shaders/") + QLatin1StringView(name) +
                             QStringLiteral(".qsb"));
    return resource.isValid() ? QShader::fromSerialized(resource.uncompressedData()) : QShader();
}

// What a frame of the surface is drawn with, apart from its textures.
struct GlassLook {
    GlassStyle style = kMiddle;
    QSizeF size;
    ContinuousCorner corner;
    double pixel_ratio = 1;
    double form = 1;
    QPointF press;
    double press_strength = 0;
    QColor tint;
    double dark = 0;
    // Of the strips' texels.
    double scale = 1;
    bool measured = true;
};

// The uniform block of liquid_glass.frag, std140.
struct GlassUniforms {
    float matrix[16];
    float tint[4];
    float press[4];
    float size[2];
    float limit[2];
    float peak[2];
    float reach[2];
    float exponent[2];
    float opacity;
    float dark;
    float pixel_ratio;
    float band;
    float shift;
    float zoom;
    float dispersion;
    float softness;
    float saturation;
    float rim_frost;
    float glint;
    float shade;
    float shadow;
};

class GlassMaterial : public QSGMaterial {
   public:
    // The shader takes its place on the surface from the vertices, which a
    // merged batch would move into the window's coordinates.
    GlassMaterial() { setFlag(Blending | NoBatching); }
    QSGMaterialType* type() const override {
        static QSGMaterialType type;
        return &type;
    }
    QSGMaterialShader* createShader(QSGRendererInterface::RenderMode) const override;
    int compare(const QSGMaterial* other) const override {
        return this == other ? 0 : (this < other ? -1 : 1);
    }

    GlassLook look;
    // Owned by the node's passes.
    std::array<QSGTexture*, 3> strips = {};
};

class GlassShader : public QSGMaterialShader {
   public:
    GlassShader() {
        setShaderFileName(VertexStage, QStringLiteral(":/niratan/shaders/liquid_glass.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/niratan/shaders/liquid_glass.frag.qsb"));
    }

    bool updateUniformData(RenderState& state, QSGMaterial* material, QSGMaterial*) override {
        const GlassLook& look = static_cast<GlassMaterial*>(material)->look;
        GlassUniforms data = {};
        const QMatrix4x4 matrix = state.combinedMatrix();
        std::memcpy(data.matrix, matrix.constData(), sizeof data.matrix);
        const GlassStyle& style = look.style;
        const auto half_minor =
            static_cast<float>(std::min(look.size.width(), look.size.height()) / 2.0);
        const auto form = static_cast<float>(look.form);
        look.tint.getRgbF(&data.tint[0], &data.tint[1], &data.tint[2]);
        const auto dark = static_cast<float>(look.dark);
        data.tint[3] = std::lerp(style.light_tint, style.dark_tint, dark);
        data.press[0] = static_cast<float>(look.press.x());
        data.press[1] = static_cast<float>(look.press.y());
        data.press[2] = kPressReach;
        data.press[3] = static_cast<float>(look.press_strength);
        data.size[0] = static_cast<float>(look.size.width());
        data.size[1] = static_cast<float>(look.size.height());
        data.opacity = state.opacity();
        data.dark = dark;
        data.reach[0] = static_cast<float>(look.corner.reach.width());
        data.reach[1] = static_cast<float>(look.corner.reach.height());
        data.exponent[0] = static_cast<float>(look.corner.exponent_x);
        data.exponent[1] = static_cast<float>(look.corner.exponent_y);
        data.pixel_ratio = static_cast<float>(look.pixel_ratio);
        // The surface arrives as a drop, curved to its middle, and flattens.
        data.band = std::clamp(half_minor + (style.band - half_minor) * form, 4.0F, half_minor);
        data.shift = style.shift * (1.6F - 0.6F * form);
        data.zoom = style.zoom * form;
        data.dispersion = style.dispersion;
        data.softness = style.softness;
        data.saturation = style.saturation;
        data.limit[0] = style.light_limit;
        data.limit[1] = style.dark_limit;
        data.peak[0] = style.light_peak;
        data.peak[1] = style.dark_peak;
        data.rim_frost = style.rim_frost;
        data.glint = style.glint;
        data.shade = style.shade;
        data.shadow = std::lerp(0.10F, 0.15F, dark);
        std::memcpy(state.uniformData()->data(), &data, sizeof data);
        return true;
    }

    void updateSampledImage(RenderState& state, int binding, QSGTexture** texture,
                            QSGMaterial* material, QSGMaterial*) override {
        if (binding >= 1 && binding <= 3) {
            *texture =
                static_cast<GlassMaterial*>(material)->strips[static_cast<size_t>(binding - 1)];
            (*texture)->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
        }
    }
};

QSGMaterialShader* GlassMaterial::createShader(QSGRendererInterface::RenderMode) const {
    return new GlassShader;
}

// The uniform block of the passes, std140.
struct PassUniforms {
    float strip[4];
    float pace[2];
    float sigma;
    float padding;
};

// One full-target pass from one texture into another.
struct Pass {
    // Owns the texture the pass draws into.
    std::unique_ptr<QSGTexture> target;
    std::unique_ptr<QRhiTextureRenderTarget> render_target;
    std::unique_ptr<QRhiRenderPassDescriptor> descriptor;
    std::unique_ptr<QRhiBuffer> uniforms;
    std::unique_ptr<QRhiShaderResourceBindings> bindings;
    std::unique_ptr<QRhiGraphicsPipeline> pipeline;

    bool create(QQuickWindow* window, const QSize& size, const char* fragment, QRhiTexture* input,
                QRhiSampler* sampler);
    bool bind(QRhiTexture* input, QRhiSampler* sampler);
    void draw(QRhiCommandBuffer* commands, QRhiResourceUpdateBatch* updates, QRhiBuffer* quad,
              const PassUniforms& data) const;
};

bool Pass::bind(QRhiTexture* input, QRhiSampler* sampler) {
    bindings->setBindings({
        QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::FragmentStage,
                                                 uniforms.get()),
        QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage,
                                                  input, sampler),
    });
    return bindings->create();
}

bool Pass::create(QQuickWindow* window, const QSize& size, const char* fragment, QRhiTexture* input,
                  QRhiSampler* sampler) {
    QRhi* rhi = window->rhi();
    std::unique_ptr<QRhiTexture> texture(
        rhi->newTexture(QRhiTexture::RGBA8, size, 1, QRhiTexture::RenderTarget));
    if (!texture->create()) {
        return false;
    }
    render_target.reset(rhi->newTextureRenderTarget({QRhiColorAttachment(texture.get())}));
    target.reset(window->createTextureFromRhiTexture(texture.release()));
    target->setFiltering(QSGTexture::Linear);
    descriptor.reset(render_target->newCompatibleRenderPassDescriptor());
    render_target->setRenderPassDescriptor(descriptor.get());
    uniforms.reset(
        rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(PassUniforms)));
    bindings.reset(rhi->newShaderResourceBindings());
    if (!render_target->create() || !uniforms->create() || !bind(input, sampler)) {
        return false;
    }
    const QShader vertex_shader = load_shader("glass_pass.vert");
    const QShader fragment_shader = load_shader(fragment);
    if (!vertex_shader.isValid() || !fragment_shader.isValid()) {
        return false;
    }
    QRhiVertexInputLayout layout;
    layout.setBindings({{2 * sizeof(float)}});
    layout.setAttributes({{0, 0, QRhiVertexInputAttribute::Float2, 0}});
    pipeline.reset(rhi->newGraphicsPipeline());
    pipeline->setTopology(QRhiGraphicsPipeline::TriangleStrip);
    pipeline->setShaderStages(
        {{QRhiShaderStage::Vertex, vertex_shader}, {QRhiShaderStage::Fragment, fragment_shader}});
    pipeline->setVertexInputLayout(layout);
    pipeline->setShaderResourceBindings(bindings.get());
    pipeline->setRenderPassDescriptor(descriptor.get());
    return pipeline->create();
}

void Pass::draw(QRhiCommandBuffer* commands, QRhiResourceUpdateBatch* updates, QRhiBuffer* quad,
                const PassUniforms& data) const {
    updates->updateDynamicBuffer(uniforms.get(), 0, sizeof data, &data);
    const QSize size = target->textureSize();
    commands->beginPass(render_target.get(), Qt::black, {1.0F, 0}, updates);
    commands->setGraphicsPipeline(pipeline.get());
    commands->setViewport(
        {0, 0, static_cast<float>(size.width()), static_cast<float>(size.height())});
    commands->setShaderResources();
    const QRhiCommandBuffer::VertexInput input(quad, 0);
    commands->setVertexInput(0, 1, &input);
    commands->draw(4);
    commands->endPass();
}

// Tells how bright the picture under the glass is, without waiting for the
// GPU: a copy of the wide strip is asked for a few times a second and picked up
// in a later frame, once it has arrived. The last picture is always measured: one
// that came too soon after a copy stays owed until its turn.
class GlassMeter : public QObject {
    Q_OBJECT

   public:
    ~GlassMeter() override;

    // After the wide strip was drawn.
    void ask(QQuickWindow* window, const QRhiTexture* strip);
    // In every frame.
    void collect(QQuickWindow* window);
    // The strip changed since the last copy of it.
    bool owes() const { return owes_; }

   signals:
    void measured(double brightness);
    // A copy is on its way or owed and needs a later frame.
    void waiting();

   private:
    GLuint buffer_ = 0;
    GLuint frame_ = 0;
    GLsync arrival_ = nullptr;
    bool owes_ = false;
    QSize size_;
    QElapsedTimer since_;
};

constexpr int kMeterInterval = 80;
constexpr int kMeterFrameDelay = 60;

GlassMeter::~GlassMeter() {
    if (QOpenGLContext* context = QOpenGLContext::currentContext(); context != nullptr) {
        QOpenGLExtraFunctions* gl = context->extraFunctions();
        gl->glDeleteBuffers(1, &buffer_);
        gl->glDeleteFramebuffers(1, &frame_);
        if (arrival_ != nullptr) {
            gl->glDeleteSync(arrival_);
        }
    }
}

void GlassMeter::ask(QQuickWindow* window, const QRhiTexture* strip) {
    if (window->rhi()->backend() != QRhi::OpenGLES2) {
        return;
    }
    owes_ = arrival_ != nullptr || (since_.isValid() && since_.elapsed() < kMeterInterval);
    if (owes_) {
        emit waiting();
        return;
    }
    since_.start();
    size_ = strip->pixelSize();
    window->beginExternalCommands();
    QOpenGLExtraFunctions* gl = QOpenGLContext::currentContext()->extraFunctions();
    if (buffer_ == 0) {
        gl->glGenBuffers(1, &buffer_);
        gl->glGenFramebuffers(1, &frame_);
    }
    GLint previous = 0;
    gl->glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);
    gl->glBindFramebuffer(GL_FRAMEBUFFER, frame_);
    gl->glFramebufferTexture2D(
        GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
        static_cast<GLuint>(const_cast<QRhiTexture*>(strip)->nativeTexture().object), 0);
    gl->glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer_);
    gl->glBufferData(GL_PIXEL_PACK_BUFFER, 4 * size_.width() * size_.height(), nullptr,
                     GL_STREAM_READ);
    gl->glPixelStorei(GL_PACK_ALIGNMENT, 4);
    gl->glReadPixels(0, 0, size_.width(), size_.height(), GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    arrival_ = gl->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    gl->glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    gl->glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previous));
    window->endExternalCommands();
    emit waiting();
}

void GlassMeter::collect(QQuickWindow* window) {
    if (arrival_ == nullptr) {
        return;
    }
    window->beginExternalCommands();
    QOpenGLExtraFunctions* gl = QOpenGLContext::currentContext()->extraFunctions();
    const GLenum state = gl->glClientWaitSync(arrival_, 0, 0);
    if (state == GL_TIMEOUT_EXPIRED) {
        window->endExternalCommands();
        emit waiting();
        return;
    }
    gl->glDeleteSync(arrival_);
    arrival_ = nullptr;
    gl->glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer_);
    const int count = size_.width() * size_.height();
    const auto* pixels = static_cast<const uchar*>(
        gl->glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, 4 * count, GL_MAP_READ_BIT));
    if (pixels != nullptr) {
        double sum = 0;
        for (int i = 0; i < count; ++i) {
            sum += 0.2126 * pixels[4 * i] + 0.7152 * pixels[4 * i + 1] + 0.0722 * pixels[4 * i + 2];
        }
        emit measured(sum / (255.0 * count));
        gl->glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    }
    gl->glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    window->endExternalCommands();
}

// Lives on the render thread. preprocess() runs after MpvItem has drawn its
// frame and before the window's own pass begins.
class GlassNode : public QObject, public QSGGeometryNode {
   public:
    GlassNode() : geometry_(QSGGeometry::defaultAttributes_Point2D(), 4) {
        setFlag(UsePreprocess);
        setGeometry(&geometry_);
        setMaterial(&material_);
    }

    // False when the graphics backend refuses a resource.
    bool synchronize(QQuickWindow* window, QSGTextureProvider* provider, const QRectF& strip,
                     const GlassLook& look);
    void preprocess() override;
    const GlassMeter* meter() const { return &meter_; }

   private:
    QQuickWindow* window_ = nullptr;
    QPointer<QSGTextureProvider> provider_;
    QRectF strip_;
    // The picture's texture the first pass is bound to.
    QRhiTexture* picture_ = nullptr;
    quint64 picture_id_ = 0;
    bool stale_ = true;

    QSGGeometry geometry_;
    GlassMaterial material_;
    std::unique_ptr<QRhiSampler> sampler_;
    std::unique_ptr<QRhiBuffer> quad_;
    Pass clear_;
    Pass soft_;
    Pass wide_;
    GlassMeter meter_;
};

bool GlassNode::synchronize(QQuickWindow* window, QSGTextureProvider* provider, const QRectF& strip,
                            const GlassLook& look) {
    window_ = window;
    if (provider != provider_) {
        if (provider_ != nullptr) {
            provider_->disconnect(this);
        }
        provider_ = provider;
        connect(
            provider, &QSGTextureProvider::textureChanged, this, [this] { stale_ = true; },
            Qt::DirectConnection);
        stale_ = true;
    }
    if (strip != strip_) {
        strip_ = strip;
        stale_ = true;
    }
    const auto strip_size = [&look](double texel) {
        return QSize(std::max(1, qCeil(look.size.width() / texel)),
                     std::max(1, qCeil(look.size.height() / texel)));
    };
    const QSize soft_size = strip_size(kSoftTexel * look.scale);
    if (soft_.target == nullptr || soft_.target->textureSize() != soft_size) {
        QRhi* rhi = window->rhi();
        if (sampler_ == nullptr) {
            sampler_.reset(rhi->newSampler(QRhiSampler::Linear, QRhiSampler::Linear,
                                           QRhiSampler::None, QRhiSampler::ClampToEdge,
                                           QRhiSampler::ClampToEdge));
            quad_.reset(
                rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::VertexBuffer, 8 * sizeof(float)));
            if (!sampler_->create() || !quad_->create()) {
                return false;
            }
        }
        // The first pass is bound to the picture once a frame needs it; until
        // then any texture of the same kind completes its layout.
        std::unique_ptr<QRhiTexture> stand_in(rhi->newTexture(QRhiTexture::RGBA8, QSize(1, 1)));
        material_.strips = {};
        wide_ = {};
        soft_ = {};
        clear_ = {};
        // The soft strip has half the clear one's texels each way, exactly, so
        // that its reads fall between them.
        const QSize clear_size = soft_size * (kSoftTexel / kClearTexel);
        if (!stand_in->create() ||
            !clear_.create(window, clear_size, "glass_reduce.frag", stand_in.get(),
                           sampler_.get()) ||
            !soft_.create(window, soft_size, "glass_blur.frag", clear_.target->rhiTexture(),
                          sampler_.get()) ||
            !wide_.create(window, strip_size(kWideTexel), "glass_blur.frag",
                          soft_.target->rhiTexture(), sampler_.get())) {
            return false;
        }
        picture_ = nullptr;
        material_.strips = {clear_.target.get(), soft_.target.get(), wide_.target.get()};
        stale_ = true;
    }
    if (look.style.sigma != material_.look.style.sigma) {
        stale_ = true;
    }
    material_.look = look;
    QSGGeometry::updateRectGeometry(
        &geometry_,
        QRectF(QPointF(), look.size)
            .adjusted(-kShadowRoom, -kShadowRoom, kShadowRoom, kShadowRoom));
    markDirty(DirtyGeometry | DirtyMaterial);
    return true;
}

void GlassNode::preprocess() {
    meter_.collect(window_);
    if (!stale_ || provider_ == nullptr || provider_->texture() == nullptr) {
        if (!stale_ && meter_.owes()) {
            meter_.ask(window_, wide_.target->rhiTexture());
        }
        return;
    }
    // A captured picture is drawn when its first reader asks for it.
    if (auto* captured = qobject_cast<QSGDynamicTexture*>(provider_->texture())) {
        captured->updateTexture();
    }
    QRhiTexture* picture = provider_->texture()->rhiTexture();
    auto* context = static_cast<QSGDefaultRenderContext*>(
        QQuickItemPrivate::get(window_->contentItem())->sceneGraphRenderContext());
    QRhiCommandBuffer* commands = context->currentFrameCommandBuffer();
    if (picture == nullptr || commands == nullptr) {
        return;
    }
    if (picture != picture_ || picture->globalResourceId() != picture_id_) {
        if (!clear_.bind(picture, sampler_.get())) {
            return;
        }
        picture_ = picture;
        picture_id_ = picture->globalResourceId();
    }
    stale_ = false;

    // One read per target texel, or `pace` of one.
    const auto uniforms = [this](const Pass& pass, float pace, float sigma) {
        const QSize size = pass.target->textureSize();
        return PassUniforms{
            .strip = {static_cast<float>(strip_.x()), static_cast<float>(strip_.y()),
                      static_cast<float>(strip_.width()), static_cast<float>(strip_.height())},
            .pace = {pace / static_cast<float>(size.width()),
                     pace / static_cast<float>(size.height())},
            .sigma = sigma,
            .padding = 0,
        };
    };
    static constexpr std::array<float, 8> corners = {0, 0, 1, 0, 0, 1, 1, 1};
    QRhi* rhi = window_->rhi();
    QRhiResourceUpdateBatch* updates = rhi->nextResourceUpdateBatch();
    updates->updateDynamicBuffer(quad_.get(), 0, sizeof corners, corners.data());
    clear_.draw(commands, updates, quad_.get(), uniforms(clear_, 1.0F, 1.0F));
    // A wide blur sets its reads further apart instead of taking more, but not
    // so far that lines fall between them; the shader adds the wide strip.
    const float sigma =
        material_.look.style.sigma / static_cast<float>(kSoftTexel * material_.look.scale);
    const float pace = std::clamp(sigma / 2.4F, 1.0F, 1.5F);
    soft_.draw(commands, rhi->nextResourceUpdateBatch(), quad_.get(),
               uniforms(soft_, pace, sigma / pace));
    wide_.draw(commands, rhi->nextResourceUpdateBatch(), quad_.get(),
               uniforms(wide_, kWidePace, kWideSigma));
    if (material_.look.measured) {
        meter_.ask(window_, wide_.target->rhiTexture());
    }
}

}  // namespace

LiquidGlass::LiquidGlass(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    connect(this, &LiquidGlass::changed, this, &QQuickItem::update);
    // While a video plays its next frame comes sooner than this.
    meter_frame_.setSingleShot(true);
    meter_frame_.setInterval(kMeterFrameDelay);
    connect(&meter_frame_, &QTimer::timeout, this, &QQuickItem::update);
}

void LiquidGlass::setBackdrop(QQuickItem* backdrop) {
    if (backdrop != backdrop_) {
        backdrop_ = backdrop;
        emit changed();
    }
}

void LiquidGlass::setCapture(QQuickItem* capture) {
    if (capture != capture_) {
        capture_ = capture;
        emit changed();
    }
}

// Runs before the scene graph takes over a frame's changes, so the glass never
// lags behind what moved it.
void LiquidGlass::follow() {
    if (!isVisible() || backdrop_ == nullptr) {
        return;
    }
    const QRectF rect = backdrop_->mapRectFromItem(this, boundingRect());
    if (rect != backdrop_rect_) {
        backdrop_rect_ = rect;
        emit backdropRectChanged();
        update();
    }
}

void LiquidGlass::geometryChange(const QRectF& new_geometry, const QRectF& old_geometry) {
    QQuickItem::geometryChange(new_geometry, old_geometry);
    update();
}

void LiquidGlass::itemChange(ItemChange change, const ItemChangeData& value) {
    if (change == ItemSceneChange && window_frames_) {
        disconnect(window_frames_);
    }
    if (change == ItemSceneChange && value.window != nullptr) {
        window_frames_ =
            connect(value.window, &QQuickWindow::afterAnimating, this, &LiquidGlass::follow);
        connect(value.window, &QQuickWindow::sceneGraphInitialized, this,
                &LiquidGlass::check_renderer, Qt::QueuedConnection);
        QMetaObject::invokeMethod(this, &LiquidGlass::check_renderer, Qt::QueuedConnection);
    }
    QQuickItem::itemChange(change, value);
}

void LiquidGlass::set_brightness(double brightness) {
    meter_frame_.stop();
    if (std::abs(brightness - brightness_) > 0.004) {
        brightness_ = brightness;
        emit brightnessChanged();
    }
}

void LiquidGlass::check_renderer() {
    const bool ready = window() != nullptr && window()->isSceneGraphInitialized() &&
        QSGRendererInterface::isApiRhiBased(window()->rendererInterface()->graphicsApi());
    if (ready != renderer_ready_) {
        renderer_ready_ = ready;
        emit availableChanged();
    }
}

void LiquidGlass::report_failure() {
    if (!failed_) {
        failed_ = true;
        qWarning("LiquidGlass: the graphics backend refused the glass passes");
        emit availableChanged();
    }
}

QSGNode* LiquidGlass::updatePaintNode(QSGNode* old_node, UpdatePaintNodeData*) {
    auto* node = static_cast<GlassNode*>(old_node);
    QQuickItem* source = readsBackdrop() ? backdrop_ : capture_;
    QSGTextureProvider* provider =
        source != nullptr && source->isTextureProvider() ? source->textureProvider() : nullptr;
    if (!available() || provider == nullptr || width() <= 0 || height() <= 0 ||
        source->width() <= 0 || source->height() <= 0 || backdrop_rect_.isEmpty()) {
        delete node;
        return nullptr;
    }
    if (node == nullptr) {
        node = new GlassNode;
        connect(node->meter(), &GlassMeter::measured, this, &LiquidGlass::set_brightness,
                Qt::QueuedConnection);
        connect(
            node->meter(), &GlassMeter::waiting, this, [this] { meter_frame_.start(); },
            Qt::QueuedConnection);
    }
    const QRectF strip = readsBackdrop()
        ? QRectF(backdrop_rect_.x() / source->width(), backdrop_rect_.y() / source->height(),
                 backdrop_rect_.width() / source->width(),
                 backdrop_rect_.height() / source->height())
        : QRectF(0, 0, 1, 1);
    const GlassLook look = {
        .style = glass_style(tinting_, drop_, coarse_),
        .size = size(),
        .corner = continuous_corner(size(), radius_),
        .pixel_ratio = window()->effectiveDevicePixelRatio(),
        .form = form_,
        .press = press_,
        .press_strength = press_strength_,
        .tint = tint_,
        .dark = dark_,
        .scale = coarse_ ? 2.0 : 1.0,
        .measured = !coarse_,
    };
    if (!node->synchronize(window(), provider, strip, look)) {
        delete node;
        QMetaObject::invokeMethod(this, &LiquidGlass::report_failure, Qt::QueuedConnection);
        return nullptr;
    }
    return node;
}

}  // namespace niratan::ui

#include "liquid_glass.moc"
