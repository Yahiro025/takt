#include "sound_controls.hpp"

#include <algorithm>
#include <cmath>

#include "settings_logic.hpp"

namespace takt::ui {
namespace {

constexpr double kPadSize = 176.0;
constexpr double kPillWidth = 64.0;
constexpr double kPillHeight = 176.0;
constexpr int kMuteHeight = 44;
constexpr double kThrottleMs = 33; // ~30/s, per spec

void rounded_rect(cairo_t* cr, double x, double y, double w, double h, double r) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI_2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI_2);
    cairo_arc(cr, x + r, y + h - r, r, M_PI_2, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, 3 * M_PI_2);
    cairo_close_path(cr);
}

// --- Volume pill --------------------------------------------------------

struct PillState {
    TaktClient* client = nullptr;
    GtkWidget* area = nullptr;
    GtkWidget* scale = nullptr;
    GtkWidget* mute = nullptr;
    GtkWidget* popover = nullptr;
    GtkWidget* percentage = nullptr;
    bool enabled = true;
    bool syncing = false;
    bool dragging = false;
    bool hovering = false;
    bool focused = false;
    Throttle throttle{std::chrono::milliseconds(static_cast<int>(kThrottleMs))};
};

void pill_draw(GtkDrawingArea*, cairo_t* cr, int width, int height, gpointer data) {
    auto* st = static_cast<PillState*>(data);

    // White pill base -- the "fill" that shows the level.
    rounded_rect(cr, 0, 0, width, height, width / 2.0);
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.08);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    // Dark translucent track over the *unfilled* portion only (top down to
    // the level), so the current volume reads as "how much white is showing
    // through", not an accent-colored bar.
    const double fill_h = gtk_range_get_value(GTK_RANGE(st->scale)) * height;
    const double unfilled_h = height - fill_h;
    if (unfilled_h > 0.0) {
        cairo_save(cr);
        rounded_rect(cr, 0, 0, width, height, width / 2.0);
        cairo_clip(cr);
        cairo_set_source_rgba(cr, 0, 0, 0, 0.35);
        cairo_rectangle(cr, 0, 0, width, unfilled_h);
        cairo_fill(cr);
        cairo_restore(cr);
    }

}

void pill_feedback(PillState* st) {
    char text[16];
    g_snprintf(text, sizeof text, "%.0f%%", gtk_range_get_value(GTK_RANGE(st->scale)) * 100.0);
    gtk_label_set_text(GTK_LABEL(st->percentage), text);
    if (st->hovering || st->focused || st->dragging)
        gtk_popover_popup(GTK_POPOVER(st->popover));
    else
        gtk_popover_popdown(GTK_POPOVER(st->popover));
}

void pill_set_enabled(PillState* st, bool enabled) {
    st->enabled = enabled;
    const bool syncing = st->syncing;
    st->syncing = true;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(st->mute), !enabled);
    gtk_button_set_icon_name(GTK_BUTTON(st->mute),
                            enabled ? "audio-volume-high-symbolic" : "audio-volume-muted-symbolic");
    gtk_widget_set_tooltip_text(st->mute, enabled ? "Mute sound" : "Unmute sound");
    gtk_accessible_update_property(GTK_ACCESSIBLE(st->mute),
                                   GTK_ACCESSIBLE_PROPERTY_LABEL, "Mute sound", -1);
    st->syncing = syncing;
}

void pill_resume(PillState* st) {
    if (st->enabled) return;
    pill_set_enabled(st, true);
    if (st->client) st->client->set_enabled(true);
}

void pill_send(PillState* st, bool final) {
    if (!st->throttle.should_emit(std::chrono::steady_clock::now(), final)) return;
    if (st->client) st->client->set_volume(gtk_range_get_value(GTK_RANGE(st->scale)));
}

void pill_value_changed(GtkRange*, gpointer data) {
    auto* st = static_cast<PillState*>(data);
    gtk_widget_queue_draw(st->area);
    pill_feedback(st);
    if (st->syncing) return;
    pill_resume(st);
    pill_send(st, !st->dragging);
}

gboolean pill_change_value(GtkRange*, GtkScrollType, double, gpointer data) {
    // A keyboard adjustment at a range boundary must also resume sound.
    pill_resume(static_cast<PillState*>(data));
    return FALSE;
}

void pill_mute_toggled(GtkToggleButton* button, gpointer data) {
    auto* st = static_cast<PillState*>(data);
    if (st->syncing) return;
    const bool enabled = !gtk_toggle_button_get_active(button);
    pill_set_enabled(st, enabled);
    if (st->client) st->client->set_enabled(enabled);
}

void pill_update_from_point(PillState* st, double y) {
    const double height = gtk_widget_get_height(st->scale);
    if (height > 1.0)
        gtk_range_set_value(GTK_RANGE(st->scale), std::clamp(1.0 - y / (height - 1.0), 0.0, 1.0));
}

void pill_drag_begin(GtkGestureDrag* gesture, double, double y, gpointer data) {
    auto* st = static_cast<PillState*>(data);
    gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
    st->dragging = true;
    gtk_widget_grab_focus(st->scale);
    pill_resume(st);
    pill_update_from_point(st, y);
    pill_feedback(st);
}

void pill_drag_update(GtkGestureDrag* gesture, double, double offset_y, gpointer data) {
    double x = 0, y = 0;
    gtk_gesture_drag_get_start_point(gesture, &x, &y);
    pill_update_from_point(static_cast<PillState*>(data), y + offset_y);
}

void pill_drag_end(GtkGestureDrag* gesture, double, double offset_y, gpointer data) {
    auto* st = static_cast<PillState*>(data);
    pill_drag_update(gesture, 0, offset_y, data);
    st->dragging = false;
    pill_send(st, true);
    pill_feedback(st);
}

void pill_drag_cancel(GtkGesture*, GdkEventSequence*, gpointer data) {
    auto* st = static_cast<PillState*>(data);
    st->dragging = false;
    pill_send(st, true);
    pill_feedback(st);
}

void pill_pointer_enter(GtkEventControllerMotion*, double, double, gpointer data) {
    auto* st = static_cast<PillState*>(data);
    st->hovering = true;
    pill_feedback(st);
}

void pill_pointer_leave(GtkEventControllerMotion*, gpointer data) {
    auto* st = static_cast<PillState*>(data);
    st->hovering = false;
    pill_feedback(st);
}

void pill_focus_enter(GtkEventControllerFocus*, gpointer data) {
    auto* st = static_cast<PillState*>(data);
    st->focused = true;
    pill_feedback(st);
}

void pill_focus_leave(GtkEventControllerFocus*, gpointer data) {
    auto* st = static_cast<PillState*>(data);
    st->focused = false;
    pill_feedback(st);
}

// --- Tone pad -------------------------------------------------------------

struct PadState {
    TaktClient* client = nullptr;
    GtkWidget* area = nullptr;
    Tone tone{};
    bool dragging = false;
    bool double_click_sequence = false;
    Throttle throttle{std::chrono::milliseconds(static_cast<int>(kThrottleMs))};
};

void pad_draw(GtkDrawingArea*, cairo_t* cr, int width, int height, gpointer data) {
    auto* st = static_cast<PadState*>(data);
    rounded_rect(cr, 0, 0, width, height, 12.0);
    cairo_set_source_rgb(cr, 0x3D / 255.0, 0x3D / 255.0, 0x3D / 255.0);
    cairo_fill(cr);

    cairo_save(cr);
    rounded_rect(cr, 0, 0, width, height, 12.0);
    cairo_clip(cr);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.08);
    for (int gx = 16; gx < width / 2; gx += 16) {
        for (int gy = 16; gy < height / 2; gy += 16) {
            cairo_new_sub_path(cr);
            cairo_arc(cr, gx, gy, 1.0, 0, 2 * M_PI);
            cairo_new_sub_path(cr);
            cairo_arc(cr, width - gx, gy, 1.0, 0, 2 * M_PI);
            cairo_new_sub_path(cr);
            cairo_arc(cr, gx, height - gy, 1.0, 0, 2 * M_PI);
            cairo_new_sub_path(cr);
            cairo_arc(cr, width - gx, height - gy, 1.0, 0, 2 * M_PI);
            cairo_fill(cr);
        }
    }
    cairo_restore(cr);

    // Knob.
    const auto [px, py] = tone_to_pixel(st->tone, width, height);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_new_sub_path(cr);
    cairo_arc(cr, px, py, 8.5, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.35);
    cairo_set_line_width(cr, 1.0);
    cairo_new_sub_path(cr);
    cairo_arc(cr, px, py, 8.5, 0, 2 * M_PI);
    cairo_stroke(cr);
}

void pad_send(PadState* st, bool final) {
    if (!st->throttle.should_emit(std::chrono::steady_clock::now(), final)) return;
    if (st->client) st->client->set_tone(st->tone.x, st->tone.y);
}

void pad_update_from_point(PadState* st, double px, double py, bool final) {
    st->tone = pixel_to_tone(px, py, gtk_widget_get_width(st->area), gtk_widget_get_height(st->area));
    gtk_widget_queue_draw(st->area);
    pad_send(st, final);
}

void pad_drag_begin(GtkGestureDrag*, double x, double y, gpointer data) {
    auto* st = static_cast<PadState*>(data);
    if (st->double_click_sequence) return;

    st->dragging = true;
    gtk_widget_grab_focus(st->area);
    pad_update_from_point(st, x, y, false);
}

void pad_drag_update(GtkGestureDrag* gesture, double offset_x, double offset_y, gpointer data) {
    auto* st = static_cast<PadState*>(data);
    if (st->double_click_sequence || !st->dragging) return;

    double sx = 0, sy = 0;
    if (!gtk_gesture_drag_get_start_point(gesture, &sx, &sy)) return;
    pad_update_from_point(st, sx + offset_x, sy + offset_y, false);
}

void pad_drag_end(GtkGestureDrag* gesture, double offset_x, double offset_y, gpointer data) {
    auto* st = static_cast<PadState*>(data);
    if (!st->dragging) return;

    double sx = 0, sy = 0;
    if (gtk_gesture_drag_get_start_point(gesture, &sx, &sy))
        pad_update_from_point(st, sx + offset_x, sy + offset_y, true);
    else
        pad_send(st, true);
    st->dragging = false;
}

void pad_drag_cancel(GtkGesture*, GdkEventSequence*, gpointer data) {
    auto* st = static_cast<PadState*>(data);
    if (st->double_click_sequence) {
        st->dragging = false;
        return;
    }
    if (!st->dragging) return;
    st->dragging = false;
    pad_send(st, true);
}

void pad_click_pressed(GtkGestureClick* gesture, gint n_press, double, double, gpointer data) {
    auto* st = static_cast<PadState*>(data);
    if (n_press == 1) st->double_click_sequence = false;
    gtk_widget_grab_focus(st->area);
    if (n_press != 2) return;

    st->double_click_sequence = true;
    st->dragging = false;
    gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
    st->tone = Tone{0.0, 0.0};
    gtk_widget_queue_draw(st->area);
    pad_send(st, true);
}

gboolean pad_key_pressed(GtkEventControllerKey*, guint keyval, guint, GdkModifierType state,
                         gpointer data) {
    auto* st = static_cast<PadState*>(data);
    const double step = (state & GDK_SHIFT_MASK) ? 0.01 : 0.05;
    switch (keyval) {
    case GDK_KEY_Left:  st->tone.x -= step; break;
    case GDK_KEY_Right: st->tone.x += step; break;
    case GDK_KEY_Up:    st->tone.y += step; break;
    case GDK_KEY_Down:  st->tone.y -= step; break;
    case GDK_KEY_Home:  st->tone = Tone{0.0, 0.0}; break;
    default: return FALSE;
    }
    st->tone = clamp_tone(st->tone);
    gtk_widget_queue_draw(st->area);
    pad_send(st, true);
    return TRUE;
}

} // namespace

GtkWidget* create_volume_pill(TaktClient* client) {
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget* label = gtk_label_new("Volume");
    gtk_widget_add_css_class(label, "kb-body");
    gtk_box_append(GTK_BOX(box), label);

    GtkWidget* overlay = gtk_overlay_new();
    gtk_widget_set_size_request(overlay, static_cast<int>(kPillWidth), static_cast<int>(kPillHeight));
    gtk_box_append(GTK_BOX(box), overlay);
    auto* st = new PillState{client};
    g_object_set_data_full(G_OBJECT(box), "pill-state", st, [](gpointer p) { delete static_cast<PillState*>(p); });
    st->area = gtk_drawing_area_new();
    gtk_widget_set_can_target(st->area, FALSE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(st->area), pill_draw, st, nullptr);
    gtk_overlay_set_child(GTK_OVERLAY(overlay), st->area);

    GtkWidget* controls = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), controls);
    st->scale = gtk_scale_new_with_range(GTK_ORIENTATION_VERTICAL, 0, 1, 0.01);
    gtk_widget_add_css_class(st->scale, "kb-volume-track");
    gtk_scale_set_draw_value(GTK_SCALE(st->scale), FALSE);
    gtk_range_set_inverted(GTK_RANGE(st->scale), TRUE);
    gtk_widget_set_vexpand(st->scale, TRUE);
    gtk_widget_set_size_request(st->scale, static_cast<int>(kPillWidth),
                               static_cast<int>(kPillHeight) - kMuteHeight);
    gtk_range_set_value(GTK_RANGE(st->scale), 1.0);
    gtk_accessible_update_property(GTK_ACCESSIBLE(st->scale),
                                   GTK_ACCESSIBLE_PROPERTY_LABEL, "Volume", -1);
    gtk_box_append(GTK_BOX(controls), st->scale);
    st->mute = gtk_toggle_button_new();
    gtk_widget_add_css_class(st->mute, "kb-volume-mute");
    gtk_widget_set_size_request(st->mute, static_cast<int>(kPillWidth), kMuteHeight);
    gtk_box_append(GTK_BOX(controls), st->mute);
    pill_set_enabled(st, true);

    st->popover = gtk_popover_new();
    gtk_widget_add_css_class(st->popover, "kb-volume-feedback");
    gtk_popover_set_autohide(GTK_POPOVER(st->popover), FALSE);
    gtk_popover_set_has_arrow(GTK_POPOVER(st->popover), FALSE);
    gtk_popover_set_position(GTK_POPOVER(st->popover), GTK_POS_LEFT);
    gtk_widget_set_focusable(st->popover, FALSE);
    gtk_widget_set_can_target(st->popover, FALSE);
    st->percentage = gtk_label_new("100%");
    gtk_popover_set_child(GTK_POPOVER(st->popover), st->percentage);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), st->popover);
    const GdkRectangle anchor{0, (static_cast<int>(kPillHeight) - kMuteHeight) / 2, 1, 1};
    gtk_popover_set_pointing_to(GTK_POPOVER(st->popover), &anchor);

    g_signal_connect(st->scale, "value-changed", G_CALLBACK(pill_value_changed), st);
    g_signal_connect(st->scale, "change-value", G_CALLBACK(pill_change_value), st);
    g_signal_connect(st->mute, "toggled", G_CALLBACK(pill_mute_toggled), st);
    GtkGesture* drag = gtk_gesture_drag_new();
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(drag), GTK_PHASE_CAPTURE);
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(drag), GDK_BUTTON_PRIMARY);
    g_signal_connect(drag, "drag-begin", G_CALLBACK(pill_drag_begin), st);
    g_signal_connect(drag, "drag-update", G_CALLBACK(pill_drag_update), st);
    g_signal_connect(drag, "drag-end", G_CALLBACK(pill_drag_end), st);
    g_signal_connect(drag, "cancel", G_CALLBACK(pill_drag_cancel), st);
    gtk_widget_add_controller(st->scale, GTK_EVENT_CONTROLLER(drag));
    GtkEventController* motion = gtk_event_controller_motion_new();
    g_signal_connect(motion, "enter", G_CALLBACK(pill_pointer_enter), st);
    g_signal_connect(motion, "leave", G_CALLBACK(pill_pointer_leave), st);
    gtk_widget_add_controller(st->scale, motion);
    GtkEventController* focus = gtk_event_controller_focus_new();
    g_signal_connect(focus, "enter", G_CALLBACK(pill_focus_enter), st);
    g_signal_connect(focus, "leave", G_CALLBACK(pill_focus_leave), st);
    gtk_widget_add_controller(st->scale, focus);
    return box;
}

void volume_pill_set_state(GtkWidget* pill, double volume, bool enabled) {
    auto* st = static_cast<PillState*>(g_object_get_data(G_OBJECT(pill), "pill-state"));
    st->syncing = true;
    if (!st->dragging) gtk_range_set_value(GTK_RANGE(st->scale), std::clamp(volume, 0.0, 1.0));
    pill_set_enabled(st, enabled);
    st->syncing = false;
}

GtkWidget* create_tone_pad(TaktClient* client) {
    GtkWidget* root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget* top_labels = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_size_request(top_labels, static_cast<int>(kPadSize), -1);
    GtkWidget* warm = gtk_label_new("Warm");
    GtkWidget* bright = gtk_label_new("Bright");
    gtk_widget_add_css_class(warm, "kb-body");
    gtk_widget_add_css_class(bright, "kb-body");
    gtk_widget_set_hexpand(warm, TRUE);
    gtk_widget_set_hexpand(bright, TRUE);
    gtk_label_set_xalign(GTK_LABEL(warm), 0.0);
    gtk_label_set_xalign(GTK_LABEL(bright), 1.0);
    gtk_box_append(GTK_BOX(top_labels), warm);
    gtk_box_append(GTK_BOX(top_labels), bright);
    gtk_box_append(GTK_BOX(root), top_labels);

    GtkWidget* area = gtk_drawing_area_new();
    gtk_widget_set_size_request(area, static_cast<int>(kPadSize), static_cast<int>(kPadSize));
    gtk_widget_add_css_class(area, "kb-tone-pad");
    gtk_widget_set_focusable(area, TRUE);
    gtk_accessible_update_property(GTK_ACCESSIBLE(area),
                                   GTK_ACCESSIBLE_PROPERTY_LABEL, "Tone pad",
                                   GTK_ACCESSIBLE_PROPERTY_DESCRIPTION,
                                   "Left is Thock, right is Clack, up is Bright, and down is Warm. "
                                   "Arrow keys adjust; Shift uses fine steps; Home resets to neutral.",
                                   -1);
    auto* st = new PadState{client, area};
    g_object_set_data_full(G_OBJECT(root), "pad-state", st,
                           [](gpointer p) { delete static_cast<PadState*>(p); });
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), pad_draw, st, nullptr);
    gtk_box_append(GTK_BOX(root), area);

    GtkWidget* bottom_labels = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_size_request(bottom_labels, static_cast<int>(kPadSize), -1);
    GtkWidget* thock = gtk_label_new("Thock");
    GtkWidget* clack = gtk_label_new("Clack");
    gtk_widget_add_css_class(thock, "kb-body");
    gtk_widget_add_css_class(clack, "kb-body");
    gtk_widget_set_hexpand(thock, TRUE);
    gtk_widget_set_hexpand(clack, TRUE);
    gtk_label_set_xalign(GTK_LABEL(thock), 0.0);
    gtk_label_set_xalign(GTK_LABEL(clack), 1.0);
    gtk_box_append(GTK_BOX(bottom_labels), thock);
    gtk_box_append(GTK_BOX(bottom_labels), clack);
    gtk_box_append(GTK_BOX(root), bottom_labels);

    GtkGesture* drag = gtk_gesture_drag_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(drag), GDK_BUTTON_PRIMARY);
    g_signal_connect(drag, "drag-begin", G_CALLBACK(pad_drag_begin), st);
    g_signal_connect(drag, "drag-update", G_CALLBACK(pad_drag_update), st);
    g_signal_connect(drag, "drag-end", G_CALLBACK(pad_drag_end), st);
    g_signal_connect(drag, "cancel", G_CALLBACK(pad_drag_cancel), st);
    gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(drag));

    GtkGesture* click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_PRIMARY);
    g_signal_connect(click, "pressed", G_CALLBACK(pad_click_pressed), st);
    gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(click));

    GtkEventController* keys = gtk_event_controller_key_new();
    g_signal_connect(keys, "key-pressed", G_CALLBACK(pad_key_pressed), st);
    gtk_widget_add_controller(area, keys);
    return root;
}

void tone_pad_set_value(GtkWidget* pad, double x, double y) {
    auto* st = static_cast<PadState*>(g_object_get_data(G_OBJECT(pad), "pad-state"));
    st->tone = clamp_tone(Tone{x, y});
    gtk_widget_queue_draw(st->area);
}

bool tone_pad_is_dragging(GtkWidget* pad) {
    auto* st = static_cast<PadState*>(g_object_get_data(G_OBJECT(pad), "pad-state"));
    return st->dragging;
}

} // namespace takt::ui
