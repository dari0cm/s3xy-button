#pragma once

#include <zephyr/bluetooth/conn.h>
#include <stdint.h>
#include <stdbool.h>

/*
 * ENH_BTN (Enhauto S3XY Button) GATT peripheral emulation.
 *
 * A single GATT database (one service, notify + ID characteristics) is shared
 * by all connections; the Commander distinguishes individual buttons by the
 * BLE identity (address + bond) each connection uses, exactly like real
 * buttons. One process-wide GATT DB + N identities == N buttons.
 */

/* Called on connect (conn != NULL) and disconnect (conn == NULL). */
typedef void (*enh_btn_conn_cb_t)(int index, struct bt_conn *conn);

/* Bring up Bluetooth, load bonds and create the advertising sets. */
int enh_btn_init(void);

enum enh_btn_adv_mode {
	ENH_BTN_ADV_OFF,
	ENH_BTN_ADV_SLOW,
	ENH_BTN_ADV_FAST,
};

/* Start, stop or change the interval of a legacy advertiser. */
int enh_btn_set_advertising(int index, enum enh_btn_adv_mode mode);

/* Request an advertising refresh when the set of saved bonds changes. */
void enh_btn_set_bond_cb(void (*cb)(void));

/* Check whether this identity has a saved bond. */
bool enh_btn_bonded(int index);

/* Forget saved bonds for this identity and disconnect the bonded peer. */
int enh_btn_unpair(int index);

/* Map a connection to its button index, or -1. */
int enh_btn_index_of(const struct bt_conn *conn);

/* True if this connection has enabled notifications on the notify char. */
bool enh_btn_subscribed(struct bt_conn *conn);

/* Gesture notifications (byte sequences from captured ENH_BTN traffic). */
int enh_btn_send_single(struct bt_conn *conn);
int enh_btn_send_double(struct bt_conn *conn);
int enh_btn_send_long(struct bt_conn *conn);

void enh_btn_set_conn_cb(enh_btn_conn_cb_t cb);
