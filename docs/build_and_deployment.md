# Build and deployment

**No QNX command in this file has been run yet** (no SDP on the build machine). A-01 is open.

## Host

    ./scripts/build_host.sh   # venv, pinned Python deps, dashboard build
    make test                 # C host tests, ruff, typecheck, pytest
    make -C qnx host-test     # C pure-logic tests only (gcc, ASan/UBSan)
    ./scripts/run_host.sh     # backend :8000, dashboard :5173

## Open decisions (M0)

| ID | Question | Answer |
|---|---|---|
| D-01 | Target architecture | `x86_64` QEMU (the development laptop is x86_64) |
| D-02 | Host/target networking | Bridged/tap network from `mkqnximage`; QEMU user-mode port-forward as fallback. Unverified |

## A-01: SDP and QEMU target (UNVERIFIED)

1. Install QNX SDP 8.0 with QNX Software Center (needs a myQNX account and licence).
2. `source ~/qnx800/qnxsdp-env.sh`
3. In an empty directory: `mkqnximage --type=qemu --arch=x86_64 --run`
4. `mkqnximage --getip` prints the target address.
5. `ssh root@<ip> uname -a`, then `ping <ip>`.
6. Paste the `qcc -V` and `ping` output here as evidence.

## Build for QNX

    ./scripts/build_qnx.sh --arch x86_64    # or aarch64le

Binaries appear in `qnx/build/<arch>/`.
