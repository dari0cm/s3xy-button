# DIY 4-button deck for S3XY Commander

![CAD view of the four-button deck with sculpted keycaps and front USB-C](docs/images/deck-assembled.png)

Build a compact, 3D-printed control deck for a **Gen 2 S3XY Commander**. Four MX-style switches connect to a single **Seeed Studio XIAO nRF52840 Sense**. The Commander sees four separately pairable buttons, each with single, double and long press actions.

The deck was designed to come out of the car for charging or service. The curved dock stays attached to the mounting surface. Slide the cartridge about 8 mm along the dock, then lift it off. Its front USB-C port is accessible with the cartridge installed or removed.

**3D models.** All printable models are prepared for Printables, including the chassis, curved dock, battery tray and sculpted keycap, with STEP files for CAD editing. The Printables download link will be added here when the listing is live.

## Make one

1. **Get the parts.** Use a XIAO nRF52840 Sense, four momentary MX-style switches, four short M2 countersunk screws, wire and suitable mounting adhesive. The [build guide](docs/BUILD.md) has dimensions and the complete parts list.
2. **Print the enclosure.** Print one chassis, one curved dock, one battery tray and four keycaps. Fit-test one keycap on your switch first. The prototype was printed in ASA with a 0.4 mm nozzle.
3. **Flash the XIAO.** Build the [Zephyr firmware](firmware/) for `xiao_ble/nrf52840/sense`. Copy the resulting UF2 to the board in bootloader mode over USB. Follow the [firmware build and flash instructions](firmware/README.md#build-and-flash).
4. **Wire and test on USB.** Each switch connects one of **D5, D6, D7 or D8** to **GND**. Use the local [browser](virtual_buttons.html) or [Python](virtual_buttons.py) bench control to test pairing and gestures before closing the case.
5. **Assemble and mount.** Seat the switches and the XIAO, check that the front USB plug fits, route the wires, install the tray, and fit the caps. If you add a battery, check the board and cell specifications first. Test the deck and slide-off motion before attaching the dock. [Detailed assembly and test steps](docs/BUILD.md)

## How it works

The four switches are wired as active-low inputs. The firmware debounces each button and classifies short taps, double taps and holds. Each button maps to its own Bluetooth Low Energy identity and stores its bond in the XIAO's persistent storage. The Commander pairs each identity separately and assigns actions to that identity's gestures.

The USB controls use the same gesture dispatch path, so you can test pairing and actions with just the XIAO and a USB data cable. The firmware idles between events and advertises a bonded slot when it needs to reconnect. [Design notes](docs/DESIGN.md)

| Source | Role |
| --- | --- |
| [firmware/src/main.c](firmware/src/main.c) | USB commands, slot state and gesture dispatch |
| [firmware/src/button.c](firmware/src/button.c) | Debounce, GPIO pin mapping and physical-button gestures |
| [firmware/src/enh_btn.c](firmware/src/enh_btn.c) | Bluetooth identities, advertising and notifications |
| [firmware/src/app_config.h](firmware/src/app_config.h) | Button count and gesture timing |
| [firmware/prj.conf](firmware/prj.conf) and [firmware/app.overlay](firmware/app.overlay) | Zephyr configuration and board settings |

## Validation

The original builder printed and fit-tested the final 3.7 mm socket keycap with the bottom lip removed. The previous three-button firmware paired and sent all three gesture types on a real Gen 2 Commander. The current four-button source is included. Four-slot operation, reconnection after vehicle sleep, and battery runtime remain to be verified on hardware. [Firmware verification notes](firmware/README.md#verification)

## Credits and AI disclosure

Thanks to **Beat-YT** for publishing the ESP32 virtual-button project that made this build possible. This project builds on that implementation and adapts the idea to multiple independently pairable identities on the XIAO nRF52840 Sense. Beat's original MIT copyright and permission notice are preserved here. [Upstream project](https://github.com/Beat-YT/s3xy-virtual-button) · [MIT notice](LICENSES/Beat-YT-MIT.txt)

This project was developed with **OpenAI Codex**. AI helped design and revise the CAD, develop the firmware and USB controls, and write the documentation. The builder defined the project, supplied hardware measurements, printed prototypes and tested the keycap fit.

This is an independent DIY project for use with the S3XY Commander.
