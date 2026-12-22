# Clocks slower than the sampling clock (--freq 72 of build_l04.sh is the
# target of MCI and of the pin counters CH_C / CH_D), for
# nextpnr --tmg-global-crit: the effort goes to the paths that need it.
# nRD: bus reads of the MCU, SDA / SCK: the serial registers (written by
# software, microseconds)
create_clock -period 17 [get_ports {nRD}]
create_clock -period 40 [get_ports {SDA}]
create_clock -period 40 [get_ports {SCK}]
