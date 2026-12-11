#include "ui/sound_controls.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>

namespace {
GtkWidget* find_widget(GtkWidget* root, GType type) {
    if (G_TYPE_CHECK_INSTANCE_TYPE(root, type)) return root;
    for (auto* child = gtk_widget_get_first_child(root); child; child = gtk_widget_get_next_sibling(child)) {
        if (auto* match = find_widget(child, type)) return match;
    }
    return nullptr;
}
}

int main() {
    if (!gtk_init_check()) return 77;
    auto* pill = takt::ui::create_volume_pill(nullptr);
    g_object_ref_sink(pill);
    takt::ui::volume_pill_set_state(pill, 0.65, true);
    auto* range = find_widget(pill, GTK_TYPE_RANGE);
    auto* mute = find_widget(pill, GTK_TYPE_TOGGLE_BUTTON);
    assert(range && mute);
    assert(std::abs(gtk_range_get_value(GTK_RANGE(range)) - 0.65) < 1e-9);

    g_signal_emit_by_name(mute, "clicked");
    assert(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(mute)));
    assert(std::abs(gtk_range_get_value(GTK_RANGE(range)) - 0.65) < 1e-9);
    g_signal_emit_by_name(range, "move-slider", GTK_SCROLL_STEP_UP);
    assert(!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(mute)));
    assert(std::abs(gtk_range_get_value(GTK_RANGE(range)) - 0.66) < 1e-9);

    gtk_range_set_value(GTK_RANGE(range), 1.0);
    g_signal_emit_by_name(mute, "clicked");
    g_signal_emit_by_name(range, "move-slider", GTK_SCROLL_STEP_UP);
    assert(!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(mute)));
    assert(gtk_range_get_value(GTK_RANGE(range)) == 1.0);
    gtk_range_set_value(GTK_RANGE(range), 0.0);
    g_signal_emit_by_name(range, "move-slider", GTK_SCROLL_STEP_DOWN);
    assert(gtk_range_get_value(GTK_RANGE(range)) == 0.0);
    takt::ui::volume_pill_set_state(pill, 0.31, false);
    assert(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(mute)));
    assert(std::abs(gtk_range_get_value(GTK_RANGE(range)) - 0.31) < 1e-9);
    g_signal_emit_by_name(mute, "clicked");
    assert(!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(mute)));
    assert(std::abs(gtk_range_get_value(GTK_RANGE(range)) - 0.31) < 1e-9);
    auto* window = gtk_window_new();
    gtk_window_set_child(GTK_WINDOW(window), pill);
    gtk_window_present(GTK_WINDOW(window));
    const auto deadline = g_get_monotonic_time() + 200000;
    while (g_get_monotonic_time() < deadline) {
        while (g_main_context_iteration(nullptr, FALSE)) {}
        g_usleep(1000);
    }
    auto* controllers = gtk_widget_observe_controllers(range);
    GtkGestureDrag* drag = nullptr;
    for (guint i = 0; i < g_list_model_get_n_items(controllers); ++i) {
        auto* controller = GTK_EVENT_CONTROLLER(g_list_model_get_item(controllers, i));
        if (GTK_IS_GESTURE_DRAG(controller) &&
            gtk_event_controller_get_propagation_phase(controller) == GTK_PHASE_CAPTURE) {
            drag = GTK_GESTURE_DRAG(controller);
            break;
        }
        g_object_unref(controller);
    }
    assert(drag);
    g_signal_emit_by_name(mute, "clicked");
    g_signal_emit_by_name(drag, "drag-begin", 32.0, gtk_widget_get_height(range) - 1.0);
    assert(gtk_range_get_value(GTK_RANGE(range)) == 0.0);
    assert(!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(mute)));
    g_signal_emit_by_name(drag, "cancel", nullptr);
    g_signal_emit_by_name(drag, "drag-begin", 32.0, 0.0);
    assert(gtk_range_get_value(GTK_RANGE(range)) == 1.0);
    g_signal_emit_by_name(drag, "cancel", nullptr);
    g_object_unref(drag);
    g_object_unref(controllers);
    gtk_window_destroy(GTK_WINDOW(window));
    g_object_unref(pill);
    std::puts("sound_controls_test: mute preserves volume; adjusting unmutes; endpoints reachable");
}
