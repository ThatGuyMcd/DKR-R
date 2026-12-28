#ifdef NDEBUG
#undef NDEBUG
#endif
#include "runtime_state.hpp"
#include "online_stability/compared_ram.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <vector>

using dkr::runtime::netplay::RuntimeState;

// Different history slots and display buffers can miss different writes.
// Compare the complete serialized image with an ordinary full copy on every
// rotation, including RAM restored from an earlier checkpoint.
static void mirror_rotation() {
    using namespace dkr::runtime::netplay;
    using dkr::online_stability::MirrorStamp;
    constexpr std::size_t bytes = 17 * 4096 + 71;
    RuntimeState state(bytes);
    auto source = make_owned_ram(bytes + 4096);
    auto ram = source->memory();
    std::vector<std::uint8_t> expected(state.snapshot_size());
    std::vector<std::vector<std::uint8_t>> slots(5, expected);
    std::array<MirrorStamp, 5> stamps{};
    std::vector<std::uint8_t> display(ram.size());
    MirrorStamp screen;
    for (std::uint32_t i = 0; i < 160; ++i) {
        auto& slot = slots[i % slots.size()];
        auto& stamp = stamps[i % slots.size()];
        if (i == 80) {
            source = make_owned_ram(bytes + 4096);
            ram = source->memory();
        }
        if (i % 11 == 10) {
            std::uint32_t frame = 0;
            const auto rewind = (i - 2) % slots.size();
            ram[4096] ^= 0x75;
            ram[bytes - 1] ^= 0x87;
            assert(state.restore(ram.data(), slots[rewind], frame, source.get(), stamps[rewind]));
            assert(state.capture(ram.data(), frame, expected));
            assert(expected == slots[rewind]);
            assert(frame == i - 2);
        }
        if (i % 4 != 0) {
            ram[i * 7151 % bytes] ^= 0xa5;
            ram[0] = std::uint8_t(i);
            ram[bytes - 1] = std::uint8_t(i + 1);
            ram[4095] = ram[4096] = std::uint8_t(i * 3);
            ram.back() ^= 0x3c;
        }
        if (i % 3 != 0) {
            source->mirror(display, screen);
            assert(std::equal(display.begin(), display.end(), ram.begin()));
        }
        assert(state.capture(ram.data(), i, slot, source.get(), &stamp));
        assert(state.capture(ram.data(), i, expected));
        assert(slot == expected);
    }
    std::vector<std::uint8_t> other(bytes, 0x4b);
    assert(state.capture(other.data(), 160, slots[0], source.get(), &stamps[0]));
    assert(!stamps[0].source);
    assert(state.capture(ram.data(), 161, slots[0], source.get(), &stamps[0]));
    assert(state.capture(ram.data(), 161, expected));
    assert(slots[0] == expected);
}

int main() {
    mirror_rotation();
    // A private camera saves a prefix twice, restores the first image, draws
    // locally and then restores the canonical image. Exercise a partial page,
    // untouched upper RAM and the failed-render path without a fresh stamp.
    const auto exercise = [](dkr::online_stability::RamSource& source) {
        auto memory = source.memory();
        using dkr::online_stability::MirrorStamp;
        MirrorStamp a{}, b{}, c{}, full{};
        std::vector<std::uint8_t> before(8193), canonical(before), local(before), all(memory.size());
        for (unsigned i = 1; i <= 64; ++i) {
            memory[4] = std::uint8_t(i);
            memory[8193] = 201;
            source.mirror(before, a);
            memory[4098] ^= 29;
            memory[8192] ^= 113;
            source.mirror(canonical, b);
            assert(!source.copy_capture(all, full, b));
            source.rewind_capture(before, a, b);
            assert(std::equal(before.begin(), before.end(), memory.begin()));
            memory[0] ^= 41;
            memory[8193] = 203;
            if (i % 2)
                source.mirror(local, c);
            source.rewind_capture(canonical, b, i % 2 ? c : MirrorStamp{});
            assert(std::equal(canonical.begin(), canonical.end(), memory.begin()) && memory[8193] == 203);
            source.mirror(all, full);
            assert(std::equal(all.begin(), all.end(), memory.begin()));
        }
    };
    dkr::online_stability::ComparedRam prefix(16384);
    exercise(prefix);
    auto platform = dkr::runtime::netplay::make_owned_ram(16384);
    exercise(*platform);
    dkr::online_stability::ComparedRam ram_source(8195);
    dkr::online_stability::MirrorStamp a, b;
    std::vector<std::uint8_t> short_image(4097), full_image(8195);
    auto live = ram_source.memory();
    ram_source.mirror(full_image, a);
    live[4097] = 55;
    ram_source.mirror(short_image, b);
    assert(ram_source.versions()[1] == b.generation && ram_source.versions()[0] == 0);
    live[8194] = 77;
    ram_source.mirror(full_image, a);
    assert(full_image[4097] == 55 && full_image.back() == 77);
    live[4096] = 22;
    ram_source.mirror(short_image, b);
    assert(short_image.back() == 22);
    ram_source.rewind(full_image, a);
    ram_source.mirror(short_image, b);
    assert(short_image.back() == 0 && live.back() == 77);
    constexpr std::size_t memory_size = 4096U;
    RuntimeState state(memory_size);
    std::vector<std::uint8_t> memory(memory_size, 0x31U);
    recomp_context first{};
    recomp_context second{};
    first.r4 = 0x12345678U;
    first.f3.u64 = 0x1122334455667788ULL;
    first.mips3_float_mode = 1;
    second.r29 = 0x87654321U;
    assert(state.register_context(&first));
    assert(state.register_context(&second));
    assert(state.active_context_count() == 2U);

    std::vector<std::uint8_t> snapshot(state.snapshot_size());
    assert(state.capture(memory.data(), 91U, snapshot));

    memory.assign(memory_size, 0xFFU);
    first.r4 = 0;
    first.f3.u64 = 0;
    first.mips3_float_mode = 0;
    second.r29 = 0;
    std::uint32_t restored_frame = 0;
    assert(state.restore(memory.data(), snapshot, restored_frame));
    assert(restored_frame == 91U);
    assert(memory.front() == 0x31U && memory.back() == 0x31U);
    assert(first.r4 == 0x12345678U);
    assert(first.f3.u64 == 0x1122334455667788ULL);
    assert(first.f_odd == &first.f1.u32l);
    assert(second.r29 == 0x87654321U);

    state.unregister_context(&second);
    assert(!state.restore(memory.data(), snapshot, restored_frame));
    state.reset();
    assert(state.active_context_count() == 0U);
}
