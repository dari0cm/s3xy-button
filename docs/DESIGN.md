# Four-button firmware design

The deck uses a Seeed Studio XIAO nRF52840 Sense running Zephyr. The controller presents four independent Bluetooth Low Energy identities, so the Gen 2 Commander can pair each button separately and assign its own actions.

## From switch to action

1. A momentary switch pulls its input to ground. The firmware debounces the transition and classifies single taps, double taps and holds. Each switch has its own gesture state.
2. The gesture is mapped to the corresponding Bluetooth identity. The browser and Python bench controls send test gestures to the same dispatcher over USB serial.
3. Zephyr serves a shared GATT database. Each slot manages its own identity, advertisement, connection and bond. The dispatcher sends the gesture to the connection for the selected slot once the connection is ready.

| Responsibility | Source |
| --- | --- |
| Input wiring, debounce and gesture detection | [`button.c`](../firmware/src/button.c) |
| Slot state and dispatch from GPIO or USB | [`main.c`](../firmware/src/main.c) |
| Bluetooth identities, advertising and notifications | [`enh_btn.c`](../firmware/src/enh_btn.c) |
| Button count and time intervals | [`app_config.h`](../firmware/src/app_config.h) |

## Pairing and reconnection

Select one slot in the USB bench controls or press its unpaired switch. The slot advertises for pairing for up to two minutes while the Commander discovers it through **Add S3XY Button**. Bonds are stored in the XIAO's persistent settings. The firmware loads its saved Bluetooth identities and bonds at startup.

The CPU idles between Bluetooth, USB and GPIO events. A bonded slot advertises quickly during the first 15 seconds after startup, disconnect, or a physical gesture while disconnected. After that it advertises on a five-second interval until it reconnects. Gestures are delivered when the Commander connection is ready.

## Validation

The previous three-identity firmware was verified on a real Gen 2 Commander for pairing and single, double and long presses. The source in this repository is configured for four identities. Pairing all four and verifying reconnection after vehicle sleep are still hardware validation items. Battery-side current measurements support a [preliminary runtime estimate](../firmware/README.md#battery-runtime-estimate). A longer test will establish real runtime and whether further power tuning is worthwhile.

Use the [firmware guide](../firmware/README.md) for the build target, USB commands and test procedure, and the [deck build guide](BUILD.md) for printing, wiring and assembly.
