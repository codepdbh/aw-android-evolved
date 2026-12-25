// A draw's textures as a set of its own, for a device without descriptor
// indexing (vk::pipeline::BoundTextures): a Mali before Valhall, a PowerVR
// Rogue, Qualcomm's own driver for an Adreno 6xx.
//
// Elsewhere set 1 is every texture there is, bound once, and a draw's record
// says which are its own. That takes an array indexed by what differs between
// the vertices and pixels of one hardware draw, entries written while the set
// is bound, and room for 65,536 images in it. Here set 1 is what one draw
// samples, and the draw binds it when the last draw's was another.
//
// A frame draws with far fewer combinations of textures than it has draws --
// the same wall in twenty pieces, the same soldier in four -- so a set made
// for one is kept for the rest of the slot's frame, by the views and samplers
// it holds. The slot's sets go all at once when it next begins a frame, by
// when the GPU has done with them; a view a set names outlives that, since
// the cache destroys one only after the frames that could name it
// (vk::textures, DestroyDoomed).

#ifdef MW2_HAVE_VULKAN

#include "renderer_state.h"
#include "bindings.h"
#include "texture_cache.h"
#include "../../log.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace vk::renderer::detail
{
    namespace
    {
        constexpr uint32_t kMost = bindings::kTextureSlots + bindings::kBoundMostVertexTextures;
        constexpr uint32_t kSetsAPool = 512;

        struct Named { void* view; void* sampler; };
        struct Made
        {
            uint64_t hash = 0;
            uint32_t pixel = 0, vertex = 0, first = 0;     // its textures, in Store::named
            VkDescriptorSet set = VK_NULL_HANDLE;
        };
        // One a frame slot. The table is open, a power of two in size and at
        // most half full; a place is empty when it was filled in another
        // frame than this.
        struct Store
        {
            std::vector<VkDescriptorPool> pools;
            uint32_t pool = 0, inPool = 0;
            std::vector<Made> made;
            std::vector<Named> named;
            std::vector<uint32_t> table;    // an index of `made` plus one
        };
        Store stores[kFrameSlots];

        VkDescriptorPool NewPool()
        {
            const uint32_t each = vk::pipeline::BoundPixelTextures() + vk::pipeline::BoundVertexTextures();
            const VkDescriptorPoolSize size{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, each * kSetsAPool };
            VkDescriptorPoolCreateInfo info{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
            info.maxSets = kSetsAPool;
            info.poolSizeCount = 1;
            info.pPoolSizes = &size;
            VkDescriptorPool pool = VK_NULL_HANDLE;
            return vkCreateDescriptorPool(g.device, &info, nullptr, &pool) == VK_SUCCESS ? pool : VK_NULL_HANDLE;
        }

        VkDescriptorSet Allocate(Store& store)
        {
            const VkDescriptorSetLayout layout =
                static_cast<VkDescriptorSetLayout>(vk::pipeline::SetLayout(bindings::kTextureSet));
            for (int attempt = 0; attempt < 2; attempt++)
            {
                if (store.inPool == kSetsAPool)
                {
                    store.pool++;
                    store.inPool = 0;
                }
                if (store.pool == store.pools.size())
                {
                    const VkDescriptorPool pool = NewPool();
                    if (!pool) return VK_NULL_HANDLE;
                    store.pools.push_back(pool);
                }
                VkDescriptorSetAllocateInfo info{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
                info.descriptorPool = store.pools[store.pool];
                info.descriptorSetCount = 1;
                info.pSetLayouts = &layout;
                VkDescriptorSet set = VK_NULL_HANDLE;
                if (vkAllocateDescriptorSets(g.device, &info, &set) == VK_SUCCESS)
                {
                    store.inPool++;
                    return set;
                }
                store.inPool = kSetsAPool;      // this one has no more, whatever it was asked for
            }
            return VK_NULL_HANDLE;
        }

        void Grow(Store& store)
        {
            const size_t size = std::max<size_t>(1024, store.table.size() * 2);
            store.table.assign(size, 0);
            for (size_t i = 0; i < store.made.size(); i++)
            {
                size_t at = store.made[i].hash & (size - 1);
                while (store.table[at]) at = (at + 1) & (size - 1);
                store.table[at] = uint32_t(i + 1);
            }
        }
    }

    VkDescriptorSet BoundTextureSet(const DrawnTextures& drawn)
    {
        Store& store = stores[g.slot];
        const uint32_t count = drawn.pixel + drawn.vertex;
        Named named[kMost];
        uint64_t hash = drawn.pixel * 0x9E3779B97F4A7C15ull;
        for (uint32_t i = 0; i < count; i++)
        {
            vk::textures::Placed(drawn.handles[i], named[i].view, named[i].sampler);
            if (!named[i].view || !named[i].sampler) return VK_NULL_HANDLE;
            hash = (hash ^ uint64_t(uintptr_t(named[i].view))) * 0xFF51AFD7ED558CCDull;
            hash = (hash ^ (hash >> 32) ^ uint64_t(uintptr_t(named[i].sampler))) * 0xC4CEB9FE1A85EC53ull;
        }
        hash ^= hash >> 29;
        if ((store.made.size() + 1) * 2 > store.table.size()) Grow(store);
        size_t at = hash & (store.table.size() - 1);
        for (; store.table[at]; at = (at + 1) & (store.table.size() - 1))
        {
            const Made& made = store.made[store.table[at] - 1];
            if (made.hash == hash && made.pixel == drawn.pixel && made.vertex == drawn.vertex &&
                !std::memcmp(&store.named[made.first], named, count * sizeof named[0]))
                return made.set;
        }

        const VkDescriptorSet set = Allocate(store);
        if (!set) return VK_NULL_HANDLE;
        VkDescriptorImageInfo images[kMost];
        VkWriteDescriptorSet writes[kMost];
        for (uint32_t i = 0; i < count; i++)
        {
            images[i] = { static_cast<VkSampler>(named[i].sampler), static_cast<VkImageView>(named[i].view),
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            writes[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            writes[i].dstSet = set;
            writes[i].dstBinding = i < drawn.pixel ? i : bindings::kBoundVertexTextures + i - drawn.pixel;
            writes[i].descriptorCount = 1;
            writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[i].pImageInfo = &images[i];
        }
        vkUpdateDescriptorSets(g.device, count, writes, 0, nullptr);
        Made made{ hash, drawn.pixel, drawn.vertex, uint32_t(store.named.size()), set };
        store.named.insert(store.named.end(), named, named + count);
        store.made.push_back(made);
        store.table[at] = uint32_t(store.made.size());
        return set;
    }

    void BeginBoundTextures()
    {
        if (!vk::pipeline::BoundTextures()) return;
        Store& store = stores[g.slot];
        // How many sets a frame needs, now and then: what this way costs.
        static uint64_t frames = 0, sets = 0;
        sets += store.made.size();
        if (++frames % 1800 == 0)
        {
            LOGI("renderer: a frame's draws take %.0f sets of textures, the mean of 1800 frames", double(sets) / 1800.0);
            sets = 0;
        }
        if (store.made.empty()) return;
        for (uint32_t i = 0; i < store.pools.size() && i <= store.pool; i++)
            vkResetDescriptorPool(g.device, store.pools[i], 0);
        store.pool = store.inPool = 0;
        store.made.clear();
        store.named.clear();
        std::fill(store.table.begin(), store.table.end(), 0u);
    }

    void DestroyBoundTextures()
    {
        for (Store& store : stores)
        {
            for (VkDescriptorPool pool : store.pools) vkDestroyDescriptorPool(g.device, pool, nullptr);
            store = Store{};
        }
    }
}

#endif  // MW2_HAVE_VULKAN
