# Kobo Clara BW overclock

Make the Kobo Clara BW up to **30% faster**. The processor normally tops out at 1 GHz. This raises it to about 1.3 GHz.

The extra speed is only used when the reader is busy, like opening a book or turning pages in a heavy PDF. When it's idle, it slows down to 600 MHz just like before.

> **Use at your own risk.** This is unofficial and not supported by Kobo. It changes nothing on the reader's system: it is a few files you can delete at any time. Delete them and restart, and the reader is back to normal.

## What you need

- A **Kobo Clara BW** from 2024 (model N365). Not the Clara Colour, Clara HD or Clara 2E.
- Firmware **4.46.23852**. Check it under *Settings → Device information*. It does nothing on any other version.
- **KOReader** installed.
- A USB cable and a computer.
- This repository: click **Code → Download ZIP** and unzip it.

## Install

1. **Connect the reader to your computer** with USB and choose to connect when the reader asks. It shows up as a drive called KOBOeReader.

2. **Show hidden folders.** The folder you need starts with a dot, so it's hidden.
   - Windows: in File Explorer, *View → Show → Hidden items*.
   - macOS: in Finder, press **Cmd + Shift + .** (period).
   - Linux: press **Ctrl + H** in the file manager.

3. **Copy two things** from the unzipped download onto the reader. Copy only these two items, not a whole `.adds` folder: on a Mac that could replace the reader's `.adds` folder and remove KOReader.

   | From the download | To the reader |
   |---|---|
   | the folder `install/clara_oc` | into `.adds` (so you get `.adds/clara_oc`) |
   | the file `install/koreader/patches/2-clara-oc.lua` | into `.adds/koreader/patches` (create the `patches` folder if it doesn't exist) |

4. **Eject the reader** safely, unplug it and **restart it**.

5. **Open KOReader** and wait 30 seconds. That's it.

To check it's running, connect the reader again and open `.adds/clara_oc/log.txt`. It should say `loaded at 1266000 kHz`.

## Choosing the speed

The speed is set in the file `.adds/clara_oc/enabled`. Open it with any text editor. It contains one number in kHz:

| Number | Speed | |
|---|---|---|
| `1266000` | 1266 MHz, +27% | Default. A speed Kobo uses on the Clara Colour. |
| `1300000` | 1300 MHz, +30% | Worked on the reader this was developed on. |
| `1303000` | 1303 MHz, +30% | The highest that reader accepted. 1304 and up were refused. |

Every chip is a little different. If you raise it and the reader misbehaves, go back to `1266000`. Save the file and restart the reader to apply a new speed. To test a speed properly first, see [Test your speed](#test-your-speed-optional) below.

## Turn it off or remove it

- **Turn off:** delete the file `.adds/clara_oc/enabled` and restart the reader.
- **Remove:** delete the folder `.adds/clara_oc` and the file `.adds/koreader/patches/2-clara-oc.lua`, then restart.

## Good to know

- **It starts with KOReader.** After you turn on the reader, it activates about 30 seconds after you first open KOReader. If you only read in Kobo's own reading app, nothing changes.
- **It protects itself from heat.** Above 60 °C it holds the processor at 1 GHz until it cools below 55 °C. In testing the reader stayed around 27 °C.
- **It switches itself off if something goes wrong.** If the reader restarts three times in a row within ten minutes of loading the overclock, it stops loading it and writes why in `log.txt`. To turn it back on, rename `disabled-after-unfinished-starts` to `enabled`.
- **If the reader freezes,** hold the power button until it turns off, then turn it on again. It starts normally. Lower the speed, or delete `enabled`.
- **Why not faster?** The Clara Colour's settings go up to 2 GHz, but the Clara BW's chip refuses anything above about 1.3 GHz.
- **Firmware updates.** After a Kobo update the overclock simply does nothing, because it only runs on firmware 4.46.23852. It needs a new version for each firmware.
- **Battery.** At idle it runs at the same 600 MHz as before. When busy it runs faster, at a slightly higher voltage.

## Test your speed (optional)

This checks that your chip really runs a speed and calculates correctly at it, for a full minute. It needs a terminal and KOReader's SSH server: *KOReader → Settings → Network → SSH server*. macOS and Linux work as they are; on Windows, use WSL. Run these in the unzipped folder, with your reader's IP address and the SSH port KOReader uses (often 2222):

```sh
KOBO=192.168.1.50
PORT=2222
ssh -T -p "$PORT" "root@$KOBO" 'cat > /tmp/clara_oc.ko' < dist/clara_oc.ko
ssh -T -p "$PORT" "root@$KOBO" "sh -s -- 1300000 02fecd83e5aea19a1d4f0e4076cfee72ed374e39c451b68d0699e228c447fcc1" < tools/oc-test.sh
```

Change `1300000` to the speed you want to test. Keep the reader awake and stay with it.

| What it says | What it means |
|---|---|
| `Passed: ... with matching checksums` | Your reader handles this speed. |
| `the clock did not change` | Your chip refuses this speed. Use a lower one. |
| `Checksum mismatch` | The chip made calculation errors. Use a lower one. |
| The reader freezes | Hold the power button until it turns off, then turn it on. Use a lower speed. |

After every test, the reader goes back to normal on its own.

## More details

[docs/how-it-works.md](docs/how-it-works.md) explains how it works, what was tested and how to build it yourself. The source code is in [module](module).

## License

GPL-2.0. See [LICENSE](LICENSE).
