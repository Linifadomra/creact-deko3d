#ifndef CREACT_NX_IMAGE_HEAP_H
#define CREACT_NX_IMAGE_HEAP_H

#include <cstdint>
#include <optional>
#include <vector>

namespace creact {
    class ImageHeap {
    public:
        explicit ImageHeap(uint32_t size = 0) { reset(size); }

        void reset(uint32_t size);

        std::optional<uint32_t> allocate(uint32_t bytes, uint32_t alignment);

        void release(uint32_t offset, uint32_t bytes);

        uint32_t largestFreeBlock() const;

    private:
        struct Block {
            uint32_t offset;
            uint32_t size;
        };

        void mergeNeighbours();

        std::vector<Block> free_;
    };

    class DescriptorSlots {
    public:
        DescriptorSlots(uint32_t first, uint32_t end) : first_(first), end_(end), next_(first) {
        }

        std::optional<uint32_t> acquire();

        void release(uint32_t slot);

        void reset();

    private:
        uint32_t first_;
        uint32_t end_;
        uint32_t next_;
        std::vector<uint32_t> recycled_;
    };
}

#endif
