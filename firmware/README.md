# S3XY Button Bench

Zephyr firmware that presents **four independent ENH_BTN identities** from one
Seeed XIAO nRF52840 Sense. Each identity pairs separately with a Gen 2
Commander and supports single, double and long press. Presses are triggered over
the board's USB serial port by [`virtual_buttons.html`](../virtual_buttons.html), or
by four optional physical switches.

The three-identity predecessor was verified with a real Commander. The current
four-identity build needs hardware validation. See [Verification](#verification).

The Zephyr firmware uses the button protocol documented by **Beat-YT** in the original ESP32 virtual-button project. [Upstream source](https://github.com/Beat-YT/s3xy-virtual-button) · [Upstream MIT notice](../LICENSES/Beat-YT-MIT.txt)

## Build and flash

The included `s3xy-bench.uf2` is a bench image for the Sense board. The source build uses the following target and toolchain.

- Board target `xiao_ble/nrf52840/sense`
- Zephyr 4.2.0
- Zephyr SDK 0.17.2

Set up the [pinned Zephyr toolchain](../docs/BUILD-ENV.md). Run the build from that environment, using an absolute path to the firmware folder if your checkout is elsewhere.

```sh
west build -b xiao_ble/nrf52840/sense -d build/s3xy firmware
```

To flash manually, connect the XIAO over USB and double-tap reset. The bootloader
mounts as a USB drive; copy `firmware/s3xy-bench.uf2` (or your
`build/s3xy/zephyr/zephyr.uf2`) onto it. The board reboots and enumerates as a
USB CDC serial port.

## Desktop controls

### Browser

Open [`virtual_buttons.html`](../virtual_buttons.html) directly in desktop Chrome
or Edge. The file runs offline and needs no server or Python installation.
Plug in the XIAO, click **Connect USB**, and select the board in the browser's
serial port picker. Click **Pair** for an unpaired slot, then open
**Add S3XY Button** in the S3XY app. The gesture buttons become available
when the Commander connects to that slot.

On Linux, follow the serial permissions step below if the browser reports
permission denied. Close any other app connected to that serial port first.
On Ubuntu, if the chooser is empty even though the XIAO has a `/dev/ttyACM*`
device, open a local copy of the HTML in desktop Google Chrome. Trying Chrome's
native package can help isolate browser packaging or sandbox restrictions.

To re-pair a button, remove its old entry in the S3XY app. If the XIAO still
shows the slot as bonded, click **Unpair** in the browser UI, then **Pair**.
**Unpair** requires the updated firmware and clears the selected XIAO bond.
The Commander keeps its own pairing record until you remove it in the S3XY app.

### Python

The Python UI requires Tkinter and pySerial.

```sh
sudo apt install python3-tk python3-serial
python3 virtual_buttons.py
```

1. Click **Refresh** and select the XIAO's port (usually `/dev/ttyACM0`).
2. Click **Connect**. The UI sends `HELLO`; a working board answers
   `S3XY BENCH 1`.
3. Click **Pair** beside an unpaired button. The row changes to **Ready to
   pair**.
4. In the S3XY app, open **Add S3XY Button** and wait for the row to reach
   **Connected**.
5. Use the **Single press**, **Double press** and **Long press** buttons; the
   message line confirms each gesture was queued over BLE.

If the port reports permission denied, add yourself to the serial group (then
log out and back in):

```sh
sudo usermod -aG dialout "$USER"
```

Close the UI's serial connection before opening the same port from a terminal.

## USB serial commands

115200 baud, newline-terminated ASCII.

| Command | Effect |
| --- | --- |
| `HELLO` | Reply `S3XY BENCH 1` (firmware identity) |
| `CHARGE` | Read back P0.13 direction and pull configuration for nominal 50 mA |
| `STATUS` | Report all four slots as `STATE <n> <state>` |
| `PAIR <n>` | Advertise identity `n` (1–4) for pairing for up to two minutes |
| `UNPAIR <n>` | Disconnect the bonded peer and clear saved bonds for identity `n` only |
| `PRESS <n> <g>` | Send gesture `g` (1 single, 2 double, 3 long) on button `n` |

Firmware with serial unpairing advertises that capability with `CAPS UNPAIR`
after its `HELLO` reply.

Replies are `OK ...` or `ERR ...`. States are `unpaired`, `pairing`,
`connecting`, `reconnecting` and `ready`. A press is only sent once the link is
encrypted (security level 2) and the Commander has subscribed to notifications;
otherwise the firmware replies that the button is not ready.

## Pairing and reconnection

Each identity uses the same service and advertisement format; only the selected
unpaired identity advertises for setup. Press any unpaired physical button to start its two-minute pairing
window. Press again to retry if it expires. Hold a paired button continuously
for 15 seconds to clear only its local bond and start pairing again. Remove
the old entry in the S3XY app if needed. A reset sends no gesture. Ordinary
long presses (1 to under 15 seconds) fire on release.

Alternatively, start pairing over USB serial with
`PAIR 1` through `PAIR 4`. Opening **Add S3XY Button** in the S3XY app lets
the Commander initiate the BLE connection. Selecting another slot replaces the
active pairing selection. Bonds are stored in NVS.

## Battery operation

The prototype uses an **Akyga AKY0384 (LP601730)**, a 3.7 V nominal, 250 mAh single-cell LiPo pack. Its built-in protection module includes over-discharge protection. [Akyga product specifications](https://b2b.akyga.com/en/eacuxxxaky-08774-aky0384.html) · [Pack specification, protection section](https://www.rcscomponents.kiev.ua/datasheets/AKY0384.pdf#page=9)

The firmware configures P0.13 as an input with no internal pull. Confirm the resulting charge current and charger voltage against your board revision and cell datasheet before connecting a cell. The USB `CHARGE` command reports the pin configuration. The firmware does not measure charge current or cell temperature. [Seeed hardware guide](https://wiki.seeedstudio.com/XIAO_BLE/)

The CPU uses System ON idle between BLE, GPIO and USB events. It retains active
connections while idle. USB command reception and buttons interrupt the idle
loop, which otherwise wakes only for advertising deadlines or retries.

- A bonded identity advertises quickly for 15 seconds at boot, after a
  disconnect, or after a physical gesture while disconnected. After that it
  advertises once every five seconds until the Commander reconnects.
- A gesture made while disconnected can speed up reconnecting. Gestures are
  delivered only when a connection is ready.
- The GPIO interrupts use the Nordic SENSE mechanism, and the XIAO Sense IMU
  supply is left off.

### Battery runtime estimate

The builder measured the following battery-side currents on the assembled deck.

| State | Measured current |
| --- | ---: |
| Asleep | 16.8 µA |
| Awake and trying to reconnect | About 260 µA |
| Connected to the Commander | 460–550 µA |

With **45 minutes connected and 23 hours 15 minutes asleep per day**, the connected time uses 0.345–0.413 mAh and sleep uses 0.391 mAh. Total use is approximately **0.736–0.803 mAh per day**. Dividing the AKY0384's rated **250 mAh** by that draw gives **311–340 days**, or roughly **10–11 months**.

This estimate assumes the pack delivers its rated capacity and assigns no separate time to reconnection. Actual runtime still needs a longer test that includes car sleep and wake cycles, reconnect time, usable capacity, and self-discharge. Those results will guide any further power optimization.

## Optional physical switches

Each switch goes between its XIAO header pin and GND. Internal pull-ups are
enabled.

| Button | XIAO header | nRF52840 pin |
| --- | --- | --- |
| 1 | D5 | P0.05 |
| 2 | D6 | P1.11 |
| 3 | D7 | P1.12 |
| 4 | D8 | P1.13 |

## Firmware layout

| File | Role |
| --- | --- |
| `src/main.c` | USB command loop, per-slot connection state, gesture dispatch |
| `src/enh_btn.c` / `.h` | ENH_BTN GATT, identities, advertising, notifications |
| `src/button.c` / `.h` | Debounce and single/double/long gesture FSM for physical switches |
| `src/app_config.h` | Button count, gesture timing, pin mapping |
| `prj.conf` | Zephyr Kconfig for four identities, four connections, USB CDC and NVS bonds |
| `app.overlay` | Low-power GPIO edge detection and Sense IMU power setting |

## Verification

Confirmed on 2026-12-06 with a Gen 2 Commander:

- All three identities pair independently via **Add S3XY Button**.
- Single, double and long press route correctly to the intended Commander slot.
- The desktop UI's nine gesture mappings work over USB.

This hardware result covers the previous three-identity build. On the current
build, verify all four slots and their wired gestures, confirm old bonds survive
the upgrade and a power cycle, then measure current and reconnect time across
a car sleep and wake cycle.
