#ifndef ONION_CLOCK_H
#define ONION_CLOCK_H

#include <stddef.h>
#include <time.h>

/* Date edit or time edit. Field 0 is the leftmost piece. */
#define CLOCK_EDIT_TIME 1
#define CLOCK_EDIT_DATE 2

/* Last Synced row. Unset wins over the others: a clock we do not trust
   is more useful than "Off" or "Waiting for Network". */
#define CLOCK_SYNC_UNSET 0
#define CLOCK_SYNC_OFF 1
#define CLOCK_SYNC_WAITING 2
#define CLOCK_SYNC_TIME 3

typedef struct TzEntry {
    char id[80];
    char label[96];
    int offset_min; /* minutes east of UTC, at the instant passed to tz_load */
} TzEntry;

int clock_build_year(void);
int days_in_month(int year, int month);

/* 12-hour form is "2:35 PM". 24-hour form is "14:35". Date is "Nov 17, 2026". */
void clock_format_time(const struct tm *tm, int hour24, char *dst, size_t dst_len);
void clock_format_date(const struct tm *tm, char *dst, size_t dst_len);
void clock_format_synced(time_t when, time_t now, int hour24, char *dst, size_t dst_len);

int clock_field_count(int editing, int hour24);

/* delta is +1 or -1. Hour and minute wrap. Month, day, and year wrap.
   Day is clamped to the month, including leap days. 12-hour hour edits
   stay in the same AM/PM half; the AM/PM field is separate. */
void clock_nudge_field(struct tm *tm, int editing, int field, int delta, int hour24);

/* "Chicago (America)", "New Salem (America/North Dakota)", "UTC". */
void tz_label_from_id(const char *id, char *dst, size_t dst_len);
void tz_format_offset(int offset_min, char *dst, size_t dst_len);

/* Read zone.tab (the full set), or zone1970.tab if that file is missing,
   drop Etc/ and Factory, add one UTC row, and sort by the offset in
   effect at `now` (west to east), then by label. Offsets come from the
   zoneinfo files via TZ and localtime_r, not from a table. The process
   TZ is restored before return. Returns the number of rows written.
   Prints the build time on stderr. */
int tz_load(TzEntry *out, int max_out, time_t now);

/* 1 when the clock cannot be trusted: system year before the build year,
   rtc0 missing, rtc0 reporting a year before the build, or the RTC
   voltage-low / invalid flag. Cheap local reads only. */
int clock_is_unset(void);

/* Fills dst from the rules above. When the result is CLOCK_SYNC_TIME,
   *when_out receives the sync timestamp (mtime of the timesyncd clock
   file, or of /run/systemd/timesync/synchronized). */
int clock_sync_read(int auto_time, time_t *when_out);
void clock_sync_text(int auto_time, int hour24, char *dst, size_t dst_len);

/* Background helpers. They return immediately. The launcher must not wait
   on timedatectl. clock_commit_time also sets CLOCK_REALTIME so the header
   updates before the helper finishes. Missing /dev/rtc0 is not an error. */
void clock_apply_ntp(int on);
void clock_apply_zone(const char *id);
void clock_commit_time(const struct tm *local_tm);

#endif
