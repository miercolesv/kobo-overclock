# Kobo Clara BW overclock

Makes the Kobo Clara BW (2024) **up to 30% faster**, from 1 GHz to about 1.3 GHz. The extra speed is used only when the reader is busy. When idle it slows down as before.

> Unofficial, use at your own risk. Nothing on the reader's system is changed. Delete the files and restart to undo it.

## You need

- Kobo Clara BW (model N365) on firmware **4.46.23852**
- **KOReader**
- A USB cable

## Install

1. Download **kobo-clara-overclock-v1.0.zip** from [Releases](../../releases/latest) and unzip it.
2. Connect the reader by USB and turn on **show hidden files** on your computer:
   Windows *View → Show → Hidden items* · macOS **Cmd + Shift + .** · Linux **Ctrl + H**
3. Copy the two highlighted items into the reader's `.adds` folder:

   ![Copy install/clara_oc into .adds, and 2-clara-oc.lua into .adds/koreader/patches](docs/folders.svg)

4. Eject the reader, restart it and open KOReader. It turns on 30 seconds later.

Copy the two items one by one. Don't drag a whole `.adds` folder onto the reader: on a Mac that can replace the existing one and remove KOReader.

## Change the speed

Open `.adds/clara_oc/enabled` in a text editor, change the number, save, and restart the reader.

- `1266000`: default, +27%
- `1300000`: +30%, worked on the developer's reader
- `1303000`: the highest that reader accepted

## Turn it off

Delete `.adds/clara_oc/enabled` and restart. To remove it completely, also delete the `.adds/clara_oc` folder and `.adds/koreader/patches/2-clara-oc.lua`.

<details>
<summary><b>Is it working?</b></summary>

Connect the reader and open `.adds/clara_oc/log.txt`. It should say `loaded at 1266000 kHz` (or your speed).

</details>

<details>
<summary><b>What if something goes wrong?</b></summary>

- **The reader freezes:** hold the power button until it turns off, then turn it on. It starts normally. Lower the speed or turn it off.
- **It turned itself off:** after three restarts in a row within ten minutes of loading, it stops and writes why in `log.txt`. Rename `disabled-after-unfinished-starts` back to `enabled` to try again.
- **It gets warm:** above 60 °C it drops back to 1 GHz until it cools below 55 °C.

</details>

<details>
<summary><b>Good to know</b></summary>

- It starts when you open KOReader. Kobo's own reading app alone runs at normal speed.
- After a Kobo firmware update it does nothing until a new version is made.
- The chip refuses speeds above about 1.3 GHz, so faster isn't possible.
- When idle it uses the same 600 MHz as before.

</details>

<details>
<summary><b>Test your speed first (optional, needs SSH)</b></summary>

This runs a one-minute check at a speed you choose. Turn on *KOReader → Settings → Network → SSH server*, then in a terminal inside the unzipped folder (Windows: use WSL), with your reader's IP address and SSH port:

```sh
KOBO=192.168.1.50
PORT=2222
ssh -T -p "$PORT" "root@$KOBO" 'cat > /tmp/clara_oc.ko' < dist/clara_oc.ko
ssh -T -p "$PORT" "root@$KOBO" "sh -s -- 1300000 02fecd83e5aea19a1d4f0e4076cfee72ed374e39c451b68d0699e228c447fcc1" < tools/oc-test.sh
```

- `Passed` means your reader handles that speed.
- `the clock did not change` or `Checksum mismatch` means it's too high. Try a lower speed.

The reader goes back to normal after each test.

</details>

## More

How it works, test results and building from source: [docs/how-it-works.md](docs/how-it-works.md). License: GPL-2.0.
