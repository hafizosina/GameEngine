#pragma once
#include <cstdint>

namespace Zhenzhu {

struct DealsDamage {
    int      amount  = 0;
    uint32_t targets = 0xFFFFFFFFu;   // collision layer bits it damages (CollisionLayers::Bit)
};

} // namespace Zhenzhu
