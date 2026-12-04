#include "user_config.h"

#include <stdio.h>

char *field_config_path(const char *name)
{
    if (name == NULL || name[0] == '\0') {
        return NULL;
    }
    return g_build_filename(g_get_user_config_dir(), "simple-desktop", name,
                            NULL);
}

int field_config_write_atomic(const char *path, const char *contents)
{
    if (path == NULL || contents == NULL) {
        return 0;
    }
    char *directory = g_path_get_dirname(path);
    if (g_mkdir_with_parents(directory, 0700) != 0) {
        fprintf(stderr, "Could not create settings directory %s.\n", directory);
        g_free(directory);
        return 0;
    }
    g_free(directory);

    GError *error = NULL;
    gboolean written = g_file_set_contents_full(
        path, contents, -1,
        G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE,
        0600, &error);
    if (!written) {
        fprintf(stderr, "Could not atomically save settings %s: %s\n", path,
                error != NULL ? error->message : "unknown file error");
        g_clear_error(&error);
        return 0;
    }
    return 1;
}