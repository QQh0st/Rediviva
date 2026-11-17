#include "clock.h"

#include "util.h"

#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef RTC_VL_READ
#define RTC_VL_DATA_INVALID (1u << 0)
#define RTC_VL_BACKUP_LOW (1u << 1)
#define RTC_VL_BACKUP_EMPTY (1u << 2)
#define RTC_VL_READ _IOR('p', 0x13, unsigned int)
#endif

static const char *MONTHS[] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun",
    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
};

int clock_build_year(void)
{
    /* __DATE__ is "Mmm dd yyyy". The day column is space-padded, so the
       year always starts at index 7. */
    int year = atoi(&__DATE__[7]);
    if (year < 1970)
        year = 1970;
    return year;
}

int days_in_month(int year, int month)
{
    static const int days[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int leap;
    if (month < 1 || month > 12)
        return 30;
    leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
    if (month == 2 && leap)
        return 29;
    return days[month];
}

void clock_format_time(const struct tm *tm, int hour24, char *dst, size_t dst_len)
{
    int hour;
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (!tm)
        return;
    if (hour24) {
        snprintf(dst, dst_len, "%02d:%02d", tm->tm_hour, tm->tm_min);
        return;
    }
    hour = tm->tm_hour % 12;
    if (hour == 0)
        hour = 12;
    snprintf(dst, dst_len, "%d:%02d %s", hour, tm->tm_min, tm->tm_hour >= 12 ? "PM" : "AM");
}

void clock_format_date(const struct tm *tm, char *dst, size_t dst_len)
{
    int month;
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (!tm)
        return;
    month = tm->tm_mon;
    if (month < 0 || month > 11)
        month = 0;
    snprintf(dst, dst_len, "%s %d, %d", MONTHS[month], tm->tm_mday, tm->tm_year + 1900);
}

void clock_format_synced(time_t when, time_t now, int hour24, char *dst, size_t dst_len)
{
    struct tm wall;
    struct tm today;
    char clock[16];
    if (!dst || dst_len == 0)
        return;
    localtime_r(&when, &wall);
    localtime_r(&now, &today);
    if (wall.tm_year == today.tm_year && wall.tm_yday == today.tm_yday) {
        clock_format_time(&wall, hour24, clock, sizeof(clock));
        snprintf(dst, dst_len, "Today, %s", clock);
        return;
    }
    clock_format_date(&wall, dst, dst_len);
}

int clock_field_count(int editing, int hour24)
{
    if (editing == CLOCK_EDIT_TIME)
        return hour24 ? 2 : 3;
    if (editing == CLOCK_EDIT_DATE)
        return 3;
    return 0;
}

static void wrap_minute(struct tm *tm, int delta)
{
    tm->tm_min += delta;
    if (tm->tm_min > 59)
        tm->tm_min = 0;
    if (tm->tm_min < 0)
        tm->tm_min = 59;
}

void clock_nudge_field(struct tm *tm, int editing, int field, int delta, int hour24)
{
    int year;
    int month;
    int day;
    int dim;
    if (!tm || delta == 0)
        return;
    if (delta > 0)
        delta = 1;
    if (delta < 0)
        delta = -1;
    if (editing == CLOCK_EDIT_TIME) {
        if (hour24) {
            if (field == 0) {
                tm->tm_hour += delta;
                if (tm->tm_hour > 23)
                    tm->tm_hour = 0;
                if (tm->tm_hour < 0)
                    tm->tm_hour = 23;
            } else {
                wrap_minute(tm, delta);
            }
            return;
        }
        if (field == 0) {
            int pm = tm->tm_hour >= 12;
            int hour = tm->tm_hour % 12;
            if (hour == 0)
                hour = 12;
            hour += delta;
            if (hour > 12)
                hour = 1;
            if (hour < 1)
                hour = 12;
            tm->tm_hour = (hour % 12) + (pm ? 12 : 0);
        } else if (field == 1) {
            wrap_minute(tm, delta);
        } else {
            tm->tm_hour = (tm->tm_hour + 12) % 24;
        }
        return;
    }
    if (editing != CLOCK_EDIT_DATE)
        return;
    year = tm->tm_year + 1900;
    month = tm->tm_mon + 1;
    if (field == 0) {
        month += delta;
        if (month > 12)
            month = 1;
        if (month < 1)
            month = 12;
    } else if (field == 1) {
        dim = days_in_month(year, month);
        day = tm->tm_mday + delta;
        if (day > dim)
            day = 1;
        if (day < 1)
            day = dim;
        tm->tm_mday = day;
    } else {
        year += delta;
        if (year > 2099)
            year = 1970;
        if (year < 1970)
            year = 2099;
    }
    tm->tm_year = year - 1900;
    tm->tm_mon = month - 1;
    dim = days_in_month(year, month);
    if (tm->tm_mday > dim)
        tm->tm_mday = dim;
    if (tm->tm_mday < 1)
        tm->tm_mday = 1;
}

void tz_label_from_id(const char *id, char *dst, size_t dst_len)
{
    const char *slash;
    char city[64];
    char area[80];
    size_t i;
    size_t n;
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (!id || !id[0])
        return;
    slash = strrchr(id, '/');
    if (!slash) {
        str_copy(dst, dst_len, id);
        return;
    }
    n = 0;
    for (i = (size_t)(slash - id); i < strlen(id) && n + 1 < sizeof(city); i++) {
        if (id[i] == '/')
            continue;
        city[n++] = id[i] == '_' ? ' ' : id[i];
    }
    city[n] = '\0';
    n = 0;
    for (i = 0; id + i < slash && n + 1 < sizeof(area); i++)
        area[n++] = id[i] == '_' ? ' ' : id[i];
    area[n] = '\0';
    snprintf(dst, dst_len, "%s (%s)", city, area);
}

void tz_format_offset(int offset_min, char *dst, size_t dst_len)
{
    int mins;
    char sign;
    if (!dst || dst_len == 0)
        return;
    if (offset_min == 0) {
        str_copy(dst, dst_len, "UTC");
        return;
    }
    sign = offset_min < 0 ? '-' : '+';
    mins = offset_min < 0 ? -offset_min : offset_min;
    if (mins % 60)
        snprintf(dst, dst_len, "UTC%c%d:%02d", sign, mins / 60, mins % 60);
    else
        snprintf(dst, dst_len, "UTC%c%d", sign, mins / 60);
}

static int zone_id_ok(const char *id)
{
    const char *p;
    if (!id || !id[0] || strlen(id) >= 80)
        return 0;
    if (strncmp(id, "Etc/", 4) == 0 || strcmp(id, "Factory") == 0)
        return 0;
    for (p = id; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (!isalnum(c) && c != '/' && c != '_' && c != '+' && c != '-')
            return 0;
    }
    return 1;
}

static int zone_known(const TzEntry *out, int count, const char *id)
{
    int i;
    for (i = 0; i < count; i++) {
        if (strcmp(out[i].id, id) == 0)
            return 1;
    }
    return 0;
}

static int zone_add(TzEntry *out, int max_out, int count, const char *id)
{
    if (!zone_id_ok(id) || strncmp(id, "Etc/", 4) == 0 || strcmp(id, "Factory") == 0)
        return count;
    if (count >= max_out || zone_known(out, count, id))
        return count;
    str_copy(out[count].id, sizeof(out[count].id), id);
    tz_label_from_id(id, out[count].label, sizeof(out[count].label));
    out[count].offset_min = 0;
    return count + 1;
}

static int read_tab(const char *path, TzEntry *out, int max_out, int count)
{
    FILE *file;
    char line[256];
    file = fopen(path, "r");
    if (!file)
        return count;
    while (fgets(line, sizeof(line), file)) {
        char *fields[4];
        char *cursor;
        int n = 0;
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\0')
            continue;
        cursor = line;
        while (n < 4) {
            fields[n++] = cursor;
            cursor = strchr(cursor, '\t');
            if (!cursor)
                break;
            *cursor++ = '\0';
        }
        if (n >= 3) {
            char *id = fields[2];
            size_t len = strlen(id);
            while (len > 0 && (id[len - 1] == '\n' || id[len - 1] == '\r' || id[len - 1] == ' '))
                id[--len] = '\0';
            count = zone_add(out, max_out, count, id);
        }
    }
    fclose(file);
    return count;
}

static int read_zi(const char *path, TzEntry *out, int max_out, int count)
{
    FILE *file;
    char line[256];
    file = fopen(path, "r");
    if (!file)
        return count;
    while (fgets(line, sizeof(line), file)) {
        char *id;
        char *end;
        if (strncmp(line, "Z ", 2) != 0)
            continue;
        id = line + 2;
        end = id;
        while (*end && *end != ' ' && *end != '\t' && *end != '\n')
            end++;
        *end = '\0';
        count = zone_add(out, max_out, count, id);
    }
    fclose(file);
    return count;
}

static int tz_cmp(const void *left, const void *right)
{
    const TzEntry *a = left;
    const TzEntry *b = right;
    if (a->offset_min != b->offset_min)
        return a->offset_min < b->offset_min ? -1 : 1;
    return strcasecmp(a->label, b->label);
}

static void fill_offsets(TzEntry *out, int count, time_t now)
{
    char saved[128];
    const char *old;
    int had;
    int i;
    old = getenv("TZ");
    had = old && old[0];
    saved[0] = '\0';
    if (had)
        str_copy(saved, sizeof(saved), old);
    for (i = 0; i < count; i++) {
        struct tm local;
        setenv("TZ", out[i].id, 1);
        tzset();
        memset(&local, 0, sizeof(local));
        localtime_r(&now, &local);
        out[i].offset_min = (int)(local.tm_gmtoff / 60);
    }
    if (had)
        setenv("TZ", saved, 1);
    else
        unsetenv("TZ");
    tzset();
}

int tz_load(TzEntry *out, int max_out, time_t now)
{
    struct timespec start;
    struct timespec stop;
    long ms;
    int count = 0;
    if (!out || max_out <= 0)
        return 0;
    clock_gettime(CLOCK_MONOTONIC, &start);
    /* zone.tab is the full user-facing set. zone1970.tab drops cities that
       share a country (Pacific/Midway is one of them), so it is only the
       fallback. tzdata.zi is the last resort when the tab files are absent.
       Etc/ and Factory are removed, then a single UTC row is added. */
    count = read_tab("/usr/share/zoneinfo/zone.tab", out, max_out, count);
    if (count == 0)
        count = read_tab("/usr/share/zoneinfo/zone1970.tab", out, max_out, count);
    if (count == 0)
        count = read_zi("/usr/share/zoneinfo/tzdata.zi", out, max_out, count);
    count = zone_add(out, max_out, count, "UTC");
    fill_offsets(out, count, now);
    qsort(out, (size_t)count, sizeof(out[0]), tz_cmp);
    clock_gettime(CLOCK_MONOTONIC, &stop);
    ms = (long)(stop.tv_sec - start.tv_sec) * 1000L + (long)(stop.tv_nsec - start.tv_nsec) / 1000000L;
    fprintf(stderr, "onion-launcher: timezone list %d zones in %ld ms\n", count, ms);
    return count;
}

int clock_is_unset(void)
{
    struct tm local;
    time_t now = time(NULL);
    int year;
    int rtc_year = 0;
    int rtc_month = 0;
    int rtc_day = 0;
    FILE *date;
    int fd;
    unsigned int vl = 0;
    localtime_r(&now, &local);
    year = local.tm_year + 1900;
    if (year < clock_build_year())
        return 1;
    if (!file_exists("/dev/rtc0") && !dir_exists("/sys/class/rtc/rtc0"))
        return 1;
    date = fopen("/sys/class/rtc/rtc0/date", "r");
    if (date) {
        if (fscanf(date, "%d-%d-%d", &rtc_year, &rtc_month, &rtc_day) != 3 || rtc_year < clock_build_year()) {
            fclose(date);
            return 1;
        }
        fclose(date);
    }
    fd = open("/dev/rtc0", O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        if (ioctl(fd, RTC_VL_READ, &vl) == 0 &&
            (vl & (RTC_VL_DATA_INVALID | RTC_VL_BACKUP_LOW | RTC_VL_BACKUP_EMPTY))) {
            close(fd);
            return 1;
        }
        close(fd);
    }
    return 0;
}

static time_t mtime_of(const char *path)
{
    struct stat st;
    if (stat(path, &st) != 0 || st.st_mtime <= 0)
        return 0;
    return st.st_mtime;
}

int clock_sync_read(int auto_time, time_t *when_out)
{
    time_t synced;
    time_t run_sync;
    if (when_out)
        *when_out = 0;
    if (clock_is_unset())
        return CLOCK_SYNC_UNSET;
    if (!auto_time)
        return CLOCK_SYNC_OFF;
    /* The persistent file is the one the tmpfiles rule keeps on /storage.
       The /run file only covers a sync since this boot. */
    synced = mtime_of("/var/lib/systemd/timesync/clock");
    run_sync = mtime_of("/run/systemd/timesync/synchronized");
    if (run_sync > synced)
        synced = run_sync;
    if (synced <= 0)
        return CLOCK_SYNC_WAITING;
    if (when_out)
        *when_out = synced;
    return CLOCK_SYNC_TIME;
}

void clock_sync_text(int auto_time, int hour24, char *dst, size_t dst_len)
{
    time_t when = 0;
    int kind;
    if (!dst || dst_len == 0)
        return;
    kind = clock_sync_read(auto_time, &when);
    if (kind == CLOCK_SYNC_UNSET)
        str_copy(dst, dst_len, "Not Set");
    else if (kind == CLOCK_SYNC_OFF)
        str_copy(dst, dst_len, "Off");
    else if (kind == CLOCK_SYNC_WAITING)
        str_copy(dst, dst_len, "Waiting for Network");
    else
        clock_format_synced(when, time(NULL), hour24, dst, dst_len);
}

static void spawn_detached(char *const argv[])
{
    pid_t pid;
    int status = 0;
    if (!argv || !argv[0])
        return;
    pid = fork();
    if (pid < 0)
        return;
    if (pid == 0) {
        pid_t worker = fork();
        if (worker < 0)
            _exit(127);
        if (worker > 0)
            _exit(0);
        setsid();
        execvp(argv[0], argv);
        _exit(127);
    }
    while (waitpid(pid, &status, 0) < 0)
        ;
}

void clock_apply_ntp(int on)
{
    char *argv[] = {"timedatectl", "set-ntp", on ? "true" : "false", NULL};
    spawn_detached(argv);
}

void clock_apply_zone(const char *id)
{
    char *argv[] = {
        "sh", "-c",
        /* Same files start_onion.sh writes. The service points
           /var/run/localtime at the zoneinfo file. setenv below updates
           this process without waiting for that restart. */
        "tz=$1; mkdir -p /storage/.cache; "
        "printf 'TIMEZONE=%s' \"$tz\" > /storage/.cache/timezone; "
        "printf '%s' \"$tz\" > /storage/.cache/system_timezone; "
        "ln -sfn \"/usr/share/zoneinfo/$tz\" /var/run/localtime; "
        "systemctl restart tz-data.service >/dev/null 2>&1 || true",
        "tz", NULL, NULL
    };
    char copy[80];
    if (!zone_id_ok(id))
        return;
    str_copy(copy, sizeof(copy), id);
    argv[4] = copy;
    setenv("TZ", copy, 1);
    tzset();
    spawn_detached(argv);
}

void clock_commit_time(const struct tm *local_tm)
{
    struct tm local;
    struct timespec ts;
    time_t sec;
    char stamp[32];
    char *argv[] = {
        "sh", "-c",
        /* timedatectl writes the RTC through systemd. If it is missing,
           set the system clock and, when rtc0 exists, the pcf8563. rtc1
           on these boards does not hold time, so it is never written.
           A missing rtc0 is ignored. */
        "timedatectl set-time \"$1\" || { date -s \"$1\" || exit 0; "
        "[ -e /dev/rtc0 ] && hwclock -w -f /dev/rtc0 || true; }",
        "set", NULL, NULL
    };
    if (!local_tm)
        return;
    local = *local_tm;
    local.tm_sec = 0;
    local.tm_isdst = -1;
    sec = mktime(&local);
    if (sec != (time_t)-1) {
        ts.tv_sec = sec;
        ts.tv_nsec = 0;
        clock_settime(CLOCK_REALTIME, &ts);
    }
    snprintf(stamp, sizeof(stamp), "%04d-%02d-%02d %02d:%02d:00",
             local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min);
    argv[4] = stamp;
    spawn_detached(argv);
}
