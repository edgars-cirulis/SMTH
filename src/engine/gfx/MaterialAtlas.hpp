#pragma once

#include "Resources.hpp"
#include "TextureMipChain.hpp"
#include "TextureStreamingPolicy.hpp"
#include "Uploader.hpp"
#include "VulkanContext.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <vector>

namespace Engine::Gfx {
class MaterialAtlas {
   public:
    static constexpr std::uint32_t kMapCount = 4;

    MaterialAtlas(VulkanContext& context, Uploader& uploader, const GraphicsSettings& settings);

    VkDescriptorSetLayout setLayout() const noexcept { return layout.get(); }
    VkDescriptorSet set() const noexcept { return sets[currentSet]; }
    std::uint32_t residentMip() const noexcept { return baseMip; }

    void stream(float nearestDistance, double timeSeconds);

   private:
    struct Map {
        VkFormat format = VK_FORMAT_UNDEFINED;
        std::vector<TextureMipLevel> mips;
        Image image;
    };

    static constexpr std::size_t kSetRing = kFramesInFlight + 2;

    void makeResident(std::uint32_t mip);
    void releaseRetired();

    VulkanContext& context;
    Uploader& uploader;
    std::array<Map, kMapCount> maps;
    UniqueSampler sampler;
    UniqueDescriptorSetLayout layout;
    UniqueDescriptorPool pool;
    std::array<VkDescriptorSet, kSetRing> sets{};
    std::array<std::uint64_t, kSetRing> lastUsedBy{};
    std::size_t currentSet = 0;
    struct Retired {
        std::array<Image, kMapCount> images;
        std::uint64_t lastUsedBy = 0;
    };
    std::deque<Retired> retired;
    std::uint32_t baseMip = kInitialResidentMip;
    double lastChangeSeconds = -1000.0;
};
}
