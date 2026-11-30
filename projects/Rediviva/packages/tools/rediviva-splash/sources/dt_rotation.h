/* SPDX-License-Identifier: GPL-2.0-only */
/* See dt_rotation.c. Copied from rocknix-splash so both splash programs agree. */
#ifndef DT_ROTATION_H
#define DT_ROTATION_H

/* Get display rotation from device tree
 * Recursively searches /proc/device-tree for rotation property
 * Returns: rotation angle in degrees (0, 90, 180, or 270)
 */
int get_display_rotation(void);

#endif
