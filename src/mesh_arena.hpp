#pragma once

#include <cstddef>
#include <optional>
#include <vector>

namespace eager {

struct ArenaAllocation {
    std::size_t offset{};
    std::size_t size{};

    [[nodiscard]] explicit operator bool() const { return size != 0; }
};

// Allocation metadata for the fixed device-local vertex arena. It never owns GPU memory.
class MeshArenaAllocator {
public:
    explicit MeshArenaAllocator(std::size_t capacity, std::size_t maximumAllocations = 2'500);

    [[nodiscard]] std::optional<ArenaAllocation> allocate(std::size_t size,
                                                          std::size_t alignment = 4);
    void release(ArenaAllocation allocation);

    [[nodiscard]] std::size_t capacity() const { return capacity_; }
    [[nodiscard]] std::size_t bytesInUse() const { return bytesInUse_; }
    [[nodiscard]] std::size_t largestFreeBlock() const;
    [[nodiscard]] std::size_t freeBlockCount() const { return freeBlocks_.size(); }

private:
    struct FreeBlock {
        std::size_t offset{};
        std::size_t size{};
    };

    std::size_t capacity_{};
    std::size_t bytesInUse_{};
    std::vector<FreeBlock> freeBlocks_;
};

} // namespace eager
