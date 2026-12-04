#define _POSIX_C_SOURCE 200809L

#include "../src/applications.h"
#include "../src/appearance.h"
#include "../src/desktop_items.h"
#include "../src/user_config.h"

#include <glib/gstdio.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int failures;

#define CHECK(condition, message) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "FAIL: %s\n", message); \
            ++failures; \
        } \
    } while (0)

static char *make_temp_directory(const char *template)
{
    char *path = g_strdup_printf("%s/%s", g_get_tmp_dir(), template);
    if (path == NULL || g_mkdtemp(path) == NULL) {
        g_free(path);
        return NULL;
    }
    return path;
}

static int write_file(const char *path, const char *contents)
{
    GError *error = NULL;
    gboolean written = g_file_set_contents(path, contents, -1, &error);
    if (!written) {
        fprintf(stderr, "Could not create test fixture %s: %s\n", path,
                error != NULL ? error->message : "unknown error");
    }
    g_clear_error(&error);
    return written;
}

static void remove_tree(const char *path)
{
      GDir *directory = g_dir_open(path, 0, NULL);
      if (directory == NULL) {
            g_remove(path);
            return;
      }
      const char *entry;
      while ((entry = g_dir_read_name(directory)) != NULL) {
            char *child = g_build_filename(path, entry, NULL);
            if (g_file_test(child, G_FILE_TEST_IS_DIR)) {
                  remove_tree(child);
            } else {
                  g_remove(child);
            }
            g_free(child);
      }
      g_dir_close(directory);
      g_rmdir(path);
}

static void check_config_and_appearance(const char *root)
{
    char *config_home = g_build_filename(root, "config", NULL);
    g_setenv("XDG_CONFIG_HOME", config_home, TRUE);

    char *path = field_config_path("features");
    char *expected = g_build_filename(config_home, "simple-desktop",
                                      "features", NULL);
    CHECK(path != NULL && g_strcmp0(path, expected) == 0,
          "config paths honor XDG_CONFIG_HOME");
    CHECK(field_config_write_atomic(path,
          "top_panel=1\ndesktop_files=0\ntaskbar=1\nicon_theme=test\n"),
          "atomic config write succeeds");
    struct stat attributes;
    CHECK(stat(path, &attributes) == 0 && (attributes.st_mode & 0777) == 0600,
          "config file is private to the user");

    Appearance appearance = {0};
    appearance.theme = 2;
    appearance.background = 1;
    CHECK(appearance_save(&appearance), "appearance saves atomically");
    Appearance loaded;
    appearance_init(&loaded);
    CHECK(loaded.theme == 2 && loaded.background == 1,
          "appearance round-trips from the XDG config path");

    g_free(path);
    g_free(expected);
    g_free(config_home);
}

static void check_applications(const char *root)
{
    char *data_home = g_build_filename(root, "data", NULL);
    char *data_dirs = g_build_filename(root, "system", NULL);
    char *user_apps = g_build_filename(data_home, "applications", NULL);
    char *nested_apps = g_build_filename(user_apps, "Utilities", NULL);
    char *system_apps = g_build_filename(data_dirs, "applications", NULL);
    g_mkdir_with_parents(nested_apps, 0700);
    g_mkdir_with_parents(system_apps, 0700);
    g_setenv("XDG_DATA_HOME", data_home, TRUE);
    g_setenv("XDG_DATA_DIRS", data_dirs, TRUE);
    g_setenv("LANGUAGE", "fr", TRUE);

    char *app_path = g_build_filename(nested_apps, "localized.desktop", NULL);
    const char *app_contents =
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=Fallback name\n"
        "Name[fr]=Nom localise\n"
        "Exec=/bin/echo \"hello world\" %c %k %%\n"
        "TryExec=/bin/echo\n"
        "Icon=utilities-terminal\n"
        "Categories=Utility;TerminalEmulator;\n";
    CHECK(write_file(app_path, app_contents), "write localized app fixture");

    char *hidden_user = g_build_filename(user_apps, "shadow.desktop", NULL);
    char *hidden_system = g_build_filename(system_apps, "shadow.desktop", NULL);
            char *terminal_path = g_build_filename(user_apps, "terminal.desktop", NULL);
            char *missing_path = g_build_filename(user_apps, "missing.desktop", NULL);
            char *nodisplay_path = g_build_filename(user_apps, "nodisplay.desktop", NULL);
    CHECK(write_file(hidden_user,
          "[Desktop Entry]\nType=Application\nName=Hidden override\n"
          "Exec=/bin/echo hidden\nHidden=true\n"),
          "write hidden user override");
    CHECK(write_file(hidden_system,
          "[Desktop Entry]\nType=Application\nName=System fallback\n"
          "Exec=/bin/echo system\n"), "write system fallback fixture");
    CHECK(write_file(terminal_path,
          "[Desktop Entry]\nType=Application\nName=Terminal only\n"
          "Exec=/bin/echo terminal\nTerminal=true\n"),
          "write terminal-only fixture");
    CHECK(write_file(missing_path,
          "[Desktop Entry]\nType=Application\nName=Missing executable\n"
          "Exec=/bin/echo missing\nTryExec=/field-desktop-does-not-exist\n"),
          "write missing executable fixture");
    CHECK(write_file(nodisplay_path,
          "[Desktop Entry]\nType=Application\nName=No menu entry\n"
          "Exec=/bin/echo nodisplay\nNoDisplay=true\n"),
          "write NoDisplay fixture");

    char *short_lived_path = g_build_filename(user_apps, "short-lived.desktop",
                                               NULL);
    CHECK(write_file(short_lived_path,
          "[Desktop Entry]\nType=Application\nName=Short lived\n"
          "Exec=/bin/true\n"), "write child process fixture");

    Application application;
    CHECK(application_load_desktop_file(app_path, &application, 0),
          "GDesktopAppInfo accepts valid desktop entries");
    CHECK(strcmp(application.name, "Nom localise") == 0,
          "localized desktop-entry name is selected");
    CHECK(strcmp(application.executable, "echo") == 0 ||
          strcmp(application.executable, "/bin/echo") == 0,
          "desktop-entry executable is retained");
    CHECK(strcmp(application.icon, "utilities-terminal") == 0,
          "themed icon name is retained");
    CHECK(!application_load_desktop_file(nodisplay_path, &application, 0),
          "NoDisplay entries are excluded from normal launcher loading");
    CHECK(application_load_desktop_file(nodisplay_path, &application, 1),
          "explicit desktop items may load NoDisplay entries");

    Application applications[16];
    size_t count = applications_load(applications,
                                     sizeof(applications) / sizeof(applications[0]));
    int found_localized = 0;
    int found_hidden = 0;
            int found_terminal = 0;
            int found_missing = 0;
            int found_nodisplay = 0;
    for (size_t i = 0; i < count; ++i) {
        found_localized |= strcmp(applications[i].name, "Nom localise") == 0;
        found_hidden |= strcmp(applications[i].name, "System fallback") == 0;
            found_terminal |= strcmp(applications[i].name, "Terminal only") == 0;
            found_missing |= strcmp(applications[i].name,
                                                "Missing executable") == 0;
            found_nodisplay |= strcmp(applications[i].name, "No menu entry") == 0;
    }
    CHECK(found_localized, "application discovery includes nested XDG entries");
    CHECK(!found_hidden, "hidden user entry masks the lower-priority system app");
    CHECK(found_terminal, "Terminal=true entries remain available in launcher");
    CHECK(!found_missing, "missing TryExec entries remain excluded");
    CHECK(!found_nodisplay,
          "NoDisplay entries are excluded from application discovery");
    Application terminal_application;
    CHECK(application_load_desktop_file(terminal_path, &terminal_application, 0) &&
          terminal_application.terminal,
          "Terminal=true metadata is preserved for GIO terminal launching");

    Application short_lived;
    CHECK(application_load_desktop_file(short_lived_path, &short_lived, 0),
          "short-lived application entry loads");
    CHECK(application_launch(&short_lived), "short-lived app launch succeeds");
    gint64 deadline = g_get_monotonic_time() + G_TIME_SPAN_SECOND;
    while (g_get_monotonic_time() < deadline) {
        while (g_main_context_iteration(NULL, FALSE)) {
        }
        g_usleep(1000);
    }
    errno = 0;
    CHECK(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD,
          "short-lived application is reaped without a zombie");

    g_free(app_path);
    g_free(hidden_user);
    g_free(hidden_system);
            g_free(terminal_path);
            g_free(missing_path);
            g_free(nodisplay_path);
    g_free(short_lived_path);
    g_free(data_home);
    g_free(data_dirs);
    g_free(user_apps);
    g_free(nested_apps);
    g_free(system_apps);
}

static void check_desktop_watch_recovery(const char *root)
{
    char *home = g_build_filename(root, "home", NULL);
    char *desktop_path = g_build_filename(home, "Desktop", NULL);
    char *item_path = g_build_filename(desktop_path, "note.txt", NULL);
    g_mkdir_with_parents(home, 0700);
    g_setenv("HOME", home, TRUE);

    DesktopItems desktop;
    CHECK(desktop_items_init(&desktop, 8),
          "desktop watcher initializes when Desktop is absent");
    CHECK(desktop.watch_fd >= 0 && desktop.parent_watch_id >= 0,
          "missing Desktop folder is watched through its parent");

    CHECK(g_mkdir(desktop_path, 0700) == 0,
          "Desktop folder can be recreated");
    desktop_items_handle_changes(&desktop);
    CHECK(write_file(item_path, "first\n"), "create monitored desktop item");
    CHECK(desktop_items_handle_changes(&desktop) > 0 && desktop.count == 1,
          "new items are observed after initial folder creation");

    CHECK(g_remove(item_path) == 0 && g_rmdir(desktop_path) == 0,
          "remove watched item and folder");
    CHECK(desktop_items_handle_changes(&desktop) > 0 && desktop.count == 0,
          "folder removal clears stale items");

    CHECK(g_mkdir(desktop_path, 0700) == 0,
          "recreate Desktop after watch invalidation");
    CHECK(write_file(item_path, "second\n"),
          "create item in recovered Desktop folder");
    CHECK(desktop_items_handle_changes(&desktop) > 0 && desktop.count == 1,
          "watcher reattaches and reports items after folder recreation");

    desktop_items_destroy(&desktop);
    g_remove(item_path);
    g_rmdir(desktop_path);
    g_rmdir(home);
    g_free(home);
    g_free(desktop_path);
    g_free(item_path);
}

int main(void)
{
    char *root = make_temp_directory("field-desktop-check-XXXXXX");
    if (root == NULL) {
        fprintf(stderr, "Could not create test directory.\n");
        return 1;
    }
    check_config_and_appearance(root);
    check_applications(root);
    check_desktop_watch_recovery(root);
    if (failures != 0) {
        fprintf(stderr, "%d core test(s) failed.\n", failures);
    }
            remove_tree(root);
            g_free(root);
    return failures == 0 ? 0 : 1;
}