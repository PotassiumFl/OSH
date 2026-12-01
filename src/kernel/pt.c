#include <kernel/pt.h>
#include <kernel/mem.h>
#include <common/string.h>
#include <aarch64/intrinsic.h>

static PTEntriesPtr alloc_pt()
{
    PTEntriesPtr page = kalloc_page();
    ASSERT(page != NULL);
    memset(page, 0, PAGE_SIZE);
    return page;
}

PTEntriesPtr get_pte(struct pgdir *pgdir, u64 va, bool alloc)
{
    if (pgdir->pt == NULL) {
        if (!alloc)
            return NULL;
        pgdir->pt = alloc_pt();
    }

    PTEntriesPtr table = pgdir->pt;
    u64 index[4] = { VA_PART0(va), VA_PART1(va), VA_PART2(va), VA_PART3(va) };
    for (int level = 0; level < 3; level++) {
        PTEntry *pte = &table[index[level]];
        if ((*pte & PTE_VALID) == 0) {
            if (!alloc)
                return NULL;
            PTEntriesPtr next = alloc_pt();
            *pte = K2P(next) | PTE_TABLE;
        }
        table = (PTEntriesPtr)P2K(PTE_ADDRESS(*pte));
    }
    return &table[index[3]];
}

void init_pgdir(struct pgdir *pgdir)
{
    pgdir->pt = NULL;
}

static void free_pt(PTEntriesPtr table, int level)
{
    if (level < 3) {
        for (int i = 0; i < N_PTE_PER_TABLE; i++) {
            if (table[i] & PTE_VALID)
                free_pt((PTEntriesPtr)P2K(PTE_ADDRESS(table[i])), level + 1);
        }
    }
    kfree_page(table);
}

void free_pgdir(struct pgdir *pgdir)
{
    if (pgdir->pt == NULL)
        return;
    free_pt(pgdir->pt, 0);
    pgdir->pt = NULL;
}

void attach_pgdir(struct pgdir *pgdir)
{
    extern PTEntries invalid_pt;
    if (pgdir->pt)
        arch_set_ttbr0(K2P(pgdir->pt));
    else
        arch_set_ttbr0(K2P(&invalid_pt));
}
