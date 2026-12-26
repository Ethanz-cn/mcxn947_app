# mcxn947_app

FRDM-MCXN947 application (Zephyr RTOS v4.5.1, central-manifest layout).

This repo contains neither the Zephyr sources nor version pins — versions live in the
`zephyr-manifest` repository, and one Zephyr checkout is shared by all app repos.

## Build locally (inside the workspace)

```bash
cd <workspace-root> && source .venv/bin/activate
cd mcxn947_app
west build              # BOARD defaults to frdm_mcxn947/mcxn947/cpu0 (see CMakeLists.txt)
```

Artifacts: `build/zephyr/zephyr.elf` / `zephyr.bin`.

## CI (GitHub Actions)

See `.github/workflows/build.yml`: clones the manifest repo → `west update` → build →
upload artifacts. Before first use, replace `REPLACE_GH_USER` with your GitHub username.

## Flashing

On-board Link2 debug probe (CMSIS-DAP):

```bash
west flash
```

## Ethernet / UDP testing

See [README_ethernet.md](README_ethernet.md) for the FRDM-MCXN947 Ethernet link, static IP, ping, UDP echo, and troubleshooting steps.
