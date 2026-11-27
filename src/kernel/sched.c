#include <kernel/sched.h>
#include <kernel/proc.h>
#include <kernel/mem.h>
#include <kernel/printk.h>
#include <aarch64/intrinsic.h>
#include <kernel/cpu.h>
#include <common/rbtree.h>
#include <common/sem.h>
#include <common/string.h>

extern bool panic_flag;

extern void swtch(KernelContext *new_ctx, KernelContext **old_ctx);

static SpinLock sched_lock;
static ListNode runq;
static Proc idleproc[NCPU];

static void handoff_exit();

void init_sched()
{
    init_spinlock(&sched_lock);
    init_list_node(&runq);
    for (int i = 0; i < NCPU; i++) {
        Proc *p = &idleproc[i];
        memset(p, 0, sizeof(*p));
        p->idle = true;
        p->state = RUNNING;
        init_list_node(&p->schinfo.runqueue);
        cpus[i].sched.idle = p;
        cpus[i].sched.current = p;
        cpus[i].sched.to_post = NULL;
    }
}

Proc *thisproc()
{
    return cpus[cpuid()].sched.current;
}

void init_schinfo(struct schinfo *p)
{
    init_list_node(&p->runqueue);
}

void acquire_sched_lock()
{
    acquire_spinlock(&sched_lock);
}

void release_sched_lock()
{
    release_spinlock(&sched_lock);
}

bool is_zombie(Proc *p)
{
    bool r;
    acquire_sched_lock();
    r = p->state == ZOMBIE;
    release_sched_lock();
    return r;
}

bool is_unused(Proc *p)
{
    bool r;
    acquire_sched_lock();
    r = p->state == UNUSED;
    release_sched_lock();
    return r;
}

bool activate_proc(Proc *p)
{
    bool ok = false;
    acquire_sched_lock();
    if (p->state == RUNNING || p->state == RUNNABLE) {
        ok = false;
    } else if (p->state == SLEEPING || p->state == UNUSED) {
        p->state = RUNNABLE;
        _insert_into_list(runq.prev, &p->schinfo.runqueue);
        ok = true;
    } else {
        PANIC();
    }
    release_sched_lock();
    return ok;
}

static void update_this_state(enum procstate new_state)
{
    Proc *p = thisproc();
    p->state = new_state;
    if (p->idle)
        return;
    if (new_state == RUNNABLE)
        _insert_into_list(runq.prev, &p->schinfo.runqueue);
}

static Proc *pick_next()
{
    if (runq.next == &runq)
        return cpus[cpuid()].sched.idle;
    ListNode *node = runq.next;
    _detach_from_list(node);
    return container_of(node, Proc, schinfo.runqueue);
}

static void update_this_proc(Proc *p)
{
    cpus[cpuid()].sched.current = p;
}

static void handoff_exit()
{
    Semaphore *sem = cpus[cpuid()].sched.to_post;
    cpus[cpuid()].sched.to_post = NULL;
    release_sched_lock();
    if (sem)
        post_sem(sem);
}

// A simple scheduler.
// You are allowed to replace it with whatever you like.
// call with sched_lock
void sched(enum procstate new_state)
{
    auto this = thisproc();
    ASSERT(this->state == RUNNING);
    update_this_state(new_state);
    auto next = pick_next();
    update_this_proc(next);
    ASSERT(next->state == RUNNABLE);
    next->state = RUNNING;
    if (new_state == ZOMBIE)
        cpus[cpuid()].sched.to_post = &this->parent->childexit;
    if (next != this) {
        attach_pgdir(&next->pgdir);
        swtch(next->kcontext, &this->kcontext);
    }
    handoff_exit();
}

__attribute__((optimize("no-omit-frame-pointer")))
u64 proc_entry(void (*entry)(u64), u64 arg)
{
    handoff_exit();
    set_return_addr(entry);
    return arg;
}
