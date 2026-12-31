#include <stdio.h>
#include <hal/nrf_gpio.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

#include "enh_btn.h"
#include "button.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

#define XIAO_CHARGE_CURRENT_SELECT_PIN 13
#define SERIAL_COMMAND_SIZE 48
#define ADV_RETRY_MS 1000

static const struct device *const bench_uart = DEVICE_DT_GET(DT_NODELABEL(board_cdc_acm_uart));
static struct bt_conn *connections[ENH_BTN_COUNT];
static int pairing_slot = -1;
static int64_t pairing_until;
static int64_t fast_reconnect_until[ENH_BTN_COUNT];
static atomic_t disconnected_slots;
static atomic_t serial_queue_full;
K_MUTEX_DEFINE(connection_lock);
K_SEM_DEFINE(main_event, 0, 1);

struct gesture {
	int index;
	click_type_t type;
};

K_MSGQ_DEFINE(physical_gestures, sizeof(struct gesture), 8, 4);
K_MSGQ_DEFINE(serial_commands, SERIAL_COMMAND_SIZE, 4, 1);

static void wake_main(void)
{
	k_sem_give(&main_event);
}

static void on_connection(int index, struct bt_conn *conn)
{
	k_mutex_lock(&connection_lock, K_FOREVER);
	if (connections[index]) {
		bt_conn_unref(connections[index]);
	}
	connections[index] = conn ? bt_conn_ref(conn) : NULL;
	k_mutex_unlock(&connection_lock);
	if (!conn) {
		atomic_set_bit(&disconnected_slots, index);
	}
	wake_main();
}

static struct bt_conn *get_connection(int index)
{
	k_mutex_lock(&connection_lock, K_FOREVER);
	struct bt_conn *conn = connections[index] ? bt_conn_ref(connections[index]) : NULL;
	k_mutex_unlock(&connection_lock);
	return conn;
}

static bool connection_ready(struct bt_conn *conn)
{
	return bt_conn_get_security(conn) >= BT_SECURITY_L2 && enh_btn_subscribed(conn);
}

static int send_gesture(int index, click_type_t type)
{
	int (*const send[])(struct bt_conn *) = {
		[CLICK_SINGLE] = enh_btn_send_single,
		[CLICK_DOUBLE] = enh_btn_send_double,
		[CLICK_LONG] = enh_btn_send_long,
	};
	struct bt_conn *conn = get_connection(index);
	int err = -EAGAIN;

	if (!conn) {
		return -ENOTCONN;
	}
	if (connection_ready(conn)) {
		err = send[type](conn);
	}
	bt_conn_unref(conn);
	return err;
}

static void on_physical_gesture(int index, click_type_t type)
{
	const struct gesture gesture = { .index = index, .type = type };

	k_msgq_put(&physical_gestures, &gesture, K_NO_WAIT);
	wake_main();
}

static void start_pairing(int index)
{
	pairing_slot = index;
	pairing_until = k_uptime_get() + PAIRING_WINDOW_MS;
}

static void handle_physical(int index, click_type_t type)
{
	static bool pairing_press[ENH_BTN_COUNT];

	if (type == BUTTON_DOWN) {
		pairing_press[index] = !enh_btn_bonded(index);
		if (pairing_press[index]) {
			start_pairing(index);
		}
		return;
	}
	if (type == BUTTON_RESET) {
		/* Don't erase a bond made during this very first press. */
		if (!pairing_press[index]) {
			int err = enh_btn_unpair(index);

			if (err) {
				LOG_ERR("Button %d reset failed: %d", index + 1, err);
				return;
			}
		}
		if (!enh_btn_bonded(index)) {
			start_pairing(index);
		}
		return;
	}
	if (!pairing_press[index] && send_gesture(index, type) == -ENOTCONN) {
		fast_reconnect_until[index] = k_uptime_get() + FAST_RECONNECT_MS;
	}
}

static int refresh_advertising(int64_t *next_check)
{
	enum enh_btn_adv_mode modes[ENH_BTN_COUNT];
	int64_t now = k_uptime_get();

	*next_check = INT64_MAX;
	if (pairing_slot >= 0) {
		if (now >= pairing_until || enh_btn_bonded(pairing_slot)) {
			pairing_slot = -1;
		} else {
			*next_check = pairing_until;
		}
	}

	for (int i = 0; i < ENH_BTN_COUNT; i++) {
		struct bt_conn *conn = get_connection(i);

		if (atomic_test_and_clear_bit(&disconnected_slots, i)) {
			fast_reconnect_until[i] = now + FAST_RECONNECT_MS;
		}
		modes[i] = ENH_BTN_ADV_OFF;
		if (conn) {
			bt_conn_unref(conn);
		} else if (i == pairing_slot) {
			modes[i] = ENH_BTN_ADV_FAST;
		} else if (enh_btn_bonded(i)) {
			modes[i] = ENH_BTN_ADV_SLOW;
			if (now < fast_reconnect_until[i]) {
				modes[i] = ENH_BTN_ADV_FAST;
				*next_check = MIN(*next_check, fast_reconnect_until[i]);
			}
		}
		/* Stop unused sets before starting another pairing slot. */
		if (modes[i] == ENH_BTN_ADV_OFF) {
			int err = enh_btn_set_advertising(i, ENH_BTN_ADV_OFF);

			if (err) {
				*next_check = MIN(*next_check, now + ADV_RETRY_MS);
				return err;
			}
		}
	}

	int pair_error = 0;
	for (int i = 0; i < ENH_BTN_COUNT; i++) {
		if (modes[i] == ENH_BTN_ADV_OFF) {
			continue;
		}
		int err = enh_btn_set_advertising(i, modes[i]);

		if (err) {
			*next_check = MIN(*next_check, now + ADV_RETRY_MS);
		}
		if (i == pairing_slot) {
			pair_error = err;
		}
	}
	return pair_error;
}

static void reply(const char *line)
{
	while (*line) {
		uart_poll_out(bench_uart, *line++);
	}
	uart_poll_out(bench_uart, '\n');
}

static void report_status(void)
{
	for (int i = 0; i < ENH_BTN_COUNT; i++) {
		struct bt_conn *conn = get_connection(i);
		const char *state;
		char line[40];

		if (conn) {
			state = connection_ready(conn) ? "ready" : "connecting";
			bt_conn_unref(conn);
		} else if (enh_btn_bonded(i)) {
			state = "reconnecting";
		} else {
			state = i == pairing_slot ? "pairing" : "unpaired";
		}
		snprintf(line, sizeof(line), "STATE %d %s", i + 1, state);
		reply(line);
	}
}

static void handle_command(const char *command, int bt_err)
{
	char line[48];
	size_t length = strlen(command);

	if (!strcmp(command, "HELLO")) {
		reply("S3XY BENCH 1");
		if (!bt_err) {
			reply("CAPS UNPAIR");
		}
	} else if (!strcmp(command, "CHARGE")) {
		const uint32_t pin = XIAO_CHARGE_CURRENT_SELECT_PIN;

		/* Read HICHG back from hardware. This is not a current measurement. */
		if (nrf_gpio_pin_dir_get(pin) == NRF_GPIO_PIN_DIR_INPUT &&
		    nrf_gpio_pin_pull_get(pin) == NRF_GPIO_PIN_NOPULL) {
			reply("OK CHARGE 50mA nominal");
		} else {
			reply("ERR unexpected HICHG configuration");
		}
	} else if (bt_err) {
		snprintf(line, sizeof(line), "ERR Bluetooth initialization failed (%d)", bt_err);
		reply(line);
	} else if (!length) {
		reply("ERR invalid or oversized command");
	} else if (!strcmp(command, "STATUS")) {
		report_status();
	} else if (length == 6 && !strncmp(command, "PAIR ", 5) &&
		   command[5] >= '1' && command[5] <= '0' + ENH_BTN_COUNT) {
		int index = command[5] - '0';

		if (enh_btn_bonded(index - 1)) {
			reply("ERR already paired");
			return;
		}
		start_pairing(index - 1);
		int64_t next_check;
		int err = refresh_advertising(&next_check);

		if (!err) {
			snprintf(line, sizeof(line), "OK PAIR %d", index);
		} else {
			pairing_slot = -1;
			snprintf(line, sizeof(line), "ERR advertising failed (%d)", err);
		}
		reply(line);
		report_status();
	} else if (length == 8 && !strncmp(command, "UNPAIR ", 7) &&
		   command[7] >= '1' && command[7] <= '0' + ENH_BTN_COUNT) {
		int index = command[7] - '1';

		if (pairing_slot == index) {
			pairing_slot = -1;
		}
		int err = enh_btn_unpair(index);

		if (err) {
			snprintf(line, sizeof(line), "ERR unpair failed (%d)", err);
		} else {
			snprintf(line, sizeof(line), "OK UNPAIR %d", index + 1);
		}
		reply(line);
	} else if (length == 9 && !strncmp(command, "PRESS ", 6) &&
		   command[6] >= '1' && command[6] <= '0' + ENH_BTN_COUNT &&
		   command[7] == ' ' && command[8] >= '1' && command[8] <= '3') {
		int index = command[6] - '0';
		int type = command[8] - '0';
		int err = send_gesture(index - 1, type);
		if (!err) {
			snprintf(line, sizeof(line), "OK PRESS %d %d", index, type);
		} else if (err == -ENOTCONN || err == -EAGAIN) {
			snprintf(line, sizeof(line), "ERR Button %d is not ready", index);
		} else {
			snprintf(line, sizeof(line), "ERR Button %d send failed (%d)", index, err);
		}
		reply(line);
	} else {
		reply("ERR unknown command");
	}
}

static void receive_serial(const struct device *dev, void *user_data)
{
	static char command[SERIAL_COMMAND_SIZE];
	static size_t length;
	static bool invalid;
	uint8_t bytes[64];

	ARG_UNUSED(user_data);
	while (uart_irq_update(dev) && uart_irq_rx_ready(dev)) {
		int count = uart_fifo_read(dev, bytes, sizeof(bytes));

		if (count <= 0) {
			break;
		}
		for (int i = 0; i < count; i++) {
			uint8_t byte = bytes[i];

			if (byte == '\n') {
				if (length || invalid) {
					command[invalid ? 0 : length] = '\0';
					if (k_msgq_put(&serial_commands, command, K_NO_WAIT)) {
						atomic_set(&serial_queue_full, 1);
					}
					wake_main();
				}
				length = 0;
				invalid = false;
			} else if (byte != '\r') {
				if (length == sizeof(command) - 1 || byte < ' ' || byte > '~') {
					invalid = true;
				} else {
					command[length++] = byte;
				}
			}
		}
	}
}

int main(void)
{
	const struct device *const gpio0 = DEVICE_DT_GET(DT_NODELABEL(gpio0));

	/* AKY0384 standard charge is 0.2C (50 mA). XIAO selects it with P0.13 as an input without pulls. */
	if (!device_is_ready(gpio0)) {
		LOG_ERR("GPIO port for charge current selection unavailable");
	} else {
		int err = gpio_pin_configure(gpio0, XIAO_CHARGE_CURRENT_SELECT_PIN,
					     GPIO_INPUT);

		if (err) {
			LOG_ERR("50 mA charge current selection failed: %d", err);
		}
	}

	if (!device_is_ready(bench_uart)) {
		LOG_ERR("USB command port unavailable");
		return 0;
	}

	enh_btn_set_conn_cb(on_connection);
	enh_btn_set_bond_cb(wake_main);
	int bt_err = enh_btn_init();
	if (bt_err) {
		LOG_ERR("Bluetooth init failed: %d", bt_err);
	}
	int gpio_err = button_init_all(on_physical_gesture);
	if (gpio_err) {
		LOG_ERR("GPIO init failed: %d", gpio_err);
	}
	int uart_err = uart_irq_callback_user_data_set(bench_uart, receive_serial, NULL);

	if (uart_err) {
		LOG_ERR("USB receive initialization failed: %d", uart_err);
	} else {
		uart_irq_rx_enable(bench_uart);
	}

	for (int i = 0; i < ENH_BTN_COUNT; i++) {
		fast_reconnect_until[i] = k_uptime_get() + FAST_RECONNECT_MS;
	}

	while (true) {
		char command[SERIAL_COMMAND_SIZE];
		struct gesture gesture;
		int64_t next_check = INT64_MAX;

		if (atomic_cas(&serial_queue_full, 1, 0)) {
			reply("ERR serial queue full");
		}
		if (k_msgq_get(&serial_commands, command, K_NO_WAIT) == 0) {
			handle_command(command, bt_err);
		}
		if (k_msgq_get(&physical_gestures, &gesture, K_NO_WAIT) == 0 && !bt_err) {
			handle_physical(gesture.index, gesture.type);
		}
		if (!bt_err) {
			refresh_advertising(&next_check);
		}
		if (!k_msgq_num_used_get(&serial_commands) &&
		    !k_msgq_num_used_get(&physical_gestures)) {
			k_sem_take(&main_event, next_check == INT64_MAX ? K_FOREVER :
				   K_MSEC(MAX(0, next_check - k_uptime_get())));
		}
	}
}
