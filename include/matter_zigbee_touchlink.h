/*
 * Copyright (c) 2026 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#ifndef MATTER_ZIGBEE_TOUCHLINK_H_
#define MATTER_ZIGBEE_TOUCHLINK_H_

/** @file
 * @defgroup matter_zigbee_touchlink Matter + Zigbee Touchlink (ZBOSS 5)
 * @{
 *
 * @brief Touchlink helpers.
 *
 * Use these instead of the matching @c zigbee_app_utils symbols when
 * @kconfig{CONFIG_MATTER_ZIGBEE_TOUCHLINK} is enabled.
 */

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/sys/util.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(CONFIG_ZIGBEE_TOUCHLINK_INITIATOR)

#if IS_ENABLED(CONFIG_MATTER_ZIGBEE_TOUCHLINK)

/** ZLL primary channel mask (channels 11, 15, 20, 25). */
uint32_t matter_zigbee_touchlink_initiator_zll_primary_channel_mask(void);

/** Configure APS/BDB primary channel mask before Touchlink initiator commissioning. */
void matter_zigbee_touchlink_initiator_prepare_scan_channels(void);

#else /* upstream zigbee_app_utils */

#include <zigbee/zigbee_app_utils.h>

static inline uint32_t matter_zigbee_touchlink_initiator_zll_primary_channel_mask(void)
{
	return zigbee_touchlink_initiator_zll_primary_channel_mask();
}

static inline void matter_zigbee_touchlink_initiator_prepare_scan_channels(void)
{
	zigbee_touchlink_initiator_prepare_scan_channels();
}

#endif /* CONFIG_MATTER_ZIGBEE_TOUCHLINK */

#endif /* CONFIG_ZIGBEE_TOUCHLINK_INITIATOR */

#if defined(CONFIG_ZIGBEE_TOUCHLINK_TARGET)

#if IS_ENABLED(CONFIG_MATTER_ZIGBEE_TOUCHLINK)

/** Process Touchlink target signals (call before @ref zigbee_default_signal_handler). */
void matter_zigbee_touchlink_target_signal_handler(uint8_t bufid);

/** True while a Touchlink target window is pending or active. */
bool matter_zigbee_touchlink_target_owns_commissioning(void);

/** True when this device is a joined router on a Touchlink distributed hub network. */
bool matter_zigbee_touchlink_distributed_hub_active(void);

#else /* upstream zigbee_app_utils */

#include <zboss_api.h>
#include <zboss_api_bdb.h>

void zigbee_touchlink_target_signal_handler(zb_cb_param_t param);

static inline void matter_zigbee_touchlink_target_signal_handler(uint8_t bufid)
{
	zigbee_touchlink_target_signal_handler((zb_cb_param_t)bufid);
}

static inline bool matter_zigbee_touchlink_target_owns_commissioning(void)
{
	return false;
}

static inline bool matter_zigbee_touchlink_distributed_hub_active(void)
{
	zb_ext_pan_id_t ext_pan_id;
	uint8_t i;

	if (!ZB_JOINED() || zb_get_network_role() != ZB_NWK_DEVICE_TYPE_ROUTER ||
	    !zb_is_network_distributed()) {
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

#endif /* CONFIG_MATTER_ZIGBEE_TOUCHLINK */

#else

static inline bool matter_zigbee_touchlink_target_owns_commissioning(void)
{
	return false;
}

#endif /* CONFIG_ZIGBEE_TOUCHLINK_TARGET */

#ifdef __cplusplus
}
#endif

/** @} */

#endif /* MATTER_ZIGBEE_TOUCHLINK_H_ */
