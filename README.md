# DeepRoot

[![Latest release](https://img.shields.io/github/v/release/MacDumi/DeepRoot?label=release)](https://github.com/MacDumi/DeepRoot/releases/latest)

DeepRoot is a replacement firmware for the
[Seeed XIAO Soil Moisture Sensor](https://www.seeedstudio.com/XIAO-Soil-Sensor-p-6452.html)
(the one built around the XIAO ESP32-C6).

The stock firmware is ESPHome over Wi-Fi. DeepRoot swaps that for **Matter over
Thread**. Matter is the smart home standard that Home Assistant, Apple Home and
Google Home all speak, and Thread is a low-power mesh radio built for small
battery devices. The result is a sensor that shows up directly in your Matter
controller, with no ESPHome integration and no Wi-Fi.

The big win is battery life. Measured on a single AA cell in dry soil (the
worst case):

- **Stock firmware:** about **1 week**
- **DeepRoot:** about **3 months**

That is roughly 14 times longer. The full numbers are in
[Battery life](#battery-life) below.

> **Before you start:** you need a **Thread border router** and a Matter
> controller that supports the **Matter 1.5 Soil Sensor** device type. Please
> read [What you need](#what-you-need) and
> [Before you switch](#before-you-switch) first.
>
> **Tested with:** Home Assistant (Matter integration) and the OpenThread
> Border Router. Other controllers and border routers should work, but they
> haven't been tried yet.

**Download:** [GitHub Releases](https://github.com/MacDumi/DeepRoot/releases) ·
**Flash in your browser:** [DeepRoot web flasher](https://macdumi.github.io/DeepRoot/)

---

## Contents

- [Battery life](#battery-life)
- [Features](#features)
- [What you need](#what-you-need)
- [Before you switch](#before-you-switch)
- [Getting the firmware](#getting-the-firmware)
- [Flashing the sensor](#flashing-the-sensor)
- [Pairing the sensor](#pairing-the-sensor)
- [Using the sensor](#using-the-sensor)
- [Updating the firmware](#updating-the-firmware)
- [Going back to ESPHome](#going-back-to-esphome)
- [Troubleshooting](#troubleshooting)
- [Building from source](#building-from-source)

---

## Battery life

The power drawn from a single AA alkaline cell (about 1.5 V) was measured with
both firmwares, with the probe in dry soil. Both firmwares report more often
when the soil is dry, so this is the most demanding situation and the numbers
below are a **worst case**. In wetter soil both last longer.

| | Stock (Wi-Fi) | DeepRoot (Thread) |
|---|---|---|
| Average power | 15.3 mW | 1.08 mW |
| Average current at 1.5 V | 10.3 mA | 0.72 mA |
| Energy used per day | 1325 J | 94 J |
| Energy for one moisture report | 15.4 J | about 0.16 J |
| Moisture report interval (dry soil) | every 17 min | every 30 min |
| **Expected life on one AA cell** | **about 7 days** | **about 96 days** |

### Where the savings come from

![Power draw over 54 minutes for both firmwares, on a log scale. The stock firmware sits low and then jumps to over 100 mW for two minutes every 17 minutes. DeepRoot stays at about 1 mW with short, thin spikes.](images/power_timeline.png)

The two firmwares take very different approaches:

- **Stock** goes into deep sleep between readings, where it draws very little
  (about 0.16 mW, or 105 uA). But every 17 minutes it wakes up, connects to
  Wi-Fi and **stays awake for about 2 minutes**, drawing 110 to 400 mW the
  whole time. Those wake-ups account for about 99% of its energy use.
- **DeepRoot** never fully powers down. It sits in light sleep at about
  0.97 mW (0.64 mA) so it can stay on the Thread network. Every 2 minutes it
  briefly checks in with its Thread parent, which costs only a few millijoules.
  Every 30 minutes it sends a moisture reading, which takes 6 to 8 seconds.

The stock firmware actually sleeps more deeply, but its wake-ups are very
expensive. Here is one moisture report from each, on the same scale:

![One moisture report from each firmware on the same scale. Stock: two minutes at 100 to 400 mW. DeepRoot: a spike to about 200 mW followed by about 6 seconds of small spikes.](images/wake_zoom.png)

One Wi-Fi report from the stock firmware uses about as much energy as **95**
DeepRoot reports.

To be fair, the two firmwares don't report at the same rate in dry soil (17
minutes vs 30 minutes). But even if the stock firmware only reported every 30
minutes, it would still average about 8.7 mW, which is 8 times more than
DeepRoot.

About 89% of DeepRoot's energy goes into simply staying asleep, not into the
radio. That means wetter soil (with fewer reports) only helps DeepRoot a little,
and lowering that sleep current is the main way to stretch the battery further.

### How long will a battery last?

The board uses a boost converter to turn the 1.5 V from the battery into the
voltage the ESP32-C6 needs. As the battery runs down, the board keeps drawing
about the same power (so the current goes up as the voltage goes down). For
that reason it makes more sense to think of the battery in watt-hours than in
milliamp-hours.

A good AA alkaline cell holds about 3 Wh in theory. In practice you get less:
the converter gives up before the cell is completely empty, high current
pulses reduce the usable capacity, and so does cold weather. The estimates
below use 2.5 Wh as the typical value, with 2.0 Wh and 3.0 Wh as the low and
high cases.

| Usable battery energy | Stock | DeepRoot |
|---|---|---|
| 2.0 Wh (low) | 5.4 days | 77 days |
| 2.5 Wh (typical) | 6.8 days | 96 days |
| 3.0 Wh (high) | 8.1 days | 115 days |

![Expected battery life in dry soil: about 7 days for stock and about 96 days for DeepRoot.](images/battery_life.png)

The real gap is probably a bit bigger than this. The stock firmware pulls about
70 mA (with frequent jumps to 200 mA) for two minutes at a time, and alkaline
cells deliver less of their energy at currents like that. DeepRoot draws under
1 mA almost all the time, which is the easiest load an alkaline cell can have.

**How it was measured:** current, voltage and power at the battery terminals,
20 samples per second (each one averaged over 50 ms, so short peaks are
smoothed out but the total energy is still correct). The stock recording ran
for 54 minutes and the DeepRoot one for 120 minutes. DeepRoot was paired with a
controller that registers for Long Idle Time check-ins, so it was polling every
2 minutes (see [Getting the most out of the battery](#getting-the-most-out-of-the-battery)).

---

## Features

**What your Matter controller sees**

Here is how the sensor looks in Home Assistant once it's paired:

![The DeepRoot sensor's device page in Home Assistant, showing device info, moisture at 56 %, firmware up to date, battery level Normal at 55 % and an Identify button.](images/home_assistant.png)

| Item | Details |
|---|---|
| Device type | Matter 1.5 **Soil Sensor** (0x0045) |
| Soil moisture | 0-100%, or *unknown* if the reading can't be trusted (for example, the probe is disconnected or the reading is far outside the calibrated range) |
| Battery | Percentage left, plus a charge level: *OK*, *Warning* (35% or below) or *Critical* (20% or below). At Critical it also sets a *replacement needed* flag. |
| Identify | The LEDs blink in a distinctive pattern so you can tell which sensor is which |
| Device info | Vendor `DIY`, product `Soil Sensor`, hardware `XIAO ESP32-C6`, serial number `SOIL-` followed by the chip's factory MAC (unique to each board) |
| Firmware updates | Matter OTA (you need an OTA provider, see [Updating](#updating-the-firmware)) |

**On the device**

- **Smart measurement schedule.** It measures rarely when the soil is wet and
  more often as it dries out (see [How often it measures](#how-often-it-measures)).
- **Only sends real changes.** Small wobbles in the reading are ignored, which
  saves radio time.
- **A button** to check moisture on the spot, calibrate the probe, or factory
  reset.
- **Three LEDs (red, yellow, green)** that show moisture, calibration progress
  and Identify.
- **Calibration on the device itself.** No tools or apps needed, and it
  survives a factory reset.
- **Built for low power.** The sensor registers as a Matter *Intermittently
  Connected Device* (ICD, Long Idle Time) and a Thread *sleepy end device*. In
  plain terms: the chip spends almost all its time in light sleep, and the
  radio only wakes up briefly to ask its Thread parent if anything is waiting.
- **Bluetooth is only used for pairing.** Once the sensor is paired, Bluetooth
  stays off, even after a restart.

---

## What you need

1. **The sensor.** A Seeed XIAO Soil Moisture Sensor (XIAO ESP32-C6). The
   firmware expects this pin-out:

   | Function | Pin |
   |---|---|
   | Battery sense | GPIO0 (A0/D0) |
   | Soil probe output | GPIO1 (A1/D1) |
   | User button | GPIO2 (A2/D2) |
   | Probe excitation | GPIO21 (D3) |
   | Red / green / yellow LED | GPIO20 / GPIO19 / GPIO18 |
   | RF switch enable / antenna select | GPIO3 / GPIO14 |

2. **A Thread border router** on the same home network as your controller. This
   is the bridge between Thread and your normal network. Tested with Home
   Assistant and the OpenThread Border Router. Others should work too, such as
   an Apple TV 4K, a HomePod mini, a Google Nest Hub (2nd gen) or a Nest Wifi
   Pro, but they haven't been tried. The sensor also needs a Thread router within
   radio range. That can be the border router itself or any mains-powered
   Thread device.

3. **A Matter controller that supports the Soil Sensor device type**, which was
   added in Matter 1.5. Tested with Home Assistant's Matter integration. Older
   controllers may refuse the device or show it without a moisture value.

4. **A phone with Bluetooth** for pairing (or a Home Assistant machine with
   Bluetooth). The phone needs to know your Thread network's credentials. With
   Home Assistant, sync them from the Companion app. Apple and Google phones
   do this on their own.

5. **For flashing:** a USB-C cable that carries data (not a charge-only one),
   and either a Chromium-based browser such as Chrome or Edge for the
   [web flasher](https://macdumi.github.io/DeepRoot/), or
   [`esptool`](https://docs.espressif.com/projects/esptool/)
   (`pip install esptool`).

---

## Before you switch

Please read these before converting a sensor.

- **No Wi-Fi and no ESPHome features.** There is no web page, no ESPHome API,
  no ESPHome OTA and no Wi-Fi fallback. Everything goes through Matter over
  Thread. To go back, you need to reflash over USB.
- **You need a Thread border router.** Without one the sensor can't reach your
  network.
- **Only tested with Home Assistant and the OpenThread Border Router.** Apple
  Home, Google Home, SmartThings and their border routers haven't been tried.
- **Every unit uses test certificates and the same pairing code.** All units
  use the Matter test vendor ID (0xFFF1 / 0x8000) and the **same** setup code
  (`20202021`, discriminator `3840`). Your controller will warn you about an
  *uncertified* device, and some controllers need developer options turned on
  (see [Pairing the sensor](#pairing-the-sensor)). Because every unit shares
  one code, **pair them one at a time**. Also keep in mind that anyone nearby
  could pair a sensor that you haven't paired yet.
- **Soil sensor support in controllers is new.** Matter 1.5 is recent, so check
  that your controller lists *Soil Sensor* or soil moisture support.
- **Commands from the controller are slow to arrive.** To save power the sensor
  only checks for incoming messages every **2 minutes** (or every **15
  seconds** if your controller doesn't register for Long Idle Time check-ins).
  Identify, reads and other actions started from the controller can take that
  long. **Press the button once** to make the sensor respond quickly for a few
  seconds.
- **Readings are infrequent on purpose.** While the soil is wet, the sensor
  only measures every 8 hours (see [How often it measures](#how-often-it-measures)).
  Press the button if you want a reading right now.
- **An unpaired sensor drains its battery.** Until it is paired, it keeps
  Bluetooth advertising on and reopens the pairing window every 15 minutes.
  Pair it soon after you put the battery in, or leave the battery out until
  you are ready.
- **The battery percentage assumes an alkaline AA cell.** It follows an
  alkaline discharge curve (1.55 V = 100%, 1.10 V = 0%). A rechargeable NiMH
  cell (about 1.2 V) will read low.
- **OTA rollback needs a recent USB flash.** If an OTA update goes wrong, the
  sensor rolls back on its own (see
  [Updating](#over-the-air-keeps-pairing-and-calibration)). This only works if
  the sensor's bootloader supports it. OTA never replaces the bootloader, so a
  sensor flashed with an older release (0.5 or older) needs one USB flash of a
  current `_full.bin` first.

---

## Getting the firmware

Grab the latest release from
**[GitHub Releases](https://github.com/MacDumi/DeepRoot/releases)**. Each
release has two files (`<N>` is the version number):

| File | What it's for |
|---|---|
| `matter_soil_sensor_v<N>_full.bin` | The complete flash image. Use this to convert a sensor from ESPHome over USB. |
| `matter_soil_sensor_v<N>.ota` | An OTA update for a sensor that already runs DeepRoot |

If you want to change any settings, see [Building from source](#building-from-source).

---

## Flashing the sensor

The easiest way is the [DeepRoot web flasher](#option-a-deeproot-web-flasher)
in your browser. You can also use [esptool](#option-b-esptool) on the command
line or [any other flasher](#option-c-another-web-flasher) that supports the
ESP32-C6. Whichever you pick, start by putting the board in download mode.

### Step 1: put the board in download mode

Plug the XIAO into your computer with a USB-C data cable. The stock ESPHome
firmware might be in deep sleep, in which case no USB port shows up. If that
happens:

1. Hold down the **BOOT** button on the XIAO module.
2. While holding it, plug in the USB cable (or press and release **RESET**).
3. Let go of **BOOT**.

### Option A: DeepRoot web flasher

The [DeepRoot web flasher](https://macdumi.github.io/DeepRoot/) runs in your
browser and flashes the file you downloaded from Releases, so you can pick any
version. It needs a desktop version of Chrome, Edge or another Chromium-based
browser, because it uses Web Serial. The firmware file stays on your computer.

1. Download `matter_soil_sensor_v<N>_full.bin` from
   [Releases](https://github.com/MacDumi/DeepRoot/releases).
2. Open <https://macdumi.github.io/DeepRoot/> and choose that file. The page
   checks that it is a full ESP32-C6 image, so it will refuse the `.ota` file.
3. Click **Connect** and pick the XIAO's serial port.
4. **Back up the ESPHome firmware (recommended):** click **Save backup**. It
   reads the whole 4 MB flash and saves it as a `.bin` file. Keep this file
   somewhere safe in case you want to [go back](#going-back-to-esphome) later.
5. Leave **Erase the whole flash first** ticked and click **Flash firmware**.

When it's done, the board restarts and the page shows its serial log, with the
pairing codes.

### Option B: esptool

Install it with `pip install esptool`. The commands below are for **esptool
5.x**. On esptool 4.x, replace the dashes with underscores (`chip_id`,
`read_flash`, `erase_flash`, `write_flash`). The port is `/dev/ttyACM0` on
Linux, `/dev/cu.usbmodem*` on macOS and `COMx` on Windows.

1. **Check that the board is connected:**

   ```bash
   esptool -p /dev/ttyACM0 chip-id
   ```

2. **Back up the ESPHome firmware (recommended).** Keep this file somewhere
   safe in case you want to [go back](#going-back-to-esphome) later.

   ```bash
   esptool --chip esp32c6 -p /dev/ttyACM0 read-flash 0 0x400000 esphome-backup.bin
   ```

3. **Erase and flash:**

   ```bash
   esptool --chip esp32c6 -p /dev/ttyACM0 erase-flash
   esptool --chip esp32c6 -p /dev/ttyACM0 write-flash 0x0 matter_soil_sensor_v<N>_full.bin
   ```

### Option C: another web flasher

Any other flasher that supports the ESP32-C6 works too, for example Espressif's
[esptool-js](https://espressif.github.io/esptool-js/):

1. Open <https://espressif.github.io/esptool-js/>, click **Connect** and pick
   the XIAO's serial port.
2. Click **Erase Flash** and wait for it to finish.
3. In the programming section, set **Flash Address** to `0x0`, choose
   `matter_soil_sensor_v<N>_full.bin` and click **Program**.
4. Click **Disconnect**.

Erasing (with any option) wipes ESPHome's saved settings, like your Wi-Fi
password, so the new firmware starts from a clean slate.

### Step 2: restart and check the log (optional)

The DeepRoot web flasher restarts the board for you. With esptool or another
flasher, press **RESET**, or unplug and plug the board back in. If you want to see the
boot log and the pairing codes, open a serial monitor at 115200 baud, for
example:

```bash
python -m serial.tools.miniterm /dev/ttyACM0 115200    # pyserial comes with esptool
```

The DeepRoot web flasher opens the log by itself after flashing. You can also
open it later with **Open serial log**, or use the **Console** section of
esptool-js.

Once the sensor starts light-sleeping, the USB log may stop or turn into
garbage. That's normal and doesn't affect the sensor. The pairing codes are
printed at boot, before that happens.

---

## Pairing the sensor

Pairing (Matter calls it *commissioning*) is how you add the sensor to your
controller.

### Pairing codes

Every unit uses the same Matter test credentials:

| | |
|---|---|
| QR code payload | `MT:Y.K9042C00KA0648G00` |
| Manual pairing code | `3497-011-2332` |
| Setup passcode / discriminator | `20202021` / `3840` |

Scan this QR code with your controller app, or type in the manual pairing code:

![Matter pairing QR code for payload MT:Y.K9042C00KA0648G00](images/pairing_qr.png)

The boot log prints the same codes, along with a link that shows the QR code.

### Home Assistant (tested)

This is the tested setup: Home Assistant's **Matter** integration with the
**OpenThread Border Router**.

1. Make sure the Matter integration and the OpenThread Border Router are set up
   and running.
2. Allow **development certificates** in the Matter Server, since this firmware
   uses the Matter test vendor ID. Turn on the test-net DCL option in the
   Matter Server's configuration.
3. On your phone, sync the Thread credentials from the Home Assistant Companion
   app so the phone can pass them on to the sensor. Leave Bluetooth on. This step
   is not needed if you plan to use a Buetooth adapter connected directly to
   your Home Assistant machine.
4. Power up the sensor (battery or USB). An unpaired sensor starts Bluetooth
   advertising by itself, so you don't need to press anything.
5. In the Companion app, go to **Settings > Devices & services > Add device >
   Add Matter device** and enter the manual pairing code. Keep the phone close
   to the sensor. If your Home Assistant machine has Bluetooth, you can instead
   go to **Matter Server > Commission Node > Thread device** and follow the
   steps there.
6. The sensor receives the Thread credentials, joins the Thread network and is
   added to Home Assistant. Once pairing succeeds, Bluetooth turns off and
   stays off.

### Other controllers (untested)

The same steps should work with any Matter controller that supports Matter 1.5
soil sensors: choose *Add device > Matter* and scan the code. Expect a warning
about an **uncertified device**. Reportedly:

- **Apple Home** shows an "Uncertified Accessory" prompt with an *Add Anyway*
  button.
- **Google Home** needs a developer project for VID `0xFFF1` / PID `0x8000` in
  the Google Home Developer Console.

These notes are untested. If pairing stops at the certificate check, look
in your controller's documentation for how to allow test devices.

The first moisture and battery values are taken at boot, so they show up right
away.

### Adding it to a second controller

Use the first controller's *share* or *pair with another app* option. This
opens a pairing window over the network (Bluetooth is off once the sensor is
paired), and the second controller pairs with the code it shows you. The sensor
supports one Long Idle Time check-in client per controller.

### Removing it

- **Remove it from your controller.** When the last controller removes it, the
  sensor restarts by itself and goes back into pairing mode.
- **Or do a factory reset** with the button (see [The button](#the-button)).

Either way, the probe calibration is kept.

---

## Using the sensor

### How often it measures

The sensor measures more often as the soil dries out:

| Soil moisture | Measures every |
|---|---|
| above 40% | 8 hours |
| 40% or below (*almost dry*) | 2 hours |
| 25% or below (*dry*) | 30 minutes |
| unknown | 2 hours |

- It speeds up as soon as a reading crosses one of these thresholds. To slow
  down again, the reading has to be 3 points past the threshold, so the
  schedule doesn't keep flipping back and forth.
- Every reading restarts the timer, including one you trigger with the button.
  So after you water the plant, one button press puts it straight back on the
  8-hour schedule.
- A new moisture value is only sent if it is **3 points or more** away from the
  last one sent, or if it changes to or from *unknown*.
- The battery is checked at boot and then roughly every 8 hours. A new value is
  sent if it changes by **5 points or more**, or if it crosses the Warning or
  Critical level.
- The sensor also sends your controller a keep-alive report about once an hour.

### The button

| What you do | What happens |
|---|---|
| **Press once** | Takes a moisture reading right away and sends it. The result shows on the LEDs for 1 second. The sensor also stays awake for a few seconds so any waiting controller actions come through quickly. |
| **Press three times quickly** (each press under 1 s, gaps under 0.5 s) | Starts [probe calibration](#calibrating-the-probe) |
| **Hold for 5 seconds** | **Factory reset.** Removes all controllers and Thread credentials, then restarts in pairing mode. The probe calibration is kept. |

A single press is recognized half a second after you let go (to make sure no
second press is coming), and the reading itself takes about a second.

### The LEDs

| What you see | What it means |
|---|---|
| Red, on for 1 s | Moisture reading: **dry** (25% or below) |
| Yellow, on for 1 s | Moisture reading: **almost dry** (26-40%) |
| Green, on for 1 s | Moisture reading: **OK** (above 40%) |
| Nothing after a button press | The reading is unknown. Check the probe or calibrate it. |
| Red flashing | Calibration: put the probe in **dry** soil |
| Green flashing | Calibration: put the probe in **wet** soil |
| Two quick green flashes | Calibration saved |
| Two quick red flashes | Calibration rejected, the previous one is kept |
| Red, yellow, green in a loop | A controller asked the sensor to **Identify** itself |

The rest of the time the LEDs stay off to save power. There is no LED signal
for pairing, connection status or factory reset.

### Calibrating the probe

Out of the box the firmware uses generic values (dry 2600 mV, wet 1100 mV). For
accurate percentages, calibrate each sensor in the soil you actually use:

1. Get some **completely dry** soil and some **fully wet** soil ready.
2. **Press the button three times** quickly.
3. **Red flashes for 10 seconds.** Push the probe into the dry soil up to its
   depth mark and hold it still.
4. Red stops. After 3 seconds of settling, the dry reading is taken.
5. **Green flashes for 10 seconds.** Move the probe into the wet soil.
6. Green stops. After 3 seconds, the wet reading is taken.
7. **Two green flashes** mean the calibration was saved, and a fresh reading is
   sent right away. **Two red flashes** mean it was rejected, usually because
   the dry and wet steps were swapped or the two readings were too close
   (they need to be at least 200 mV apart). The previous calibration stays in
   use.

The calibration is stored on the sensor. It survives factory resets, OTA
updates and app-only USB updates, but flashing the `_full.bin` image or erasing
the flash wipes it. Readings more than 400 mV outside the calibrated range are
reported as *unknown*.

### Identify

When a controller asks the sensor to identify itself (usually during setup),
the LEDs cycle red, yellow, green, off. Identify takes priority over the
moisture display, and calibration takes priority over both. To save battery,
the LEDs stop after 30 seconds no matter how long the controller asked for.

If the sensor is idle, the request can take up to 2 minutes to arrive (see
[Before you switch](#before-you-switch)). Press the button once first, then
use Identify in the app.

### Getting the most out of the battery

- Pair the sensor soon after powering it up. An unpaired sensor keeps Bluetooth
  running.
- Battery life is much better if your controller registers for **Long Idle Time
  check-ins**. The sensor then checks for messages every 2 minutes instead of
  every 15 seconds. Whether this happens is up to the controller, not the
  sensor. You can check the current mode in the ICD Management cluster
  (`OperatingMode`, endpoint 0) with a Matter developer tool.
- Keep the sensor in good range of a Thread router. A weak link means more
  retries, and every retry costs power.
- Don't judge battery life while USB is plugged in.

---

## Updating the firmware

### Over the air (keeps pairing and calibration)

The sensor checks for updates through Matter. Download the `.ota` file from
[Releases](https://github.com/MacDumi/DeepRoot/releases). You also need an
**OTA provider**, a Matter tool that offers the update file to the sensor.

An update is only accepted if its version number is **higher** than the one
already on the sensor. The sensor restarts into the new firmware and keeps its
pairing and calibration.

**Automatic rollback.** New firmware starts out on probation:

- It is kept once the sensor has stayed connected to Thread for 1 minute.
- If it crashes or restarts before that, or can't connect within 15 minutes,
  the sensor switches back to the previous firmware by itself.
- If your Thread network happens to be down during those 15 minutes, even a
  good update gets rolled back. Your OTA provider will offer it again later.

Rollback needs a bootloader that supports it, see
[Before you switch](#before-you-switch).

### Over USB (starts fresh)

Flash the new `_full.bin` exactly as described in
[Flashing the sensor](#flashing-the-sensor). The full image overwrites
everything stored on the sensor, so you lose both the pairing **and the
calibration**. Remove the sensor from your controller first, then pair and
calibrate it again afterwards.

Because the sensor sleeps, the USB port may not respond. Use the BOOT/RESET
trick from [step 1](#step-1-put-the-board-in-download-mode).

---

## Going back to ESPHome

1. Remove the sensor from your Matter controller.
2. Put the board in [download mode](#step-1-put-the-board-in-download-mode).
3. Restore your backup, either with esptool:

   ```bash
   esptool --chip esp32c6 -p /dev/ttyACM0 write-flash 0x0 esphome-backup.bin
   ```

   or with the [DeepRoot web flasher](https://macdumi.github.io/DeepRoot/): choose your backup
   file, connect and click **Flash firmware** with the erase box ticked. Any
   other web flasher works too (Flash Address `0x0`). If you don't have a
   backup, install a fresh ESPHome build using the ESPHome tools.

---

## Troubleshooting

| Problem | What to check |
|---|---|
| No USB port shows up | Make sure the cable carries data (not charge-only). Use the BOOT/RESET trick to force download mode. |
| The web flasher shows no port | Use Chrome or Edge. Close any other program that has the port open (a serial monitor or esptool). |
| The controller can't find the sensor | The sensor must be unpaired. A paired sensor keeps Bluetooth off, so factory reset it (hold the button for 5 seconds). Keep the phone close. Make sure no other unpaired unit is advertising at the same time, since they all share one code. |
| Pairing stops at the certificate check | Allow development/test certificates in your controller (see [Pairing the sensor](#pairing-the-sensor)). |
| Pairing stops while joining the network | Check that the Thread border router is online and that your phone has the Thread credentials. |
| Moisture shows *unknown* | Check that the probe is pushed in all the way and connected. Calibrate it. |
| The moisture value looks wrong, or never reaches 0% or 100% | Calibrate it in your own soil. |
| Battery% is low with a fresh rechargeable cell | That's expected, the curve is made for alkaline cells. |
| Controller actions are slow | Normal for a sleepy device. Press the button once first. |
| The sensor drops off the network | Check the distance to the nearest Thread router and which antenna is selected. |
| The serial log stops after a while | Normal, the USB log pauses while the chip sleeps. |
| The sensor keeps resetting or losing its pairing | The button may be stuck or wet. |

---

## Building from source

You only need this if you want to change a setting. The release images use the
defaults listed below.

### Settings you can change

Most settings are in [`main/app_config.h`](main/app_config.h).

| Setting | Default | What it does |
|---|---|---|
| `main/antenna.cpp`, the level written to `kAntennaSelectGpio` | `1`: external (u.FL) | Write `0` to use the on-board antenna |
| `radio::kThreadTxPowerDbm` | 8 dBm | Thread transmit power |
| `measure::kDryPercent` / `kAlmostDryPercent` | 25 / 40% | Thresholds for the measurement schedule and the LED colors |
| `measure::kIntervalNormal` / `AlmostDry` / `Dry` | 8 h / 2 h / 30 min | How often it measures |
| `measure::kMoistureDeadbandPercent` | 3 | Smallest change that gets sent as a new moisture value |
| `icd::kIcdSlowPollMs` | 120 s | How often the sensor checks for messages when idle. Longer saves battery but makes controller actions slower. |
| `icd::kIcdIdleModeSec` | 1 h | Check-in and keep-alive interval |
| `battery::kCurve`, `kBatteryWarningPercent`, `kBatteryCriticalPercent` | alkaline AA, 35 / 20% | Battery percentage curve and alert levels |
| `button::kLongHoldMs` | 5 s | How long to hold the button for a factory reset |
| `display::kIdentifyMaxMs` | 30 s | Longest time the Identify LEDs stay on |

The firmware version is set in `sdkconfig.defaults`
(`CONFIG_DEVICE_SOFTWARE_VERSION_NUMBER` and `CONFIG_APP_PROJECT_VER`). Raise
both if you want an OTA update to be offered.

### Building

You need Python 3 and either [PlatformIO](https://platformio.org/) or ESP-IDF
**5.4.x or 5.5.x** (6.0 does **not** work with esp-matter).

```bash
git clone https://github.com/MacDumi/DeepRoot.git && cd DeepRoot
make full                  # builds with PlatformIO, then writes the images to dist/
# or
make full BACKEND=idf      # builds with ESP-IDF (sources ~/esp/esp-idf-v5.4.1/export.sh,
                           # override with IDF_EXPORT=/path/to/export.sh)
```

The first build downloads the Matter SDK, so it takes a while. The `dist/`
folder ends up with the same two files as a release, and the vendor ID,
product ID and version in the OTA image are taken from the build
automatically.

- If you change `sdkconfig.defaults`, **delete `sdkconfig.xiao_soil_sensor`**
  (PlatformIO) or `sdkconfig` (ESP-IDF) before rebuilding. Otherwise the old
  generated config quietly wins. `make` warns you if the version numbers don't
  match.
- To update a sensor over USB **without** losing its pairing and calibration,
  use `pio run -t upload` (or `idf.py flash`). These write the bootloader,
  partition table and app, but leave the stored data alone.
