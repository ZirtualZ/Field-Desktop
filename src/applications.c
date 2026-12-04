#define _POSIX_C_SOURCE 200809L

#include "applications.h"

#include <gio/gdesktopappinfo.h>

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <spawn.h>
#include <sys/types.h>
#include <unistd.h>

#include <glib.h>

extern char **environ;

static int executable_available(const char *name)
{
    if (name[0] == '\0') {
        return 0;
    }
    if (strchr(name, '/') != NULL) {
        return access(name, X_OK) == 0;
    }

    const char *path = getenv("PATH");
    if (path == NULL) {
        return 0;
    }
    char *copy = strdup(path);
    if (copy == NULL) {
        return 0;
    }

    int found = 0;
    char *save = NULL;
    for (char *directory = strtok_r(copy, ":", &save); directory != NULL;
         directory = strtok_r(NULL, ":", &save)) {
        char candidate[PATH_MAX];
        int length = snprintf(candidate, sizeof(candidate), "%s/%s",
                              directory[0] == '\0' ? "." : directory, name);
        if (length > 0 && (size_t)length < sizeof(candidate) &&
            access(candidate, X_OK) == 0) {
            found = 1;
            break;
        }
    }
    free(copy);
    return found;
}

static void copy_text(char *destination, size_t size, const char *source)
{
    if (source != NULL) {
        g_strlcpy(destination, source, size);
    }
}

static void copy_icon(Application *application, GIcon *icon)
{
    if (icon == NULL) {
        return;
    }
    if (G_IS_THEMED_ICON(icon)) {
        const char *const *names = g_themed_icon_get_names(G_THEMED_ICON(icon));
        copy_text(application->icon, sizeof(application->icon),
                  names != NULL ? names[0] : NULL);
    } else if (G_IS_FILE_ICON(icon)) {
        GFile *file = g_file_icon_get_file(G_FILE_ICON(icon));
        char *path = g_file_get_path(file);
        copy_text(application->icon, sizeof(application->icon), path);
        g_free(path);
    }
}

static int copy_app_info(GDesktopAppInfo *info, const char *path,
                         Application *application, int allow_no_display)
{
    if (g_desktop_app_info_get_is_hidden(info) ||
        (!allow_no_display && !g_app_info_should_show(G_APP_INFO(info))) ||
        (allow_no_display &&
         !g_desktop_app_info_get_show_in(info, NULL))) {
        return 0;
    }
    char *try_exec = g_desktop_app_info_get_string(info, "TryExec");
    int try_exec_available = try_exec == NULL ||
        executable_available(try_exec);
    g_free(try_exec);
    if (!try_exec_available) {
        return 0;
    }

    copy_text(application->name, sizeof(application->name),
              g_app_info_get_name(G_APP_INFO(info)));
    copy_text(application->exec, sizeof(application->exec),
              g_app_info_get_commandline(G_APP_INFO(info)));
    copy_text(application->executable, sizeof(application->executable),
              g_app_info_get_executable(G_APP_INFO(info)));
    application->terminal =
        g_desktop_app_info_get_boolean(info, "Terminal");
    copy_text(application->categories, sizeof(application->categories),
              g_desktop_app_info_get_categories(info));
    copy_text(application->desktop_id, sizeof(application->desktop_id),
              g_app_info_get_id(G_APP_INFO(info)));
    copy_text(application->path, sizeof(application->path),
              g_desktop_app_info_get_filename(info));
    if (application->path[0] == '\0') {
        copy_text(application->path, sizeof(application->path), path);
    }
    copy_icon(application, g_app_info_get_icon(G_APP_INFO(info)));
    return 1;
}

int application_load_desktop_file(const char *path, Application *application,
                                  int allow_no_display)
{
    if (path == NULL || application == NULL) {
        return 0;
    }
    memset(application, 0, sizeof(*application));
    GDesktopAppInfo *info = g_desktop_app_info_new_from_filename(path);
    if (info == NULL) {
        return 0;
    }
    int loaded = copy_app_info(info, path, application, allow_no_display);
    g_object_unref(info);
    return loaded;
}

static int compare_applications(const void *left, const void *right)
{
    const Application *first = left;
    const Application *second = right;
    return strcasecmp(first->name, second->name);
}

size_t applications_load(Application *applications, size_t capacity)
{
    if (applications == NULL || capacity == 0) {
        return 0;
    }

    size_t count = 0;
    int truncated = 0;
    GList *infos = g_app_info_get_all();
    GHashTable *seen = g_hash_table_new(g_str_hash, g_str_equal);
    for (GList *node = infos; node != NULL; node = node->next) {
        GAppInfo *app_info = node->data;
        if (!G_IS_DESKTOP_APP_INFO(app_info) ||
            !g_app_info_should_show(app_info)) {
            continue;
        }
        const char *id = g_app_info_get_id(app_info);
        if (id == NULL || g_hash_table_contains(seen, id)) {
            continue;
        }
        g_hash_table_add(seen, (gpointer)id);
        if (count == capacity) {
            truncated = 1;
            break;
        }
        Application application = {0};
        if (copy_app_info(G_DESKTOP_APP_INFO(app_info), NULL,
                          &application, 0)) {
            applications[count++] = application;
        }
    }
    g_hash_table_unref(seen);
    g_list_free_full(infos, g_object_unref);
    qsort(applications, count, sizeof(*applications), compare_applications);
    if (truncated) {
        fprintf(stderr, "Application list limit reached (%zu).\n", capacity);
    }
    return count;
}

static int contains_case_insensitive(const char *text, const char *query)
{
    if (query[0] == '\0') {
        return 1;
    }
    for (const char *start = text; *start != '\0'; ++start) {
        const char *left = start;
        const char *right = query;
        while (*left != '\0' && *right != '\0' &&
               tolower((unsigned char)*left) == tolower((unsigned char)*right)) {
            ++left;
            ++right;
        }
        if (*right == '\0') {
            return 1;
        }
    }
    return 0;
}

int application_matches(const Application *application, const char *query)
{
    return contains_case_insensitive(application->name, query) ||
           contains_case_insensitive(application->exec, query);
}

static void application_child_exited(GPid pid, gint status, gpointer data)
{
    (void)status;
    (void)data;
    g_spawn_close_pid(pid);
}

static void application_child_started(GDesktopAppInfo *info, GPid pid,
                                      gpointer data)
{
    (void)info;
    (void)data;
    g_child_watch_add(pid, application_child_exited, NULL);
}

static int launch_arguments(char **arguments)
{
    pid_t child;
    int error = posix_spawnp(&child, arguments[0], NULL, NULL, arguments,
                             environ);
    if (error != 0) {
        fprintf(stderr, "Could not start application %s: %s\n",
                arguments[0], strerror(error));
        return 0;
    }
    g_child_watch_add(child, application_child_exited, NULL);
    return 1;
}

static int launch_desktop_app_info(const Application *application)
{
    GDesktopAppInfo *info = application->path[0] != '\0'
        ? g_desktop_app_info_new_from_filename(application->path)
        : g_desktop_app_info_new(application->desktop_id);
    if (info == NULL) {
        fprintf(stderr, "Could not reload application entry %s\n",
                application->path[0] != '\0' ? application->path :
                                                application->desktop_id);
        return 0;
    }
    GError *error = NULL;
    int launched = g_desktop_app_info_launch_uris_as_manager(
        info, NULL, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD,
        NULL, NULL, application_child_started, NULL, &error);
    if (!launched) {
        fprintf(stderr, "Could not start application %s: %s\n",
                application->name,
                error != NULL ? error->message : "unknown launch error");
    }
    g_clear_error(&error);
    g_object_unref(info);
    return launched;
}

int application_launch_with_catalog(const Application *application,
                                    const Application *applications,
                                    size_t count)
{
    if (application == NULL) {
        fprintf(stderr, "Cannot launch an empty application.\n");
        return 0;
    }
    (void)applications;
    (void)count;
    return launch_desktop_app_info(application);
}

int application_launch(const Application *application)
{
    return application_launch_with_catalog(application, NULL, 0);
}

int application_open_path(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        fprintf(stderr, "Cannot open an empty path.\n");
        return 0;
    }
    if (!executable_available("xdg-open")) {
        fprintf(stderr, "Could not open %s: install xdg-utils for default-app support.\n",
                path);
        return 0;
    }
    char *arguments[] = {"xdg-open", (char *)path, NULL};
    return launch_arguments(arguments);
}

static int has_category(const Application *application, const char *category)
{
    size_t category_length = strlen(category);
    const char *cursor = application->categories;
    while (*cursor != '\0') {
        const char *end = strchr(cursor, ';');
        size_t length = end == NULL ? strlen(cursor) : (size_t)(end - cursor);
        if (length == category_length &&
            strncmp(cursor, category, category_length) == 0) {
            return 1;
        }
        if (end == NULL) {
            break;
        }
        cursor = end + 1;
    }
    return 0;
}

static int known_kind_executable(const Application *application,
                                 ApplicationKind kind)
{
    static const char *const browsers[] = {
        "firefox", "firefox-esr", "chromium", "chromium-browser",
        "google-chrome", "brave", "librewolf", "epiphany"
    };
    static const char *const file_managers[] = {
        "thunar", "pcmanfm", "pcmanfm-qt", "nemo", "dolphin",
        "nautilus", "caja", "xdg-open"
    };
    const char *const *names = kind == APPLICATION_BROWSER
        ? browsers : file_managers;
    size_t count = kind == APPLICATION_BROWSER
        ? sizeof(browsers) / sizeof(browsers[0])
        : sizeof(file_managers) / sizeof(file_managers[0]);

    const char *executable = strrchr(application->executable, '/');
    executable = executable != NULL ? executable + 1 : application->executable;
    for (size_t i = 0; i < count; ++i) {
        if (strcmp(executable, names[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

static int launch_fallback(ApplicationKind kind)
{
    static const char *const browsers[] = {
        "firefox", "firefox-esr", "chromium", "chromium-browser",
        "google-chrome", "brave", "librewolf", "epiphany"
    };
    static const char *const file_managers[] = {
        "xdg-open", "thunar", "pcmanfm", "pcmanfm-qt", "nemo",
        "dolphin", "nautilus", "caja"
    };
    const char *const *names = kind == APPLICATION_BROWSER
        ? browsers : file_managers;
    size_t count = kind == APPLICATION_BROWSER
        ? sizeof(browsers) / sizeof(browsers[0])
        : sizeof(file_managers) / sizeof(file_managers[0]);

    for (size_t i = 0; i < count; ++i) {
        if (!executable_available(names[i])) {
            continue;
        }
        char *arguments[3] = {(char *)names[i], NULL, NULL};
        if (kind == APPLICATION_FILE_MANAGER &&
            (strcmp(names[i], "xdg-open") == 0 ||
             strcmp(names[i], "thunar") == 0 ||
             strcmp(names[i], "pcmanfm") == 0 ||
             strcmp(names[i], "pcmanfm-qt") == 0 ||
             strcmp(names[i], "nemo") == 0 ||
             strcmp(names[i], "dolphin") == 0 ||
             strcmp(names[i], "nautilus") == 0 ||
             strcmp(names[i], "caja") == 0)) {
            const char *home = getenv("HOME");
            arguments[1] = (char *)(home != NULL && home[0] != '\0' ? home : "/");
        }
        return launch_arguments(arguments);
    }
    fprintf(stderr, "No compatible %s application is installed.\n",
            kind == APPLICATION_BROWSER ? "browser" : "file manager");
    return 0;
}

int applications_launch_kind(const Application *applications, size_t count,
                             ApplicationKind kind)
{
    const char *category = kind == APPLICATION_BROWSER
        ? "WebBrowser" : "FileManager";
    for (size_t i = 0; i < count; ++i) {
        if (has_category(&applications[i], category)) {
            return application_launch_with_catalog(&applications[i],
                                                   applications, count);
        }
    }
    for (size_t i = 0; i < count; ++i) {
        if (known_kind_executable(&applications[i], kind)) {
            return application_launch_with_catalog(&applications[i],
                                                   applications, count);
        }
    }
    return launch_fallback(kind);
}

int applications_launch_terminal(const Application *applications, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        if (!applications[i].terminal &&
            has_category(&applications[i], "TerminalEmulator")) {
            return application_launch_with_catalog(&applications[i],
                                                   applications, count);
        }
    }

    static const char *const terminals[] = {
        "xfce4-terminal", "konsole", "xterm", "gnome-terminal",
        "alacritty", "kitty", "foot", "urxvt", "st", "wezterm"
    };
    for (size_t i = 0; i < sizeof(terminals) / sizeof(terminals[0]); ++i) {
        if (executable_available(terminals[i])) {
            char *arguments[] = {(char *)terminals[i], NULL};
            return launch_arguments(arguments);
        }
    }
    fprintf(stderr, "No supported terminal emulator is installed.\n");
    return 0;
}
