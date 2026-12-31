# Build a four-button deck

## 1. Gather the parts

| Qty | Part |
| ---: | --- |
| 1 each | Printed chassis, curved dock and battery tray |
| 4 | Printed sculpted MX keycaps with the closed 3.7 mm cross socket |
| 4 | MX-style momentary switches. The builder tested the caps on Brown switches from a Royal Kludge RK96. |
| 1 | Seeed Studio XIAO nRF52840 Sense |
| 4 | M2 countersunk screws, approximately 3.9 mm overall, 3.4 mm head diameter and 2.2 mm of thread |
| As needed | Thin insulated hookup wire, USB-C data cable and adhesive suitable for the mounting surface |
| 1 for battery operation | Akyga AKY0384 (LP601730), the protected 3.7 V, 250 mAh single-cell LiPo installed in the prototype. Its nominal size is 30 × 17 × 6 mm. [Akyga specifications](https://b2b.akyga.com/en/eacuxxxaky-08774-aky0384.html) |

[Download the 3D models on Printables](https://www.printables.com/model/1992526-diy-4-button-deck-for-s3xy-commander-slide-off-car).

## 2. Print and dry-fit

1. Slice the chassis, dock and tray in ASA. The prototype used a **0.4 mm nozzle, 0.20 mm layers, four Arachne walls and 25% gyroid infill**. Use supports under the chassis and dock overhangs. The tray prototype used supports and a two-layer raft.
2. Print one keycap **dish up** with **0.16 mm layers**, four walls and support under the body. Remove support material and check that the cross socket is clear. Seat the cap on your actual switch and compare its full travel and return with the factory cap before printing the other three.
3. Clean the slide surfaces and test the cartridge on the dock before adding electronics. The deck should release after roughly 8 mm of slide. Dry-fit the curved dock to the intended surface.

## 3. Program and wire the XIAO

1. Keep the battery disconnected and power the XIAO over USB. Build and install the firmware for the **Sense** board, then confirm that it appears as a USB serial device. [Build and flash steps](../firmware/README.md#build-and-flash)
2. Disconnect USB before soldering. Connect each switch between its XIAO pin and **GND**. The firmware enables the pull-ups and treats a closed switch as a press.

   | Button | XIAO pin | nRF52840 pin | Other switch terminal |
   | ---: | --- | --- | --- |
   | 1 | D5 | P0.05 | GND |
   | 2 | D6 | P1.11 | GND |
   | 3 | D7 | P1.12 | GND |
   | 4 | D8 | P1.13 | GND |

3. Reconnect USB. Open the [browser controls](../virtual_buttons.html) in desktop Chrome or Edge, or run the [Python controls](../virtual_buttons.py). Select the XIAO's serial port. A working connection reports `S3XY BENCH 1`. [Desktop control instructions](../firmware/README.md#desktop-controls)

## 4. Pair and test on the bench

1. Select **Pair** for slot 1 in the USB controls, or press its unpaired physical switch. In the S3XY app, open **Add S3XY Button**. Pair the selected slot with your Commander and give it a recognizable name.
2. Repeat one slot at a time for slots 2 through 4. Assign a gesture to each slot and verify it using both the USB controls and the wired switch. Check single taps, double taps and holds.
3. Power-cycle the board and confirm all slots reconnect. Check wireless operation at the intended mounting location before applying adhesive.

## 5. Assemble the deck

1. Seat the switches in the chassis. Position the XIAO with USB-C facing the front opening and make sure your cable plug clears the fascia.
2. Dry-fit the battery, connector and leads in the tray without compressing the pouch. The cylindrical battery in earlier CAD is a packaging placeholder. Check the cell's allowed charge voltage, current and temperature range against the charger on your board revision and follow the documented battery pad polarity. [Seeed XIAO nRF52840 Sense datasheet and hardware guide](https://wiki.seeedstudio.com/XIAO_BLE/)
3. Route wires away from the slide rails and switch pins. Install the tray with four short countersunk M2 screws. Fit the keycaps and check that every switch travels fully and springs back with the tray installed.
4. Dry-fit the dock on the car with enough end clearance for the slide-off motion. Attach the dock only after the fit and wireless tests pass. Slide the cartridge back into its operating position.

![CAD view of the removable cartridge separated from the curved dock](images/deck-cartridge.png)
