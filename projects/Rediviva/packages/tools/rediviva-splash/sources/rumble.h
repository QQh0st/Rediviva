/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Boot-splash rumble for the Lewisia rediviva bloom.
 *
 * The magnitude curve is timed from the first painted frame, not from
 * process start. The H700 Gamepad force-feedback path plays it.
 */
#ifndef REDIVIVA_SPLASH_RUMBLE_H
#define REDIVIVA_SPLASH_RUMBLE_H

/* Milliseconds from the first painted frame. Magnitude is 0..65535. */
unsigned rumble_magnitude_at_ms(unsigned ms);

/* Keep /dev and /sys open. Call this before init moves those mounts. */
void rumble_hold_boot(void);

/* Remember that the bloom has started. Safe to call more than once. */
void rumble_begin(void);

/* Open the pad if it has appeared, then play the level for this instant. */
void rumble_tick(void);

/* Stop the motor. Safe from the SIGTERM path. */
void rumble_stop(void);

#endif
