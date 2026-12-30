/*
 * Minimal UDS-over-ISO-TP bring-up: periodically request an extended
 * diagnostic session from a peer ECU and print its response.
 *
 * The CAN controller is started by the cantx thread in flexcan.c; this
 * thread waits for it before touching the bus.
 */
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/can.h>
#include <zephyr/canbus/isotp.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

/* Physical request/response pair of the ECU under test, and the
 * functional group address. Adjust to the target's spec. */
#define UDS_PHYS_REQ_ID 0x7E0
#define UDS_PHYS_RESP_ID 0x7E8
#define UDS_FUNC_REQ_ID 0x7DF

#define DIAG_THREAD_STACK_SIZE 2048
#define DIAG_THREAD_PRIORITY 7
#define DIAG_CYCLE_PERIOD K_SECONDS(5)
#define UDS_RESP_TIMEOUT K_SECONDS(2)
#define UDS_MAX_RESP_LEN 64

#define UDS_SID_DIAG_SESSION_CONTROL 0x10
#define UDS_SID_TESTER_PRESENT 0x3E
#define UDS_SUBFUNC_EXT_SESSION 0x03
#define UDS_TP_RESPONSE_SUPPRESSED 0x80
#define UDS_NEG_RESP 0x7F

static const struct device *const can_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_canbus));

static struct isotp_recv_ctx uds_recv_ctx;
static struct isotp_send_ctx uds_send_ctx; /* stays valid until send completes */

/* Classic CAN: RX_DL/TX_DL 8, standard (11 bit) addressing */
static const struct isotp_msg_id uds_tx_addr = {
	.std_id = UDS_PHYS_REQ_ID,
	.dl = CAN_MAX_DLC,
};
static const struct isotp_msg_id uds_rx_addr = {
	.std_id = UDS_PHYS_RESP_ID,
	.dl = CAN_MAX_DLC,
};
static const struct isotp_msg_id uds_func_addr = {
	.std_id = UDS_FUNC_REQ_ID,
	.dl = CAN_MAX_DLC,
};
/* FC options advertised when we are the receiver; 0 = send all CF at once */
static const struct isotp_fc_opts uds_fc_opts = { .bs = 0, .stmin = 0 };

static void uds_print_data(const char *what, const uint8_t *data, size_t len)
{
	char hex[2 * UDS_MAX_RESP_LEN + 1];

	bin2hex(data, len, hex, sizeof(hex));
	printk("UDS %s (%zu bytes): %s\n", what, len, hex);
}

static void diag_thread(void *arg1, void *arg2, void *arg3)
{
	uint8_t resp[UDS_MAX_RESP_LEN];
	int ret;

	ARG_UNUSED(arg1);
	ARG_UNUSED(arg2);
	ARG_UNUSED(arg3);

	if (!device_is_ready(can_dev)) {
		printk("CAN device %s not ready\n", can_dev->name);
		return;
	}

	/* Wait until the cantx thread has started the controller */
	while (true) {
		enum can_state state;

		if (can_get_state(can_dev, &state, NULL) == 0 &&
		    state != CAN_STATE_STOPPED) {
			break;
		}
		k_sleep(K_MSEC(100));
	}

	ret = isotp_bind(&uds_recv_ctx, can_dev, &uds_rx_addr, &uds_tx_addr,
			 &uds_fc_opts, K_FOREVER);
	if (ret != ISOTP_N_OK) {
		printk("isotp_bind() failed: %d\n", ret);
		return;
	}

	printk("CAN ISO-TP diag started: req 0x%03x, resp 0x%03x, functional 0x%03x\n",
	       UDS_PHYS_REQ_ID, UDS_PHYS_RESP_ID, UDS_FUNC_REQ_ID);

	while (true) {
		/* DiagnosticSessionControl, extendedDiagnosticSession */
		const uint8_t session_req[] = { UDS_SID_DIAG_SESSION_CONTROL,
						UDS_SUBFUNC_EXT_SESSION };
		/* Functional TesterPresent, suppressPosRspMsgIndicationBit set */
		const uint8_t tester_present[] = { UDS_SID_TESTER_PRESENT,
						   UDS_TP_RESPONSE_SUPPRESSED };

		/*
		 * Both requests are single frames (<= 7 bytes), so isotp_send()
		 * completes without waiting for flow control.
		 */
		ret = isotp_send(&uds_send_ctx, can_dev, session_req,
				 sizeof(session_req), &uds_tx_addr, &uds_rx_addr,
				 NULL, NULL);
		if (ret != ISOTP_N_OK) {
			printk("UDS session request send failed: %d\n", ret);
		} else {
			printk("UDS -> DiagnosticSessionControl(extended)\n");
		}

		ret = isotp_recv(&uds_recv_ctx, resp, sizeof(resp), UDS_RESP_TIMEOUT);
		if (ret == ISOTP_RECV_TIMEOUT) {
			printk("UDS <- response timeout (no peer answering)\n");
		} else if (ret < 0) {
			printk("UDS <- receive error: %d\n", ret);
		} else if (resp[0] == (UDS_SID_DIAG_SESSION_CONTROL + 0x40)) {
			uds_print_data("DiagnosticSessionControl positive", resp, ret);
		} else if (resp[0] == UDS_NEG_RESP) {
			printk("UDS <- negative response, SID 0x%02x, NRC 0x%02x\n",
			       resp[1], resp[2]);
		} else {
			uds_print_data("unexpected", resp, ret);
		}

		ret = isotp_send(&uds_send_ctx, can_dev, tester_present,
				 sizeof(tester_present), &uds_func_addr,
				 &uds_rx_addr, NULL, NULL);
		if (ret != ISOTP_N_OK) {
			printk("UDS tester present send failed: %d\n", ret);
		}

		k_sleep(DIAG_CYCLE_PERIOD);
	}
}

K_THREAD_DEFINE(diag_thread_id, DIAG_THREAD_STACK_SIZE, diag_thread,
		NULL, NULL, NULL, DIAG_THREAD_PRIORITY, 0, 0);
