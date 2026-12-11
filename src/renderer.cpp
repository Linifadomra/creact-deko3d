#include "core/asset_names.h"
#include "core/asset_sources.h"
#include "core/math.h"
#include "diagnostics/log.h"
#include "common.h"
#include "device.h"
#include "draw_recorder.h"
#include "glyph_atlas.h"
#include "pipeline.h"
#include "swapchain.h"
#include "texture_cache.h"
#include "render/backend/draw/draw_list.h"
#include "render/backend/draw/inline_shadow_blur.h"
#include "render/backend/renderer.h"
#include "renderer.h"
#include "render/backend/text/measure_adapter.h"

#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace creact {
    class DekoRendererBackend final : public IRendererBackend {
    public:
        explicit DekoRendererBackend(RendererOptions opts)
            : opts_(std::move(opts)), assets_(opts_.assetsRoot, opts_.assetSource) {
        }

        ~DekoRendererBackend() override { shutdown(); }

        bool init(std::string *error) override;

        void shutdown() override;

        void invalidateTexture(const std::string &asset) override;

        void resize(int logicalWidth, int logicalHeight, float deviceScale) override;

        void prepare(PrimitiveNode *root, int framebufferW, int framebufferH) override;

        bool submit(PrimitiveNode *root, const FrameTarget &target) override;

        void surfaceLost() override;

        bool surfaceRestored(void *nativeWindow, std::string *error) override;

        bool wantsAnotherFrame() const override { return glyphs_.wantsRetryFrame(); }

        const char *entryPointMismatch(const FrameTarget &target, bool adoptedDevice) const override {
            if (adoptedDevice && !target.colorTarget) {
                return "creact-nx: renderFrame() draws nothing on a deko3d backend that adopted "
                        "your DkDevice. Call renderInto(nullptr, colorTarget, w, h) with the "
                        "DkImageView const* for this frame "
                        "(creact_host_render_into from C).";
            }

            return nullptr;
        }

    private:
        bool validateOptions(std::string *error) const;

        bool createDevice(std::string *error);

        bool attachGlyphAtlas();

        int framebufferW(int requested) const { return requestedOrScaled(requested, w_, scale_); }

        int framebufferH(int requested) const { return requestedOrScaled(requested, h_, scale_); }

        bool presentToSwapchain(int fbW, int fbH);

        bool recordFrame(const DkImageView *view, int fbW, int fbH);

        void beginCommands(const DkImageView *view, int fbW, int fbH);

        void bindStaticState();

        void writeAtlasDescriptor();

        void waitForPendingFrame();

        RendererOptions opts_;
        AssetSourceRef assets_;
        DekoDevice gpu_;
        DekoSwapchain swapchain_;
        dk::Fence frameFence_;
        DekoLinearAllocator scratch_;
        DekoPipelines pipelines_;
        DekoGlyphAtlas glyphs_;
        DekoTextureCache textures_;
        MeasureGlyphAdapter measure_;
        DrawList drawList_;
        std::vector<TextInstance> texts_;
        std::mutex drawMutex_;
        int w_ = 0;
        int h_ = 0;
        float scale_ = 1.0f;
        ScissorScale preparedScale_;
        bool prepared_ = false;
        bool deviceReady_ = false;
        bool adopted_ = false;
        bool framePending_ = false;
        bool atlasDescriptorWritten_ = false;
    };

    bool DekoRendererBackend::validateOptions(std::string *error) const {
        if (adopted_ && !opts_.nativeQueue) {
            if (error) {
                *error = "deko3d: creact_host_create_info::native_device was given without native_queue. Both must "
                        "be supplied together.";
            }

            return false;
        }

        if (!adopted_ && !opts_.nativeWindow) {
            if (error) {
                *error = "deko3d: no native window. The platform shell must pass nwindowGetDefault() through "
                        "creact_host_create_info::native_window, or hand over its own device through native_device "
                        "and native_queue.";
            }

            return false;
        }

        return true;
    }

    bool DekoRendererBackend::init(std::string *error) {
        adopted_ = opts_.nativeDevice != nullptr;
        if (!validateOptions(error)) return false;

        if (!glyphs_.loadFonts(assets_)) {
            const std::string dir = joinAssetPath(opts_.assetsRoot, asset_names::kFontsDir);
            CREACT_LOG_ERROR("creact deko3d: no font loaded, so every glyph would be invisible. Searched \"%s\" for "
                             "Default-Regular.ttf / Default.ttf / *.ttf.", dir.c_str());
            if (error) *error = "deko3d: font loading failed, no font found in \"" + dir + "\"";

            return false;
        }

        measure_.source = &glyphs_;
        setMeasureGlyphSource(&measure_);

        return createDevice(error);
    }

    bool DekoRendererBackend::createDevice(std::string *error) {
        if (!gpu_.create(opts_.nativeDevice, opts_.nativeQueue, error)) return false;

        scratch_.reset(gpu_.scratchMemory.getCpuAddr(), gpu_.scratchMemory.getGpuAddr(), kDekoScratchMemorySize);
        if (!pipelines_.load(gpu_.device, gpu_.codeMemory, kDekoCodeMemorySize, assets_, asset_names::kShadersDir,
                             error)) {
            CREACT_LOG_ERROR("creact deko3d: no pipeline could be built, so the screen would stay blank. Searched "
                             "\"%s\" for box/text/image .vert.dksh + .frag.dksh.",
                             joinAssetPath(opts_.assetsRoot, asset_names::kShadersDir).c_str());

            return false;
        }

        textures_.attach(&gpu_, &assets_);
        if (!attachGlyphAtlas()) {
            if (error) *error = "deko3d: no image memory for the glyph atlas";

            return false;
        }

        deviceReady_ = true;

        return true;
    }

    bool DekoRendererBackend::attachGlyphAtlas() {
        uint32_t alignment = 0;
        const uint32_t size = DekoGlyphAtlas::requiredMemory(gpu_.device, &alignment);
        const std::optional<uint32_t> offset = textures_.reserveImageMemory(size, alignment);
        if (!offset) return false;

        glyphs_.attach(gpu_.device, gpu_.imageMemory, *offset, &gpu_);

        return true;
    }

    void DekoRendererBackend::shutdown() {
        if (getMeasureGlyphSource() == &measure_) setMeasureGlyphSource(nullptr);

        std::lock_guard<std::mutex> lock(drawMutex_);
        if (gpu_.queue) gpu_.queue.waitIdle();

        framePending_ = false;
        swapchain_.destroy();
        glyphs_.detach();
        pipelines_.unload();
        textures_.reset();
        gpu_.destroy();
        adopted_ = false;
        deviceReady_ = false;
        prepared_ = false;
        atlasDescriptorWritten_ = false;
    }

    void DekoRendererBackend::surfaceLost() {
        std::lock_guard<std::mutex> lock(drawMutex_);
        if (gpu_.queue) gpu_.queue.waitIdle();

        framePending_ = false;
        swapchain_.destroy();
    }

    bool DekoRendererBackend::surfaceRestored(void *nativeWindow, std::string *error) {
        if (nativeWindow) opts_.nativeWindow = nativeWindow;

        if (!deviceReady_) {
            if (error) *error = "deko3d: surfaceRestored before the device was created";

            return false;
        }

        if (!adopted_ && !opts_.nativeWindow) {
            if (error) *error = "deko3d: surfaceRestored without a native window";

            return false;
        }

        return true;
    }

    void DekoRendererBackend::resize(int w, int h, float scale) {
        w_ = w;
        h_ = h;
        scale_ = positiveOrOne(scale);
    }

    void DekoRendererBackend::prepare(PrimitiveNode *root, int requestedW, int requestedH) {
        if (!root || w_ <= 0 || h_ <= 0) return;

        const ScissorScale scale{
            float(framebufferW(requestedW)) / float(w_),
            float(framebufferH(requestedH)) / float(h_)
        };
        std::lock_guard<std::mutex> lock(drawMutex_);
        drawList_.setFeatures(DrawFeatures{.layers = false, .effects = false, .uniformGradients = false});
        drawList_.setViewport(float(w_), float(h_));
        drawList_.build(root, [this](const std::string &asset) { return textures_.tokenFor(asset); }, &glyphs_,
                        scale.x, scale.y);
        preparedScale_ = scale;
        prepared_ = true;
    }

    void DekoRendererBackend::invalidateTexture(const std::string &asset) {
        std::lock_guard<std::mutex> lock(drawMutex_);
        waitForPendingFrame();
        textures_.invalidate(asset);
    }

    bool DekoRendererBackend::submit(PrimitiveNode *, const FrameTarget &target) {
        const int fbW = framebufferW(target.width);
        const int fbH = framebufferH(target.height);
        std::lock_guard<std::mutex> lock(drawMutex_);
        if (!deviceReady_ || !prepared_ || !pipelines_.ready() || w_ <= 0 || h_ <= 0 || fbW <= 0 || fbH <= 0) {
            return false;
        }

        if (!adopted_) return presentToSwapchain(fbW, fbH);

        const auto *view = static_cast<DkImageView const *>(target.colorTarget);

        return view && recordFrame(view, fbW, fbH);
    }

    bool DekoRendererBackend::presentToSwapchain(int fbW, int fbH) {
        if (!swapchain_.ensure(gpu_.device, opts_.nativeWindow, fbW, fbH)) return false;

        const int slot = swapchain_.acquire(gpu_.queue);
        if (slot < 0) return false;

        recordFrame(swapchain_.view(slot), fbW, fbH);
        swapchain_.present(gpu_.queue, slot);
        gpu_.queue.waitIdle();

        return true;
    }

    void DekoRendererBackend::waitForPendingFrame() {
        if (!framePending_) return;

        frameFence_.wait();
        framePending_ = false;
    }

    bool DekoRendererBackend::recordFrame(const DkImageView *view, int fbW, int fbH) {
        waitForPendingFrame();
        glyphs_.flush();
        writeAtlasDescriptor();
        beginCommands(view, fbW, fbH);
        textsWithInlineShadowBlur(drawList_, texts_);
        DekoDrawRecorder recorder(gpu_, scratch_, pipelines_, textures_, drawList_, texts_);
        recorder.record(DekoFrame{fbW, fbH, float(w_), float(h_), preparedScale_, glyphs_.imageReady()});
        if (adopted_) {
            gpu_.cmdbuf.signalFence(frameFence_);
            framePending_ = true;
        }

        gpu_.queue.submitCommands(gpu_.cmdbuf.finishList());
        if (adopted_) gpu_.queue.flush();

        return true;
    }

    void DekoRendererBackend::beginCommands(const DkImageView *view, int fbW, int fbH) {
        scratch_.rewind();
        gpu_.cmdbuf.clear();
        gpu_.cmdbuf.addMemory(gpu_.cmdMemory, 0, kDekoCmdMemorySize);
        gpu_.cmdbuf.bindRenderTargets(view);
        gpu_.cmdbuf.setViewports(0, {DkViewport{0.0f, 0.0f, float(fbW), float(fbH), 0.0f, 1.0f}});
        gpu_.cmdbuf.setScissors(0, {DkScissor{0, 0, static_cast<uint32_t>(fbW), static_cast<uint32_t>(fbH)}});
        if (!adopted_) gpu_.cmdbuf.clearColor(0, DkColorMask_RGBA, 0.0f, 0.0f, 0.0f, 1.0f);

        bindStaticState();
    }

    void DekoRendererBackend::bindStaticState() {
        dk::RasterizerState rasterizer;
        rasterizer.setCullMode(DkFace_None);
        dk::ColorState color;
        color.setBlendEnable(0, true);
        dk::ColorWriteState colorWrite;
        dk::BlendState blend;
        blend.setFactors(DkBlendFactor_One, DkBlendFactor_InvSrcAlpha, DkBlendFactor_One, DkBlendFactor_InvSrcAlpha);
        blend.setOps(DkBlendOp_Add, DkBlendOp_Add);
        dk::DepthStencilState depthStencil;
        depthStencil.setDepthTestEnable(false);
        depthStencil.setDepthWriteEnable(false);

        gpu_.cmdbuf.bindRasterizerState(rasterizer);
        gpu_.cmdbuf.bindColorState(color);
        gpu_.cmdbuf.bindColorWriteState(colorWrite);
        gpu_.cmdbuf.bindBlendStates(0, {blend});
        gpu_.cmdbuf.bindDepthStencilState(depthStencil);
        gpu_.cmdbuf.bindImageDescriptorSet(gpu_.imageDescriptorAddress(), kDekoDescriptorCount);
        gpu_.cmdbuf.bindSamplerDescriptorSet(gpu_.samplerDescriptorAddress(), 1);
        gpu_.cmdbuf.barrier(DkBarrier_None, DkInvalidateFlags_Descriptors);
    }

    void DekoRendererBackend::writeAtlasDescriptor() {
        if (atlasDescriptorWritten_ || !glyphs_.imageReady()) return;

        dk::ImageView view = glyphs_.view();
        gpu_.imageDescriptors()[kDekoAtlasDescriptorId].initialize(view);
        atlasDescriptorWritten_ = true;
    }

    std::unique_ptr<IRendererBackend> createRendererDeko(RendererOptions opts) {
        return std::make_unique<DekoRendererBackend>(std::move(opts));
    }
}
