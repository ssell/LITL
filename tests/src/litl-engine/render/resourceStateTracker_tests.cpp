#include "tests.hpp"
#include "litl-engine/render/resourceStateTracker.hpp"

namespace litl::tests
{
    namespace
    {
        constexpr ImageAccessFlag NoAccess = ImageAccessFlagBits::None;
        constexpr PipelineStageFlag NoStage = PipelineStageFlagBits::None;
        constexpr PipelineStageFlag FragmentTests = PipelineStageFlagBits::EarlyFragmentTests | PipelineStageFlagBits::LateFragmentTests;

        [[nodiscard]] TextureResourceHandle texture(uint32_t index)
        {
            return TextureResourceHandle{ .index = index, .version = 1u };
        }

        [[nodiscard]] RenderPassResourceUse use(TextureResourceHandle handle, RenderResourceAccess access, bool discard = false, uint32_t mip = 0u, uint32_t mipCount = 1u)
        {
            return RenderPassResourceUse{
                .texture = handle,
                .access = access,
                .mipLevel = mip,
                .mipCount = mipCount,
                .discard = discard
            };
        }

        /// Runs require for a single use and returns the emitted barriers.
        [[nodiscard]] std::vector<PipelineBarrierCommand> require(ResourceStateTracker& tracker, PipelineBindType kind, RenderPassResourceUse const& passUse)
        {
            std::vector<PipelineBarrierCommand> barriers;
            tracker.require(kind, std::span<RenderPassResourceUse const>{ &passUse, 1u }, barriers);
            return barriers;
        }

        [[nodiscard]] std::vector<PipelineBarrierCommand> require(ResourceStateTracker& tracker, PipelineBindType kind, std::initializer_list<RenderPassResourceUse> passUses)
        {
            std::vector<PipelineBarrierCommand> barriers;
            tracker.require(kind, std::span<RenderPassResourceUse const>{ passUses.begin(), passUses.size() }, barriers);
            return barriers;
        }
    }

    // -------------------------------------------------------------------------------------
    // Tracking
    // -------------------------------------------------------------------------------------

    LITL_TEST_CASE("Track Untrack", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);

        REQUIRE(tracker.isTracked(tex) == false);

        tracker.track(tex, 1u);

        REQUIRE(tracker.isTracked(tex) == true);
        REQUIRE(tracker.getLayout(tex, 0u) == ImageLayoutType::Undefined);

        tracker.untrack(tex);

        REQUIRE(tracker.isTracked(tex) == false);
        REQUIRE(tracker.getLayout(tex, 0u) == ImageLayoutType::Undefined);
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Track Initial Layout", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);

        tracker.track(tex, 1u, ImageLayoutType::ShaderReadOnly);

        REQUIRE(tracker.getLayout(tex, 0u) == ImageLayoutType::ShaderReadOnly);

        // Already in the right layout and never written: sampling needs no barrier.
        const auto barriers = require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::Sampled));

        REQUIRE(barriers.empty() == true);
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Require Untracked Asserts", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        std::vector<PipelineBarrierCommand> barriers;

        LITL_START_ASSERT_CAPTURE
            barriers = require(tracker, PipelineBindType::Graphics, use(texture(1u), RenderResourceAccess::Sampled));
        LITL_END_ASSERT_CAPTURE

            REQUIRE(barriers.empty() == true);
    } LITL_END_TEST_CASE

        // -------------------------------------------------------------------------------------
        // Single uses
        // -------------------------------------------------------------------------------------

        LITL_TEST_CASE("First Use Discard Color", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);
        tracker.track(tex, 1u);

        const auto barriers = require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::ColorAttachment, true));

        REQUIRE(barriers.size() == 1u);
        REQUIRE(barriers[0].texture == tex);
        REQUIRE(barriers[0].fromLayout == ImageLayoutType::Undefined);
        REQUIRE(barriers[0].toLayout == ImageLayoutType::Color);
        REQUIRE(barriers[0].sourceStage == NoStage);
        REQUIRE(barriers[0].sourceAccess == NoAccess);
        REQUIRE(barriers[0].destStage == PipelineStageFlagBits::ColorAttachmentOutput);
        REQUIRE(barriers[0].destAccess == (ImageAccessFlagBits::ColorRead | ImageAccessFlagBits::ColorWrite));
        REQUIRE(barriers[0].mipLevel == 0u);
        REQUIRE(barriers[0].mipCount == 1u);
        REQUIRE(tracker.getLayout(tex, 0u) == ImageLayoutType::Color);
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Color Write Then Sample", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);
        tracker.track(tex, 1u);

        (void)require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::ColorAttachment, true));
        const auto barriers = require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::Sampled));

        REQUIRE(barriers.size() == 1u);
        REQUIRE(barriers[0].fromLayout == ImageLayoutType::Color);
        REQUIRE(barriers[0].toLayout == ImageLayoutType::ShaderReadOnly);
        REQUIRE(barriers[0].sourceStage == PipelineStageFlagBits::ColorAttachmentOutput);
        REQUIRE(barriers[0].sourceAccess == ImageAccessFlagBits::ColorWrite);       // read bits stripped
        REQUIRE(barriers[0].destStage == PipelineStageFlagBits::FragmentShader);
        REQUIRE(barriers[0].destAccess == ImageAccessFlagBits::ShaderSampledRead);
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Depth Write Then Read Only", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);
        tracker.track(tex, 1u);

        (void)require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::DepthAttachment, true));
        const auto barriers = require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::DepthReadOnly));

        REQUIRE(barriers.size() == 1u);
        REQUIRE(barriers[0].fromLayout == ImageLayoutType::DepthStencil);
        REQUIRE(barriers[0].toLayout == ImageLayoutType::DepthStencilReadOnly);
        REQUIRE(barriers[0].sourceStage == FragmentTests);
        REQUIRE(barriers[0].sourceAccess == ImageAccessFlagBits::DepthStencilWrite);
        REQUIRE(barriers[0].destStage == FragmentTests);
        REQUIRE(barriers[0].destAccess == ImageAccessFlagBits::DepthStencilRead);
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Compute Default Stage", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);
        tracker.track(tex, 1u);

        const auto barriers = require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::StorageWrite, true));

        REQUIRE(barriers.size() == 1u);
        REQUIRE(barriers[0].toLayout == ImageLayoutType::General);
        REQUIRE(barriers[0].destStage == PipelineStageFlagBits::ComputeShader);
        REQUIRE(barriers[0].destAccess == ImageAccessFlagBits::ShaderStorageWrite);
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Stage Override", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);
        tracker.track(tex, 1u);

        auto vertexSample = use(tex, RenderResourceAccess::Sampled, true);
        vertexSample.stage = PipelineStageFlagBits::VertexShader;

        const auto barriers = require(tracker, PipelineBindType::Graphics, vertexSample);

        REQUIRE(barriers.size() == 1u);
        REQUIRE(barriers[0].destStage == PipelineStageFlagBits::VertexShader);
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Attachment In Compute Asserts", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);
        tracker.track(tex, 1u);

        std::vector<PipelineBarrierCommand> barriers;

        LITL_START_ASSERT_CAPTURE
            barriers = require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::ColorAttachment, true));
        LITL_END_ASSERT_CAPTURE

            REQUIRE(barriers.empty() == true);
        REQUIRE(tracker.getLayout(tex, 0u) == ImageLayoutType::Undefined);           // state untouched
    } LITL_END_TEST_CASE

        // -------------------------------------------------------------------------------------
            // Hazards
        // -------------------------------------------------------------------------------------

        LITL_TEST_CASE("Read After Read No Barrier", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);
        tracker.track(tex, 1u);

        (void)require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::ColorAttachment, true));
        const auto first = require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::Sampled));
        const auto second = require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::Sampled));

        REQUIRE(first.size() == 1u);
        REQUIRE(second.empty() == true);
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Write After Read Waits On All Readers", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);
        tracker.track(tex, 1u);

        (void)require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::ColorAttachment, true));
        (void)require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::Sampled));     // e.g. SSAO
        (void)require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::Sampled));    // e.g. composite

        const auto barriers = require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::ColorAttachment, true));

        REQUIRE(barriers.size() == 1u);
        REQUIRE(barriers[0].fromLayout == ImageLayoutType::Undefined);
        REQUIRE(barriers[0].toLayout == ImageLayoutType::Color);
        REQUIRE(barriers[0].sourceStage == (PipelineStageFlagBits::ComputeShader | PipelineStageFlagBits::FragmentShader));
        REQUIRE(barriers[0].sourceAccess == NoAccess);                              // execution dependency only
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Write After Write Same Layout", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);
        tracker.track(tex, 1u);

        (void)require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::StorageWrite, true));
        const auto barriers = require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::StorageWrite));

        REQUIRE(barriers.size() == 1u);
        REQUIRE(barriers[0].fromLayout == ImageLayoutType::General);
        REQUIRE(barriers[0].toLayout == ImageLayoutType::General);
        REQUIRE(barriers[0].sourceStage == PipelineStageFlagBits::ComputeShader);
        REQUIRE(barriers[0].sourceAccess == ImageAccessFlagBits::ShaderStorageWrite);
        REQUIRE(barriers[0].destAccess == ImageAccessFlagBits::ShaderStorageWrite);
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Discard Keeps Source Stage", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);
        tracker.track(tex, 1u);

        (void)require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::StorageWrite, true));
        const auto barriers = require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::ColorAttachment, true));

        REQUIRE(barriers.size() == 1u);
        REQUIRE(barriers[0].fromLayout == ImageLayoutType::Undefined);              // contents discarded...
        REQUIRE(barriers[0].sourceStage == PipelineStageFlagBits::ComputeShader);  // ...but still ordered after the write
        REQUIRE(barriers[0].sourceAccess == ImageAccessFlagBits::ShaderStorageWrite);
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("State Persists Across Frames", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);
        tracker.track(tex, 1u);

        for (uint32_t frame = 0u; frame < 4u; ++frame)
        {
            const auto write = require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::ColorAttachment, true));
            const auto read = require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::Sampled));

            REQUIRE(write.size() == 1u);
            REQUIRE(read.size() == 1u);

            // Frame 0 has nothing to wait on; every later frame waits on the previous frame's sample.
            REQUIRE(write[0].sourceStage == ((frame == 0u) ? NoStage : PipelineStageFlag{ PipelineStageFlagBits::FragmentShader }));
        }
    } LITL_END_TEST_CASE

        // -------------------------------------------------------------------------------------
            // Merging uses within a pass
        // -------------------------------------------------------------------------------------

        LITL_TEST_CASE("Merge Sampled And Depth Read Only", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);
        tracker.track(tex, 1u);

        (void)require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::DepthAttachment, true));

        const auto barriers = require(tracker, PipelineBindType::Graphics, {
            use(tex, RenderResourceAccess::DepthReadOnly),
            use(tex, RenderResourceAccess::Sampled)
            });

        REQUIRE(barriers.size() == 1u);
        REQUIRE(barriers[0].toLayout == ImageLayoutType::DepthStencilReadOnly);
        REQUIRE(barriers[0].destStage == (FragmentTests | PipelineStageFlagBits::FragmentShader));
        REQUIRE(barriers[0].destAccess == (ImageAccessFlagBits::DepthStencilRead | ImageAccessFlagBits::ShaderSampledRead));
        REQUIRE(tracker.getLayout(tex, 0u) == ImageLayoutType::DepthStencilReadOnly);
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Merge Duplicate Uses", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);
        tracker.track(tex, 1u);

        (void)require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::ColorAttachment, true));

        const auto barriers = require(tracker, PipelineBindType::Compute, {
            use(tex, RenderResourceAccess::Sampled),
            use(tex, RenderResourceAccess::Sampled)
            });

        REQUIRE(barriers.size() == 1u);
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Merge Discard Only If All Discard", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);
        tracker.track(tex, 1u);

        (void)require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::StorageWrite, true));

        const auto barriers = require(tracker, PipelineBindType::Compute, {
            use(tex, RenderResourceAccess::StorageWrite, true),
            use(tex, RenderResourceAccess::StorageRead, false)
            });

        REQUIRE(barriers.size() == 1u);
        REQUIRE(barriers[0].fromLayout == ImageLayoutType::General);               // contents kept
        REQUIRE(barriers[0].destAccess == (ImageAccessFlagBits::ShaderStorageRead | ImageAccessFlagBits::ShaderStorageWrite));
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Conflicting Layouts Assert", "[engine::render::resourceStateTracker]")
    {
        ResourceStateTracker tracker{};
        const auto tex = texture(1u);
        tracker.track(tex, 1u);

        LITL_START_ASSERT_CAPTURE
        (void)require(tracker, PipelineBindType::Graphics, {
            use(tex, RenderResourceAccess::ColorAttachment, true),
            use(tex, RenderResourceAccess::Sampled)
            });
        LITL_END_ASSERT_CAPTURE
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Multiple Textures One Pass", "[engine::render::resourceStateTracker]")
        {
            ResourceStateTracker tracker{};
            const auto gb0 = texture(1u);
            const auto gb1 = texture(2u);
            const auto depth = texture(3u);

            tracker.track(gb0, 1u);
            tracker.track(gb1, 1u);
            tracker.track(depth, 1u);

            const auto barriers = require(tracker, PipelineBindType::Graphics, {
                use(gb0, RenderResourceAccess::ColorAttachment, true),
                use(gb1, RenderResourceAccess::ColorAttachment, true),
                use(depth, RenderResourceAccess::DepthAttachment, true)
                });

            REQUIRE(barriers.size() == 3u);
            REQUIRE(barriers[0].texture == gb0);
            REQUIRE(barriers[1].texture == gb1);
            REQUIRE(barriers[2].texture == depth);
        } LITL_END_TEST_CASE

            // -------------------------------------------------------------------------------------
                // Mips
            // -------------------------------------------------------------------------------------

            LITL_TEST_CASE("Mip Chain Per Mip Barriers", "[engine::render::resourceStateTracker]")
        {
            constexpr uint32_t MipCount = 6u;

            ResourceStateTracker tracker{};
            const auto tex = texture(1u);
            tracker.track(tex, MipCount);

            // Bloom downsample: each dispatch reads mip n-1 and writes mip n.
            (void)require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::StorageWrite, true, 0u));

            for (uint32_t mip = 1u; mip < MipCount; ++mip)
            {
                const auto barriers = require(tracker, PipelineBindType::Compute, {
                    use(tex, RenderResourceAccess::Sampled, false, mip - 1u),
                    use(tex, RenderResourceAccess::StorageWrite, true, mip)
                    });

                REQUIRE(barriers.size() == 2u);
                REQUIRE(barriers[0].mipLevel == (mip - 1u));
                REQUIRE(barriers[0].toLayout == ImageLayoutType::ShaderReadOnly);
                REQUIRE(barriers[1].mipLevel == mip);
                REQUIRE(barriers[1].toLayout == ImageLayoutType::General);
            }

            REQUIRE(tracker.getLayout(tex, 0u) == ImageLayoutType::ShaderReadOnly);
            REQUIRE(tracker.getLayout(tex, MipCount - 1u) == ImageLayoutType::General);
        } LITL_END_TEST_CASE

            LITL_TEST_CASE("Mip Chain Coalesces", "[engine::render::resourceStateTracker]")
        {
            constexpr uint32_t MipCount = 6u;

            ResourceStateTracker tracker{};
            const auto tex = texture(1u);
            tracker.track(tex, MipCount);

            for (uint32_t mip = 0u; mip < MipCount; ++mip)
            {
                (void)require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::StorageWrite, true, mip));
            }

            const auto barriers = require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::Sampled, false, 0u, ResourceStateTracker::AllRemainingMips));

            REQUIRE(barriers.size() == 1u);
            REQUIRE(barriers[0].mipLevel == 0u);
            REQUIRE(barriers[0].mipCount == MipCount);
            REQUIRE(barriers[0].fromLayout == ImageLayoutType::General);
            REQUIRE(barriers[0].toLayout == ImageLayoutType::ShaderReadOnly);
        } LITL_END_TEST_CASE

            LITL_TEST_CASE("Mip Chain Splits On Differing State", "[engine::render::resourceStateTracker]")
        {
            constexpr uint32_t MipCount = 4u;

            ResourceStateTracker tracker{};
            const auto tex = texture(1u);
            tracker.track(tex, MipCount);

            // Mips 0-1 written, mips 2-3 sampled: the whole-chain read needs two barrier ranges.
            (void)require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::StorageWrite, true, 0u, 2u));
            (void)require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::StorageWrite, true, 2u, 2u));
            (void)require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::Sampled, false, 2u, 2u));

            const auto barriers = require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::Sampled, false, 0u, ResourceStateTracker::AllRemainingMips));

            REQUIRE(barriers.size() == 2u);
            REQUIRE(barriers[0].mipLevel == 0u);
            REQUIRE(barriers[0].mipCount == 2u);
            REQUIRE(barriers[0].fromLayout == ImageLayoutType::General);
            REQUIRE(barriers[1].mipLevel == 2u);
            REQUIRE(barriers[1].mipCount == 2u);
            REQUIRE(barriers[1].fromLayout == ImageLayoutType::ShaderReadOnly);       // no layout change, but the stage widened... see note
        } LITL_END_TEST_CASE

            LITL_TEST_CASE("Mip Out Of Range Asserts", "[engine::render::resourceStateTracker]")
        {
            ResourceStateTracker tracker{};
            const auto tex = texture(1u);
            tracker.track(tex, 2u);

            LITL_START_ASSERT_CAPTURE
            (void)require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::Sampled, false, 1u, 2u));
            LITL_END_ASSERT_CAPTURE
        } LITL_END_TEST_CASE

            // -------------------------------------------------------------------------------------
                // Reset
            // -------------------------------------------------------------------------------------

                LITL_TEST_CASE("Reset After Write", "[engine::render::resourceStateTracker]")
            {
                ResourceStateTracker tracker{};
                const auto tex = texture(1u);
                tracker.track(tex, 1u);

                (void)require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::StorageWrite, true));
                tracker.reset(tex);

                REQUIRE(tracker.getLayout(tex, 0u) == ImageLayoutType::Undefined);

                const auto barriers = require(tracker, PipelineBindType::Compute, use(tex, RenderResourceAccess::StorageWrite));

                REQUIRE(barriers.size() == 1u);
                REQUIRE(barriers[0].fromLayout == ImageLayoutType::Undefined);
                REQUIRE(barriers[0].sourceStage == PipelineStageFlagBits::ComputeShader);
                REQUIRE(barriers[0].sourceAccess == ImageAccessFlagBits::ShaderStorageWrite);
            } LITL_END_TEST_CASE

                LITL_TEST_CASE("Reset After Read", "[engine::render::resourceStateTracker]")
            {
                ResourceStateTracker tracker{};
                const auto tex = texture(1u);
                tracker.track(tex, 1u);

                (void)require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::ColorAttachment, true));
                (void)require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::Sampled));
                tracker.reset(tex);

                const auto barriers = require(tracker, PipelineBindType::Graphics, use(tex, RenderResourceAccess::ColorAttachment));

                REQUIRE(barriers.size() == 1u);
                REQUIRE(barriers[0].fromLayout == ImageLayoutType::Undefined);
                REQUIRE(barriers[0].sourceStage == PipelineStageFlagBits::FragmentShader);
                REQUIRE(barriers[0].sourceAccess == NoAccess);
            } LITL_END_TEST_CASE

            LITL_TEST_CASE("Reset Untracked Asserts", "[engine::render::resourceStateTracker]")
            {
                ResourceStateTracker tracker{};

                LITL_START_ASSERT_CAPTURE
                    tracker.reset(texture(1u));
                LITL_END_ASSERT_CAPTURE
            } LITL_END_TEST_CASE
}