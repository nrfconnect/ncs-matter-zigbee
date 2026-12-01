/*
 * Copyright (c) 2026 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

/** @file Touchlink for Matter + Zigbee (ZBOSS 5). */

#include <matter_zigbee_network_rejoin.h>
#include <matter_zigbee_touchlink.h>

#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include <zboss_api.h>
#include <zboss_api_bdb.h>
#include <zigbee/zigbee_app_utils.h>
#include <zigbee/zigbee_error_handler.h>
#if defined(CONFIG_ZIGBEE_TOUCHLINK_INITIATOR) || defined(CONFIG_ZIGBEE_TOUCHLINK_TARGET)
#include <zb_config.h>
#include <zboss_api_zcl.h>
#endif

LOG_MODULE_REGISTER(matter_zigbee_touchlink, CONFIG_MATTER_ZIGBEE_TOUCHLINK_LOG_LEVEL);

#if defined(CONFIG_ZIGBEE_TOUCHLINK_INITIATOR) || defined(CONFIG_ZIGBEE_TOUCHLINK_TARGET)

static zb_uint32_t zll_primary_channel_mask(void)
{
	/* BDB Touchlink primary channels (reflects ZB_ZLL_PRIMARY_CHANNELS). */
	static const zb_uint8_t channels[] = { 11, 15, 20, 25 };
	zb_uint32_t mask = 0U;

	for (size_t i = 0U; i < ARRAY_SIZE(channels); i++) {
		mask |= (zb_uint32_t)1U << channels[i];
	}
	return mask;
}

static zb_uint32_t configured_channel_mask(void)
{
#if defined(CONFIG_ZIGBEE_CHANNEL_SELECTION_MODE_SINGLE)
	return (zb_uint32_t)1U << CONFIG_ZIGBEE_CHANNEL;
#else
	return (zb_uint32_t)CONFIG_ZIGBEE_CHANNEL_MASK;
#endif
}

#endif

#if defined(CONFIG_ZIGBEE_TOUCHLINK_INITIATOR)

uint32_t matter_zigbee_touchlink_initiator_zll_primary_channel_mask(void)
{
	return zll_primary_channel_mask();
}

void matter_zigbee_touchlink_initiator_prepare_scan_channels(void)
{
	zb_uint32_t mask = zll_primary_channel_mask() | configured_channel_mask();

	zb_set_channel_mask(mask);
	zigbee_bdb_set_primary_channel_mask(mask);
}

#endif /* CONFIG_ZIGBEE_TOUCHLINK_INITIATOR */

#if defined(CONFIG_ZIGBEE_TOUCHLINK_TARGET)

extern void bdb_touchlink_target_start(zb_cb_param_t param);

enum matter_tl_target_state_e {
	MATTER_TL_TARGET_STATE_IDLE,
	MATTER_TL_TARGET_STATE_PENDING,
	MATTER_TL_TARGET_STATE_STARTED,
	MATTER_TL_TARGET_STATE_ON_NETWORK,
};

static enum matter_tl_target_state_e tl_target_state = MATTER_TL_TARGET_STATE_IDLE;

#define MATTER_TL_STEERING_TO_TARGET_DELAY_BI (ZB_TIME_ONE_SECOND * 2U)

static zb_bool_t bdb_start_steering_tracked(void)
{
	zb_bool_t started = bdb_start_top_level_commissioning(ZB_BDB_NETWORK_STEERING);

	if (started == ZB_TRUE) {
		zigbee_network_join_commissioning_set_active(true);
	}

	return started;
}

static void touchlink_target_request_network_steering(void)
{
	zb_set_bdb_commissioning_mode(ZB_BDB_NETWORK_STEERING);

	if (bdb_start_steering_tracked() != ZB_TRUE) {
		LOG_WRN("Network steering: commissioning start rejected");
	}
}

static bool touchlink_target_is_distributed_nwk_owner(void)
{
	zb_ext_pan_id_t ext_pan_id;
	uint8_t i;

	if (zb_get_network_role() != ZB_NWK_DEVICE_TYPE_ROUTER) {
		return false;
	}

	if (!zb_is_network_distributed()) {
		return false;
	}

	zb_get_extended_pan_id(ext_pan_id);
	for (i = 0; i < sizeof(ext_pan_id); i++) {
		if (ext_pan_id[i] != 0U) {
			return true;
		}
	}

	return false;
}

static void touchlink_target_relink_distributed_formation(void)
{
	if (!touchlink_target_is_distributed_nwk_owner()) {
		return;
	}

	zb_bdb_enable_distributed_network_formation();
	tl_target_state = MATTER_TL_TARGET_STATE_ON_NETWORK;
	LOG_INF("Touchlink: re-linked distributed formation after reboot join");
}

static bool touchlink_target_resume_distributed_nwk(void)
{
	if (!touchlink_target_is_distributed_nwk_owner()) {
		return false;
	}

	zb_bdb_enable_distributed_network_formation();
	zigbee_network_join_commissioning_set_active(true);

	if (bdb_start_top_level_commissioning(ZB_BDB_NETWORK_FORMATION_ONLY) != ZB_TRUE) {
		zigbee_network_join_commissioning_set_active(false);
		return false;
	}

	return true;
}

static void touchlink_target_set_idle(void)
{
	tl_target_state = MATTER_TL_TARGET_STATE_IDLE;
	zb_set_channel_mask(configured_channel_mask());
}

bool matter_zigbee_touchlink_target_owns_commissioning(void)
{
	return (tl_target_state == MATTER_TL_TARGET_STATE_PENDING) ||
	       (tl_target_state == MATTER_TL_TARGET_STATE_STARTED);
}

bool matter_zigbee_touchlink_distributed_hub_active(void)
{
	return ZB_JOINED() && touchlink_target_is_distributed_nwk_owner();
}

static bool touchlink_target_request(void)
{
	zb_ret_t zret;

	zb_set_channel_mask(configured_channel_mask() | zll_primary_channel_mask());
	zb_zdo_touchlink_set_rssi_threshold((zb_int8_t)-64);
	zb_set_bdb_commissioning_mode(ZB_BDB_TOUCHLINK_TARGET);

	zigbee_network_join_commissioning_set_active(true);
	zret = zb_buf_get_out_delayed(bdb_touchlink_target_start);
	if (zret != RET_OK) {
		zigbee_network_join_commissioning_set_active(false);
		LOG_WRN("Touchlink target: zb_buf_get_out_delayed failed (%d)", zret);
		return false;
	}

	return true;
}

static void touchlink_target_delayed_start(zb_cb_param_t unused)
{
	ZVUNUSED(unused);

	if (!touchlink_target_request()) {
		touchlink_target_set_idle();
		touchlink_target_request_network_steering();
	}
}

void matter_zigbee_touchlink_target_signal_handler(uint8_t bufid)
{
	zb_zdo_app_signal_type_t sig = zb_get_app_signal(bufid, NULL);
	zb_ret_t status = ZB_GET_APP_SIGNAL_STATUS(bufid);

	if (sig == ZB_BDB_SIGNAL_DEVICE_REBOOT && status == RET_OK && ZB_JOINED()) {
		touchlink_target_relink_distributed_formation();
	} else if (sig == ZB_BDB_SIGNAL_DEVICE_REBOOT && status != RET_OK && !ZB_JOINED() &&
		   tl_target_state == MATTER_TL_TARGET_STATE_IDLE) {
		if (touchlink_target_resume_distributed_nwk()) {
			tl_target_state = MATTER_TL_TARGET_STATE_STARTED;
		}
	}

	if ((sig == ZB_BDB_SIGNAL_STEERING || sig == ZB_BDB_SIGNAL_DEVICE_FIRST_START) && status != RET_OK &&
	    !ZB_JOINED() && tl_target_state == MATTER_TL_TARGET_STATE_IDLE) {
		zb_ret_t zr;

		if (touchlink_target_resume_distributed_nwk()) {
			tl_target_state = MATTER_TL_TARGET_STATE_STARTED;
		} else {
			zr = ZB_SCHEDULE_APP_ALARM_CANCEL(touchlink_target_delayed_start, ZB_ALARM_ANY_PARAM);
			ZVUNUSED(zr);
			zr = ZB_SCHEDULE_APP_ALARM(touchlink_target_delayed_start, 0,
						   MATTER_TL_STEERING_TO_TARGET_DELAY_BI);
			if (zr != RET_OK) {
				LOG_WRN("Touchlink: schedule delayed start failed (%d)", zr);
			} else {
				tl_target_state = MATTER_TL_TARGET_STATE_PENDING;
			}
		}
	}

	switch (sig) {
	case ZB_BDB_SIGNAL_TOUCHLINK_TARGET:
		LOG_INF("Touchlink target: stack reported status %d", status);
		if (status == RET_OK) {
			tl_target_state = MATTER_TL_TARGET_STATE_STARTED;
		} else {
			touchlink_target_set_idle();
			touchlink_target_request_network_steering();
		}
		break;

	case ZB_BDB_SIGNAL_TOUCHLINK_NWK:
		LOG_INF("Touchlink: network started/joined as target (status %d)", status);
		if (status == RET_OK) {
			zb_ret_t nvram_status;

			tl_target_state = MATTER_TL_TARGET_STATE_ON_NETWORK;
			zigbee_network_join_commissioning_set_active(false);
#if defined(CONFIG_MATTER_ZIGBEE_NETWORK_REJOIN)
			matter_zigbee_network_rejoin_stop();
#else
			zigbee_network_rejoin_abort();
#endif

			nvram_status = zb_nvram_write_dataset(ZB_NVRAM_COMMON_DATA);
			LOG_INF("Touchlink: persisted NWK security material to NVRAM (status: %d)", nvram_status);
		}
		break;

	case ZB_BDB_SIGNAL_FORMATION:
		if (zb_get_network_role() != ZB_NWK_DEVICE_TYPE_ROUTER || !zb_is_network_distributed()) {
			break;
		}

		if (status == RET_OK) {
			tl_target_state = MATTER_TL_TARGET_STATE_ON_NETWORK;
			zigbee_network_join_commissioning_set_active(false);
#if defined(CONFIG_MATTER_ZIGBEE_NETWORK_REJOIN)
			matter_zigbee_network_rejoin_stop();
#else
			zigbee_network_rejoin_abort();
#endif
		} else {
			touchlink_target_set_idle();
		}
		break;

	case ZB_BDB_SIGNAL_TOUCHLINK_TARGET_FINISHED:
		LOG_INF("Touchlink target window finished (status %d)", status);
		if (status == RET_OK) {
			if (tl_target_state == MATTER_TL_TARGET_STATE_ON_NETWORK) {
				LOG_INF("Touchlink: on network after target window");
			} else {
				LOG_INF("Touchlink: no pairing; idle (steering retries continue)");
				touchlink_target_set_idle();
			}
		} else {
			LOG_WRN("Touchlink target finished with error");
			touchlink_target_set_idle();
			touchlink_target_request_network_steering();
		}
		break;

	default:
		break;
	}
}

#endif /* CONFIG_ZIGBEE_TOUCHLINK_TARGET */
