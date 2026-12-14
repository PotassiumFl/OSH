#pragma once
#include <common/defines.h>

NO_RETURN void idle_entry();

/* Second MBR partition, filled in by kernel_entry for later filesystem use. */
extern u32 part2_lba;
extern u32 part2_nsectors;