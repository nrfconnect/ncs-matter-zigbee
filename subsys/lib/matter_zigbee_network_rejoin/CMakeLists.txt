#
# Copyright (c) 2026 Nordic Semiconductor ASA
#
# SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
#

zephyr_library()
zephyr_library_sources(matter_zigbee_network_rejoin.c)

zephyr_library_include_directories(
	$<TARGET_PROPERTY:zigbee,INTERFACE_INCLUDE_DIRECTORIES>
	$<TARGET_PROPERTY:zboss,INTERFACE_INCLUDE_DIRECTORIES>
)

zephyr_library_link_libraries(zboss)
zephyr_library_link_libraries(zigbee)
