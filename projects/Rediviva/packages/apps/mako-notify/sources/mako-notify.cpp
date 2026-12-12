// SPDX-License-Identifier: GPL-2.0
// Copyright (C) 2026-present ROCKNIX (https://github.com/ROCKNIX)

#include <dbus/dbus.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <unistd.h>
#include <cerrno>
#include <fcntl.h>
#include <sys/wait.h>

// -1 asks mako to use default-timeout from the matching criteria.
// A positive expire timeout would ignore the 2500 ms level timeout.
static const int32_t kServerTimeout = -1;

static void usage(const char *argv0)
{
    std::cerr << "Usage: " << argv0
              << " [--app-name NAME] [--category NAME] [--icon PATH]"
              << " [--value 0-100] [--tag TAG] [--timeout MS]"
              << " [--dry-run] [-no-es] [-no-ra] [message]\n";
}

static bool path_ok(const char *path)
{
    if (!path || !path[0])
        return false;
    for (const char *p = path; *p; ++p) {
        if (*p == ' ' || *p == ';' || *p == '\n' || *p == '\'' || *p == '"' || *p == '\\')
            return false;
    }
    return true;
}

static void apply_style(void)
{
    // osd-notify already wrote the config. Parsing the theme again, and
    // reloading mako, is slower than the hold interval.
    const char *applied = std::getenv("OSD_STYLE_APPLIED");
    if (applied && applied[0] == '1' && applied[1] == '\0')
        return;
    const char *style = std::getenv("OSD_STYLE");
    if (!path_ok(style))
        style = "/usr/bin/osd-style";

    pid_t pid = fork();
    if (pid < 0)
        return;
    if (pid == 0)
    {
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0)
        {
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            if (devnull > STDERR_FILENO)
                close(devnull);
        }
        const char *argv_timeout[] = {"timeout", "8", style, "apply", nullptr};
        execvp("timeout", const_cast<char *const *>(argv_timeout));
        // Fall back if timeout is not installed.
        const char *argv_direct[] = {style, "apply", nullptr};
        execvp(style, const_cast<char *const *>(argv_direct));
        _exit(127);
    }

    // A failed refresh still sends. The previous config remains.
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
        ;
}

static std::string get_focused_app(void)
{
    std::string result;
    char buffer[128];
    // swaymsg has no deadline of its own. Fail open so an unanswered
    // compositor still shows the popup.
    FILE *pipe = popen("timeout 0.4 swaymsg -t get_tree | jq -r '.. | select(.focused?) | .app_id'", "r");
    if (!pipe)
        return "";
    while (fgets(buffer, sizeof(buffer), pipe) != nullptr)
        result += buffer;
    pclose(pipe);
    if (!result.empty() && result.back() == '\n')
        result.pop_back();
    return result;
}

static void append_hint_string(DBusMessageIter *dict, const char *key, const char *value)
{
    DBusMessageIter entry, variant;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "s", &variant);
    dbus_message_iter_append_basic(&variant, DBUS_TYPE_STRING, &value);
    dbus_message_iter_close_container(&entry, &variant);
    dbus_message_iter_close_container(dict, &entry);
}

static void append_hint_int32(DBusMessageIter *dict, const char *key, int32_t value)
{
    DBusMessageIter entry, variant;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "i", &variant);
    dbus_message_iter_append_basic(&variant, DBUS_TYPE_INT32, &value);
    dbus_message_iter_close_container(&entry, &variant);
    dbus_message_iter_close_container(dict, &entry);
}

int main(int argc, char *argv[])
{
    std::string app_name = "mako-notify";
    std::string category;
    std::string icon;
    std::string tag;
    std::string message;
    bool have_message = false;
    bool have_value = false;
    bool dry_run = false;
    bool no_es = false;
    bool no_ra = false;
    int32_t value = 0;
    int32_t timeout = kServerTimeout;

    if (argc < 2) {
        usage(argv[0]);
        return 1;
    }

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--app-name" && i + 1 < argc) {
            app_name = argv[++i];
        } else if (arg == "--category" && i + 1 < argc) {
            category = argv[++i];
        } else if (arg == "--icon" && i + 1 < argc) {
            icon = argv[++i];
        } else if (arg == "--tag" && i + 1 < argc) {
            tag = argv[++i];
        } else if (arg == "--value" && i + 1 < argc) {
            value = static_cast<int32_t>(std::atoi(argv[++i]));
            if (value < 0)
                value = 0;
            if (value > 100)
                value = 100;
            have_value = true;
        } else if (arg == "--timeout" && i + 1 < argc) {
            timeout = static_cast<int32_t>(std::atoi(argv[++i]));
        } else if (arg == "--dry-run") {
            dry_run = true;
        } else if (arg == "-no-es") {
            no_es = true;
        } else if (arg == "-no-ra") {
            no_ra = true;
        } else if (arg == "--") {
            if (i + 1 < argc) {
                if (have_message) {
                    usage(argv[0]);
                    return 1;
                }
                message = argv[++i];
                have_message = true;
            }
        } else if (!arg.empty() && arg[0] == '-') {
            usage(argv[0]);
            return 1;
        } else {
            if (have_message) {
                usage(argv[0]);
                return 1;
            }
            message = arg;
            have_message = true;
        }
    }

    if (dry_run) {
        std::cout << "app-name=" << app_name << "\n";
        if (!category.empty())
            std::cout << "category=" << category << "\n";
        std::cout << "icon=" << icon << "\n";
        std::cout << "summary=" << message << "\n";
        std::cout << "body=\n";
        if (have_value)
            std::cout << "value=" << value << "\n";
        if (!tag.empty())
            std::cout << "tag=" << tag << "\n";
        std::cout << "timeout=" << timeout << "\n";
        return 0;
    }

    if (no_es || no_ra) {
        std::string focused = get_focused_app();
        if (no_es && focused == "emulationstation")
            return 0;
        if (no_ra && focused == "com.libretro.RetroArch")
            return 0;
    }

    apply_style();

    DBusError err;
    dbus_error_init(&err);
    DBusConnection *conn = dbus_bus_get(DBUS_BUS_SESSION, &err);
    if (dbus_error_is_set(&err)) {
        std::cerr << "Connection Error: " << err.message << std::endl;
        dbus_error_free(&err);
        return 1;
    }
    if (!conn)
        return 1;

    DBusMessage *msg = dbus_message_new_method_call(
        "org.freedesktop.Notifications",
        "/org/freedesktop/Notifications",
        "org.freedesktop.Notifications",
        "Notify");
    if (!msg) {
        std::cerr << "Message Null" << std::endl;
        return 1;
    }

    DBusMessageIter args;
    dbus_message_iter_init_append(msg, &args);

    const char *app_c = app_name.c_str();
    uint32_t replaces_id = 0;
    const char *icon_c = icon.c_str();
    const char *summary = message.c_str();
    const char *body = "";

    dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &app_c);
    dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &replaces_id);
    dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &icon_c);
    dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &summary);
    dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &body);

    DBusMessageIter actions;
    dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "s", &actions);
    dbus_message_iter_close_container(&args, &actions);

    DBusMessageIter dict;
    dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "{sv}", &dict);
    if (!category.empty())
        append_hint_string(&dict, "category", category.c_str());
    if (have_value)
        append_hint_int32(&dict, "value", value);
    if (!tag.empty())
        append_hint_string(&dict, "x-canonical-private-synchronous", tag.c_str());
    if (!icon.empty())
        append_hint_string(&dict, "image-path", icon.c_str());
    dbus_message_iter_close_container(&args, &dict);

    dbus_message_iter_append_basic(&args, DBUS_TYPE_INT32, &timeout);

    // Flush the message and return. Waiting on the reply held each step
    // for up to 400 ms, which is longer than the hold interval.
    dbus_uint32_t serial = 0;
    if (!dbus_connection_send(conn, msg, &serial)) {
        std::cerr << "Failed to send message" << std::endl;
        dbus_message_unref(msg);
        return 1;
    }
    dbus_connection_flush(conn);
    dbus_message_unref(msg);
    return 0;
}
