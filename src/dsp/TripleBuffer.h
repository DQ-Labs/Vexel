#pragma once

#include <array>
#include <atomic>

namespace vexel {

// Single-producer, single-consumer wait-free triple buffer.
// Note: If multiple non-audio writers may publish, serialize calls to write() externally.
// Only the writer thread ever overwrites/destroys slot contents; read()/peek() never allocate or deallocate.
template <typename T>
class TripleBuffer {
public:
    TripleBuffer() = default;

    explicit TripleBuffer(const T& initial) {
        buffers_[0] = initial;
        buffers_[1] = initial;
        buffers_[2] = initial;
    }

    void reset(const T& initial) {
        buffers_[0] = initial;
        buffers_[1] = initial;
        buffers_[2] = initial;
        sharedIdx_.store(0, std::memory_order_release);
        writeIdx_ = 1;
        readIdx_ = 2;
    }

    void write(const T& val) {
        buffers_[static_cast<size_t>(writeIdx_)] = val;
        int prev = sharedIdx_.exchange(writeIdx_ | kDirtyBit, std::memory_order_acq_rel);
        writeIdx_ = prev & kIndexMask;
    }

    void write(T&& val) {
        buffers_[static_cast<size_t>(writeIdx_)] = std::move(val);
        int prev = sharedIdx_.exchange(writeIdx_ | kDirtyBit, std::memory_order_acq_rel);
        writeIdx_ = prev & kIndexMask;
    }

    // Swaps to the latest published buffer if dirty and returns a const reference
    // to the reader-owned buffer. Valid until the next read()/readRef() call on the reader thread.
    const T& readRef() noexcept {
        int cur = sharedIdx_.load(std::memory_order_acquire);
        if ((cur & kDirtyBit) != 0) {
            int prev = sharedIdx_.exchange(readIdx_, std::memory_order_acq_rel);
            readIdx_ = prev & kIndexMask;
        }
        return buffers_[static_cast<size_t>(readIdx_)];
    }

    T read() noexcept {
        return readRef();
    }

private:
    static constexpr int kIndexMask = 0x3;
    static constexpr int kDirtyBit  = 0x4;

    std::array<T, 3> buffers_{};
    std::atomic<int> sharedIdx_{ 0 };
    int writeIdx_ = 1;
    int readIdx_ = 2;
};

} // namespace vexel
