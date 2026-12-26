#ifndef ONION_DSPERATE_H
#define ONION_DSPERATE_H

/* One-time choice between DSperate 4.6.0 and the 2.x binary that can
   still load old .dss save states. Host tests override the paths with
   ONION_DSPERATE_VERSION and ONION_DSPERATE_STATES. */

#define DSPERATE_PREPARE_LAUNCH 0
#define DSPERATE_PREPARE_PROMPT 1

#define DSPERATE_CHOICE_IGNORE 0
#define DSPERATE_CHOICE_LEGACY 1
#define DSPERATE_CHOICE_LATEST 2
#define DSPERATE_CHOICE_CANCEL 3

/* Printed buttons on the H700 pad. */
#define DSPERATE_BUTTON_A 0
#define DSPERATE_BUTTON_B 1
#define DSPERATE_BUTTON_X 2
#define DSPERATE_BUTTON_Y 3

/* 1 when this launch is an NDS or DSiWare game. */
int dsperate_is_nds_launch(const char *system, const char *command);

/* If /storage/.config/dsperate/version already exists, launch.
   If it does not and no 2.x .dss files are in the states folder,
   write "latest" and launch. If old states exist, return PROMPT
   and leave the version file unwritten. */
int dsperate_prepare_launch(void);

/* Map a printed button on the one-time popup. A is ignored so a
   double-tap that launched the game cannot confirm through it. */
int dsperate_prompt_choice(int button);

/* Write "legacy" or "latest" for a confirming choice. Cancel and
   ignore leave the version file alone. Returns 0 on success. */
int dsperate_apply_choice(int choice);

#endif
