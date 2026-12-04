#ifndef FIELD_DESKTOP_USER_CONFIG_H
#define FIELD_DESKTOP_USER_CONFIG_H

#include <glib.h>

char *field_config_path(const char *name);
int field_config_write_atomic(const char *path, const char *contents);

#endif