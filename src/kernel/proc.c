#include <kernel/proc.h>
#include <kernel/mem.h>
#include <kernel/sched.h>
#include <aarch64/mmu.h>
#include <common/list.h>
#include <common/string.h>
#include <kernel/printk.h>
#include <common/defines.h>

Proc root_proc;

static int next_pid = 0;

void kernel_entry();
u64 proc_entry(void (*entry)(u64), u64 arg);

// init_kproc initializes the kernel process
// NOTE: should call after kinit
void init_kproc()
{
    init_proc(&root_proc);
    root_proc.parent = &root_proc;
    start_proc(&root_proc, kernel_entry, 123456);
}

void init_proc(Proc *p)
{
    memset(p, 0, sizeof(*p));
    acquire_sched_lock();
    p->pid = ++next_pid;
    release_sched_lock();
    p->kstack = kalloc_page();
    init_list_node(&p->children);
    init_list_node(&p->ptnode);
    init_sem(&p->childexit, 0);
    init_schinfo(&p->schinfo);
    p->state = UNUSED;
    p->parent = NULL;
    p->killed = false;
    p->idle = false;
}

Proc *create_proc()
{
    Proc *p = kalloc(sizeof(Proc));
    init_proc(p);
    return p;
}

void set_parent_to_this(Proc *proc)
{
    acquire_sched_lock();
    proc->parent = thisproc();
    _insert_into_list(&proc->parent->children, &proc->ptnode);
    release_sched_lock();
}

int start_proc(Proc *p, void (*entry)(u64), u64 arg)
{
    acquire_sched_lock();
    if (p->parent == NULL) {
        p->parent = &root_proc;
        _insert_into_list(&root_proc.children, &p->ptnode);
    }
    release_sched_lock();

    KernelContext *ctx =
        (KernelContext *)((u64)p->kstack + PAGE_SIZE - sizeof(KernelContext));
    memset(ctx, 0, sizeof(*ctx));
    ctx->x0 = (u64)entry;
    ctx->x1 = arg;
    ctx->x30 = (u64)proc_entry;
    p->kcontext = ctx;

    activate_proc(p);
    return p->pid;
}

int wait(int *exitcode)
{
    acquire_sched_lock();
    for (;;) {
        bool has_child = false;
        ListNode *it = thisproc()->children.next;
        while (it != &thisproc()->children) {
            Proc *child = container_of(it, Proc, ptnode);
            ListNode *next = it->next;
            has_child = true;
            if (child->state == ZOMBIE) {
                int pid = child->pid;
                int code = child->exitcode;
                _detach_from_list(it);
                release_sched_lock();
                kfree_page(child->kstack);
                kfree(child);
                if (exitcode)
                    *exitcode = code;
                return pid;
            }
            it = next;
        }
        if (!has_child) {
            release_sched_lock();
            return -1;
        }
        release_sched_lock();
        wait_sem(&thisproc()->childexit);
        acquire_sched_lock();
    }
}

NO_RETURN void exit(int code)
{
    Proc *this = thisproc();
    acquire_sched_lock();
    this->exitcode = code;

    int nzombie = 0;
    ListNode *it = this->children.next;
    while (it != &this->children) {
        ListNode *next = it->next;
        Proc *child = container_of(it, Proc, ptnode);
        _detach_from_list(it);
        child->parent = &root_proc;
        _insert_into_list(&root_proc.children, it);
        if (child->state == ZOMBIE)
            nzombie++;
        it = next;
    }
    release_sched_lock();

    for (int i = 0; i < nzombie; i++)
        post_sem(&root_proc.childexit);

    acquire_sched_lock();
    sched(ZOMBIE);
    PANIC(); // prevent the warning of 'no_return function returns'
}

int kill(int pid)
{
    // TODO:
    // Set the killed flag of the proc to true and return 0.
    // Return -1 if the pid is invalid (proc not found).
}