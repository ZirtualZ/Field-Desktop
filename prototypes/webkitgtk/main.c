#define _POSIX_C_SOURCE 200809L

#include <gtk/gtk.h>
#include <webkit2/webkit2.h>

#include <stdio.h>

static char *content_uri;

static void title_changed(WebKitWebView *view, GParamSpec *property,
                          gpointer data)
{
    const char *title = webkit_web_view_get_title(view);
    if (title != NULL) {
        gtk_window_set_title(GTK_WINDOW(data), title);
    }
    (void)property;
}

static void activate(GtkApplication *application, gpointer data)
{
    GtkWidget *window = gtk_application_window_new(application);
    gtk_window_set_title(GTK_WINDOW(window), "Field HTML Prototype");
    gtk_window_set_default_size(GTK_WINDOW(window), 1024, 720);

    GtkWidget *view = webkit_web_view_new();
    WebKitSettings *settings = webkit_web_view_get_settings(
        WEBKIT_WEB_VIEW(view));
    g_object_set(settings,
                 "enable-developer-extras", FALSE,
                 "javascript-can-open-windows-automatically", FALSE,
                 NULL);
    g_signal_connect(view, "notify::title", G_CALLBACK(title_changed), window);
    gtk_container_add(GTK_CONTAINER(window), view);
    webkit_web_view_load_uri(WEBKIT_WEB_VIEW(view), content_uri);
    gtk_widget_show_all(window);
    (void)data;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] :
        "prototypes/webkitgtk/index.html";
    char *absolute_path = g_canonicalize_filename(path, NULL);
    GError *error = NULL;
    content_uri = g_filename_to_uri(absolute_path, NULL, &error);
    g_free(absolute_path);
    if (content_uri == NULL) {
        fprintf(stderr, "Could not load prototype page: %s\n",
                error != NULL ? error->message : "invalid file path");
        g_clear_error(&error);
        return 1;
    }

    GtkApplication *application = gtk_application_new(
        "org.fielddesktop.webkit-prototype", G_APPLICATION_NON_UNIQUE);
    g_signal_connect(application, "activate", G_CALLBACK(activate), NULL);
    char *application_argv[] = {argv[0], NULL};
    int result = g_application_run(G_APPLICATION(application), 1,
                                   application_argv);
    g_object_unref(application);
    g_free(content_uri);
    return result;
}