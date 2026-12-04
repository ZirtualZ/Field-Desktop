#define _POSIX_C_SOURCE 200809L

#include <X11/Xlib.h>

#include <stddef.h>
#include <stdio.h>
#include <time.h>

enum { TEST_WINDOW_COUNT = 140 };

int main(void)
{
    Display *display = XOpenDisplay(NULL);
    if (display == NULL) {
        fprintf(stderr, "Could not open X11 display for WM capacity test.\n");
        return 1;
    }
    Window root = DefaultRootWindow(display);
    Window windows[TEST_WINDOW_COUNT];
    for (size_t i = 0; i < TEST_WINDOW_COUNT; ++i) {
        windows[i] = XCreateSimpleWindow(display, root, 0, 0, 160, 100, 0,
                                         0, 0);
        char title[48];
        snprintf(title, sizeof(title), "WM capacity test %zu", i);
        XStoreName(display, windows[i], title);
        XMapWindow(display, windows[i]);
    }
    XSync(display, False);

    struct timespec start;
    clock_gettime(CLOCK_MONOTONIC, &start);
    size_t mapped = 0;
    do {
        mapped = 0;
        for (size_t i = 0; i < TEST_WINDOW_COUNT; ++i) {
            XWindowAttributes attributes;
            if (XGetWindowAttributes(display, windows[i], &attributes) &&
                attributes.map_state == IsViewable) {
                ++mapped;
            }
        }
        if (mapped == TEST_WINDOW_COUNT) {
            break;
        }
        struct timespec pause = {.tv_nsec = 10000000};
        nanosleep(&pause, NULL);
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        if (now.tv_sec - start.tv_sec >= 5) {
            break;
        }
    } while (mapped < TEST_WINDOW_COUNT);

    for (size_t i = 0; i < TEST_WINDOW_COUNT; ++i) {
        XDestroyWindow(display, windows[i]);
    }
    XSync(display, False);
    XCloseDisplay(display);

    if (mapped != TEST_WINDOW_COUNT) {
        fprintf(stderr, "WM mapped %zu of %d windows; expected all.\n",
                mapped, TEST_WINDOW_COUNT);
        return 1;
    }
    printf("WM capacity check passed (%d simultaneously viewable windows).\n",
           TEST_WINDOW_COUNT);
    return 0;
}