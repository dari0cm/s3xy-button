#include "button.h"

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(button, LOG_LEVEL_INF);

struct button {
	const struct device *port;
	gpio_pin_t pin;
	struct gpio_callback cb;
	struct k_work_delayable debounce_work;
	struct k_work_delayable gesture_work;
	bool pressed;
	bool pending_single;
	bool reset_sent;
	int64_t pressed_at;
	int index;
	button_cb_t cb_user;
};

static struct button buttons[ENH_BTN_COUNT] = {
	{ .port = DEVICE_DT_GET(DT_NODELABEL(gpio0)), .pin = 5 },
	{ .port = DEVICE_DT_GET(DT_NODELABEL(gpio1)), .pin = 11 },
	{ .port = DEVICE_DT_GET(DT_NODELABEL(gpio1)), .pin = 12 },
	{ .port = DEVICE_DT_GET(DT_NODELABEL(gpio1)), .pin = 13 },
};

static void gpio_isr(const struct device *port, struct gpio_callback *cb, uint32_t pins)
{
	struct button *button = CONTAINER_OF(cb, struct button, cb);

	k_work_reschedule(&button->debounce_work, K_MSEC(DEBOUNCE_MS));
}

static void gesture_expired(struct k_work *work)
{
	struct button *button = CONTAINER_OF(k_work_delayable_from_work(work),
					     struct button, gesture_work);

	if (button->pressed) {
		/* A release edge may still be waiting for debounce. */
		if (!button->reset_sent && k_uptime_get() - button->pressed_at >= RESET_HOLD_MS &&
		    gpio_pin_get(button->port, button->pin) > 0) {
			button->reset_sent = true;
			button->pending_single = false;
			button->cb_user(button->index, BUTTON_RESET);
		}
	} else if (button->pending_single) {
		button->pending_single = false;
		button->cb_user(button->index, CLICK_SINGLE);
	}
}

static void debounced_edge(struct k_work *work)
{
	struct button *button = CONTAINER_OF(k_work_delayable_from_work(work),
					     struct button, debounce_work);
	int active = gpio_pin_get(button->port, button->pin);

	if (active < 0 || (active != 0) == button->pressed) {
		return;
	}

	button->pressed = active != 0;
	if (button->pressed) {
		button->reset_sent = false;
		button->pressed_at = k_uptime_get();
		button->cb_user(button->index, BUTTON_DOWN);
		k_work_reschedule(&button->gesture_work, K_MSEC(RESET_HOLD_MS));
		return;
	}

	k_work_cancel_delayable(&button->gesture_work);
	if (button->reset_sent) {
		return;
	}
	/* Defer long actions so resetting never sends a Commander gesture. */
	int64_t held = k_uptime_get() - button->pressed_at;

	if (held >= LONG_PRESS_MS) {
		button->pending_single = false;
		button->cb_user(button->index, held >= RESET_HOLD_MS ? BUTTON_RESET : CLICK_LONG);
	} else if (button->pending_single) {
		button->pending_single = false;
		button->cb_user(button->index, CLICK_DOUBLE);
	} else {
		button->pending_single = true;
		k_work_reschedule(&button->gesture_work, K_MSEC(DOUBLE_CLICK_MS));
	}
}

int button_init_all(button_cb_t cb)
{
	for (int i = 0; i < ENH_BTN_COUNT; i++) {
		struct button *button = &buttons[i];
		int err;

		button->index = i;
		button->cb_user = cb;
		k_work_init_delayable(&button->debounce_work, debounced_edge);
		k_work_init_delayable(&button->gesture_work, gesture_expired);

		if (!device_is_ready(button->port)) {
			LOG_ERR("GPIO port for button %d unavailable", i + 1);
			return -ENODEV;
		}
		err = gpio_pin_configure(button->port, button->pin,
					 GPIO_INPUT | GPIO_PULL_UP | GPIO_ACTIVE_LOW);
		if (err) {
			return err;
		}
		gpio_init_callback(&button->cb, gpio_isr, BIT(button->pin));
		err = gpio_add_callback(button->port, &button->cb);
		if (err) {
			return err;
		}
		err = gpio_pin_interrupt_configure(button->port, button->pin, GPIO_INT_EDGE_BOTH);
		if (err) {
			return err;
		}
	}
	return 0;
}
