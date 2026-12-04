#define _POSIX_C_SOURCE 200809L

#include "desktop_items.h"

#include "applications.h"

#include <glib.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

static int compare_items(const void *left, const void *right)
{
    const DesktopItem *first = left;
    const DesktopItem *second = right;
    if (first->is_directory != second->is_directory) {
        return second->is_directory - first->is_directory;
    }
    return strcasecmp(first->name, second->name);
}

int desktop_items_refresh(DesktopItems *desktop)
{
    if (desktop == NULL || desktop->items == NULL || desktop->directory[0] == '\0') {
        return 0;
    }
    DIR *directory = opendir(desktop->directory);
    if (directory == NULL) {
        if (errno != ENOENT) {
            perror("Could not read Desktop folder");
        } else {
            desktop->count = 0;
        }
        return errno == ENOENT;
    }

    DesktopItem *items = calloc(desktop->capacity, sizeof(*items));
    if (items == NULL) {
        perror("Could not allocate Desktop folder refresh buffer");
        closedir(directory);
        return 0;
    }
    size_t count = 0;
    int truncated = 0;
    struct dirent *entry;
    for (;;) {
        errno = 0;
        entry = readdir(directory);
        if (entry == NULL) {
            break;
        }
        if (entry->d_name[0] == '.') {
            continue;
        }
        if (count >= desktop->capacity) {
            truncated = 1;
            continue;
        }
        char path[DESKTOP_ITEM_PATH_SIZE];
        int length = snprintf(path, sizeof(path), "%s/%s",
                              desktop->directory, entry->d_name);
        if (length < 0 || (size_t)length >= sizeof(path)) {
            continue;
        }
        struct stat attributes;
        if (stat(path, &attributes) != 0) {
            continue;
        }
        DesktopItem *item = &items[count];
        char *display_name = g_filename_display_name(entry->d_name);
        if (display_name == NULL) {
            continue;
        }
        g_strlcpy(item->name, display_name, sizeof(item->name));
        g_free(display_name);
        snprintf(item->path, sizeof(item->path), "%s", path);
        item->is_directory = S_ISDIR(attributes.st_mode);
        size_t name_length = strlen(entry->d_name);
        item->is_desktop_entry = name_length > 8 &&
            strcmp(entry->d_name + name_length - 8, ".desktop") == 0;
        ++count;
    }
    int read_error = errno;
    closedir(directory);
    if (read_error != 0) {
        errno = read_error;
        perror("Could not finish reading Desktop folder");
        free(items);
        return 0;
    }
    qsort(items, count, sizeof(*items), compare_items);
    memcpy(desktop->items, items, count * sizeof(*items));
    desktop->count = count;
    free(items);
    if (truncated) {
        fprintf(stderr, "Desktop folder item limit reached (%zu).\n",
                desktop->capacity);
    }
    return 1;
}

int desktop_items_watch(DesktopItems *desktop)
{
    if (desktop == NULL || desktop->directory[0] == '\0' ||
        desktop->parent_directory[0] == '\0') {
        return 0;
    }
    if (desktop->watch_fd >= 0) {
        close(desktop->watch_fd);
    }
    desktop->watch_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    desktop->watch_id = -1;
    desktop->parent_watch_id = -1;
    if (desktop->watch_fd < 0) {
        return 0;
    }

    uint32_t mask = IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO |
        IN_CLOSE_WRITE | IN_ATTRIB | IN_DELETE_SELF | IN_MOVE_SELF;
    desktop->parent_watch_id = inotify_add_watch(
        desktop->watch_fd, desktop->parent_directory, mask | IN_ONLYDIR);
    desktop->watch_id = inotify_add_watch(
        desktop->watch_fd, desktop->directory, mask | IN_ONLYDIR);
    if (desktop->parent_watch_id < 0 && desktop->watch_id < 0) {
        close(desktop->watch_fd);
        desktop->watch_fd = -1;
        return 0;
    }
    return 1;
}

int desktop_items_init(DesktopItems *desktop, size_t capacity)
{
    if (desktop == NULL || capacity == 0) {
        return 0;
    }
    memset(desktop, 0, sizeof(*desktop));
    desktop->watch_fd = -1;
    desktop->watch_id = -1;
    desktop->parent_watch_id = -1;
    const char *home = getenv("HOME");
    if (home == NULL || home[0] == '\0') {
        fprintf(stderr, "Desktop folder unavailable: HOME is not set.\n");
        return 0;
    }
    int length = snprintf(desktop->directory, sizeof(desktop->directory),
                          "%s/Desktop", home);
    if (length < 0 || (size_t)length >= sizeof(desktop->directory)) {
        fprintf(stderr, "Desktop folder path is too long.\n");
        return 0;
    }
    length = snprintf(desktop->parent_directory,
                      sizeof(desktop->parent_directory), "%s", home);
    if (length < 0 || (size_t)length >= sizeof(desktop->parent_directory)) {
        fprintf(stderr, "Desktop folder parent path is too long.\n");
        return 0;
    }
    desktop->items = calloc(capacity, sizeof(*desktop->items));
    if (desktop->items == NULL) {
        perror("Could not allocate Desktop folder items");
        return 0;
    }
    desktop->capacity = capacity;
    if (!desktop_items_refresh(desktop)) {
        free(desktop->items);
        memset(desktop, 0, sizeof(*desktop));
        desktop->watch_fd = -1;
        desktop->watch_id = -1;
        desktop->parent_watch_id = -1;
        return 0;
    }

    (void)desktop_items_watch(desktop);
    return 1;
}

void desktop_items_destroy(DesktopItems *desktop)
{
    if (desktop == NULL) {
        return;
    }
    if (desktop->watch_fd >= 0) {
        if (desktop->watch_id >= 0) {
            inotify_rm_watch(desktop->watch_fd, desktop->watch_id);
        }
        if (desktop->parent_watch_id >= 0) {
            inotify_rm_watch(desktop->watch_fd, desktop->parent_watch_id);
        }
        close(desktop->watch_fd);
    }
    free(desktop->items);
    memset(desktop, 0, sizeof(*desktop));
    desktop->watch_fd = -1;
    desktop->watch_id = -1;
    desktop->parent_watch_id = -1;
}

int desktop_items_handle_changes(DesktopItems *desktop)
{
    if (desktop == NULL || desktop->watch_fd < 0) {
        return 0;
    }
    union {
        struct inotify_event align;
        char data[4096];
    } events;
    int changed = 0;
    for (;;) {
        ssize_t bytes = read(desktop->watch_fd, events.data,
                             sizeof(events.data));
        if (bytes < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            }
            if (errno == EINTR) {
                continue;
            }
            perror("Could not read Desktop folder changes");
            return -1;
        }
        if (bytes == 0) {
            break;
        }
        for (size_t offset = 0; offset < (size_t)bytes;) {
            struct inotify_event *event =
                (struct inotify_event *)(events.data + offset);
            size_t event_size = sizeof(*event) + event->len;
            if (event_size > (size_t)bytes - offset) {
                return -1;
            }
            if ((event->mask & IN_Q_OVERFLOW) != 0) {
                changed = 1;
            } else if (event->wd == desktop->watch_id) {
                changed = 1;
                if ((event->mask & (IN_IGNORED | IN_DELETE_SELF |
                                    IN_MOVE_SELF)) != 0) {
                    desktop->watch_id = -1;
                }
            } else if (event->wd == desktop->parent_watch_id) {
                if ((event->mask & (IN_IGNORED | IN_DELETE_SELF |
                                    IN_MOVE_SELF)) != 0) {
                    desktop->parent_watch_id = -1;
                }
                if (event->len > 0 && strcmp(event->name, "Desktop") == 0) {
                    changed = 1;
                    if ((event->mask & (IN_DELETE | IN_MOVED_FROM)) != 0) {
                        if (desktop->watch_id >= 0) {
                            inotify_rm_watch(desktop->watch_fd,
                                             desktop->watch_id);
                        }
                        desktop->watch_id = -1;
                    }
                }
            }
            offset += event_size;
        }
    }
    if (desktop->parent_watch_id < 0) {
        desktop->parent_watch_id = inotify_add_watch(
            desktop->watch_fd, desktop->parent_directory,
            IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO |
            IN_ATTRIB | IN_DELETE_SELF | IN_MOVE_SELF | IN_ONLYDIR);
    }
    if (desktop->watch_id < 0) {
        desktop->watch_id = inotify_add_watch(
            desktop->watch_fd, desktop->directory,
            IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO |
            IN_CLOSE_WRITE | IN_ATTRIB | IN_DELETE_SELF | IN_MOVE_SELF |
            IN_ONLYDIR);
    }
    return changed ? (desktop_items_refresh(desktop) ? 1 : -1) : 0;
}

const DesktopItem *desktop_items_get(const DesktopItems *desktop, size_t index)
{
    return desktop != NULL && index < desktop->count
        ? &desktop->items[index] : NULL;
}

int desktop_item_open(const DesktopItem *item,
                      const Application *applications, size_t count)
{
    if (item == NULL || item->path[0] == '\0') {
        return 0;
    }
    if (item->is_desktop_entry) {
        Application application;
        if (!application_load_desktop_file(item->path, &application, 0)) {
            fprintf(stderr, "Desktop entry is not a launchable application: %s\n",
                    item->path);
            return 0;
        }
        return application_launch_with_catalog(&application, applications,
                                               count);
    }
    return application_open_path(item->path);
}
