#pragma once

// Sound-tab controls, with throttled D-Bus updates during dragging and a
// final-value flush on release.

#include <gtk/gtk.h>

#include "kbus_client.hpp"

namespace takt::ui {

// Volume slider and independent mute button. `client` must outlive the widget.
GtkWidget* create_volume_pill(TaktClient* client);
void volume_pill_set_state(GtkWidget* pill, double volume, bool enabled);

// Tone-pad control wrapper; see settings_logic.hpp for axis mapping.
// `client` must outlive the widget.
GtkWidget* create_tone_pad(TaktClient* client);
void tone_pad_set_value(GtkWidget* pad, double x, double y);
bool tone_pad_is_dragging(GtkWidget* pad);

} // namespace takt::ui
