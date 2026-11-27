#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>

typedef struct OrionPool OrionPool;
typedef struct OrionBlock OrionBlock;

struct OrionBlock {
    OrionBlock *next;
    OrionPool *pool;
    size_t size;
    uint32_t magic;
    uint32_t free;
};

struct OrionPool {
    OrionPool *next;
    size_t size;
    OrionBlock *first;
};

static OrionPool *orion_pools;

static size_t align_size(size_t value) {
    return (value + 15) & ~(size_t)15;
}

static OrionPool *new_pool(size_t requested) {
    size_t first_offset = align_size(sizeof(OrionPool));
    size_t total = first_offset + sizeof(OrionBlock) + requested;
    if (total < 65536) total = 65536;
    total = (total + 4095) & ~(size_t)4095;
    OrionPool *pool = mmap(NULL, total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (pool == MAP_FAILED) return NULL;
    pool->size = total;
    pool->next = orion_pools;
    pool->first = (OrionBlock *)((unsigned char *)pool + first_offset);
    pool->first->next = NULL;
    pool->first->pool = pool;
    pool->first->size = total - first_offset - sizeof(OrionBlock);
    pool->first->magic = 0x4f52424c;
    pool->first->free = 1;
    orion_pools = pool;
    return pool;
}

void *malloc(size_t size) {
    if (!size) size = 1;
    size = align_size(size);
    for (;;) {
        for (OrionPool *pool = orion_pools; pool; pool = pool->next) {
            for (OrionBlock *block = pool->first; block; block = block->next) {
                if (!block->free || block->size < size) continue;
                if (block->size >= size + sizeof(OrionBlock) + 32) {
                    OrionBlock *tail = (OrionBlock *)((unsigned char *)(block + 1) + size);
                    tail->next = block->next;
                    tail->pool = pool;
                    tail->size = block->size - size - sizeof(OrionBlock);
                    tail->magic = 0x4f52424c;
                    tail->free = 1;
                    block->next = tail;
                    block->size = size;
                }
                block->free = 0;
                return block + 1;
            }
        }
        if (!new_pool(size)) return NULL;
    }
}

void free(void *pointer) {
    if (!pointer) return;
    OrionBlock *block = (OrionBlock *)pointer - 1;
    if (block->magic != 0x4f52424c) return;
    block->free = 1;
    OrionPool *pool = block->pool;
    for (OrionBlock *current = pool->first; current && current->next;) {
        OrionBlock *next = current->next;
        if (current->free && next->free && (unsigned char *)(current + 1) + current->size == (unsigned char *)next) {
            current->size += sizeof(OrionBlock) + next->size;
            current->next = next->next;
        } else {
            current = current->next;
        }
    }
}

void *calloc(size_t count, size_t size) {
    if (size && count > (size_t)-1 / size) return NULL;
    size_t total = count * size;
    void *pointer = malloc(total);
    if (pointer) memset(pointer, 0, total);
    return pointer;
}

void *realloc(void *pointer, size_t size) {
    if (!pointer) return malloc(size);
    if (!size) {
        free(pointer);
        return NULL;
    }
    OrionBlock *block = (OrionBlock *)pointer - 1;
    if (block->magic != 0x4f52424c) return NULL;
    if (block->size >= size) return pointer;
    void *replacement = malloc(size);
    if (!replacement) return NULL;
    memcpy(replacement, pointer, block->size);
    free(pointer);
    return replacement;
}
