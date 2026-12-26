#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/sys/printk.h>

#define LED0_NODE DT_ALIAS(led0)

int main(void)
{
	printk("Hello from %s!\n", CONFIG_BOARD_TARGET);

#if DT_NODE_EXISTS(LED0_NODE)
	static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(LED0_NODE, gpios);
	int ret = gpio_pin_configure_dt(&led, GPIO_OUTPUT_ACTIVE);
	if (ret < 0) {
		printk("LED0 configure failed: %d\n", ret);
		return 0;
	}

	for (int i = 0;; i++) {
		printk("uptime %d ms, led %s\n", (int)k_uptime_get_32(),
		       (i % 2) ? "off" : "on");
		gpio_pin_toggle_dt(&led);
		k_sleep(K_SECONDS(1));
	}
#else
	printk("board has no led0 alias, idle loop\n");
	while (true) {
		k_sleep(K_SECONDS(1));
	}
#endif

	return 0;
}
