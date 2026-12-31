#include "enh_btn.h"
#include "app_config.h"

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/settings/settings.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>
#include <zephyr/logging/log.h>
#include <string.h>

LOG_MODULE_REGISTER(enh_btn, LOG_LEVEL_INF);

/* UUIDs, byte-for-byte identical to the real ENH_BTN device. */
#define BT_UUID_ENH_SERVICE_VAL \
	BT_UUID_128_ENCODE(0x00003d46, 0x87d2, 0x479e, 0x7e45, 0x8551415a6de1)
#define BT_UUID_ENH_NOTIFY_VAL \
	BT_UUID_128_ENCODE(0x00003d50, 0x87d2, 0x479e, 0x7e45, 0x8551415a6de1)
#define BT_UUID_ENH_ID_VAL \
	BT_UUID_128_ENCODE(0x00003d49, 0x87d2, 0x479e, 0x7e45, 0x8551415a6de1)

/* Attribute indices inside enh_svc (see the BT_GATT_SERVICE_DEFINE below). */
#define ATTR_NOTIFY_VAL 2
#define ATTR_ID_VAL     5

static uint8_t g_notify_val = 0x00;
static const uint8_t g_button_id[10] = {
	'S', 'A', 'B', 'R', 'I', 'N', 'A', 'S', 'N', 'S'
};

static const struct bt_gatt_attr *g_notify_attr;
static enh_btn_conn_cb_t g_conn_cb;
static void (*g_bond_cb)(void);

static uint8_t g_identity[ENH_BTN_COUNT];
static struct bt_le_ext_adv *g_adv[ENH_BTN_COUNT];
static enum enh_btn_adv_mode g_adv_interval[ENH_BTN_COUNT];

/* ------------------------------------------------------------------ */
/* GATT                                                                */
/* ------------------------------------------------------------------ */

static ssize_t read_notify(struct bt_conn *conn,
			   const struct bt_gatt_attr *attr,
			   void *buf, uint16_t len, uint16_t offset)
{
	return bt_gatt_attr_read(conn, attr, buf, len, offset,
				 &g_notify_val, sizeof(g_notify_val));
}

static ssize_t read_id(struct bt_conn *conn, const struct bt_gatt_attr *attr,
		       void *buf, uint16_t len, uint16_t offset)
{
	return bt_gatt_attr_read(conn, attr, buf, len, offset,
				 g_button_id, sizeof(g_button_id));
}

static ssize_t write_id(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			const void *buf, uint16_t len, uint16_t offset,
			uint8_t flags)
{
	const uint8_t *d = buf;

	if (offset > 0) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
	}
	if (!g_notify_attr) {
		return len;
	}

	if (len == 1 && d[0] == 0xB6) {
		/* Commander handshake -> firmware/version ack */
		const uint8_t r[] = { 0xC7, 0x00, 0x01 };

		bt_gatt_notify(conn, g_notify_attr, r, sizeof(r));
	} else if (len == 1 && d[0] == 0xA1) {
		struct bt_conn_info info;

		if (!bt_conn_get_info(conn, &info)) {
			bt_addr_le_t peer = *info.le.dst;

			bt_unpair(info.id, &peer);
		}
	} else if (len == 4 && d[0] == 0xA4) {
		/* rename (button tag assignment) */
		const uint8_t r[] = { 0xA4, 0x00, d[1], d[2] };

		bt_gatt_notify(conn, g_notify_attr, r, sizeof(r));
	}
	return len;
}

static void notify_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	LOG_INF("CCCD changed: 0x%04x", value);
}

BT_GATT_SERVICE_DEFINE(enh_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_DECLARE_128(BT_UUID_ENH_SERVICE_VAL)),
	BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(BT_UUID_ENH_NOTIFY_VAL),
		BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
		BT_GATT_PERM_READ_ENCRYPT, read_notify, NULL, &g_notify_val),
	BT_GATT_CCC(notify_ccc_changed,
		BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT),
	BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(BT_UUID_ENH_ID_VAL),
		BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
		BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT,
		read_id, write_id, (void *)g_button_id),
);

/* ------------------------------------------------------------------ */
/* Connection tracking                                                 */
/* ------------------------------------------------------------------ */

int enh_btn_index_of(const struct bt_conn *conn)
{
	struct bt_conn_info info;

	if (bt_conn_get_info(conn, &info) != 0) {
		return -1;
	}
	for (int i = 0; i < ENH_BTN_COUNT; i++) {
		if (info.id == g_identity[i]) {
			return i;
		}
	}
	return -1;
}

bool enh_btn_subscribed(struct bt_conn *conn)
{
	if (!g_notify_attr) {
		return false;
	}
	return bt_gatt_is_subscribed(conn, g_notify_attr, BT_GATT_CCC_NOTIFY);
}

static void security_changed(struct bt_conn *conn, bt_security_t level,
			     enum bt_security_err err)
{
	int id = enh_btn_index_of(conn);

	LOG_INF("id=%d security -> level %d (err %d)", id, level, err);
}

static void connected(struct bt_conn *conn, uint8_t err)
{
	int id = enh_btn_index_of(conn);

	if (err) {
		LOG_ERR("connection failed (0x%02x)", err);
		return;
	}
	LOG_INF("connected: id=%d", id);

	if (bt_conn_get_security(conn) < BT_SECURITY_L2) {
		bt_conn_set_security(conn, BT_SECURITY_L2);
	}
	if (g_conn_cb && id >= 0) {
		g_conn_cb(id, conn);
	}
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	int id = enh_btn_index_of(conn);

	LOG_INF("disconnected: id=%d reason=0x%02x", id, reason);

	if (g_conn_cb && id >= 0) {
		g_conn_cb(id, NULL);
	}
}

static struct bt_conn_cb g_conn_cb_struct = {
	.connected = connected,
	.disconnected = disconnected,
	.security_changed = security_changed,
};

static void pairing_complete(struct bt_conn *conn, bool bonded)
{
	if (bonded && g_bond_cb) {
		g_bond_cb();
	}
}

static void bond_deleted(uint8_t id, const bt_addr_le_t *peer)
{
	if (g_bond_cb) {
		g_bond_cb();
	}
}

static struct bt_conn_auth_info_cb g_auth_info_cb = {
	.pairing_complete = pairing_complete,
	.bond_deleted = bond_deleted,
};

void enh_btn_set_bond_cb(void (*cb)(void))
{
	g_bond_cb = cb;
}

/* ------------------------------------------------------------------ */
/* Identities + advertising                                            */
/* ------------------------------------------------------------------ */

static void found_bond(const struct bt_bond_info *info, void *user_data)
{
	*(bool *)user_data = true;
}

bool enh_btn_bonded(int index)
{
	bool bonded = false;

	bt_foreach_bond(g_identity[index], found_bond, &bonded);
	return bonded;
}

int enh_btn_unpair(int index)
{
	return bt_unpair(g_identity[index], NULL);
}

static const struct bt_data g_ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA_BYTES(BT_DATA_GAP_APPEARANCE, 0x00, 0x00),
	BT_DATA(BT_DATA_NAME_COMPLETE, "ENH_BTN", 7),
};

static const struct bt_data g_scan_response[] = {
	BT_DATA_BYTES(BT_DATA_UUID128_ALL, BT_UUID_ENH_SERVICE_VAL),
};

static struct bt_le_adv_param adv_params(int index, enum enh_btn_adv_mode mode)
{
	return (struct bt_le_adv_param) {
		.id = g_identity[index],
		.options = BT_LE_ADV_OPT_CONN | BT_LE_ADV_OPT_USE_IDENTITY,
		.interval_min = mode == ENH_BTN_ADV_FAST ? BT_GAP_ADV_FAST_INT_MIN_2 :
				BT_GAP_MS_TO_ADV_INTERVAL(SLOW_ADV_MS),
		.interval_max = mode == ENH_BTN_ADV_FAST ? BT_GAP_ADV_FAST_INT_MAX_2 :
				BT_GAP_MS_TO_ADV_INTERVAL(SLOW_ADV_MS),
	};
}

int enh_btn_set_advertising(int index, enum enh_btn_adv_mode mode)
{
	struct bt_le_ext_adv *adv = g_adv[index];
	int err;

	if (mode == ENH_BTN_ADV_OFF) {
		return bt_le_ext_adv_stop(adv);
	}
	if (g_adv_interval[index] != mode) {
		struct bt_le_adv_param param = adv_params(index, mode);

		err = bt_le_ext_adv_stop(adv);
		if (err) {
			return err;
		}
		err = bt_le_ext_adv_update_param(adv, &param);
		if (err) {
			return err;
		}
		g_adv_interval[index] = mode;
	}
	err = bt_le_ext_adv_start(adv, BT_LE_EXT_ADV_START_DEFAULT);

	return err == -EALREADY ? 0 : err;
}

static int create_advertisers(void)
{
	for (int i = 0; i < ENH_BTN_COUNT; i++) {
		struct bt_le_adv_param param = adv_params(i, ENH_BTN_ADV_FAST);
		int err;

		err = bt_le_ext_adv_create(&param, NULL, &g_adv[i]);
		if (err) {
			LOG_ERR("ext_adv_create(%d): %d", i, err);
			return err;
		}
		g_adv_interval[i] = ENH_BTN_ADV_FAST;
		err = bt_le_ext_adv_set_data(g_adv[i], g_ad, ARRAY_SIZE(g_ad),
					     g_scan_response, ARRAY_SIZE(g_scan_response));
		if (err) {
			LOG_ERR("ext_adv_set_data(%d): %d", i, err);
			return err;
		}
	}
	return 0;
}

/* ------------------------------------------------------------------ */
/* Gesture notifications                                               */
/* ------------------------------------------------------------------ */

static int send_bytes(struct bt_conn *conn, const uint8_t *d, size_t n)
{
	if (!conn || !g_notify_attr) {
		return -ENOTCONN;
	}
	if (!enh_btn_subscribed(conn)) {
		return -EAGAIN;
	}
	return bt_gatt_notify(conn, g_notify_attr, d, n);
}

int enh_btn_send_single(struct bt_conn *conn)
{
	static const uint8_t p1[] = { 0x01 };
	static const uint8_t p0[] = { 0x00 };
	static const uint8_t pc1[] = { 0xC1, 0x01 };
	int err;

	err = send_bytes(conn, p1, sizeof(p1));
	if (err) {
		return err;
	}
	k_msleep(5);
	err = send_bytes(conn, p0, sizeof(p0));
	if (err) {
		return err;
	}
	k_msleep(5);
	err = send_bytes(conn, pc1, sizeof(pc1));
	if (err) {
		return err;
	}
	k_msleep(5);
	return send_bytes(conn, p0, sizeof(p0));
}

int enh_btn_send_double(struct bt_conn *conn)
{
	static const uint8_t p[] = { 0xC1, 0x02 };

	return send_bytes(conn, p, sizeof(p));
}

int enh_btn_send_long(struct bt_conn *conn)
{
	static const uint8_t p[] = { 0xC3, 0x01 };

	return send_bytes(conn, p, sizeof(p));
}

void enh_btn_set_conn_cb(enh_btn_conn_cb_t cb)
{
	g_conn_cb = cb;
}

/* ------------------------------------------------------------------ */
/* Init                                                                */
/* ------------------------------------------------------------------ */

int enh_btn_init(void)
{
	bt_addr_le_t addresses[CONFIG_BT_ID_MAX];
	size_t count = ARRAY_SIZE(addresses);
	int err;

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("bt_enable: %d", err);
		return err;
	}

	if (IS_ENABLED(CONFIG_BT_SETTINGS)) {
		err = settings_load();
		if (err) {
			LOG_ERR("settings_load: %d", err);
			return err;
		}
	}

	g_notify_attr = &enh_svc.attrs[ATTR_NOTIFY_VAL];

	bt_id_get(addresses, &count);
	int button = 0;
	for (size_t id = 0; id < count && button < ENH_BTN_COUNT; id++) {
		if (bt_addr_le_cmp(&addresses[id], BT_ADDR_LE_ANY) != 0) {
			g_identity[button++] = id;
		}
	}

	while (button < ENH_BTN_COUNT) {
		int id = bt_id_create(NULL, NULL);
		if (id < 0) {
			LOG_ERR("bt_id_create(%d): %d", button, id);
			return id;
		}
		g_identity[button++] = id;
	}

	bt_conn_cb_register(&g_conn_cb_struct);
	err = bt_conn_auth_info_cb_register(&g_auth_info_cb);
	if (err) {
		return err;
	}
	return create_advertisers();
}
