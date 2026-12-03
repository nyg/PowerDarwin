# The first boots in QEMU

Screenshots and a driver listing from the first boot tests in QEMU's `mac99`, of images that still held Leopard's BootX and drivers. The book's [Booting](../../docs/src/system/booting.md) and [Drivers](../../docs/src/system/drivers.md) describe the system as it is.

`kextstat.txt` is what our `kextstat` printed in one of them: 16 entries built into our kernel and its `System.kext`, and 38 drivers, all Leopard's, ApplePMU and seatbelt among them. The image holds none of Leopard's drivers.
