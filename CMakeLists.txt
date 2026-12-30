cmake_minimum_required(VERSION 3.20.0)

# Default board: frdm_mcxn947 CPU0 (primary Cortex-M33 core); plain `west build` works.
# To build for another board: west build -p always -b <board>
set(BOARD frdm_mcxn947/mcxn947/cpu0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(mcxn947_app)

target_sources(app PRIVATE src/main.c src/ethernet_udp.c src/flexcan.c src/can_isotp.c)
