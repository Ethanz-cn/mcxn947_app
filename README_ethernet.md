# FRDM-MCXN947 Ethernet and UDP Debugging

This guide covers a basic Ethernet check for `mcxn947_app`: link status, IPv4 ping, and UDP echo. It uses the board's Ethernet port and the Linux host's wired NIC; the USB LinkServer connection is only for programming/debugging.

## Current test setup

| Node | Interface | IPv4 | Purpose |
|---|---|---|---|
| FRDM-MCXN947 | On-board Ethernet | `192.0.2.1/24` | Zephyr UDP echo server |
| Ubuntu PC | Wired Ethernet NIC (example: `enp129s0`) | `192.0.2.2/24` | Ping and UDP client |

The addresses are static. DHCP is not used. `192.0.2.0/24` is reserved for documentation; use it only on this isolated board-to-PC link, not as an address for a routed production LAN.

Application settings are in `prj.conf`. `src/main.c` runs the LED blink loop, while `src/ethernet_udp.c` starts the UDP echo service in its own thread. The server listens on UDP port `4242`.

## 1. Connect and start the firmware

1. Connect the board's Ethernet jack directly to the PC's Ethernet jack, or connect both to the same Layer-2 switch.
2. Check that the Ethernet link LEDs are on. The Linux link state should include `LOWER_UP`.
3. Start the application using the workspace's F5 Cortex-Debug launch configuration. The LinkServer gdbserver message `waiting for cortex-debug` only means the debug server is ready; wait for Cortex-Debug to connect and run the image.
4. Open the serial console at 115200 baud. Expected startup messages include `Hello from...`, `MCXN947 UDP echo server starting`, and `UDP echo server is ready`; the LED should continue blinking.

The Ethernet link does not use the LinkServer USB connection. A running debugger does not, by itself, prove that the Ethernet cable or IP path is working.

## 2. Identify the PC wired NIC

Run:

```sh
ip -br link
```

Choose the wired interface connected to the board, not `lo` or the Wi-Fi interface. In the example below it is `enp129s0`; replace that name if yours differs. `UP` and `LOWER_UP` indicate that the interface is administratively enabled and has a physical link.

## 3. Add a temporary PC address and verify routing

Add the test address to the wired NIC:

```sh
sudo ip addr replace 192.0.2.2/24 dev enp129s0
ip -br addr show dev enp129s0
ip route get 192.0.2.1
```

The address listing should include `192.0.2.2/24`. The route lookup should show the wired NIC and source address, similar to:

```text
192.0.2.1 dev enp129s0 src 192.0.2.2
```

It must **not** say `via ... dev wlp...` or select a `192.168.x.x` source address. Wi-Fi and Ethernet can be active together; Linux will use Ethernet for this destination when the wired `/24` address and connected route are present.

The `ip addr` change is temporary. NetworkManager may remove it when the wired connection reconnects or renews. If that happens, repeat the command above, or set the wired connection's IPv4 method to Manual in NetworkManager with address `192.0.2.2/24` and no gateway/DNS. Keep Wi-Fi configured separately if it provides Internet access.

## 4. Ping the board

Bind ping to the configured **source address** so the Wi-Fi route cannot be selected accidentally:

```sh
ping -c 4 -I 192.0.2.2 192.0.2.1
```

Success looks like `64 bytes from 192.0.2.1` and `0% packet loss`. The first reply can be slow while ARP resolves or the Ethernet link comes up; following replies should normally be much faster.

To inspect neighbor resolution if ping fails:

```sh
ip neigh show dev enp129s0
```

A board MAC address with a `REACHABLE` or `STALE` state indicates that ARP found a neighbor. `INCOMPLETE` or `FAILED` suggests checking the cable/link, the selected NIC, and the board's running firmware.

## 5. Test UDP echo

After ping works, send several datagrams while explicitly binding the client to the PC's wired address:

```sh
python3 - <<'PY'
import socket

with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
    sock.bind(("192.0.2.2", 0))
    sock.settimeout(3)
    for index in range(5):
        message = f"hello MCXN947 {index}".encode()
        sock.sendto(message, ("192.0.2.1", 4242))
        reply, peer = sock.recvfrom(128)
        print(f"{peer}: {reply.decode()}")
PY
```

Each line should contain the sent text. The serial console should also print `Received ... bytes from 192.0.2.2:<port>`. A single successful exchange proves the UDP service worked at that moment; if later attempts time out, check that the host address and route have not changed (step 3) and that the debugger has not halted the board.

## Troubleshooting checklist

- **Ping used source `192.168.x.x`, or route lookup shows Wi-Fi:** the temporary `192.0.2.2/24` address is missing from the wired NIC. Re-add it and confirm `ip route get 192.0.2.1` before testing.
- **No `LOWER_UP`:** verify the Ethernet cable and board/PC/switch port link LEDs.
- **Route is correct but ping fails:** confirm that the application is running (LED and serial output), then inspect `ip neigh show dev enp129s0`.
- **Ping works but UDP times out:** confirm the serial log says `UDP echo server is ready`, port `4242` is being used, and the Python client binds to `192.0.2.2` as above.
- **Only the first test works:** check whether NetworkManager removed the temporary PC address, whether the route switched to Wi-Fi, or whether Cortex-Debug halted the MCU.

Remove the temporary PC address after testing if it is no longer needed:

```sh
sudo ip addr del 192.0.2.2/24 dev enp129s0
```
