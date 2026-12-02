#pragma once

#include "memory_symbols.hpp"
#include "regional_memory_symbols.hpp"
#include "revision_addresses.hpp"

// The shared allocator code is also compiled into the US owned engine. Bind
// its pool lookup to the regional symbols only in this native offline adapter.
static std::uint32_t RuntimeMemoryPoolsAddress(unsigned legacy_revision) {
    using namespace dkr::runtime;
    switch (revision_addresses::selected_revision()) {
    case rom::Revision::JpnV79:
        return revision_addresses::kJpnV79MemoryPools;
    case rom::Revision::PalV80:
        return revision_addresses::kPalV80MemoryPools;
    default:
        return dkr_memory_pools_address(legacy_revision);
    }
}
#define dkr_memory_pools_address RuntimeMemoryPoolsAddress
#include "mods/legacy_memory_safety.h"
#undef dkr_memory_pools_address
