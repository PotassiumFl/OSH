#include <aarch64/intrinsic.h>
#include <common/buf.h>
#include <driver/virtio.h>
#include <kernel/cpu.h>
#include <kernel/printk.h>
#include <kernel/sched.h>
#include <test/test.h>

volatile bool panic_flag;

u32 part2_lba;
u32 part2_nsectors;

static u32 read_le32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

NO_RETURN void idle_entry()
{
    set_cpu_on();
    while (1) {
        yield();
        if (panic_flag)
            break;
        arch_with_trap
        {
            arch_wfi();
        }
    }
    set_cpu_off();
    arch_stop_cpu();
}

NO_RETURN void kernel_entry()
{
    printk("Hello world! (Core %lld)\n", cpuid());
    // proc_test();
    // vm_test();
    // user_proc_test();
    io_test();

    /* LAB 4 TODO 3 BEGIN */
    Buf mbr;
    mbr.flags = 0;
    mbr.block_no = 0;
    if (virtio_blk_rw(&mbr) != 0)
        PANIC();
    printk("MBR signature %x %x\n", mbr.data[510], mbr.data[511]);
    if (mbr.data[510] != 0x55 || mbr.data[511] != 0xAA)
        PANIC();
    /* Partition entry 2 is at 0x1CE; LBA and sector count are unaligned. */
    part2_lba = read_le32(mbr.data + 0x1CE + 0x8);
    part2_nsectors = read_le32(mbr.data + 0x1CE + 0xC);
    printk("Partition 2: LBA %u, sectors %u\n", part2_lba, part2_nsectors);
    /* LAB 4 TODO 3 END */

    while (1)
        yield();
}

NO_INLINE NO_RETURN void _panic(const char *file, int line)
{
    printk("=====%s:%d PANIC%lld!=====\n", file, line, cpuid());
    panic_flag = true;
    set_cpu_off();
    for (int i = 0; i < NCPU; i++) {
        if (cpus[i].online)
            i--;
    }
    printk("Kernel PANIC invoked at %s:%d. Stopped.\n", file, line);
    arch_stop_cpu();
}