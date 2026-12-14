.. _known_issues:

Known issues
############

.. contents::
   :local:
   :depth: 2

Known issues listed on this page *and* tagged with the :ref:`latest release version <release_notes>` are valid for the current state of development.
Use the drop-down filter to see known issues for previous releases and check if they are still valid.

Items can have one or both of the following entries:

* **Affected platforms:**

  If a known issue does not have any specific platforms listed, it is valid for all hardware platforms.

* **Workaround:**

  Some known issues have a workaround.
  Sometimes, they are discovered later and added over time.

The |addon| inherits the known issues related to the Zigbee and Matter stacks from the `Zigbee R23 add-on known issues`_ and the `nRF Connect SDK known issues`_.

List of known issues
********************

.. version-filter::
  :default: v2-0-0
  :container: dl/dt
  :tags: [("wontfix", "Won't fix")]

.. page-filter::
  :name: issues

  wontfix    Won't fix

.. rst-class:: v2-0-0

KRKNWK-22862: Touchlink commissioning and factory-new steering failures on ZBOSS 5
  On ZBOSS 5, failed ``ZB_BDB_SIGNAL_DEVICE_FIRST_START`` handling prevents factory-new routers and end devices from retrying steering or opening a Touchlink target window, and restarts rejoin even on ``RET_INTERRUPTED``.
  In addition, single-channel mode keeps the default BDB secondary channel mask, and pressing the Touchlink button in the :ref:`matter_zigbee_light_switch_sample` while Touchlink is running can loop or restart rejoin.
  Starting a Touchlink target window without any Zigbee Light Link (ZLL) primary channel (11, 15, 20, or 25) in the APS channel mask (for example, in single-channel mode when another channel is configured) can also select an invalid radio channel, triggering an IEEE 802.15.4 radio assertion and resetting the device.

  **Workaround:** Cherry-pick and apply the commit with the fix from the ``main`` branch of the Zigbee R23 add-on repository (commit hash: ``dd97e367031cae3b6947d2c7311c43c7db9641dd``).
  You must also adapt the signal handler changes from the commit in the sample code.

.. rst-class:: v1-0-0

KRKNWK-22334: Zigbee Touchlink commissioning does not work reliably when Zigbee FOTA is enabled
  When Zigbee Firmware-Over-the-Air (FOTA) is enabled, Zigbee Touchlink commissioning does not work reliably.
  This issue is not observed when Zigbee FOTA is disabled.

.. rst-class:: v1-0-0

KRKNWK-22335: Zigbee Touchlink initiator is not always able to pair after single button activation
  In some cases, pressing the dedicated button does not pair the :ref:`matter_zigbee_light_switch_sample`, acting as Touchlink initiator, with the :ref:`matter_zigbee_light_bulb_sample`, acting as Touchlink target.

  **Workaround:** If the devices are not paired within 5–7 seconds after pressing the button, short-press the button once again on the light switch.
  
.. _matter_zigbee_known_issue_touchlink_sleepy:

.. rst-class:: v1-0-0

KRKNWK-22343: Zigbee Touchlink initiator does not work when Zigbee Sleepy End Device behavior is enabled
  Touchlink commissioning uses inter-PAN frames that require the Zigbee End Device to keep its radio receiver active.
  Sleepy End Device behavior disables the receiver between polls to the parent, so Touchlink pairing fails when it is enabled.

  **Workaround:** Do not enable both options at the same time.
  In the :ref:`matter_zigbee_light_switch_sample`, ``CONFIG_LIGHT_SWITCH_ZIGBEE_SLEEPY`` depends on ``!CONFIG_ZIGBEE_TOUCHLINK_INITIATOR`` and is unavailable when Touchlink initiator mode is selected.
  Use Sleepy End Device behavior for low-power operation without Touchlink, or disable sleepy mode when building with Touchlink initiator support.
