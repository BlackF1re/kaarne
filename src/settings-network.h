/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef KAARNE_SETTINGS_NETWORK_H
#define KAARNE_SETTINGS_NETWORK_H
#include <stdbool.h>
bool wifi_read(void);
bool wifi_write(int,char **);
bool profiles_read(void);
bool profiles_write(int,char **);
#endif
