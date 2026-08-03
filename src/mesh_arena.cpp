#include "mesh_arena.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace eager {
namespace {

std::size_t alignUp(std::size_t value, std::size_t alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

} // namespace

MeshArenaAllocator::MeshArenaAllocator(std::size_t capacity, std::size_t maximumAllocations)
    : capacity_(capacity) {
    if (capacity == 0) {
        throw std::invalid_argument("mesh arena capacity must be nonzero");
    }
    // One allocation can introduce one extra free block; leave room for both ends.
    freeBlocks_.reserve(maximumAllocations + 2);
    freeBlocks_.push_back({0, capacity});
}

std::optional<ArenaAllocation> MeshArenaAllocator::allocate(std::size_t size, std::size_t alignment) {
    if (size == 0 || alignment == 0 || (alignment & (alignment - 1)) != 0) {
        return std::nullopt;
    }

    std::size_t bestIndex = freeBlocks_.size();
    std::size_t bestOffset{};
    std::size_t bestWaste = std::numeric_limits<std::size_t>::max();
    for (std::size_t index = 0; index < freeBlocks_.size(); ++index) {
        const FreeBlock block = freeBlocks_[index];
        const std::size_t alignedOffset = alignUp(block.offset, alignment);
        if (alignedOffset < block.offset || alignedOffset - block.offset > block.size ||
            size > block.size - (alignedOffset - block.offset)) {
            continue;
        }
        const std::size_t waste = block.size - (alignedOffset - block.offset) - size;
        if (waste < bestWaste) {
            bestIndex = index;
            bestOffset = alignedOffset;
            bestWaste = waste;
        }
    }
    if (bestIndex == freeBlocks_.size()) {
        return std::nullopt;
    }

    FreeBlock& block = freeBlocks_[bestIndex];
    const std::size_t originalEnd = block.offset + block.size;
    const std::size_t prefixSize = bestOffset - block.offset;
    const std::size_t suffixOffset = bestOffset + size;
    const std::size_t suffixSize = originalEnd - suffixOffset;
    if (prefixSize != 0 && suffixSize != 0) {
        block.size = prefixSize;
        freeBlocks_.insert(freeBlocks_.begin() + static_cast<std::ptrdiff_t>(bestIndex + 1),
                           {suffixOffset, suffixSize});
    } else if (prefixSize != 0) {
        block.size = prefixSize;
    } else if (suffixSize != 0) {
        block.offset = suffixOffset;
        block.size = suffixSize;
    } else {
        freeBlocks_.erase(freeBlocks_.begin() + static_cast<std::ptrdiff_t>(bestIndex));
    }
    bytesInUse_ += size;
    return ArenaAllocation{bestOffset, size};
}

void MeshArenaAllocator::release(ArenaAllocation allocation) {
    if (!allocation || allocation.offset > capacity_ || allocation.size > capacity_ - allocation.offset ||
        allocation.size > bytesInUse_) {
        throw std::invalid_argument("invalid mesh arena release");
    }
    const auto position = std::lower_bound(freeBlocks_.begin(), freeBlocks_.end(), allocation.offset,
                                           [](const FreeBlock& block, std::size_t offset) {
                                               return block.offset < offset;
                                           });
    const std::size_t index = static_cast<std::size_t>(position - freeBlocks_.begin());
    if ((index > 0 && freeBlocks_[index - 1].offset + freeBlocks_[index - 1].size > allocation.offset) ||
        (index < freeBlocks_.size() && allocation.offset + allocation.size > freeBlocks_[index].offset)) {
        throw std::invalid_argument("overlapping mesh arena release");
    }
    freeBlocks_.insert(position, {allocation.offset, allocation.size});
    bytesInUse_ -= allocation.size;

    std::size_t mergedIndex = index;
    if (mergedIndex > 0) {
        FreeBlock& previous = freeBlocks_[mergedIndex - 1];
        const FreeBlock& current = freeBlocks_[mergedIndex];
        if (previous.offset + previous.size == current.offset) {
            previous.size += current.size;
            freeBlocks_.erase(freeBlocks_.begin() + static_cast<std::ptrdiff_t>(mergedIndex));
            --mergedIndex;
        }
    }
    if (mergedIndex + 1 < freeBlocks_.size()) {
        FreeBlock& current = freeBlocks_[mergedIndex];
        const FreeBlock& next = freeBlocks_[mergedIndex + 1];
        if (current.offset + current.size == next.offset) {
            current.size += next.size;
            freeBlocks_.erase(freeBlocks_.begin() + static_cast<std::ptrdiff_t>(mergedIndex + 1));
        }
    }
}

std::size_t MeshArenaAllocator::largestFreeBlock() const {
    std::size_t largest{};
    for (const FreeBlock block : freeBlocks_) {
        largest = std::max(largest, block.size);
    }
    return largest;
}

} // namespace eager
