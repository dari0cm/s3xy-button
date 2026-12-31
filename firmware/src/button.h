#pragma once

#include <stdint.h>
#include "app_config.h"

typedef enum {
	CLICK_NONE = 0,
	CLICK_SINGLE = 1,
	CLICK_DOUBLE = 2,
	CLICK_LONG = 3,
	BUTTON_DOWN,
	BUTTON_RESET,
} click_type_t;

typedef void (*button_cb_t)(int index, click_type_t type);

/* Initialise all buttons (GPIO + debounce/gesture FSM). Registers `cb`,
 * which is called from a work-queue context on press and gesture completion. */
int button_init_all(button_cb_t cb);
