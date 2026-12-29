#pragma once
#include <cstddef>
#include <cstdint>
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_SPIRAM 2
struct multi_heap_info_t {
    size_t total_free_bytes = 0, total_allocated_bytes = 0, largest_free_block = 0, minimum_free_bytes = 0;
    size_t allocated_blocks = 0, free_blocks = 0, total_blocks = 0;
};
inline void heap_caps_malloc_extmem_enable(size_t) {}
size_t heap_caps_get_free_size(uint32_t caps);
inline void heap_caps_get_info(multi_heap_info_t* i, uint32_t caps) {
    *i = multi_heap_info_t();
    i->total_free_bytes = heap_caps_get_free_size(caps);
}
