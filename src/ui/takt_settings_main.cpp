// takt-settings: GTK4 settings window for TAKT. Talks to the running
// `takt` engine only over D-Bus (org.takt.Control1); no audio, input or
// engine code linked into this process. Single-instance via GtkApplication's
// default GApplication uniqueness (app id org.takt.Settings).

#include <gtk/gtk.h>

#include "app.hpp"

namespace {

void activate(GtkApplication* app, gpointer user_data) {
    auto* ctx = static_cast<takt::ui::AppContext*>(user_data);
    GtkWidget* window = takt::ui::build_window(app, *ctx);
    gtk_window_present(GTK_WINDOW(window));
}

} // namespace

int main(int argc, char** argv) {
    // The GL/Vulkan renderers pull in the Intel and NVIDIA driver stacks
    // (~29 MB private) and fail to realize on Windows anyway ("requires
    // Direct Composition"). This window draws nothing GL can help with.
    if (!g_getenv("GSK_RENDERER")) g_setenv("GSK_RENDERER", "cairo", TRUE);
    GtkApplication* app = gtk_application_new("org.takt.Settings", G_APPLICATION_DEFAULT_FLAGS);
    takt::ui::AppContext ctx;
    g_signal_connect(app, "activate", G_CALLBACK(activate), &ctx);
    const int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
