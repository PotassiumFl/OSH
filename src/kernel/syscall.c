#include <kernel/syscall.h>
#include <kernel/sched.h>
#include <kernel/printk.h>
#include <common/sem.h>
#include <test/test.h>
#include <aarch64/intrinsic.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Woverride-init"

void *syscall_table[NR_SYSCALL] = {
    [0 ... NR_SYSCALL - 1] = NULL,
    [SYS_myreport] = (void *)syscall_myreport,
};

void syscall_entry(UserContext *context)
{
    u64 id = context->x8;
    if (id >= NR_SYSCALL || syscall_table[id] == NULL)
        PANIC();
    u64 (*func)(u64, u64, u64, u64, u64, u64) = syscall_table[id];
    context->x0 = func(context->x0, context->x1, context->x2, context->x3,
                       context->x4, context->x5);
}

#pragma GCC diagnostic pop