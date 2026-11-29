# PumpSwap tests

Run this suite on the PC from the repository root:

```powershell
pio test -e native
```

Do not pass an upload port. The `native` environment runs the production
PumpSwap logic with a fake clock and test-only substitutes for hardware-bound
headers; it does not build the application in `src/`.

On Windows, PlatformIO Native requires a host GCC toolchain available on `PATH`.
The PlatformIO Native platform does not install that compiler itself.

The tests for a true demand in the last logical slot and for an immediate reset
snapshot encode the expected behavior and are intended to expose the current
PumpSwap defects in those cases.
