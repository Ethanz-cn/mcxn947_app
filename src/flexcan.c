#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/can.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>

#define CAN_TX_THREAD_STACK_SIZE 1024
#define CAN_TX_THREAD_PRIORITY 7
#define CAN_TX_ID 0x123
#define CAN_TX_PERIOD_MS 500
#define CAN_TX_PERIOD K_MSEC(CAN_TX_PERIOD_MS)

#define CAN_RX_THREAD_STACK_SIZE 1024
#define CAN_RX_THREAD_PRIORITY 6
#define CAN_RX_MSGQ_FRAMES 4

/* zephyr,canbus -> &flexcan0 on frdm_mcxn947; bitrate is set in app.overlay */
static const struct device *const can_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_canbus));

/* Accept every ID, standard and extended, into the same message queue */
static const struct can_filter can_rx_filter_std = { .id = 0, .mask = 0, .flags = 0 };
static const struct can_filter can_rx_filter_ext = { .id = 0, .mask = 0, .flags = CAN_FILTER_IDE };

CAN_MSGQ_DEFINE(can_rx_msgq, CAN_RX_MSGQ_FRAMES);

static const char *can_state_to_str(enum can_state state)
{
	switch (state) {
	case CAN_STATE_ERROR_ACTIVE:
		return "error-active";
	case CAN_STATE_ERROR_WARNING:
		return "error-warning";
	case CAN_STATE_ERROR_PASSIVE:
		return "error-passive";
	case CAN_STATE_BUS_OFF:
		return "bus-off";
	case CAN_STATE_STOPPED:
		return "stopped";
	default:
		return "unknown";
	}
}

/* Runs in ISR context, so only failures are reported from here */
static void can_tx_callback(const struct device *dev, int error, void *user_data)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(user_data);

	if (error != 0) {
		printk("CAN TX failed: %d\n", error);
	}
}

static void cantx_thread(void *arg1, void *arg2, void *arg3)
{
	struct can_frame frame = {
		.id = CAN_TX_ID,
		.dlc = 8,
	};
	enum can_state state_prev = CAN_STATE_STOPPED;
	uint32_t counter = 0;
	int ret;

	ARG_UNUSED(arg1);
	ARG_UNUSED(arg2);
	ARG_UNUSED(arg3);

	if (!device_is_ready(can_dev)) {
		printk("CAN device %s not ready\n", can_dev->name);
		return;
	}

	ret = can_start(can_dev);
	if (ret != 0) {
		printk("can_start() failed: %d\n", ret);
		return;
	}

	printk("CAN TX started on %s at %u bit/s, id 0x%03x every %u ms\n",
	       can_dev->name,
	       DT_PROP_OR(DT_CHOSEN(zephyr_canbus), bitrate, CONFIG_CAN_DEFAULT_BITRATE),
	       CAN_TX_ID, CAN_TX_PERIOD_MS);

	while (true) {
		enum can_state state;
		struct can_bus_err_cnt err_cnt;

		sys_put_le32(counter, frame.data);
		frame.data[4] = 0x55;
		frame.data[5] = 0xAA;
		frame.data[6] = 0x55;
		frame.data[7] = 0xAA;

		/*
		 * Send with a callback: with callback == NULL, can_send() waits
		 * K_FOREVER for completion, which never comes without an ACK on
		 * the bus. The timeout below only covers getting a free TX MB.
		 */
		ret = can_send(can_dev, &frame, K_MSEC(100), can_tx_callback, NULL);
		if (ret != 0) {
			printk("can_send() failed: %d\n", ret);
		}
		counter++;

		k_sleep(CAN_TX_PERIOD);

		/* A missing ACK or a wiring fault shows up as a state change */
		if (can_get_state(can_dev, &state, &err_cnt) == 0 && state != state_prev) {
			state_prev = state;
			printk("CAN state: %s, tx_err %u, rx_err %u\n", can_state_to_str(state),
			       err_cnt.tx_err_cnt, err_cnt.rx_err_cnt);
		}
	}
}

static void canrx_thread(void *arg1, void *arg2, void *arg3)
{
	struct can_frame frame;
	int filter_id;

	ARG_UNUSED(arg1);
	ARG_UNUSED(arg2);
	ARG_UNUSED(arg3);

	if (!device_is_ready(can_dev)) {
		printk("CAN device %s not ready\n", can_dev->name);
		return;
	}

	/* Filters can be installed while the controller is still stopped */
	filter_id = can_add_rx_filter_msgq(can_dev, &can_rx_msgq, &can_rx_filter_std);
	if (filter_id < 0) {
		printk("can_add_rx_filter_msgq(std) failed: %d\n", filter_id);
		return;
	}

	filter_id = can_add_rx_filter_msgq(can_dev, &can_rx_msgq, &can_rx_filter_ext);
	if (filter_id < 0) {
		printk("can_add_rx_filter_msgq(ext) failed: %d\n", filter_id);
		return;
	}

	printk("CAN RX started on %s, accepting all standard and extended ids\n", can_dev->name);

	while (true) {
		char hex[CAN_MAX_DLC * 2 + 1];

		k_msgq_get(&can_rx_msgq, &frame, K_FOREVER);

		bin2hex(frame.data, MIN(frame.dlc, CAN_MAX_DLC), hex, sizeof(hex));
		printk("CAN RX %s id=0x%03x dlc=%u data=%s\n",
		       (frame.flags & CAN_FRAME_IDE) ? "ext" : "std", frame.id,
		       frame.dlc, hex);
	}
}

K_THREAD_DEFINE(cantx_thread_id, CAN_TX_THREAD_STACK_SIZE, cantx_thread,
		NULL, NULL, NULL, CAN_TX_THREAD_PRIORITY, 0, 0);

K_THREAD_DEFINE(canrx_thread_id, CAN_RX_THREAD_STACK_SIZE, canrx_thread,
		NULL, NULL, NULL, CAN_RX_THREAD_PRIORITY, 0, 0);
