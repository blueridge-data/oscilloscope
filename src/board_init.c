#include <zephyr/init.h>
#include <zephyr/kernel.h>

/* Give the ILI9341 power rails time to settle before display initialization. */
static int early_display_settle(void)
{
	k_busy_wait(150000);
	return 0;
}

SYS_INIT(early_display_settle, POST_KERNEL, 0);
