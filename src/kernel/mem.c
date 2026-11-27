#include <aarch64/mmu.h>
#include <common/rc.h>
#include <common/spinlock.h>
#include <driver/memlayout.h>
#include <kernel/mem.h>
// #include <kernel/printk.h>

#define ALIGNMENT 8
#define CLASS_COUNT (PAGE_SIZE / ALIGNMENT + 1)

RefCount kalloc_page_cnt;

typedef struct FreePage {
    struct FreePage *next;
} FreePage;

typedef union BlockHeader {
    union BlockHeader *next;
    u64 block_size;
} BlockHeader;

static FreePage *free_pages;
static SpinLock page_lock;
static SpinLock block_lock;
static BlockHeader *free_blocks[CLASS_COUNT];

extern char end[];

void kinit() {
    init_rc(&kalloc_page_cnt);
    init_spinlock(&page_lock);
    init_spinlock(&block_lock);

    free_pages = NULL;
    for (int i = 0; i < CLASS_COUNT; i++) {
        free_blocks[i] = NULL;
    }

    u64 first_pa = round_up(K2P(end), PAGE_SIZE);
    for (u64 pa = first_pa; pa < PHYSTOP; pa += PAGE_SIZE) {
        FreePage *page = (FreePage *) P2K(pa);
        page->next = free_pages;
        free_pages = page;
    }

    return;
}

void* kalloc_page() {
    acquire_spinlock(&page_lock);

    FreePage *page = free_pages;
    if (page != NULL) {
        free_pages = page->next;
    }

    release_spinlock(&page_lock);
    if (page != NULL) {
        increment_rc(&kalloc_page_cnt);
    }
    return page;
}

void kfree_page(void* p) {
    if (p == NULL) {
        return;
    }

    decrement_rc(&kalloc_page_cnt);
    acquire_spinlock(&page_lock);
    FreePage *page = (FreePage *) p;
    page->next = free_pages;
    free_pages = page;
    release_spinlock(&page_lock);
    return;
}

void* kalloc(unsigned long long size) {
    if (size == 0 || size > PAGE_SIZE - sizeof(BlockHeader)) {
        return NULL;
    }

    u64 block_size = round_up(size + sizeof(BlockHeader), ALIGNMENT);
    u64 class_idx = block_size / ALIGNMENT;

    acquire_spinlock(&block_lock);

    if (free_blocks[class_idx] == NULL) {
        void *page = kalloc_page();
        if (page == NULL) {
            release_spinlock(&block_lock);
            return NULL;
        }

        for (u64 offset = 0; offset + block_size <= PAGE_SIZE;
             offset += block_size) {
            BlockHeader *block = (BlockHeader *)((u8 *)page + offset);
            block->next = free_blocks[class_idx];
            free_blocks[class_idx] = block;
        }
    }

    BlockHeader *block = free_blocks[class_idx];
    free_blocks[class_idx] = block->next;
    block->block_size = block_size;

    release_spinlock(&block_lock);
    return (u8 *)block + sizeof(BlockHeader);
}

void kfree(void* ptr) {
    if (ptr == NULL) {
        return;
    }

    BlockHeader *block =
        (BlockHeader *)((u8 *)ptr - sizeof(BlockHeader));
    u64 block_size = block->block_size;
    u64 class_idx = block_size / ALIGNMENT;

    acquire_spinlock(&block_lock);
    block->next = free_blocks[class_idx];
    free_blocks[class_idx] = block;
    release_spinlock(&block_lock);
}
