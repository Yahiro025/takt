#include "control_service.hpp"

#include <gio/gio.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <optional>
#include <string_view>
#include <utility>

namespace takt {
struct ControlService::State {
    std::string bus_name;
    ControlHandlers handlers;
    GDBusConnection* connection = nullptr;
    GDBusNodeInfo* introspection = nullptr;
    guint registration_id = 0;
    guint owner_id = 0;
    bool name_ready = false;
    bool acquired = false;
    std::string error;

    ~State() {
        if (introspection) g_dbus_node_info_unref(introspection);
        if (connection) g_object_unref(connection);
    }
};
namespace {

constexpr const char* kObjectPath = "/org/takt/Takt";
constexpr const char* kInterface = "org.takt.Control1";
constexpr const char* kInvalidArgumentError = "org.takt.Error.InvalidArgument";
constexpr const char* kProfileFailedError = "org.takt.Error.ProfileFailed";
constexpr const char* kFailedError = "org.takt.Error.Failed";
constexpr const char* kServiceUnknownError = "org.freedesktop.DBus.Error.ServiceUnknown";
constexpr auto kCtlTimeoutMs = 2000;

constexpr const char* kIntrospectionXml = R"XML(
<node>
  <interface name="org.takt.Control1">
    <method name="Toggle"><arg type="b" direction="out"/></method>
    <method name="SetEnabled"><arg type="b" direction="in"/></method>
    <method name="SetVolume"><arg type="d" direction="in"/></method>
    <method name="SetStereoWidth"><arg type="d" direction="in"/></method>
    <method name="SetProfile"><arg type="s" direction="in"/></method>
    <method name="ListProfiles"><arg type="as" direction="out"/></method>
    <method name="ListProfilesDetailed"><arg type="a(ss)" direction="out"/></method>
    <method name="GetState">
      <arg type="b" direction="out"/><arg type="d" direction="out"/>
      <arg type="d" direction="out"/><arg type="s" direction="out"/>
    </method>
    <method name="GetTone"><arg type="d" direction="out"/><arg type="d" direction="out"/></method>
    <method name="SetTone"><arg type="d" direction="in"/><arg type="d" direction="in"/></method>
    <method name="GetInfo"><arg type="s" direction="out"/><arg type="b" direction="out"/></method>
    <method name="GetVisualizer">
      <arg type="b" direction="out"/><arg type="s" direction="out"/>
      <arg type="u" direction="out"/><arg type="d" direction="out"/>
    </method>
    <method name="SetVisualizer"><arg type="b" direction="in"/></method>
    <method name="SetVisualizerPosition"><arg type="s" direction="in"/></method>
    <method name="SetVisualizerDismiss"><arg type="u" direction="in"/></method>
    <method name="SetVisualizerFollowSpeed"><arg type="d" direction="in"/></method>
    <method name="Quit"/>
    <signal name="StateChanged"/>
  </interface>
</node>
)XML";

struct CliState {
    bool enabled = false;
    double volume = 0.0;
    double width = 0.0;
    std::string profile;
};

struct CliVisualizer {
    bool enabled = false;
    std::string position;
    uint32_t dismiss_ms = 0;
    double follow_speed = 1.0;
};
struct PercentArg {
    double points;
    bool relative;
};


void destroy_shared_state(gpointer data) {
    delete static_cast<std::shared_ptr<ControlService::State>*>(data);
}

void return_error(GDBusMethodInvocation* invocation, const char* name, const char* message) {
    g_dbus_method_invocation_return_dbus_error(invocation, name, message);
}

template <typename F>
void guard_handler(GDBusMethodInvocation* invocation, F&& callback) noexcept {
    try {
        callback();
    } catch (const std::exception& error) {
        return_error(invocation, kFailedError, error.what());
    } catch (...) {
        return_error(invocation, kFailedError, "handler threw an unknown exception");
    }
}

void handle_method_call(GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar* method,
                        GVariant* parameters, GDBusMethodInvocation* invocation, gpointer user_data) {
    auto* state = static_cast<ControlService::State*>(user_data);
    const ControlHandlers& handlers = state->handlers;

    if (g_str_equal(method, "Toggle")) {
        guard_handler(invocation, [&] {
            const bool next = !handlers.get_state().enabled;
            handlers.set_enabled(next);
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(b)", next));
        });
    } else if (g_str_equal(method, "SetEnabled")) {
        gboolean enabled = FALSE;
        g_variant_get(parameters, "(b)", &enabled);
        guard_handler(invocation, [&] {
            handlers.set_enabled(enabled);
            g_dbus_method_invocation_return_value(invocation, nullptr);
        });
    } else if (g_str_equal(method, "SetVolume") || g_str_equal(method, "SetStereoWidth") ||
               g_str_equal(method, "SetVisualizerFollowSpeed")) {
        double value = 0.0;
        g_variant_get(parameters, "(d)", &value);
        if (!std::isfinite(value)) {
            return_error(invocation, kInvalidArgumentError, "value must be finite");
            return;
        }
        guard_handler(invocation, [&] {
            if (g_str_equal(method, "SetVolume")) handlers.set_volume(value);
            else if (g_str_equal(method, "SetStereoWidth")) handlers.set_stereo_width(value);
            else if (handlers.set_visualizer_follow_speed) handlers.set_visualizer_follow_speed(value);
            g_dbus_method_invocation_return_value(invocation, nullptr);
        });
    } else if (g_str_equal(method, "SetProfile")) {
        gchar* profile = nullptr;
        g_variant_get(parameters, "(s)", &profile);
        guard_handler(invocation, [&] {
            std::expected<void, std::string> result =
                std::unexpected(std::string("profile switching unavailable"));
            if (handlers.set_profile) result = handlers.set_profile(profile ? profile : "");
            if (result) g_dbus_method_invocation_return_value(invocation, nullptr);
            else return_error(invocation, kProfileFailedError, result.error().c_str());
        });
        g_free(profile);
    } else if (g_str_equal(method, "ListProfiles")) {
        guard_handler(invocation, [&] {
            GVariantBuilder values;
            g_variant_builder_init(&values, G_VARIANT_TYPE("as"));
            if (handlers.list_profiles)
                for (const auto& profile : handlers.list_profiles()) g_variant_builder_add(&values, "s", profile.c_str());
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(as)", &values));
        });
    } else if (g_str_equal(method, "ListProfilesDetailed")) {
        guard_handler(invocation, [&] {
            GVariantBuilder values;
            g_variant_builder_init(&values, G_VARIANT_TYPE("a(ss)"));
            if (handlers.list_profiles_detailed)
                for (const auto& [id, name] : handlers.list_profiles_detailed())
                    g_variant_builder_add(&values, "(ss)", id.c_str(), name.c_str());
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(a(ss))", &values));
        });
    } else if (g_str_equal(method, "GetState")) {
        guard_handler(invocation, [&] {
            const ControlState state_value = handlers.get_state();
            g_dbus_method_invocation_return_value(
                invocation, g_variant_new("(bdds)", state_value.enabled, state_value.volume,
                                          state_value.stereo_width, state_value.profile.c_str()));
        });
    } else if (g_str_equal(method, "GetTone")) {
        guard_handler(invocation, [&] {
            const auto tone = handlers.get_tone ? handlers.get_tone() : std::pair<double, double>{0.0, 0.0};
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(dd)", tone.first, tone.second));
        });
    } else if (g_str_equal(method, "SetTone")) {
        double x = 0.0;
        double y = 0.0;
        g_variant_get(parameters, "(dd)", &x, &y);
        if (!std::isfinite(x) || !std::isfinite(y)) {
            return_error(invocation, kInvalidArgumentError, "value must be finite");
            return;
        }
        guard_handler(invocation, [&] {
            if (handlers.set_tone) handlers.set_tone(x, y);
            g_dbus_method_invocation_return_value(invocation, nullptr);
        });
    } else if (g_str_equal(method, "GetInfo")) {
        guard_handler(invocation, [&] {
            const gboolean connected = !handlers.device_connected || handlers.device_connected();
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(sb)", "0.1.0", connected));
        });
    } else if (g_str_equal(method, "GetVisualizer")) {
        guard_handler(invocation, [&] {
            const VisualizerState visualizer = handlers.get_visualizer
                ? handlers.get_visualizer()
                : VisualizerState{false, viz::kDefaultPosition, viz::kDefaultDismissMs, viz::kDefaultFollowSpeed};
            g_dbus_method_invocation_return_value(
                invocation, g_variant_new("(bsud)", visualizer.enabled,
                                          viz::to_string(visualizer.position),
                                          static_cast<guint32>(visualizer.dismiss_ms), visualizer.follow_speed));
        });
    } else if (g_str_equal(method, "SetVisualizer")) {
        gboolean enabled = FALSE;
        g_variant_get(parameters, "(b)", &enabled);
        guard_handler(invocation, [&] {
            if (handlers.set_visualizer) handlers.set_visualizer(enabled);
            g_dbus_method_invocation_return_value(invocation, nullptr);
        });
    } else if (g_str_equal(method, "SetVisualizerPosition")) {
        gchar* position = nullptr;
        g_variant_get(parameters, "(s)", &position);
        const auto parsed = viz::position_from_string(position ? position : "");
        if (!parsed) {
            const std::string message = std::string("unknown visualizer position: ") + (position ? position : "");
            return_error(invocation, kInvalidArgumentError, message.c_str());
        } else {
            guard_handler(invocation, [&] {
                if (handlers.set_visualizer_position) handlers.set_visualizer_position(*parsed);
                g_dbus_method_invocation_return_value(invocation, nullptr);
            });
        }
        g_free(position);
    } else if (g_str_equal(method, "SetVisualizerDismiss")) {
        guint32 ms = 0;
        g_variant_get(parameters, "(u)", &ms);
        guard_handler(invocation, [&] {
            if (handlers.set_visualizer_dismiss) handlers.set_visualizer_dismiss(ms);
            g_dbus_method_invocation_return_value(invocation, nullptr);
        });
    } else if (g_str_equal(method, "Quit")) {
        guard_handler(invocation, [&] {
            if (handlers.quit) handlers.quit();
            g_dbus_method_invocation_return_value(invocation, nullptr);
        });
    } else {
        return_error(invocation, "org.freedesktop.DBus.Error.UnknownMethod", "unknown method");
    }
}

const GDBusInterfaceVTable kVTable = {handle_method_call, nullptr, nullptr, {nullptr}};

void on_bus_acquired(GDBusConnection* connection, const gchar*, gpointer user_data) {
    auto* shared = static_cast<std::shared_ptr<ControlService::State>*>(user_data);
    const auto& state = *shared;
    state->connection = G_DBUS_CONNECTION(g_object_ref(connection));
    GError* error = nullptr;
    state->introspection = g_dbus_node_info_new_for_xml(kIntrospectionXml, &error);
    if (!state->introspection) {
        state->error = error ? error->message : "invalid Control1 introspection XML";
        if (error) g_error_free(error);
        return;
    }
    state->registration_id = g_dbus_connection_register_object(
        connection, kObjectPath, state->introspection->interfaces[0], &kVTable, state.get(), nullptr, &error);
    if (!state->registration_id) {
        state->error = error ? error->message : "could not register Control1 object";
        if (error) g_error_free(error);
    }
}

void on_name_acquired(GDBusConnection*, const gchar*, gpointer user_data) {
    auto* shared = static_cast<std::shared_ptr<ControlService::State>*>(user_data);
    (*shared)->acquired = true;
    (*shared)->name_ready = true;
}

void on_name_lost(GDBusConnection* connection, const gchar*, gpointer user_data) {
    auto* shared = static_cast<std::shared_ptr<ControlService::State>*>(user_data);
    const auto& state = *shared;
    state->acquired = false;
    state->name_ready = true;
    if (!connection) state->error = "session bus is unavailable";
}

std::optional<PercentArg> parse_percent(const std::string& value) {
    if (value.empty()) return std::nullopt;
    char* end = nullptr;
    const double number = std::strtod(value.c_str(), &end);
    if (end != value.c_str() + value.size() || !std::isfinite(number)) return std::nullopt;
    return PercentArg{number, value[0] == '+' || value[0] == '-'};
}

void print_usage(std::FILE* output) {
    std::fprintf(output,
                 "usage: takt ctl <command> [args]\n"
                 "commands:\n"
                 "  toggle          flip enabled on/off\n"
                 "  on              enable sound\n"
                 "  off             disable sound\n"
                 "  volume <0-100>  set volume percent\n"
                 "  volume +N|-N    adjust volume by N percentage points\n"
                 "  width <0-200>   set stereo width percent\n"
                 "  tone <x> <y>    set tone pad, each -100..100 percent (x: Thock..Clack, y: Warm..Bright)\n"
                 "  profile <id>    switch sound profile\n"
                 "  profiles        list available profiles\n"
                 "  visualizer on|off           toggle the on-screen keyboard visualizer\n"
                 "  visualizer position <p>     top-left|top-center|top-right|\n"
                 "                              bottom-left|bottom-center|bottom-right|\n"
                 "                              follow-cursor (default)\n"
                 "  visualizer dismiss <ms>     250-5000\n"
                 "  visualizer speed <x>        follow-cursor speed multiplier, 0.1-4.0\n"
                 "  status          print current state\n"
                 "  quit            tell the running instance to exit\n"
                 "  help            show this help\n"
                 "exit codes: 0 ok, 1 call failed, 2 not running, 64 usage error\n");
}

GVariant* call(GDBusConnection* connection, const std::string& bus_name, const char* method,
               GVariant* parameters, GError** error) {
    return g_dbus_connection_call_sync(connection, bus_name.c_str(), kObjectPath, kInterface, method, parameters,
                                       nullptr, G_DBUS_CALL_FLAGS_NONE, kCtlTimeoutMs, nullptr, error);
}

bool fetch_state(GDBusConnection* connection, const std::string& bus_name, CliState& state, GError** error) {
    GVariant* result = call(connection, bus_name, "GetState", nullptr, error);
    if (!result) return false;
    gboolean enabled = FALSE;
    gchar* profile = nullptr;
    g_variant_get(result, "(bdds)", &enabled, &state.volume, &state.width, &profile);
    state.enabled = enabled;
    state.profile = profile ? profile : "";
    g_free(profile);
    g_variant_unref(result);
    return true;
}

bool fetch_tone(GDBusConnection* connection, const std::string& bus_name, std::pair<double, double>& tone,
                GError** error) {
    GVariant* result = call(connection, bus_name, "GetTone", nullptr, error);
    if (!result) return false;
    g_variant_get(result, "(dd)", &tone.first, &tone.second);
    g_variant_unref(result);
    return true;
}

bool fetch_visualizer(GDBusConnection* connection, const std::string& bus_name, CliVisualizer& visualizer,
                      GError** error) {
    GVariant* result = call(connection, bus_name, "GetVisualizer", nullptr, error);
    if (!result) return false;
    gboolean enabled = FALSE;
    gchar* position = nullptr;
    guint32 dismiss_ms = 0;
    g_variant_get(result, "(bsud)", &enabled, &position, &dismiss_ms, &visualizer.follow_speed);
    visualizer.dismiss_ms = dismiss_ms;
    visualizer.enabled = enabled;
    visualizer.position = position ? position : "";
    g_free(position);
    g_variant_unref(result);
    return true;
}

void print_state(const CliState& state, const std::pair<double, double>& tone, const CliVisualizer& visualizer) {
    std::printf("enabled=%s volume=%ld width=%ld profile=%s tone=%ld,%ld\n", state.enabled ? "true" : "false",
                std::lround(state.volume * 100.0), std::lround(state.width * 100.0), state.profile.c_str(),
                std::lround(tone.first * 100.0), std::lround(tone.second * 100.0));
    std::printf("visualizer=%s,%s,%u,%.1f\n", visualizer.enabled ? "on" : "off", visualizer.position.c_str(),
                visualizer.dismiss_ms, visualizer.follow_speed);
}

int report_call_error(GError* error) {
    if (!error) {
        std::fprintf(stderr, "takt: call failed\n");
        return 1;
    }
    gchar* remote_name = g_dbus_error_get_remote_error(error);
    if (remote_name && g_str_equal(remote_name, kServiceUnknownError)) {
        std::fprintf(stderr, "takt: not running\n");
        g_free(remote_name);
        g_error_free(error);
        return 2;
    }
    g_free(remote_name);
    std::fprintf(stderr, "takt: %s\n", error->message ? error->message : "call failed");
    g_error_free(error);
    return 1;
}

} // namespace

ControlService::ControlService(std::string bus_name, ControlHandlers handlers) : state_(std::make_shared<State>()) {
    state_->bus_name = std::move(bus_name);
    state_->handlers = std::move(handlers);
}

std::expected<std::unique_ptr<ControlService>, std::string> ControlService::create(
    std::string bus_name, ControlHandlers handlers) noexcept {
    try {
        return std::unique_ptr<ControlService>(new ControlService(std::move(bus_name), std::move(handlers)));
    } catch (const std::exception& error) {
        return std::unexpected(error.what());
    } catch (...) {
        return std::unexpected("could not create Control1 service");
    }
}

ControlService::~ControlService() { stop(); }

std::expected<bool, std::string> ControlService::start() noexcept {
    try {
        if (state_->owner_id) return std::unexpected("Control1 service already started");
        if (state_->bus_name.empty()) return std::unexpected("Control1 bus name is empty");
        auto* shared = new std::shared_ptr<State>(state_);
        state_->owner_id = g_bus_own_name(G_BUS_TYPE_SESSION, state_->bus_name.c_str(),
                                          G_BUS_NAME_OWNER_FLAGS_DO_NOT_QUEUE, on_bus_acquired,
                                          on_name_acquired, on_name_lost, shared, destroy_shared_state);
        if (!state_->owner_id) {
            delete shared;
            return std::unexpected("could not request Control1 bus name");
        }
        while (!state_->name_ready) g_main_context_iteration(nullptr, TRUE);
        if (!state_->error.empty()) {
            const std::string error = state_->error;
            stop();
            return std::unexpected(error);
        }
        if (!state_->acquired) {
            stop();
            return false;
        }
        return true;
    } catch (const std::exception& error) {
        stop();
        return std::unexpected(error.what());
    } catch (...) {
        stop();
        return std::unexpected("could not start Control1 service");
    }
}

void ControlService::stop() noexcept {
    if (!state_) return;
    if (state_->connection && state_->registration_id) {
        g_dbus_connection_unregister_object(state_->connection, state_->registration_id);
        state_->registration_id = 0;
    }
    if (state_->owner_id) {
        g_bus_unown_name(state_->owner_id);
        state_->owner_id = 0;
    }
}

void ControlService::notify_state_changed() noexcept {
    if (!state_ || !state_->connection || !state_->acquired) return;
    GError* error = nullptr;
    g_dbus_connection_emit_signal(state_->connection, nullptr, kObjectPath, kInterface, "StateChanged", nullptr,
                                  &error);
    if (error) g_error_free(error);
}

int run_ctl(const std::vector<std::string>& args, const std::string& bus_name) {
    try {
        if (args.empty()) {
            print_usage(stderr);
            return 64;
        }
        const std::string& command = args[0];
        if (command == "help") {
            print_usage(stdout);
            return 0;
        }

        GError* error = nullptr;
        GDBusConnection* connection = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &error);
        if (!connection) return report_call_error(error);

        const int result = [&]() -> int {
            if (command == "toggle" && args.size() == 1) {
                GVariant* reply = call(connection, bus_name, "Toggle", nullptr, &error);
                if (!reply) return -1;
                gboolean enabled = FALSE;
                g_variant_get(reply, "(b)", &enabled);
                std::printf("enabled=%s\n", enabled ? "true" : "false");
                g_variant_unref(reply);
            } else if ((command == "on" || command == "off") && args.size() == 1) {
                const gboolean enabled = command == "on";
                if (!call(connection, bus_name, "SetEnabled", g_variant_new("(b)", enabled), &error)) return -1;
                std::printf("enabled=%s\n", enabled ? "true" : "false");
            } else if (command == "volume" && args.size() == 2) {
                const auto percent = parse_percent(args[1]);
                if (!percent) { print_usage(stderr); return 64; }
                CliState state;
                if (percent->relative && !fetch_state(connection, bus_name, state, &error)) return -1;
                const double volume = percent->relative ? state.volume + percent->points / 100.0
                                                        : percent->points / 100.0;
                if (!call(connection, bus_name, "SetVolume", g_variant_new("(d)", volume), &error)) return -1;
                if (!fetch_state(connection, bus_name, state, &error)) return -1;
                std::printf("volume=%ld\n", std::lround(state.volume * 100.0));
            } else if (command == "width" && args.size() == 2) {
                const auto percent = parse_percent(args[1]);
                if (!percent) { print_usage(stderr); return 64; }
                if (!call(connection, bus_name, "SetStereoWidth", g_variant_new("(d)", percent->points / 100.0),
                          &error)) return -1;
                CliState state;
                if (!fetch_state(connection, bus_name, state, &error)) return -1;
                std::printf("width=%ld\n", std::lround(state.width * 100.0));
            } else if (command == "tone" && args.size() == 3) {
                const auto x = parse_percent(args[1]);
                const auto y = parse_percent(args[2]);
                if (!x || !y) { print_usage(stderr); return 64; }
                if (!call(connection, bus_name, "SetTone", g_variant_new("(dd)", x->points / 100.0,
                                                                           y->points / 100.0), &error)) return -1;
                std::pair<double, double> tone;
                if (!fetch_tone(connection, bus_name, tone, &error)) return -1;
                std::printf("tone=%ld,%ld\n", std::lround(tone.first * 100.0), std::lround(tone.second * 100.0));
            } else if (command == "profile" && args.size() == 2) {
                if (!call(connection, bus_name, "SetProfile", g_variant_new("(s)", args[1].c_str()), &error))
                    return -1;
                std::printf("profile=%s\n", args[1].c_str());
            } else if (command == "profiles" && args.size() == 1) {
                GVariant* reply = call(connection, bus_name, "ListProfiles", nullptr, &error);
                if (!reply) return -1;
                GVariant* values = g_variant_get_child_value(reply, 0);
                GVariantIter iterator;
                g_variant_iter_init(&iterator, values);
                const gchar* profile = nullptr;
                while (g_variant_iter_next(&iterator, "&s", &profile)) std::printf("%s\n", profile);
                g_variant_unref(values);
                g_variant_unref(reply);
            } else if (command == "visualizer" && args.size() == 2 && (args[1] == "on" || args[1] == "off")) {
                const gboolean enabled = args[1] == "on";
                if (!call(connection, bus_name, "SetVisualizer", g_variant_new("(b)", enabled), &error)) return -1;
                std::printf("visualizer=%s\n", enabled ? "on" : "off");
            } else if (command == "visualizer" && args.size() == 3 && args[1] == "position") {
                if (!call(connection, bus_name, "SetVisualizerPosition", g_variant_new("(s)", args[2].c_str()),
                          &error)) return -1;
                std::printf("visualizer_position=%s\n", args[2].c_str());
            } else if (command == "visualizer" && args.size() == 3 && args[1] == "dismiss") {
                char* end = nullptr;
                const long ms = std::strtol(args[2].c_str(), &end, 10);
                if (end != args[2].c_str() + args[2].size() || ms < 0) { print_usage(stderr); return 64; }
                if (!call(connection, bus_name, "SetVisualizerDismiss", g_variant_new("(u)",
                          static_cast<guint32>(ms)), &error)) return -1;
                std::printf("visualizer_dismiss_ms=%ld\n", ms);
            } else if (command == "visualizer" && args.size() == 3 && args[1] == "speed") {
                char* end = nullptr;
                const double speed = std::strtod(args[2].c_str(), &end);
                if (end != args[2].c_str() + args[2].size() || !std::isfinite(speed)) {
                    print_usage(stderr); return 64;
                }
                if (!call(connection, bus_name, "SetVisualizerFollowSpeed", g_variant_new("(d)", speed), &error))
                    return -1;
                CliVisualizer visualizer;
                if (!fetch_visualizer(connection, bus_name, visualizer, &error)) return -1;
                std::printf("visualizer_follow_speed=%.1f\n", visualizer.follow_speed);
            } else if (command == "status" && args.size() == 1) {
                CliState state;
                std::pair<double, double> tone;
                CliVisualizer visualizer;
                if (!fetch_state(connection, bus_name, state, &error) ||
                    !fetch_tone(connection, bus_name, tone, &error) ||
                    !fetch_visualizer(connection, bus_name, visualizer, &error)) return -1;
                print_state(state, tone, visualizer);
            } else if (command == "quit" && args.size() == 1) {
                if (!call(connection, bus_name, "Quit", nullptr, &error)) return -1;
            } else {
                print_usage(stderr);
                return 64;
            }
            return 0;
        }();
        g_object_unref(connection);
        if (result == -1) return report_call_error(error);
        if (error) g_error_free(error);
        return result;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "takt: %s\n", error.what());
        return 1;
    } catch (...) {
        std::fprintf(stderr, "takt: unknown failure\n");
        return 1;
    }
}

} // namespace takt
