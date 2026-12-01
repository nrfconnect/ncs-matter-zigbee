/*
 * Copyright (c) 2026 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

/** @file
 *
 * Network rejoin / backoff steering
 * This file reflects the same behavior as zigbee_app_utils.c in ncs-zigbee.
 */

#include <matter_zigbee_network_rejoin.h>
#include <matter_zigbee_touchlink.h>

#include <stdbool.h>

#include <zephyr/logging/log.h>

#include <zboss_api.h>
#include <zboss_api_bdb.h>
#include <zigbee/zigbee_app_utils.h>
#include <zigbee/zigbee_error_handler.h>

/* Maximum interval between join/rejoin attempts. */
#define REJOIN_INTERVAL_MAX_S (15 * 60)

/* Rejoin interval after which the device performs Trust Center Rejoin. */
#define TC_REJOIN_INTERVAL_THRESHOLD_S (2 * 60)

/* Timeout for network steering (safe guard if steering is stuck) */
#define NETWORK_STEERING_TIMEOUT_S (10 * 60)

/* Timeout for TC rejoin (safe guard if TC rejoin is stuck) */
#define TC_REJOIN_TIMEOUT_S NETWORK_STEERING_TIMEOUT_S

LOG_MODULE_REGISTER(matter_zigbee_network_rejoin, CONFIG_MATTER_ZIGBEE_NETWORK_REJOIN_LOG_LEVEL);

static bool stack_initialised;
static bool is_rejoin_procedure_started;
static bool is_rejoin_stop_requested;
static bool is_rejoin_in_progress;
static uint8_t rejoin_attempt_cnt;
#if defined(CONFIG_ZIGBEE_ROLE_END_DEVICE)
static volatile bool wait_for_user_input;
static volatile bool is_rejoin_start_scheduled;
#endif

static void rejoin_the_network(zb_cb_param_t param);
static void start_network_rejoin(bool force);
static void stop_network_rejoin(zb_cb_param_t param);
static void network_steering_timeout(zb_cb_param_t param);
static void tc_rejoin_timeout(zb_cb_param_t param);
static void start_tc_rejoin(zb_cb_param_t param);
static void rejoin_attempt_finished(void);

static zb_bool_t bdb_start_steering_tracked(void)
{
	zb_bool_t started = bdb_start_top_level_commissioning(ZB_BDB_NETWORK_STEERING);

	if (started == ZB_TRUE) {
		zigbee_network_join_commissioning_set_active(true);
	}

	return started;
}

static void network_steering_timeout(zb_cb_param_t param)
{
	if (param == ZB_UNDEFINED_BUFFER) {
		zb_buf_get_out_delayed(network_steering_timeout);
	} else {
		LOG_ERR("network_steering_timeout() is called, cancel steering");
		bdb_cancel_joining(param);
	}
}

static void start_network_steering(zb_cb_param_t param)
{
	zb_bool_t ret;

	ZVUNUSED(param);
	ret = bdb_start_steering_tracked();
	if (ret) {
		ZB_SCHEDULE_APP_ALARM(network_steering_timeout, ZB_UNDEFINED_BUFFER,
				      ZB_MILLISECONDS_TO_BEACON_INTERVAL(NETWORK_STEERING_TIMEOUT_S * 1000));
	} else {
		LOG_WRN("Couldn't start bdb_start_top_level_commissioning(), one is already in progress?");
	}
}

static void tc_rejoin_timeout(zb_cb_param_t param)
{
	ZVUNUSED(param);
	LOG_ERR("tc_rejoin_timeout() is called, consider attempt finished, try again");
	rejoin_attempt_finished();
	rejoin_the_network(0);
}

static void start_tc_rejoin(zb_cb_param_t param)
{
	zb_bdb_initiate_tc_rejoin(param);
	ZB_SCHEDULE_APP_ALARM(tc_rejoin_timeout, ZB_UNDEFINED_BUFFER,
			      ZB_MILLISECONDS_TO_BEACON_INTERVAL(TC_REJOIN_TIMEOUT_S * 1000));
}

static void rejoin_the_network(zb_cb_param_t param)
{
	ZVUNUSED(param);

	if (stack_initialised && is_rejoin_procedure_started) {
		if (is_rejoin_stop_requested) {
			is_rejoin_procedure_started = false;
			is_rejoin_stop_requested = false;

#if defined(CONFIG_ZIGBEE_ROLE_END_DEVICE)
			LOG_INF("Network rejoin procedure stopped as %sscheduled.",
				(wait_for_user_input) ? "" : "NOT ");
#else
			LOG_INF("Network rejoin procedure stopped.");
#endif
		} else if (!is_rejoin_in_progress && !matter_zigbee_touchlink_target_owns_commissioning()) {
			zb_time_t timeout_s;
			zb_ret_t zb_err_code;
			zb_callback_t alarm_cb = start_network_steering;
			zb_uint8_t alarm_cb_param = ZB_FALSE;

			if ((1 << rejoin_attempt_cnt) > REJOIN_INTERVAL_MAX_S) {
				timeout_s = REJOIN_INTERVAL_MAX_S;
			} else {
				timeout_s = (1 << rejoin_attempt_cnt);
				rejoin_attempt_cnt++;
			}

			if (IS_ENABLED(CONFIG_ZIGBEE_TC_REJOIN_ENABLED)) {
				if ((timeout_s > TC_REJOIN_INTERVAL_THRESHOLD_S) && !zb_bdb_is_factory_new()) {
					zigbee_network_join_commissioning_set_active(true);
					alarm_cb = start_tc_rejoin;
					alarm_cb_param = ZB_UNDEFINED_BUFFER;
				}
			}

			ZB_SCHEDULE_APP_ALARM_CANCEL(alarm_cb, alarm_cb_param);
			zb_err_code = ZB_SCHEDULE_APP_ALARM(alarm_cb, alarm_cb_param,
							    ZB_MILLISECONDS_TO_BEACON_INTERVAL(timeout_s * 1000));

			if (zb_err_code != RET_OK) {
				LOG_ERR("Failed to schedule network rejoin alarm (%d)", zb_err_code);
				return;
			}
			is_rejoin_in_progress = true;
		}
	}
}

static void rejoin_attempt_finished(void)
{
	LOG_INF("rejoin attempt #%u finished", rejoin_attempt_cnt);
	ZB_SCHEDULE_APP_ALARM_CANCEL(network_steering_timeout, ZB_ALARM_ANY_PARAM);
	ZB_SCHEDULE_APP_ALARM_CANCEL(tc_rejoin_timeout, ZB_ALARM_ANY_PARAM);
	is_rejoin_in_progress = false;
}

static void matter_network_rejoin_abort_local(void)
{
	ZB_SCHEDULE_APP_ALARM_CANCEL(network_steering_timeout, ZB_ALARM_ANY_PARAM);
	ZB_SCHEDULE_APP_ALARM_CANCEL(tc_rejoin_timeout, ZB_ALARM_ANY_PARAM);
	ZB_SCHEDULE_APP_ALARM_CANCEL(start_network_steering, ZB_ALARM_ANY_PARAM);
	ZB_SCHEDULE_APP_ALARM_CANCEL(start_tc_rejoin, ZB_ALARM_ANY_PARAM);
	ZB_SCHEDULE_APP_ALARM_CANCEL(rejoin_the_network, ZB_ALARM_ANY_PARAM);

#if defined(CONFIG_ZIGBEE_ROLE_END_DEVICE)
	wait_for_user_input = false;
	is_rejoin_start_scheduled = false;
#endif

	is_rejoin_stop_requested = false;
	is_rejoin_in_progress = false;
	is_rejoin_procedure_started = false;
	rejoin_attempt_cnt = 0;
	zigbee_network_join_commissioning_set_active(false);
}

static void stop_network_rejoin(zb_cb_param_t param)
{
	zb_bool_t was_scheduled = (zb_bool_t)param;
	zb_ret_t zb_err_code;

#if defined(CONFIG_ZIGBEE_ROLE_END_DEVICE)
	wait_for_user_input = was_scheduled;
#else
	ZVUNUSED(was_scheduled);
#endif

	if (is_rejoin_procedure_started) {
		zb_err_code = ZB_SCHEDULE_APP_ALARM_CANCEL(start_network_steering, ZB_ALARM_ANY_PARAM);
		if (zb_err_code == RET_NOT_FOUND) {
			zb_err_code = ZB_SCHEDULE_APP_ALARM_CANCEL(start_tc_rejoin, ZB_ALARM_ANY_PARAM);
		}
		if (zb_err_code == RET_OK) {
			zigbee_network_join_commissioning_set_active(false);
			is_rejoin_procedure_started = false;
			is_rejoin_stop_requested = false;
			is_rejoin_in_progress = false;
#if defined(CONFIG_ZIGBEE_ROLE_END_DEVICE)
			LOG_INF("Network rejoin procedure stopped as %sscheduled.",
				(wait_for_user_input) ? "" : "not ");
#else
			LOG_INF("Network rejoin procedure stopped.");
#endif
		} else {
			is_rejoin_stop_requested = true;
		}
	}

	if (IS_ENABLED(CONFIG_ZIGBEE_ROLE_END_DEVICE)) {
		zb_err_code = ZB_SCHEDULE_APP_ALARM_CANCEL(stop_network_rejoin, ZB_ALARM_ANY_PARAM);
		if (zb_err_code != RET_NOT_FOUND) {
			ZB_ERROR_CHECK(zb_err_code);
		}
	}
}

static void start_network_rejoin(bool force)
{
#if defined(CONFIG_ZIGBEE_ROLE_END_DEVICE)
	if ((force || !ZB_JOINED()) && stack_initialised && (force || !wait_for_user_input)) {
#else
	if ((force || !ZB_JOINED()) && stack_initialised) {
#endif
		if (!is_rejoin_procedure_started) {
			is_rejoin_procedure_started = true;
			is_rejoin_stop_requested = false;
			rejoin_attempt_cnt = 0;

#if defined(CONFIG_ZIGBEE_ROLE_END_DEVICE)
			wait_for_user_input = false;
			is_rejoin_start_scheduled = false;

			zb_ret_t zb_err_code = ZB_SCHEDULE_APP_ALARM(
				stop_network_rejoin, ZB_TRUE,
				ZB_MILLISECONDS_TO_BEACON_INTERVAL(CONFIG_ZIGBEE_DEV_REJOIN_TIMEOUT_MS));

			if (zb_err_code != RET_OK) {
				LOG_ERR("Failed to schedule network rejoin stop alarm (%d)", zb_err_code);
				is_rejoin_procedure_started = false;
				return;
			}
#endif

			LOG_INF("Started network rejoin procedure.");
		}
	}
}

void matter_zigbee_rejoin_attempt_finished(void)
{
	rejoin_attempt_finished();
	zigbee_network_rejoin_abort();
}

void matter_zigbee_start_network_rejoin(bool force)
{
	stack_initialised = true;
	zigbee_network_rejoin_abort();
	matter_network_rejoin_abort_local();
	start_network_rejoin(force);
}

void matter_zigbee_network_rejoin_stop(void)
{
	stop_network_rejoin((zb_cb_param_t)ZB_FALSE);
	zigbee_network_rejoin_abort();
}

void matter_zigbee_network_rejoin_on_signal(uint8_t bufid)
{
	zb_zdo_app_signal_hdr_t *sig_hdr = NULL;
	const zb_zdo_app_signal_type_t sig = zb_get_app_signal(bufid, &sig_hdr);
	const zb_ret_t status = ZB_GET_APP_SIGNAL_STATUS(bufid);

	stack_initialised = true;

	if (!is_rejoin_procedure_started) {
		const zb_nwk_device_type_t role = zb_get_network_role();

		switch (sig) {
		case ZB_BDB_SIGNAL_DEVICE_FIRST_START:
			if (role != ZB_NWK_DEVICE_TYPE_COORDINATOR) {
				if (status == RET_OK) {
					matter_zigbee_start_network_rejoin(false);
				} else if (status != RET_INTERRUPTED) {
					matter_zigbee_start_network_rejoin(true);
				}
			}
			break;
		case ZB_BDB_SIGNAL_DEVICE_REBOOT:
			if (status != RET_OK && role != ZB_NWK_DEVICE_TYPE_COORDINATOR) {
				matter_zigbee_start_network_rejoin(true);
			}
			break;
		case ZB_BDB_SIGNAL_STEERING:
		case ZB_BDB_SIGNAL_TC_REJOIN_DONE:
			if (status != RET_OK && role != ZB_NWK_DEVICE_TYPE_COORDINATOR) {
				matter_zigbee_start_network_rejoin(true);
			}
			break;
		default:
			break;
		}
	}

	if (!is_rejoin_procedure_started) {
		return;
	}

	zigbee_network_rejoin_abort();

	switch (sig) {
	case ZB_BDB_SIGNAL_DEVICE_FIRST_START:
		if (is_rejoin_procedure_started && status != RET_INTERRUPTED) {
			rejoin_attempt_finished();
		}
		break;
	case ZB_BDB_SIGNAL_DEVICE_REBOOT:
		if (status == RET_OK) {
			stop_network_rejoin((zb_cb_param_t)ZB_FALSE);
		}
		break;
	case ZB_BDB_SIGNAL_STEERING:
	case ZB_BDB_SIGNAL_TC_REJOIN_DONE:
		rejoin_attempt_finished();
		if (status == RET_OK && ZB_JOINED()) {
			stop_network_rejoin((zb_cb_param_t)ZB_FALSE);
		}
		break;
	case ZB_BDB_SIGNAL_STEERING_CANCELLED:
		if (is_rejoin_procedure_started && !matter_zigbee_touchlink_target_owns_commissioning()) {
			rejoin_attempt_finished();
		}
		break;
	default:
		break;
	}

	rejoin_the_network(0);
}

void matter_zigbee_clear_single_channel_secondary_mask(void)
{
#if defined(CONFIG_ZIGBEE_CHANNEL_SELECTION_MODE_SINGLE)
	zb_channel_list_t secondary_channel_list;

	zb_channel_list_init(secondary_channel_list);
	zb_channel_page_list_set_2_4GHz_mask(secondary_channel_list, 0U);
	zb_set_bdb_secondary_channel_list(secondary_channel_list);
#endif
}
