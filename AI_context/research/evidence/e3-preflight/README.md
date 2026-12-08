# Hosted Exec Message Ports preflight

Built the standalone [C probe](../../../../tests/e3/exec_ports.c) with the E1 pinned x86_64-aros GCC 10.5.0 cross compiler. Use a persistent `.e3-work/` directory and the unmodified source image from [E1](../../../../docs/build-e1.md).

```sh
mkdir -p .e3-work
/path/x86_64-aros-gcc -std=gnu11 -O2 -Wall -Wextra -Werror \
  tests/e3/exec_ports.c -o .e3-work/exec_ports
cp -a --reflink=auto /path/AROS .e3-work/guest
cp .e3-work/exec_ports .e3-work/guest/C/
```

Use a new guest directory. Set its `S/Startup-Sequence` to the following.

```text
FailAt 21
C:Stack 65536
C:exec_ports >SYS:e3-probe.log
C:Shutdown
```

Launch `boot/linux/AROSBootstrap` from the copied guest root. Send `Execute S:Startup-Sequence` and `EndCLI` on separate lines to the emergency shell input. The executed run used the early crash patterns from `scripts/verify-e1.py` and a 12-second wall-clock bound. Record the guest log and bootstrap log in the project workspace. Pass requires `E3 EXEC PORTS PASS` and no trap or timeout. The graphics fallback in the recorded bootstrap log is expected for this headless setup.

Image source `cf305037adbc34dbe47cc1777f2a560eda58232d`. Bootstrap SHA-256 `74215e21e65cef85288eb14c7d0bd70329dd4822da8fd0c0ede7a8ebbf98dedc`. Kernel SHA-256 `8243593a68994c575525420ed2e8b246e73d1e0c40f1476e17cf57769eafb9b1`. Probe SHA-256 `7eef5a9d247699b70af54af8a505543d63e6881c447f3d9245162175d5866c63`.
