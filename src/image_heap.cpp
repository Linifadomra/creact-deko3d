#include "image_heap.h"

#include <algorithm>

namespace creact {
    namespace {
        uint32_t alignUp(uint32_t value, uint32_t alignment) {
            if (alignment == 0) return value;

            return (value + alignment - 1u) / alignment * alignment;
        }
    }

    void ImageHeap::reset(uint32_t size) {
        free_.clear();
        if (size > 0) free_.push_back(Block{0, size});
    }

    std::optional<uint32_t> ImageHeap::allocate(uint32_t bytes, uint32_t alignment) {
        if (bytes == 0) return std::nullopt;

        for (size_t i = 0; i < free_.size(); ++i) {
            const Block block = free_[i];
            const uint32_t start = alignUp(block.offset, alignment);
            const uint64_t end = uint64_t(start) + bytes;
            if (end > uint64_t(block.offset) + block.size) continue;

            free_.erase(free_.begin() + std::ptrdiff_t(i));
            if (start > block.offset) free_.push_back(Block{block.offset, start - block.offset});

            const uint32_t tail = block.offset + block.size - uint32_t(end);
            if (tail > 0) free_.push_back(Block{uint32_t(end), tail});

            mergeNeighbours();

            return start;
        }

        return std::nullopt;
    }

    void ImageHeap::release(uint32_t offset, uint32_t bytes) {
        if (bytes == 0) return;

        free_.push_back(Block{offset, bytes});
        mergeNeighbours();
    }

    void ImageHeap::mergeNeighbours() {
        std::sort(free_.begin(), free_.end(), [](const Block &a, const Block &b) { return a.offset < b.offset; });
        std::vector<Block> merged;
        for (const Block &block: free_) {
            if (!merged.empty() && merged.back().offset + merged.back().size == block.offset) {
                merged.back().size += block.size;
                continue;
            }

            merged.push_back(block);
        }

        free_.swap(merged);
    }

    uint32_t ImageHeap::largestFreeBlock() const {
        uint32_t largest = 0;
        for (const Block &block: free_) largest = std::max(largest, block.size);

        return largest;
    }

    std::optional<uint32_t> DescriptorSlots::acquire() {
        if (!recycled_.empty()) {
            const uint32_t slot = recycled_.back();
            recycled_.pop_back();

            return slot;
        }

        if (next_ >= end_) return std::nullopt;

        return next_++;
    }

    void DescriptorSlots::release(uint32_t slot) {
        if (slot >= first_ && slot < end_) recycled_.push_back(slot);
    }

    void DescriptorSlots::reset() {
        next_ = first_;
        recycled_.clear();
    }
}
