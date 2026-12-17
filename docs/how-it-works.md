# How it works

## The idea

The Clara BW (N365) and the Clara Colour run the same Linux kernel and the same MediaTek CPU frequency driver in firmware 4.46.23852. The BW's device tree lists five CPU speeds, 600 to 1000 MHz. The Colour's lists sixteen, up to 2 GHz, with the voltage for each. These modules add speeds above 1 GHz using voltages along the Colour's table:

| Colour point | Vproc | Vsram |
|---:|---:|---:|
| 1133 MHz | 750 mV | 850 mV |
| 1266 MHz | 775 mV | 875 mV |
| 1400 MHz | 800 mV | 900 mV |

Speeds in between get a linearly interpolated voltage, rounded up to the regulator's 6.25 mV step. For example, 1300 MHz uses 787.5 mV.

Nothing is flashed. The modules are loaded at run time and need a matching kernel. They check the firmware's kernel build before doing anything.

## The two modules

**`clara_opp.ko`** is the one that gets installed. It adds one operating point and a sixth row to the live CPU frequency table, then raises `cpuinfo_max_freq`. The stock `interactive` governor then picks the new speed under load and drops to 600 MHz when idle. Speed changes go through the stock driver, which raises the voltages first and parks the CPU on an intermediate clock while it reprograms the PLL.

Two kernel behaviours needed handling:

- **MediaTek's thermal hook** clamps the policy to its own five-row maximum of 1 GHz after any thermal event, even when cool. The module registers a policy notifier that runs after it and restores the top speed while the CPU is cool.
- **Touch boost** rewrites the policy limits on every touch. It takes the maximum from `cpuinfo_max_freq`, so the raised value keeps the top speed available.

The module reads the `mtktscpu` sensor every 2 seconds. From 60 °C, or if the sensor can't be read, it limits the policy to 1 GHz until the CPU is below 55 °C. That stays under MediaTek's first thermal trip at 65 °C. Unloading steps the CPU down and restores the stock table.

**`clara_oc.ko`** is only for testing a speed. It needs the `userspace` governor at 1 GHz and switches to one fixed speed. Any policy update returns the CPU to 1 GHz. [tools/oc-test.sh](../tools/oc-test.sh) uses it to:

- record a reference checksum at 1 GHz,
- run a checked workload for 60 seconds at the new speed,
- confirm the PLL actually reached that speed,
- turn touch boost off during the test,
- and always unload and restore the governor.

## Loading at boot

The contents of [install](../install) go into `/mnt/onboard/.adds`, which is the `.adds` folder on the reader's USB drive. KOReader runs every file named `2-*.lua` in its `patches` folder once its interface is ready. `2-clara-oc.lua` starts `clara_oc/start.sh` in the background, which:

- does nothing unless `clara_oc/enabled` exists, and reads the speed from it,
- does nothing if the module is already loaded or the firmware differs,
- waits 30 seconds, then runs `insmod`,
- counts starts in `strikes` and resets the count after ten minutes with the module loaded,
- renames `enabled` after three starts that didn't reach ten minutes, so a freeze can't loop,
- writes one line per event to `log.txt`.

Nothing on the system partition changes.

## Results on one reader

| Speed | Result |
|---|---|
| 1133, 1266, 1300, 1301, 1303 MHz | 60-second checksum test passed, PLL confirmed, about 27 °C |
| 1304, 1306, 1312, 1313, 1316, 1333, 1400 MHz | Refused: Linux wrote the PLL register, the chip kept the old value |
| Everyday module at 1303 MHz | Loaded at boot. 600 MHz idle, 1303 MHz under load, back to 600 MHz afterwards. PLL confirmed. |

The PLL runs at twice the CPU clock. On this reader it accepted 2.606 GHz (1303 MHz) and refused 2.608 GHz (1304 MHz). Other chips may stop at a slightly different point. The frequency-hopping controller was inactive, and nothing in Linux blocks the higher values.

The tests were short. Long-term stability on any one chip isn't established.

## Build it yourself

On Linux with `curl`, `zstd`, `make`, `bc`, `python3` and an ARM cross compiler (Debian or Ubuntu: `gcc-arm-linux-gnueabihf`):

```sh
bash module/build.sh
sh module/package.sh
```

`build.sh` downloads Kobo's published kernel source and checks it against pinned SHA-256 hashes. It uses the 4.46.23852 kernel configuration in [module/kernel.config](../module/kernel.config). It then builds both modules and checks every imported symbol's CRC against the firmware's export table in [module/firmware-exports.txt](../module/firmware-exports.txt), along with the `vermagic` string. `package.sh` copies the everyday module to `install/clara_oc/clara_opp.ko` and the test module to `dist/clara_oc.ko`. A clean build reproduces both exactly. Their hashes are in [dist/SHA256SUMS](../dist/SHA256SUMS).

The scripts have mock tests that need only Python:

```sh
python3 -m unittest discover -s tests
```

The modules were also run offline before any hardware test. Their compiled code was linked into an ARM emulator and run together with the firmware's own governor, CPU frequency core, MediaTek driver and thermal code. That covered loading, load and idle, thermal events, touch boost, the temperature guard, sensor failure and unloading.
