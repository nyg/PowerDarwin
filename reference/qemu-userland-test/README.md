# The first boots in QEMU

Screenshots and a driver listing from the first boot tests in QEMU's `mac99`, on 19 November 2026 ([Step 1, part 1](../../docs/src/steps/step-1-kernel-and-userland.md) and [part 2](../../docs/src/steps/step-1-drivers-and-bootx.md)).

`kextstat.txt` is what our `kextstat` printed in the third test: 16 entries built into our kernel and its `System.kext`, and 38 drivers, all Leopard's, ApplePMU and seatbelt among them. No image holds Leopard's drivers since the twelfth test.
