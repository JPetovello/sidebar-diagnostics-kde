# WReX preflight protocol

The existing machine is Ubuntu 26.04 with Plasma 6/Wayland, hostname SubaruWRX (nickname WReX). Do not infer installed -dev packages or LayerShellQt support from desktop runtime libraries.

1. Unpack the development-only package into the exact project directory.
2. Execute `./scripts/preflight-wrex.sh` from that folder. It checks hostname, OS, Wayland environment, installed build tools, pkg-config Qt modules, LayerShellQt package presence and readable kernel sensor interfaces. It does not run apt, sudo, install, download or modify files.
3. Review the output before any build. Missing dependencies must be separately approved before install. There is no automated dependency bootstrap.
4. On approval, use `./scripts/build-local.sh`: it stores all outputs in `./build` and `./.runtime`. It does not install software.
5. Only then test `./scripts/run-local.sh --no-public-ip` as a regular window. A subsequent run without `--no-public-ip` exercises the requested public IPv4 lookup.
6. Do not test `--layer-shell`, `--reserve-space`, or system integration until we have confirmed the binary and normal window behave correctly.

If an error occurs, collect the terminal output. Avoid running alternate installation commands, modifying Plasma settings, or moving project files outside `~/development/sidebar-diagnostics-linux`.
