#include "time_trial/theatre_frames.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>

using dkr::runtime::time_trial::FrameStamp;
using dkr::runtime::time_trial::TheatreFrames;

namespace {

void require(bool condition) {
    if (!condition)
        std::abort();
}

void set_frame(unsigned update, std::vector<std::uint8_t>& image) {
    image[0] = static_cast<std::uint8_t>(update / 2);
    image[4109] = static_cast<std::uint8_t>((update / 2) % 5);
    image[image.size() - 1] = static_cast<std::uint8_t>((update / 2) * 17);
}

} // namespace

int main() {
    std::vector<std::uint8_t> initial(TheatreFrames::ImageBytes);
    for (std::size_t i = 0; i < initial.size(); ++i)
        initial[i] = static_cast<std::uint8_t>((i * 31) / 7);
    std::vector<std::uint8_t> image = initial;
    TheatreFrames archive;
    const auto start = std::chrono::steady_clock::now();
    for (unsigned update = 1; update <= 94; ++update) {
        set_frame(update, image);
        FrameStamp stamp{};
        stamp.progress.updates = update;
        require(archive.append({}, stamp, std::span<const std::uint8_t, TheatreFrames::ImageBytes>(image)));
    }
    const double append_ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    require(archive.last() == 94);
    for (unsigned update : {1, 44, 45, 46, 47, 89, 90, 91, 94, 51, 52, 1, 3, 4, 93}) {
        const auto* frame = archive.load(update);
        require(frame && frame->stamp.progress.updates == update);
        set_frame(update, initial);
        require(std::memcmp(archive.image(), initial.data(), initial.size()) == 0);
    }
    std::printf("Theatre archive: exact images across forward seeks and rewinds; append-ms=%.3f\n", append_ms);

    TheatreFrames stream(true);
    const auto stream_start = std::chrono::steady_clock::now();
    for (unsigned update = 1; update <= 94; ++update) {
        set_frame(update, image);
        FrameStamp stamp{};
        stamp.progress.updates = update;
        require(stream.append({}, stamp, std::span<const std::uint8_t, TheatreFrames::ImageBytes>(image)));
        if (update == 12) {
            stamp.progress.updates = 13;
            require(!stream.append({}, stamp, std::span<const std::uint8_t, TheatreFrames::ImageBytes>(image)));
        }
        if (update < 12)
            continue;
        const auto* frame = stream.load(update);
        require(frame && frame->stamp.progress.updates == update);
        set_frame(update, initial);
        require(std::memcmp(stream.image(), initial.data(), initial.size()) == 0);
    }
    const double stream_ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - stream_start).count();
    std::printf("Theatre stream: exact images with a bounded queue; append-and-read-ms=%.3f\n", stream_ms);

    using namespace dkr::runtime;
    GraphicsSnapshotPool<TheatreFrames::ImageBytes> pool;
    TheatreFrames retained_stream(true);
    auto submitted = pool.acquire();
    std::memcpy(submitted.get(), initial.data(), initial.size());
    auto* expected = submitted.get();
    FrameStamp owned_stamp{};
    owned_stamp.progress.updates = 1;
    {
        graphics_handoff::RendererSubmission submission(submitted);
        require(!graphics_handoff::RendererSubmission::take(image.data()));
        const std::span<const std::uint8_t, TheatreFrames::ImageBytes> view(expected, TheatreFrames::ImageBytes);
        require(retained_stream.append({}, owned_stamp, view, graphics_handoff::RendererSubmission::take(expected)));
        require(!submitted && !graphics_handoff::RendererSubmission::take(expected));
    }
    require(retained_stream.load(1) && retained_stream.image() == expected);
    require(std::memcmp(retained_stream.image(), initial.data(), initial.size()) == 0);
    require(!graphics_handoff::RendererSubmission::take(expected));
    owned_stamp.progress.updates = 2;
    require(retained_stream.append({}, owned_stamp, std::span<const std::uint8_t, TheatreFrames::ImageBytes>(initial)));
    require(retained_stream.load(2) && retained_stream.image() != expected);
    require(pool.acquire().get() == expected);

    TheatreFrames retained_archive;
    auto archived = pool.acquire();
    std::memcpy(archived.get(), initial.data(), initial.size());
    owned_stamp.progress.updates = 1;
    const std::span<const std::uint8_t, TheatreFrames::ImageBytes> archived_view(archived.get(), initial.size());
    require(retained_archive.append({}, owned_stamp, archived_view, std::move(archived)));
    require(retained_archive.load(1));
    const auto* pinned_image = retained_archive.image();
    // Advance past the producer queue capacity while keeping the frame that
    // the renderer has already loaded alive.
    for (unsigned update = 2; update <= 9; ++update) {
        owned_stamp.progress.updates = update;
        set_frame(update, image);
        require(
            retained_archive.append({}, owned_stamp, std::span<const std::uint8_t, TheatreFrames::ImageBytes>(image)));
    }
    require(std::memcmp(pinned_image, initial.data(), initial.size()) == 0);
    require(retained_archive.load(1));
    require(std::memcmp(retained_archive.image(), initial.data(), initial.size()) == 0);
}
