/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef KAARNE_BATTERY_H
#define KAARNE_BATTERY_H
#include <stdbool.h>
typedef enum { BAT_UNKNOWN, BAT_OTHER, BAT_CHARGING, BAT_FULL } BatteryStatus;
typedef struct { int percent; BatteryStatus status; } Battery;
Battery battery_read(const char *root);
bool battery_equal(Battery a, Battery b);
void battery_label(Battery b, char label[16]);
#endif
