/*
 * Copyright (c) 2026 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#ifndef MATTER_ZIGBEE_NETWORK_REJOIN_H_
#define MATTER_ZIGBEE_NETWORK_REJOIN_H_

/** @file
 * @defgroup matter_zigbee_network_rejoin Matter + Zigbee network rejoin helpers
 * @{
 *
 * @brief Backoff / steering / Trust Center rejoin helpers for coexistence samples.
 *
 * The logic mirrors @c zigbee_app_utils.c network rejoin.
 *
 * When this module starts or adjusts a rejoin attempt, it cancels the automatic
 * rejoin state in @ref zigbee_network_rejoin_abort and runs its own scheduler
 * callbacks instead. After @ref zigbee_default_signal_handler, call
 * @ref matter_zigbee_network_rejoin_on_signal so pending alarms can run (same role
 * as @c rejoin_the_network() inside the default handler).
 */

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/sys/util.h>

#ifdef __cplusplus
extern "C" {
#endif

#if IS_ENABLED(CONFIG_MATTER_ZIGBEE_NETWORK_REJOIN)

/** @brief Mark the end of a single join/rejoin attempt (success or failure).
 *
 * Cancels in-progress steering / TC-rejoin guard timers for this module and
 * clears the corresponding state in @ref zigbee_app_utils via
 * @ref zigbee_network_rejoin_abort.
 */
void matter_zigbee_rejoin_attempt_finished(void);

/** @brief Start or continue the exponential-backoff rejoin procedure.
 *
 * @param force If true, start rejoin even when @c ZB_JOINED() is true (BDB
 *              steering failed while the NWK layer still looks joined).
 *
 * This call aborts any automatic rejoin managed by @ref zigbee_app_utils so
 * only one rejoin state machine is active.
 */
void matter_zigbee_start_network_rejoin(bool force);

/** @brief Stop the add-on rejoin procedure after a successful join. */
void matter_zigbee_network_rejoin_stop(void);

/** @brief Handle join/rejoin signals and run the backoff state machine.
 *
 * Call once at the end of @c zboss_signal_handler(), after
 * @ref zigbee_default_signal_handler when applicable. Stops this module's
 * rejoin procedure when the default handler reports a successful join.
 *
 * @param bufid Zigbee stack buffer id passed to @c zboss_signal_handler().
 */
void matter_zigbee_network_rejoin_on_signal(uint8_t bufid);

/** @brief Clear BDB secondary channel list in single-channel mode (ZBOSS 5). */
void matter_zigbee_clear_single_channel_secondary_mask(void);

#else /* !CONFIG_MATTER_ZIGBEE_NETWORK_REJOIN */

static inline void matter_zigbee_rejoin_attempt_finished(void)
{
}

static inline void matter_zigbee_start_network_rejoin(bool force)
{
	ARG_UNUSED(force);
}

static inline void matter_zigbee_network_rejoin_stop(void)
{
}

static inline void matter_zigbee_network_rejoin_on_signal(uint8_t bufid)
{
	ARG_UNUSED(bufid);
}

static inline void matter_zigbee_clear_single_channel_secondary_mask(void)
{
}

#endif /* CONFIG_MATTER_ZIGBEE_NETWORK_REJOIN */

#ifdef __cplusplus
}
#endif

/** @} */

#endif /* MATTER_ZIGBEE_NETWORK_REJOIN_H_ */
