#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/* Start Ethernet. DHCP first, static fallback (see menuconfig "Captair Display"). */
void net_init(void);
bool net_link_up(void);
bool net_has_ip(void);
void net_get_ip(char *buf, size_t len);
