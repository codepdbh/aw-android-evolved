#pragma once

#include "gpu/texture.h"
#include <cstdint>

namespace vk::bc
{
    // Whether this Xenos texture format is a Block-Compressed format (BC1..BC5).
    bool IsBCFormat(uint32_t xenosFormat);

    // Whether Decompress can also write this uncompressed format in one that
    // every device samples: 4_4_4_4 as eight bits a channel, and one, two or
    // four channels of sixteen bits as half floats (eleven bits of the
    // sixteen). Qualcomm's own driver for an Adreno 5xx samples none of them.
    bool Widens(uint32_t xenosFormat);

    // How much of the Snapdragon workaround applies where the driver's own BC
    // sampling is left enabled (pipeline.cpp turns it off on Qualcomm's
    // driver, because its compressed-sampling path renders
    // BC1-with-1-bit-alpha surfaces black or missing for a frame at a time,
    // and leaves it on under Turnip). MW2_ADRENO_BC says otherwise:
    //   hw    -- keep the driver's BC sampling, as MW2_FORCE_BC_HW=1 does
    //   dxt1  -- keep it, and decode only the BC1 family in software
    //   sw    -- every BC format in software, Turnip's too
    // Unset is `sw` on Qualcomm's driver and `hw` on Turnip.
    enum class AdrenoBC { kAll, kHardware, kDxt1Only };
    AdrenoBC AdrenoMode();

    // Decompress a BC texture into uncompressed formats (RGBA8, R8, RG8), or
    // write one that Widens in the format named there.
    // Returns true on success and updates outVulkanFormat to the uncompressed VkFormat.
    bool Decompress(const gpu::TextureData& src, uint32_t xenosFormat,
                    gpu::TextureData& dst, int& outVulkanFormat);
}
