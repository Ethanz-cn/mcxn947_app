#include <zephyr/kernel.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/sys/printk.h>
#include <string.h>

#define UDP_PORT 4242
#define UDP_BUFFER_SIZE 128
#define UDP_THREAD_STACK_SIZE 2048
#define UDP_THREAD_PRIORITY 7

static void udp_echo_thread(void *arg1, void *arg2, void *arg3)
{
	int sock;
	struct sockaddr_in local_addr = { 0 };
	char buffer[UDP_BUFFER_SIZE];

	ARG_UNUSED(arg1);
	ARG_UNUSED(arg2);
	ARG_UNUSED(arg3);

	printk("MCXN947 UDP echo server starting\n");
	printk("Listening on 192.0.2.1:%u\n", UDP_PORT);

	sock = zsock_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (sock < 0) {
		printk("zsock_socket() failed: %d\n", errno);
		return;
	}

	local_addr.sin_family = AF_INET;
	local_addr.sin_port = htons(UDP_PORT);
	local_addr.sin_addr.s_addr = htonl(INADDR_ANY);
	if (zsock_bind(sock, (struct sockaddr *)&local_addr, sizeof(local_addr)) < 0) {
		printk("zsock_bind() failed: %d\n", errno);
		(void)zsock_close(sock);
		return;
	}

	printk("UDP echo server is ready\n");

	while (true) {
		struct sockaddr_in peer_addr;
		socklen_t peer_addr_len = sizeof(peer_addr);
		char peer_ip[INET_ADDRSTRLEN];
		ssize_t received;

		received = zsock_recvfrom(sock, buffer, sizeof(buffer), 0,
					  (struct sockaddr *)&peer_addr, &peer_addr_len);
		if (received < 0) {
			printk("zsock_recvfrom() failed: %d\n", errno);
			continue;
		}

		if (net_addr_ntop(AF_INET, &peer_addr.sin_addr, peer_ip,
				  sizeof(peer_ip)) == NULL) {
			strcpy(peer_ip, "unknown");
		}
		printk("Received %d bytes from %s:%u\n", (int)received,
		       peer_ip, ntohs(peer_addr.sin_port));

		if (zsock_sendto(sock, buffer, received, 0,
				 (struct sockaddr *)&peer_addr, peer_addr_len) < 0) {
			printk("zsock_sendto() failed: %d\n", errno);
		}
	}
}

K_THREAD_DEFINE(udp_echo_thread_id, UDP_THREAD_STACK_SIZE, udp_echo_thread,
		NULL, NULL, NULL, UDP_THREAD_PRIORITY, 0, 0);
