#pragma once

/*
 * Shared configuration for the multi-button S3XY emulator.
 */

/* Number of emulated S3XY buttons. One button == one BLE identity. */
#define ENH_BTN_COUNT 4

#define FAST_RECONNECT_MS  15000
#define PAIRING_WINDOW_MS 120000
#define SLOW_ADV_MS         5000

/* Gesture timing (ms). */
#define DEBOUNCE_MS      30
#define RESET_HOLD_MS    15000
#define LONG_PRESS_MS    1000
#define DOUBLE_CLICK_MS  600

/* Button wiring: active-low momentary switches to GND, internal pull-up.
 *
 * Default mapping (Seeed XIAO nRF52840):
 *   button 1 -> P0.05  (D5)
 *   button 2 -> P1.11  (D6)
 *   button 3 -> P1.12  (D7)
 *   button 4 -> P1.13  (D8)
 *
 * The pins are declared in src/button.c.
 */
