#include "modernime/settings/settings_widgets.h"

#include "modernime/settings/detail/gtk_raii.h"
#include "modernime/settings/page_registry.h"
#include "modernime/settings/settings_shell_state.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

namespace modernime::settings {
namespace {

struct ClientPalette {
    std::string_view key;
    const char *canvas, *surface, *sidebar, *inset, *control;
    const char *ink, *muted, *border, *controlBorder, *accent, *selectedInk;
    bool dark;
};
const ClientPalette &clientPalette(std::string_view key) {
    static constexpr ClientPalette palettes[]{
        {"blue", "#f5f6f7", "#ffffff", "#edf0f4", "#f0f2f5", "#ffffff",
         "#262b32", "#6b727d", "#dfe2e7", "#c8cdd5", "#3869d4", "#ffffff", false},
        {"jade", "#f5f6f5", "#ffffff", "#edf1ef", "#f0f3f1", "#ffffff",
         "#282e2b", "#69726d", "#dee3e0", "#c6cec9", "#347b65", "#ffffff", false},
        {"night", "#151f2c", "#212e3e", "#192635", "#192534", "#29394c",
         "#e8eef7", "#abbcd0", "#394b60", "#586e88", "#8bb5ed", "#142940", true},
        {"amber", "#f6f5f3", "#ffffff", "#f1eee8", "#f3f1ed", "#ffffff",
         "#302c28", "#746e66", "#e3e0da", "#cec8bf", "#966033", "#ffffff", false},
        {"rose", "#f6f5f5", "#ffffff", "#f2edef", "#f3f0f1", "#ffffff",
         "#30292d", "#756b70", "#e5dfe2", "#d0c6cb", "#a04d70", "#ffffff", false},
        {"lavender", "#f6f6f7", "#ffffff", "#efedf3", "#f2f1f5", "#ffffff",
         "#2b2930", "#706c78", "#e1dfe6", "#cbc7d3", "#765b9f", "#ffffff", false},
        {"contrast", "#080a0c", "#14181b", "#0c1013", "#0c1115", "#171d22",
         "#ffffff", "#e3ebf2", "#a3b1be", "#d0dbe5", "#ffdf70", "#141719", true},
    };
    for (const auto &palette : palettes) if (palette.key == key) return palette;
    return palettes[0];
}

bool containsAsciiCaseInsensitive(std::string_view haystack, std::string_view needle) {
    if (needle.empty() || haystack.size() < needle.size()) return false;
    for (std::size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
        bool matched = true;
        for (std::size_t j = 0; j < needle.size(); ++j) {
            if (std::tolower(static_cast<unsigned char>(haystack[i + j])) !=
                std::tolower(static_cast<unsigned char>(needle[j]))) {
                matched = false;
                break;
            }
        }
        if (matched) return true;
    }
    return false;
}

bool detectSystemDarkTheme() {
    if (const char *gtkTheme = std::getenv("GTK_THEME"); gtkTheme != nullptr && *gtkTheme != '\0') {
        if (containsAsciiCaseInsensitive(gtkTheme, "dark")) {
            return true;
        }
        if (containsAsciiCaseInsensitive(gtkTheme, "light")) {
            return false;
        }
    }
    if (auto *source = g_settings_schema_source_get_default()) {
        if (auto *schema = g_settings_schema_source_lookup(source, "org.gnome.desktop.interface", TRUE)) {
            auto *gsettings = g_settings_new_full(schema, nullptr, nullptr);
            const bool hasColorScheme = g_settings_schema_has_key(schema, "color-scheme");
            g_settings_schema_unref(schema);
            if (gsettings != nullptr) {
                bool determined = false;
                bool dark = false;
                if (hasColorScheme) {
                    gchar *scheme = g_settings_get_string(gsettings, "color-scheme");
                    if (scheme != nullptr) {
                        if (std::string_view(scheme) == "prefer-dark") {
                            determined = true;
                            dark = true;
                        } else if (std::string_view(scheme) == "prefer-light") {
                            determined = true;
                            dark = false;
                        }
                        g_free(scheme);
                    }
                }
                if (!determined) {
                    gchar *themeName = g_settings_get_string(gsettings, "gtk-theme");
                    if (themeName != nullptr) {
                        if (containsAsciiCaseInsensitive(themeName, "dark")) {
                            determined = true;
                            dark = true;
                        }
                        g_free(themeName);
                    }
                }
                g_object_unref(gsettings);
                if (determined) return dark;
            }
        }
    }
    if (auto *settings = gtk_settings_get_default()) {
        constexpr const char *kOriginalDarkKey = "modernime-original-prefer-dark";
        if (g_object_get_data(G_OBJECT(settings), kOriginalDarkKey) == nullptr) {
            gboolean preferDark = FALSE;
            g_object_get(settings, "gtk-application-prefer-dark-theme", &preferDark, nullptr);
            g_object_set_data(G_OBJECT(settings), kOriginalDarkKey, GINT_TO_POINTER(preferDark ? 2 : 1));
        }
        const int stored = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(settings), kOriginalDarkKey));
        if (stored == 2) return true;
    }
    return false;
}

void addStyleClass(GtkWidget *widget, std::string_view className) {
    gtk_style_context_add_class(gtk_widget_get_style_context(widget),
                                std::string(className).c_str());
}

void restoreFocusFallback(GtkWidget *widget) {
    gtk_style_context_remove_class(
        gtk_widget_get_style_context(widget),
        std::string(kSettingsFocusFallbackClass).c_str());
    gtk_widget_set_can_focus(widget, FALSE);
}

gboolean onFocusFallbackOut(GtkWidget *widget, GdkEventFocus *, gpointer) {
    restoreFocusFallback(widget);
    return FALSE;
}

void onFocusFallbackUnmap(GtkWidget *widget, gpointer) {
    restoreFocusFallback(widget);
}

void ensureFocusFallbackCleanup(GtkWidget *widget) {
    constexpr const char *kCleanupInstalled =
        "modernime-focus-fallback-cleanup-installed";
    if (g_object_get_data(G_OBJECT(widget), kCleanupInstalled) != nullptr) {
        return;
    }
    g_object_set_data(G_OBJECT(widget), kCleanupInstalled,
                      GINT_TO_POINTER(1));
    g_signal_connect(widget, "focus-out-event",
                     G_CALLBACK(onFocusFallbackOut), nullptr);
    g_signal_connect(widget, "unmap", G_CALLBACK(onFocusFallbackUnmap),
                     nullptr);
}

struct PopoverFade {
    guint tick = 0;
    gint64 started = 0;
};

bool animationsEnabled(GtkWidget *widget) {
    gboolean enabled = TRUE;
    g_object_get(gtk_widget_get_settings(widget), "gtk-enable-animations", &enabled, nullptr);
    return enabled;
}

void finishPopoverFade(GtkWidget *widget, PopoverFade *fade) {
    if (fade->tick) gtk_widget_remove_tick_callback(widget, fade->tick);
    fade->tick = 0;
    gtk_widget_set_opacity(widget, 1.0);
}

} // namespace

GtkWidget *createSettingsPopover(GtkWidget *relativeTo) {
    auto *popover = gtk_popover_new(relativeTo);
    // GTK3's translated transition repositions and allocates the window on
    // every frame. Keep native modality/focus and fade at its final position.
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    gtk_popover_set_transitions_enabled(GTK_POPOVER(popover), FALSE);
    G_GNUC_END_IGNORE_DEPRECATIONS
    auto *fade = new PopoverFade;
    g_object_set_data_full(G_OBJECT(popover), "modernime-popover-fade", fade,
        +[](gpointer data) { delete static_cast<PopoverFade *>(data); });
    g_signal_connect_after(popover, "map", G_CALLBACK(+[](GtkWidget *widget, gpointer data) {
        auto *state = static_cast<PopoverFade *>(data);
        finishPopoverFade(widget, state);
        if (!animationsEnabled(widget)) return;
        state->started = g_get_monotonic_time();
        gtk_widget_set_opacity(widget, 0.0);
        state->tick = gtk_widget_add_tick_callback(widget,
            +[](GtkWidget *view, GdkFrameClock *clock, gpointer value) -> gboolean {
                auto *current = static_cast<PopoverFade *>(value);
                const double progress = std::clamp(
                    static_cast<double>(gdk_frame_clock_get_frame_time(clock) - current->started) / 150000.0, 0.0, 1.0);
                if (!animationsEnabled(view) || progress >= 1.0) {
                    current->tick = 0;
                    gtk_widget_set_opacity(view, 1.0);
                    return G_SOURCE_REMOVE;
                }
                gtk_widget_set_opacity(view, 1.0 - std::pow(1.0 - progress, 3.0));
                return G_SOURCE_CONTINUE;
            }, state, nullptr);
    }), fade);
    g_signal_connect(popover, "unmap", G_CALLBACK(+[](GtkWidget *widget, gpointer data) {
        finishPopoverFade(widget, static_cast<PopoverFade *>(data));
    }), fade);
    g_signal_connect_object(gtk_widget_get_settings(popover), "notify::gtk-enable-animations",
        G_CALLBACK(+[](GObject *, GParamSpec *, gpointer data) {
            auto *widget = GTK_WIDGET(data);
            if (!animationsEnabled(widget)) finishPopoverFade(widget, static_cast<PopoverFade *>(
                g_object_get_data(G_OBJECT(widget), "modernime-popover-fade")));
        }), popover, GConnectFlags(0));
    return popover;
}

void setAccessibleWidgetText(GtkWidget *widget, std::string_view name,
                             std::string_view description) {
    if (widget == nullptr) {
        return;
    }
    auto *accessible = gtk_widget_get_accessible(widget);
    if (!name.empty()) {
        atk_object_set_name(accessible, std::string(name).c_str());
    }
    if (!description.empty()) {
        atk_object_set_description(accessible,
                                   std::string(description).c_str());
    }
}

void setSettingsFocusChain(
    GtkWidget *container,
    std::initializer_list<GtkWidget *> focusableWidgets) {
    if (!GTK_IS_CONTAINER(container)) {
        return;
    }

    std::unordered_map<GtkWidget *, std::vector<GtkWidget *>> chains;
    for (auto *focusable : focusableWidgets) {
        if (focusable == nullptr || focusable == container) {
            continue;
        }
        std::vector<GtkWidget *> path;
        auto *current = focusable;
        while (current != nullptr && current != container) {
            path.push_back(current);
            current = gtk_widget_get_parent(current);
        }
        if (current != container) {
            continue;
        }

        auto *parent = container;
        for (auto item = path.rbegin(); item != path.rend(); ++item) {
            auto *child = *item;
            if (!GTK_IS_CONTAINER(parent)) {
                break;
            }
            auto &chain = chains[parent];
            if (std::find(chain.begin(), chain.end(), child) == chain.end()) {
                chain.push_back(child);
            }
            parent = child;
        }
    }

    for (const auto &[focusContainer, widgets] : chains) {
        GList *chain = nullptr;
        for (auto *widget : widgets) {
            chain = g_list_append(chain, widget);
        }
        G_GNUC_BEGIN_IGNORE_DEPRECATIONS
        gtk_container_set_focus_chain(GTK_CONTAINER(focusContainer), chain);
        G_GNUC_END_IGNORE_DEPRECATIONS
        g_list_free(chain);
    }
}

void prependSettingsFocusChainChild(GtkWidget *container, GtkWidget *child) {
    if (!GTK_IS_CONTAINER(container) || child == nullptr) {
        return;
    }
    std::vector<GtkWidget *> path;
    auto *current = child;
    while (current != nullptr && current != container) {
        path.push_back(current);
        current = gtk_widget_get_parent(current);
    }
    if (current != container || path.empty()) {
        return;
    }
    auto *parent = container;
    for (auto it = path.rbegin(); it != path.rend(); ++it) {
        auto *item = *it;
        if (!GTK_IS_CONTAINER(parent)) {
            break;
        }
        GList *chain = nullptr;
        G_GNUC_BEGIN_IGNORE_DEPRECATIONS
        const bool hasChain =
            gtk_container_get_focus_chain(GTK_CONTAINER(parent), &chain);
        G_GNUC_END_IGNORE_DEPRECATIONS
        if (hasChain && chain != nullptr) {
            chain = g_list_remove(chain, item);
            chain = g_list_prepend(chain, item);
        } else {
            chain = g_list_append(nullptr, item);
        }
        G_GNUC_BEGIN_IGNORE_DEPRECATIONS
        gtk_container_set_focus_chain(GTK_CONTAINER(parent), chain);
        G_GNUC_END_IGNORE_DEPRECATIONS
        g_list_free(chain);
        parent = item;
    }
}

void bindSettingsFocusVisibility(GtkWindow *window) {
    constexpr const char *boundKey = "modernime-focus-visibility-bound";
    if (!window || g_object_get_data(G_OBJECT(window), boundKey)) return;
    g_object_set_data(G_OBJECT(window), boundKey, GINT_TO_POINTER(1));
    const auto update = +[](GObject *object, GParamSpec *, gpointer) {
        auto *widget = GTK_WIDGET(object);
        auto *context = gtk_widget_get_style_context(widget);
        if (gtk_window_get_focus_visible(GTK_WINDOW(widget)))
            gtk_style_context_add_class(context, "modernime-keyboard-focus");
        else
            gtk_style_context_remove_class(context, "modernime-keyboard-focus");
    };
    // GTK owns the input modality. Mirror it for CSS instead of clearing the
    // actual focus, which would break keyboard activation and focus return.
    g_signal_connect(window, "notify::focus-visible", G_CALLBACK(update), nullptr);
    g_signal_connect(window, "button-press-event",
                     G_CALLBACK(+[](GtkWidget *widget, GdkEventButton *, gpointer) -> gboolean {
                         if (gtk_window_get_focus_visible(GTK_WINDOW(widget))) {
                             gtk_window_set_focus_visible(GTK_WINDOW(widget), FALSE);
                         }
                         gtk_style_context_remove_class(gtk_widget_get_style_context(widget),
                                                        "modernime-keyboard-focus");
                         return FALSE;
                     }),
                     nullptr);
    update(G_OBJECT(window), nullptr, nullptr);
}

void configureSettingsTabSwitcher(GtkWidget *switcher, GtkStack *stack) {
    if (!switcher || !stack) return;
    gtk_widget_set_halign(switcher, GTK_ALIGN_START);
    addStyleClass(switcher, "modernime-dictionary-switcher");
    g_signal_connect_object(
        stack, "notify::visible-child",
        G_CALLBACK(+[](GObject *, GParamSpec *, gpointer data) {
            auto *widget = GTK_WIDGET(data);
            auto *toplevel = gtk_widget_get_toplevel(widget);
            if (!GTK_IS_WINDOW(toplevel)) return;
            auto *window = GTK_WINDOW(toplevel);
            auto *focus = gtk_window_get_focus(window);
            if (!focus || !gtk_widget_is_ancestor(focus, widget)) return;
            GtkWidget *activeButton = nullptr;
            auto *children = gtk_container_get_children(GTK_CONTAINER(widget));
            for (auto *item = children; item; item = item->next) {
                auto *child = GTK_WIDGET(item->data);
                if (GTK_IS_TOGGLE_BUTTON(child) && gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(child))) {
                    activeButton = child;
                    break;
                }
            }
            g_list_free(children);
            if (activeButton && activeButton != focus) {
                const gboolean focusVisible = gtk_window_get_focus_visible(window);
                gtk_widget_grab_focus(activeButton);
                if (!focusVisible) {
                    gtk_window_set_focus_visible(window, FALSE);
                }
            }
        }),
        switcher, static_cast<GConnectFlags>(0));
}

void setDialogResponseAccessibility(GtkDialog *dialog, int response,
                                    std::string_view name,
                                    std::string_view description) {
    if (dialog == nullptr) {
        return;
    }
    // Application-owned prompts use the same theme as their parent window.
    // Keep native file chooser presentation and behavior under GTK's control.
    if (!GTK_IS_FILE_CHOOSER(dialog)) {
        addStyleClass(GTK_WIDGET(dialog), kSettingsWindowClass);
        addStyleClass(GTK_WIDGET(dialog), "modernime-dialog");
        bindSettingsFocusVisibility(GTK_WINDOW(dialog));
    }
    auto *button = gtk_dialog_get_widget_for_response(dialog, response);
    auto *actions = button ? gtk_widget_get_parent(button) : nullptr;
    if (!GTK_IS_FILE_CHOOSER(dialog) && GTK_IS_BUTTON_BOX(actions)) {
        gtk_button_box_set_layout(GTK_BUTTON_BOX(actions), GTK_BUTTONBOX_END);
        gtk_box_set_spacing(GTK_BOX(actions), 8);
        gtk_button_box_set_child_non_homogeneous(GTK_BUTTON_BOX(actions), button, TRUE);
    }
    if (GTK_IS_BUTTON(button) && !name.empty()) {
        gtk_button_set_label(GTK_BUTTON(button), std::string(name).c_str());
    }
    setAccessibleWidgetText(button, name, description);
}

GtkWidget *createSettingsPageIcon(SettingsPageId page, int size) {
    auto *icon = gtk_drawing_area_new();
    gtk_widget_set_size_request(icon, size, size);
    gtk_widget_set_valign(icon, GTK_ALIGN_CENTER);
    gtk_widget_set_has_window(icon, FALSE);
    gtk_widget_set_can_focus(icon, FALSE);
    atk_object_set_role(gtk_widget_get_accessible(icon), ATK_ROLE_REDUNDANT_OBJECT);
    g_signal_connect(icon, "draw", G_CALLBACK(+[](GtkWidget *widget, cairo_t *cr, gpointer data) -> gboolean {
        GdkRGBA ink{};
        gtk_style_context_get_color(gtk_widget_get_style_context(widget),
                                    gtk_widget_get_state_flags(widget), &ink);
        int pixels = 16;
        gtk_widget_get_size_request(widget, &pixels, nullptr);
        cairo_save(cr);
        cairo_translate(cr, (gtk_widget_get_allocated_width(widget) - pixels) / 2.0,
                        (gtk_widget_get_allocated_height(widget) - pixels) / 2.0);
        gdk_cairo_set_source_rgba(cr, &ink);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
        cairo_scale(cr, pixels / 24.0, pixels / 24.0);
        cairo_set_line_width(cr, 1.65);

        const auto rounded = [](cairo_t *ctx, double x, double y, double w, double h, double r) {
            constexpr double pi = 3.141592653589793;
            cairo_new_sub_path(ctx);
            cairo_arc(ctx, x + w - r, y + r, r, -pi / 2.0, 0);
            cairo_arc(ctx, x + w - r, y + h - r, r, 0, pi / 2.0);
            cairo_arc(ctx, x + r, y + h - r, r, pi / 2.0, pi);
            cairo_arc(ctx, x + r, y + r, r, pi, 3.0 * pi / 2.0);
            cairo_close_path(ctx);
        };

        switch (static_cast<SettingsPageId>(GPOINTER_TO_INT(data))) {
        case SettingsPageId::Overview:
            rounded(cr, 3.5, 3.5, 7.2, 7.2, 2.0);
            cairo_stroke(cr);
            rounded(cr, 13.3, 3.5, 7.2, 7.2, 2.0);
            cairo_stroke(cr);
            rounded(cr, 3.5, 13.3, 7.2, 7.2, 2.0);
            cairo_stroke(cr);
            rounded(cr, 13.3, 13.3, 7.2, 7.2, 2.0);
            cairo_stroke(cr);
            break;
        case SettingsPageId::Input:
            rounded(cr, 2.5, 5.5, 19.0, 13.0, 2.8);
            cairo_stroke(cr);
            for (double x : {6.5, 10.2, 13.8, 17.5}) {
                cairo_move_to(cr, x, 9.5);
                cairo_line_to(cr, x + 0.01, 9.5);
            }
            for (double x : {7.8, 12.0, 16.2}) {
                cairo_move_to(cr, x, 12.6);
                cairo_line_to(cr, x + 0.01, 12.6);
            }
            cairo_stroke(cr);
            cairo_move_to(cr, 8.0, 15.6);
            cairo_line_to(cr, 16.0, 15.6);
            cairo_stroke(cr);
            break;
        case SettingsPageId::Candidates:
            rounded(cr, 2.8, 4.2, 18.4, 8.2, 2.4);
            cairo_stroke(cr);
            rounded(cr, 5.2, 6.2, 5.0, 4.2, 1.2);
            cairo_fill(cr);
            cairo_move_to(cr, 12.4, 8.3); cairo_line_to(cr, 14.3, 8.3);
            cairo_move_to(cr, 16.8, 8.3); cairo_line_to(cr, 18.7, 8.3);
            cairo_stroke(cr);
            cairo_arc(cr, 6.8, 17.5, 1.6, 0, 2 * G_PI); cairo_fill(cr);
            cairo_arc(cr, 12.0, 17.5, 1.6, 0, 2 * G_PI); cairo_stroke(cr);
            cairo_arc(cr, 17.2, 17.5, 1.6, 0, 2 * G_PI); cairo_stroke(cr);
            break;
        case SettingsPageId::Dictionary:
            rounded(cr, 4.2, 3.2, 15.6, 17.6, 2.2);
            cairo_stroke(cr);
            cairo_move_to(cr, 8.2, 3.4);
            cairo_line_to(cr, 8.2, 20.6);
            cairo_move_to(cr, 11.4, 8.2);
            cairo_line_to(cr, 16.4, 8.2);
            cairo_move_to(cr, 11.4, 12.0);
            cairo_line_to(cr, 16.4, 12.0);
            cairo_move_to(cr, 11.4, 15.8);
            cairo_line_to(cr, 14.8, 15.8);
            cairo_stroke(cr);
            break;
        case SettingsPageId::Clipboard:
            rounded(cr, 4.8, 5.2, 14.4, 15.6, 2.2);
            cairo_stroke(cr);
            rounded(cr, 8.6, 2.8, 6.8, 3.8, 1.2);
            cairo_stroke(cr);
            cairo_move_to(cr, 8.4, 11.0);
            cairo_line_to(cr, 15.6, 11.0);
            cairo_move_to(cr, 8.4, 14.8);
            cairo_line_to(cr, 13.6, 14.8);
            cairo_stroke(cr);
            break;
        case SettingsPageId::Learning:
            cairo_save(cr);
            cairo_scale(cr, 24.0 / 16.0, 24.0 / 16.0);
            cairo_set_line_width(cr, 1.15);
            cairo_move_to(cr, 8, 3.2);
            cairo_curve_to(cr, 7.5, 1.1, 4.5, 1.1, 4, 3.1);
            cairo_curve_to(cr, 1.6, 3.1, 1, 5.9, 2.5, 7.3);
            cairo_curve_to(cr, .9, 9.3, 2, 11.9, 4.1, 12);
            cairo_curve_to(cr, 4.5, 14.4, 7.4, 14.5, 8, 12.5);
            cairo_curve_to(cr, 8.6, 14.5, 11.5, 14.4, 11.9, 12);
            cairo_curve_to(cr, 14, 11.9, 15.1, 9.3, 13.5, 7.3);
            cairo_curve_to(cr, 15, 5.9, 14.4, 3.1, 12, 3.1);
            cairo_curve_to(cr, 11.5, 1.1, 8.5, 1.1, 8, 3.2);
            cairo_line_to(cr, 8, 12.5);
            cairo_move_to(cr, 4.2, 5.1);
            cairo_curve_to(cr, 5.9, 5.2, 6.2, 6.4, 5.6, 7.5);
            cairo_move_to(cr, 11.8, 5.1);
            cairo_curve_to(cr, 10.1, 5.2, 9.8, 6.4, 10.4, 7.5);
            cairo_move_to(cr, 4.6, 10.4);
            cairo_curve_to(cr, 5.8, 9.4, 7.3, 9.8, 8, 11);
            cairo_curve_to(cr, 8.7, 9.8, 10.2, 9.4, 11.4, 10.4);
            cairo_stroke(cr);
            cairo_restore(cr);
            break;
        case SettingsPageId::Updates:
            cairo_move_to(cr, 12.0, 15.2);
            cairo_line_to(cr, 12.0, 4.5);
            cairo_move_to(cr, 7.8, 8.6);
            cairo_line_to(cr, 12.0, 4.3);
            cairo_line_to(cr, 16.2, 8.6);
            cairo_move_to(cr, 5.0, 18.8);
            cairo_line_to(cr, 19.0, 18.8);
            cairo_stroke(cr);
            break;
        case SettingsPageId::Diagnostics:
            rounded(cr, 3.0, 4.2, 18.0, 15.6, 2.6);
            cairo_stroke(cr);
            cairo_move_to(cr, 6.0, 12.2);
            cairo_line_to(cr, 9.0, 12.2);
            cairo_line_to(cr, 10.8, 8.4);
            cairo_line_to(cr, 13.4, 15.8);
            cairo_line_to(cr, 15.2, 12.2);
            cairo_line_to(cr, 18.0, 12.2);
            cairo_stroke(cr);
            break;
        }
        cairo_restore(cr);
        return FALSE;
    }), GINT_TO_POINTER(static_cast<int>(page)));
    return icon;
}

GtkWidget *createSettingsStatusArt(SettingsStatusArt kind) {
    auto *art = gtk_drawing_area_new();
    gtk_widget_set_size_request(art, 72, 64);
    gtk_widget_set_valign(art, GTK_ALIGN_CENTER);
    addStyleClass(art, "modernime-status-art");
    setAccessibleWidgetText(art, kind == SettingsStatusArt::Release ? "版本更新" : "输入服务", {});
    g_signal_connect(art, "draw", G_CALLBACK(+[](GtkWidget *widget, cairo_t *cr, gpointer data) -> gboolean {
        auto *context = gtk_widget_get_style_context(widget);
        GdkRGBA ink{};
        GdkRGBA paper{};
        gtk_style_context_get_color(context, gtk_widget_get_state_flags(widget), &ink);
        gtk_style_context_lookup_color(context, "theme_base_color", &paper);
        cairo_save(cr);
        cairo_translate(cr, (gtk_widget_get_allocated_width(widget) - 72) / 2.0,
                        (gtk_widget_get_allocated_height(widget) - 64) / 2.0);
        cairo_set_line_width(cr, 1.8);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
        const auto color = [&](double alpha) {
            cairo_set_source_rgba(cr, ink.red, ink.green, ink.blue, alpha);
        };
        const auto rounded = [&](double x, double y, double w, double h, double radius) {
            constexpr double pi = 3.141592653589793;
            cairo_new_sub_path(cr);
            cairo_arc(cr, x+w-radius, y+radius, radius, -pi/2, 0);
            cairo_arc(cr, x+w-radius, y+h-radius, radius, 0, pi/2);
            cairo_arc(cr, x+radius, y+h-radius, radius, pi/2, pi);
            cairo_arc(cr, x+radius, y+radius, radius, pi, 3*pi/2);
            cairo_close_path(cr);
        };
        if (GPOINTER_TO_INT(data) == static_cast<int>(SettingsStatusArt::Release)) {
            // Successive release sheets; the download mark describes updates,
            // not a claim that the remote repository is already current.
            for (int layer = 0; layer < 3; ++layer) {
                rounded(20-layer*5, 5+layer*6, 34, 40, 6);
                gdk_cairo_set_source_rgba(cr, &paper); cairo_fill_preserve(cr);
                color(0.07 + layer*0.04); cairo_fill_preserve(cr);
                color(0.25 + layer*0.25); cairo_stroke(cr);
            }
            color(0.85);
            cairo_move_to(cr, 19, 29); cairo_line_to(cr, 35, 29);
            cairo_move_to(cr, 19, 36); cairo_line_to(cr, 30, 36);
            cairo_move_to(cr, 19, 43); cairo_line_to(cr, 26, 43); cairo_stroke(cr);
            cairo_arc(cr, 53, 47, 13, 0, 6.283185307);
            gdk_cairo_set_source_rgba(cr, &paper); cairo_fill_preserve(cr);
            color(0.12); cairo_fill_preserve(cr); color(0.8); cairo_stroke(cr);
            cairo_move_to(cr, 53, 40); cairo_line_to(cr, 53, 49);
            cairo_move_to(cr, 49, 46); cairo_line_to(cr, 53, 50); cairo_line_to(cr, 57, 46);
            cairo_move_to(cr, 48, 54); cairo_line_to(cr, 58, 54); cairo_stroke(cr);
        } else {
            // Composition strip above a keyboard ties diagnostics to typing.
            rounded(11, 6, 45, 17, 5); color(0.09); cairo_fill_preserve(cr);
            color(0.5); cairo_stroke(cr);
            color(0.9);
            cairo_move_to(cr, 19, 15); cairo_line_to(cr, 28, 15);
            cairo_move_to(cr, 33, 15); cairo_line_to(cr, 39, 15);
            cairo_move_to(cr, 46, 11); cairo_line_to(cr, 46, 18); cairo_stroke(cr);
            rounded(4, 30, 62, 28, 7); color(0.08); cairo_fill_preserve(cr);
            color(0.65); cairo_stroke(cr);
            for (int key = 0; key < 6; ++key) {
                rounded(12+key*7.5, 37, 4.5, 4.5, 1); color(0.65); cairo_fill(cr);
            }
            rounded(23, 47, 23, 4, 1.5); color(0.65); cairo_fill(cr);
            cairo_arc(cr, 61, 12, 5, 0, 6.283185307);
            gdk_cairo_set_source_rgba(cr, &paper); cairo_fill_preserve(cr);
            color(1.0); cairo_fill(cr);
        }
        cairo_restore(cr);
        return FALSE;
    }), GINT_TO_POINTER(static_cast<int>(kind)));
    return art;
}

std::string_view settingsStyles() {
    return R"css(
        /* Native settings surfaces: neutral chrome, bounded groups, restrained accents. */
        @define-color theme_bg_color #f5f6f7;
        @define-color theme_base_color #ffffff;
        @define-color theme_fg_color #242b35;
        @define-color insensitive_fg_color #626c79;
        @define-color borders #dce0e5;
        @define-color theme_selected_bg_color #1262ff;
        @define-color theme_selected_fg_color #ffffff;
        @define-color modernime_sidebar_color #edf0f4;
        @define-color modernime_sidebar_ink #262b32;
        @define-color modernime_sidebar_selected_bg @theme_selected_bg_color;
        @define-color modernime_sidebar_selected_fg @theme_selected_fg_color;
        @define-color modernime_sidebar_muted #6b727d;
        @define-color modernime_control_border #bfc7d1;
        @define-color modernime_accent_surface #e5eeff;
        @define-color modernime_nav_fg_color #0b55eb;
        @define-color modernime_shadow #203a64;
        @define-color warning_color #805800;
        @define-color error_color #b83042;
        @define-color success_color #147452;
        @define-color modernime_hover_color #f7faff;
        @define-color modernime_pressed_color #dce8ff;
        @define-color modernime_inset_color #eceff2;
        @define-color modernime_accent_hover #0957ed;
        @define-color modernime_accent_pressed #084bd0;
        @define-color modernime_muted_control #9aa9bd;
        @define-color modernime_control_surface #ffffff;
        @define-color modernime_switch_thumb #ffffff;
        @define-color modernime_disabled_fg #748195;
        @define-color modernime_nav_border_color alpha(@theme_selected_bg_color, 0.32);
        @define-color modernime_nav_marker_color transparent;
        @define-color modernime_focus_hint_fill alpha(@theme_selected_bg_color, 0.08);
        @define-color modernime_focus_hint_border alpha(@theme_selected_bg_color, 0.55);
        .modernime-settings {
            background-color: @theme_bg_color;
            color: @theme_fg_color;
            border-radius: 12px;
            font-size: 14px;
        }

        .modernime-sidebar { border-right: 1px solid @borders; background-color: @modernime_sidebar_color; color: @modernime_sidebar_ink; box-shadow: none; padding: 18px 6px 10px; }

        .modernime-sidebar viewport {
            background-color: transparent;
            border: none;
        }

        .modernime-sidebar-group {
            font-size: 11px;
            font-weight: 700;
            color: @insensitive_fg_color;
            margin-top: 6px;
            margin-bottom: 2px;
            margin-left: 8px;
            letter-spacing: 0.5px;
        }

        .modernime-settings entry.modernime-search-box { border-radius: 7px; background-image: none; background-color: @theme_base_color; border: 1px solid transparent; box-shadow: none; color: @theme_fg_color; padding: 7px 10px; margin-bottom: 6px; }
        .modernime-settings entry.modernime-search-box:hover { border-color: @borders; }
        .modernime-settings entry.modernime-search-box:focus { background-color: @theme_base_color; color: @theme_fg_color; border-color: @theme_selected_bg_color; }

        .modernime-nav-button { border-radius: 8px; background-image: none; background-color: transparent; box-shadow: none; padding: 4px 8px; margin: 2px 0; border: 1px solid transparent; color: @modernime_sidebar_ink; transition: none; }

        .modernime-settings .modernime-nav-button:hover { background-color: alpha(@modernime_sidebar_ink, 0.08); border-color: alpha(@modernime_sidebar_ink, 0.16); box-shadow: none; }

        .modernime-settings .modernime-nav-button:active {
            background-color: @modernime_pressed_color;
            box-shadow: none;
        }

        .modernime-settings .modernime-nav-button.modernime-nav-selected {
            background-color: @modernime_sidebar_selected_bg;
            border-color: @modernime_sidebar_selected_bg;
            background-image: none;
            color: @modernime_sidebar_selected_fg;
            outline-color: @modernime_sidebar_selected_fg;
            box-shadow: none;
            font-weight: 500;
        }
        .modernime-settings .modernime-nav-button.modernime-nav-selected:hover,
        .modernime-settings .modernime-nav-button.modernime-nav-selected:active {
            background-color: @modernime_sidebar_selected_bg;
            border-color: @modernime_sidebar_selected_bg;
            box-shadow: none;
        }
        .modernime-nav-button.modernime-nav-selected * {
            color: @modernime_sidebar_selected_fg;
        }
        .modernime-settings .modernime-nav-button,
        .modernime-settings .modernime-nav-button * {
            transition: none;
        }
        /* The moving selection is painted once by the navigation container. */
        .modernime-settings .modernime-nav-motion .modernime-nav-button.modernime-nav-selected,
        .modernime-settings .modernime-nav-motion .modernime-nav-button.modernime-nav-selected:hover,
        .modernime-settings .modernime-nav-motion .modernime-nav-button.modernime-nav-selected:active {
            background-color: transparent;
            background-image: none;
            border-color: transparent;
            box-shadow: none;
        }

        .modernime-code-block {
            background-color: @modernime_inset_color;
            border: 1px solid @borders;
            border-radius: 8px;
            padding: 12px;
            color: @theme_fg_color;
            font-family: monospace;
            font-size: 12px;
        }

        .modernime-update-notice {
            background-color: @modernime_accent_surface;
            border: 1px solid @borders;
            border-radius: 8px;
            padding: 12px;
            color: @theme_fg_color;
        }
        .modernime-update-notice label, .modernime-update-notice image {
            color: @theme_fg_color;
        }

        .modernime-page,
        .modernime-page-scroller,
        .modernime-page-viewport,
        .modernime-page-scroller > viewport,
        .modernime-page-stack,
        .modernime-page-surface {
            background-color: @theme_bg_color;
            border: none;
        }

        .modernime-page-title { font-size: 23px; font-weight: 600; color: @theme_fg_color; }

        .modernime-page-subtitle {
            font-size: 13px;
            color: @insensitive_fg_color;
            margin-top: 2px;
            margin-bottom: 0;
        }

        .modernime-description,
        .modernime-path {
            color: @insensitive_fg_color;
            font-size: 12.5px;
        }

        .modernime-dictionary-switcher {
            background-color: @modernime_inset_color;
            border: 1px solid @borders;
            border-radius: 7px;
            padding: 3px;
        }
        .modernime-settings .modernime-dictionary-switcher button {
            background-color: transparent;
            background-image: none;
            border: 1px solid transparent;
            padding: 4px 14px;
            min-width: 0;
            min-height: 22px;
            border-radius: 5px;
            box-shadow: none;
            color: @insensitive_fg_color;
            font-size: 13px;
        }
        .modernime-settings .modernime-dictionary-switcher button:checked {
            background-color: @theme_base_color;
            border-color: @modernime_control_border;
            color: @theme_fg_color;
            font-weight: 600;
            box-shadow: none;
        }
        .modernime-settings .modernime-dictionary-switcher button:hover:not(:checked) {
            color: @theme_fg_color;
            background-color: @modernime_hover_color;
        }
        .modernime-settings.modernime-keyboard-focus .modernime-dictionary-switcher button:focus {
            -gtk-outline-radius: 5px;
        }
        .modernime-style-selector {
            background-color: @modernime_inset_color;
            border-radius: 9px;
            padding: 3px;
        }
        .modernime-settings .modernime-style-option {
            background-color: transparent;
            border-color: transparent;
            border-radius: 7px;
            min-width: 38px;
            padding: 6px 12px;
        }
        .modernime-settings .modernime-style-option:checked {
            background-color: @modernime_control_surface;
            border-color: @borders;
            color: @modernime_nav_fg_color;
            font-weight: 600;
            box-shadow: none;
        }
        .modernime-settings .modernime-style-option:hover:not(:checked) {
            background-color: @modernime_hover_color;
        }
        .modernime-settings treeview header button,
        .modernime-settings treeview header button:hover,
        .modernime-settings treeview header button:active {
            min-height: 22px;
            padding: 6px 10px;
            border: none;
            border-bottom: 1px solid @borders;
            border-radius: 0;
            background-color: @modernime_inset_color;
            box-shadow: none;
            color: @insensitive_fg_color;
            font-size: 12px;
            font-weight: 500;
        }
        .modernime-settings treeview {
            -GtkTreeView-horizontal-separator: 16;
            -GtkTreeView-vertical-separator: 8;
            border: none;
        }
        .modernime-settings treeview:selected { color: @modernime_nav_fg_color; }
        .modernime-settings treeview:selected:focus { color: @modernime_nav_fg_color; }
        .modernime-settings treeview:selected,
        .modernime-settings treeview:selected:focus { background-color: @modernime_accent_surface; }
        .modernime-settings treeview:hover:not(:selected) { background-color: @modernime_hover_color; }
        .modernime-settings treeview:focus { outline-offset: -2px; }
        .modernime-data-summary {
            font-size: 16px;
            font-weight: 600;
            margin: 6px 0;
        }
        .modernime-calculator-result { font-size: 26px; font-weight: 600; }
        .modernime-editor-header { margin-bottom: 10px; }
        .modernime-editor-header .modernime-section-title { margin: 0; }

        .modernime-settings .modernime-details-button,
        .modernime-settings .modernime-details-button:hover,
        .modernime-settings .modernime-details-button:checked {
            padding: 14px 10px;
            font-size: 15px;
            font-weight: 500;
            background-color: transparent;
            border: none;
            box-shadow: none;
        }
        .modernime-details {
            border-bottom: 1px solid @borders;
        }
        .modernime-details:last-child { border-bottom: none; }
        .modernime-details-content { padding: 4px 10px 18px; }
        .modernime-section.modernime-compact-disclosure { padding: 4px 10px; }
        .modernime-compact-disclosure .modernime-details-content { padding: 0 10px 10px; }
        .modernime-update-details .modernime-details { border: none; }
        .modernime-update-details .modernime-details-content { padding: 14px 12px 18px; }
        .modernime-update-details .modernime-details-content.modernime-release-content { padding: 0; }
        .modernime-release-notes-scroll {
            border: none;
            border-radius: 0;
            background-color: transparent;
        }
        .modernime-release-notes-scroll:focus {
            outline: 2px solid alpha(@theme_selected_bg_color, 0.6);
            outline-offset: -2px;
        }
        .modernime-release-notes-scroll viewport { background-color: transparent; }
        .modernime-release-notes-scroll undershoot { background: none; box-shadow: none; }
        .modernime-release-notes-body { padding: 0; }
        .modernime-settings .modernime-update-details .modernime-details-button {
            padding: 12px;
        }
        .modernime-settings .modernime-update-details .modernime-details-button:checked {
            background-color: transparent;
        }
        .modernime-settings .modernime-update-details .modernime-details-button:hover {
            background-color: transparent;
            color: @modernime_nav_fg_color;
        }
        .modernime-settings .modernime-update-details .modernime-details-button:active {
            background-color: @modernime_pressed_color;
        }
        .modernime-update-summary { padding: 20px 22px; }
        .modernime-update-progress trough { min-height: 6px; border-radius: 6px; background: @modernime_accent_surface; border: none; }
        .modernime-update-progress progress { min-height: 6px; border-radius: 6px; background: @theme_selected_bg_color; border: none; }
        .modernime-current-version { font-size: 26px; font-weight: 600; }
        .modernime-update-status { font-size: 13px; color: @insensitive_fg_color; }
        .modernime-diagnostics-card { padding: 18px 22px; }
        .modernime-diagnostics-card .modernime-setting-row { padding: 16px 0; }
        .modernime-diagnostics-card .modernime-setting-title { font-size: 14px; }
        .modernime-runtime-summary {
            background-color: transparent;
            border: none;
            box-shadow: none;
            padding: 12px 0 20px;
        }
        .modernime-runtime-summary label {
            font-size: 18px;
            font-weight: 600;
            color: @theme_fg_color;
        }
        .modernime-runtime-summary image { color: @theme_selected_bg_color; }
        .modernime-runtime-summary.warning label,
        .modernime-runtime-summary.warning image { color: @warning_color; }
        .modernime-runtime-summary.error label,
        .modernime-runtime-summary.error image { color: @error_color; }
        .modernime-diagnostics-card .modernime-diagnostics-value {
            font-size: 15px;
            font-weight: 500;
            color: @theme_fg_color;
            background-color: transparent;
            border: none;
            border-radius: 0;
            padding: 0;
        }
        .modernime-diagnostics-card .modernime-badge-amber { color: @warning_color; }
        .modernime-diagnostics-card .modernime-badge-red { color: @error_color; }
        .modernime-diagnostics-card button { padding: 7px 13px; }

        .modernime-section {
            border: 1px solid @borders;
            border-radius: 9px;
            background-color: @theme_base_color;
            box-shadow: 0 1px 2px alpha(@modernime_shadow, 0.025);
            padding: 14px 18px;
            margin-bottom: 4px;
        }
        .modernime-section .modernime-section {
            border: none;
            background-color: transparent;
            box-shadow: none;
            padding: 4px 0;
            margin-bottom: 0;
        }

        .modernime-section > .modernime-description {
            margin-bottom: 12px;
        }

        .modernime-section-title {
            margin-bottom: 8px;
            font-size: 15px;
            font-weight: 600;
            color: @theme_fg_color;
        }

        .modernime-setting-row {
            padding: 12px 0;
            border-bottom: 1px solid alpha(@borders, 0.7);
        }

        .modernime-setting-row:last-child {
            border-bottom: none;
        }

        .modernime-setting-title {
            font-size: 14px;
            font-weight: 500;
            color: @theme_fg_color;
        }

        .modernime-setting-desc {
            font-size: 12px;
            color: @insensitive_fg_color;
        }

        /* Overview workbench & onboarding */
        .modernime-status-dot {
            min-width: 9px;
            min-height: 9px;
            border-radius: 999px;
            background-color: @success_color;
        }
        .modernime-status-dot.warning { background-color: @warning_color; }
        .modernime-status-dot.error { background-color: @error_color; }
        .modernime-overview-hero {
            padding: 12px 16px;
        }
        .modernime-compact-card {
            padding: 13px 18px;
        }
        .modernime-compact-card .modernime-section-title {
            margin-bottom: 6px;
        }
        .modernime-compact-card .modernime-setting-row {
            padding: 8px 0;
        }
        .modernime-overview-status-label { font-size: 15px; font-weight: 600; color: @theme_fg_color; }
        .modernime-overview-meta { font-size: 12.5px; color: @insensitive_fg_color; }
        .modernime-overview-tile {
            border: 1px solid @borders;
            border-radius: 9px;
            background-color: @theme_base_color;
            padding: 10px 14px;
            box-shadow: none;
        }
        .modernime-settings button.modernime-overview-tile:hover {
            background-color: @modernime_hover_color;
            border-color: @modernime_control_border;
        }
        .modernime-settings button.modernime-overview-tile:active {
            background-color: @modernime_pressed_color;
        }
        .modernime-overview-tile-count { font-size: 20px; font-weight: 600; color: @theme_fg_color; }
        .modernime-overview-tile-title { font-size: 13px; color: @insensitive_fg_color; }
        .modernime-onboarding-card {
            border: 1px solid @modernime_nav_border_color;
            border-radius: 10px;
            background-color: @theme_base_color;
            padding: 16px 18px;
        }
        .modernime-onboarding-step {
            font-size: 12px;
            font-weight: 600;
            color: @modernime_nav_fg_color;
        }
        .modernime-sandbox-entry {
            min-height: 32px;
            padding: 6px 12px;
            border-radius: 8px;
        }

        /* Candidate theme swatch grid */
        .modernime-theme-grid { background-color: transparent; }
        .modernime-theme-grid > flowboxchild { padding: 0; outline: none; }
        .modernime-settings button.modernime-theme-tile {
            border: 1px solid @borders;
            border-radius: 8px;
            background-color: @modernime_control_surface;
            padding: 8px 10px;
            min-width: 0;
            box-shadow: none;
        }
        .modernime-settings button.modernime-theme-tile:hover {
            background-color: @modernime_hover_color;
            border-color: @modernime_control_border;
        }
        .modernime-settings button.modernime-theme-tile:checked {
            background-color: @modernime_accent_surface;
            border-color: @theme_selected_bg_color;
            color: @modernime_nav_fg_color;
            font-weight: 600;
        }
        .modernime-settings button.modernime-theme-tile:checked label {
            color: @modernime_nav_fg_color;
        }

        /* Floating Toast */
        .modernime-toast {
            background-color: @theme_base_color;
            border: 1px solid @modernime_control_border;
            border-radius: 999px;
            padding: 7px 14px;
            box-shadow: 0 6px 20px alpha(@modernime_shadow, 0.14);
        }
        .modernime-toast.error {
            border-color: alpha(@error_color, 0.55);
        }
        .modernime-toast.error label { color: @error_color; }
        .modernime-toast.warning {
            border-color: alpha(@warning_color, 0.55);
        }
        .modernime-toast-text { font-size: 13px; font-weight: 500; color: @theme_fg_color; }
        .modernime-settings button.modernime-toast-action {
            min-height: 20px;
            padding: 2px 10px;
            border-radius: 999px;
            font-size: 12px;
            font-weight: 600;
            color: @modernime_nav_fg_color;
            background-color: @modernime_accent_surface;
            border-color: transparent;
        }
        .modernime-settings button.modernime-toast-action:hover {
            background-color: @modernime_pressed_color;
        }
        .modernime-settings button.modernime-sidebar-version {
            background-color: transparent;
            border-color: transparent;
            box-shadow: none;
            padding: 4px 0;
            min-height: 0;
            font-size: 12px;
            color: @modernime_sidebar_muted;
        }
        .modernime-settings button.modernime-sidebar-version:hover {
            color: @modernime_sidebar_ink;
            background-color: transparent;
            border-color: transparent;
        }

        /* Overview is a native status and destination list, without a trial field. */
        .modernime-overview-status-line {
            padding: 8px 2px 14px;
        }
        .modernime-overview-status-label { font-size: 14px; color: @theme_fg_color; }
        .modernime-overview-list {
            border: 1px solid @borders;
            border-radius: 9px;
            background-color: @theme_base_color;
            padding: 2px 16px;
        }
        .modernime-settings button.modernime-overview-row {
            padding: 15px 0;
            min-height: 24px;
            border: none;
            border-bottom: 1px solid @borders;
            border-radius: 0;
            background-color: transparent;
            box-shadow: none;
        }
        .modernime-settings button.modernime-overview-row:last-child { border-bottom: none; }
        .modernime-settings button.modernime-overview-row:hover { background-color: @modernime_hover_color; }
        .modernime-settings button.modernime-overview-row:active { background-color: @modernime_pressed_color; }
        .modernime-overview-row-title { font-size: 14px; font-weight: 500; color: @theme_fg_color; }
        .modernime-overview-row-count { font-size: 13px; color: @insensitive_fg_color; }
        .modernime-overview-row image { color: @insensitive_fg_color; }
        .modernime-overview-notices {
            border: 1px solid alpha(@warning_color, 0.4);
            border-radius: 9px;
            background-color: alpha(@warning_color, 0.06);
        }
        .modernime-settings button.modernime-overview-notice {
            padding: 10px 12px;
            border: none;
            box-shadow: none;
            background-color: transparent;
        }
        .modernime-settings button.modernime-overview-notice:hover {
            background-color: @modernime_hover_color;
        }
        .modernime-overview-notice image { color: @warning_color; }

        /* Status & Badges */
        .modernime-status {
            border-radius: 6px;
            color: @insensitive_fg_color;
            transition: color 150ms ease;
        }
        .modernime-status label, .modernime-status image { transition: color 150ms ease; }

        .modernime-status-banner {
            background-color: @modernime_accent_surface;
            border: 1px solid @borders;
            border-radius: 8px;
            padding: 9px 13px;
            margin-bottom: 14px;
        }
        .modernime-status-banner label {
            color: @modernime_nav_fg_color;
            font-size: 13px;
            font-weight: 500;
        }
        .modernime-status-banner image {
            color: @theme_selected_bg_color;
        }
        .modernime-status-banner.error {
            background-color: alpha(@error_color, 0.10);
            border-color: alpha(@error_color, 0.3);
        }
        .modernime-status-banner.error label {
            color: @error_color;
        }
        .modernime-status-banner.error image {
            color: @error_color;
        }
        .modernime-status-banner.warning {
            background-color: alpha(@warning_color, 0.12);
            border-color: alpha(@warning_color, 0.12);
        }
        .modernime-status-banner.warning label {
            color: @warning_color;
        }
        .modernime-status-banner.warning image {
            color: @warning_color;
        }
        .modernime-status-banner.success {
            background-color: alpha(@success_color, 0.12);
            border-color: alpha(@success_color, 0.12);
        }
        .modernime-status-banner.success label {
            color: @success_color;
        }
        .modernime-status-banner.success image {
            color: @success_color;
        }

        .modernime-badge-green {
            background-color: alpha(@success_color, 0.12);
            color: @success_color;
            font-weight: 600;
            font-size: 12.5px;
            border-radius: 6px;
            padding: 3px 8px;
            border: 1px solid transparent;
        }

        .modernime-badge-amber {
            background-color: alpha(@warning_color, 0.12);
            color: @warning_color;
            font-weight: 600;
            font-size: 12.5px;
            border-radius: 6px;
            padding: 3px 8px;
            border: 1px solid transparent;
        }

        .modernime-badge-red {
            background-color: alpha(@error_color, 0.12);
            color: @error_color;
            font-weight: 600;
            font-size: 12.5px;
            border-radius: 6px;
            padding: 3px 8px;
            border: 1px solid transparent;
        }

        .modernime-badge-neutral {
            background-color: @modernime_inset_color;
            color: @theme_fg_color;
            font-weight: 500;
            font-size: 12.5px;
            border-radius: 6px;
            padding: 3px 8px;
            border: 1px solid transparent;
        }

        .modernime-status-dirty {
            color: @modernime_nav_fg_color;
            font-weight: 600;
        }

        .modernime-status-error,
        entry.error,
        .modernime-settings button.modernime-shortcut-btn.error {
            color: @error_color;
        }

        .modernime-focus-fallback {
            border-radius: 8px;
            box-shadow: inset 0 0 0 2px @theme_selected_bg_color;
        }
        .modernime-settings:not(.modernime-keyboard-focus) .modernime-focus-fallback {
            box-shadow: none;
        }

        entry.error,
        .modernime-settings button.modernime-shortcut-btn.error {
            border-color: @error_color;
        }

        /* Bottom Bar */
        .modernime-bottom-bar {
            border-top: 1px solid @borders;
            background-color: @theme_base_color;
            box-shadow: none;
            border-radius: 0 0 12px 12px;
            padding: 8px 24px;
        }

        /* Preview Box */
        .modernime-preview-bar {
            background-color: @modernime_inset_color;
            border: 1px solid @borders;
            border-radius: 10px;
            padding: 12px 16px;
            margin-top: 8px;
        }

        /* Clipboard History Cards & Color Blocks */
        .modernime-clipboard-list { background-color: transparent; }
        .modernime-clipboard-list row {
            background-color: transparent;
            padding: 3px 0;
            border: none;
            color: @theme_fg_color;
        }
        .modernime-clipboard-list row:selected { background-color: transparent; }
        .modernime-clipboard-card {
            border: 1px solid @borders;
            border-left: 1px solid @borders;
            border-radius: 8px;
            background-color: @theme_base_color;
            padding: 14px 16px;
            margin: 1px 2px;
            transition: background-color 140ms ease, border-color 140ms ease;
        }
        .modernime-clipboard-card:hover {
            background-color: @modernime_hover_color;
            border-color: @borders;
        }
        .modernime-clipboard-list row:selected .modernime-clipboard-card {
            border-color: @modernime_control_border;
            background-color: @modernime_accent_surface;
            box-shadow: none;
        }
        .modernime-card-index {
            min-width: 20px;
            font-size: 11px;
            font-weight: 600;
            color: @insensitive_fg_color;
        }
        .modernime-badge-code, .modernime-badge-url,
        .modernime-badge-multiline, .modernime-badge-text {
            font-size: 12px;
            color: @insensitive_fg_color;
        }
        .modernime-card-meta { font-size: 11px; color: @insensitive_fg_color; }
        .modernime-card-preview { font-size: 14px; color: @theme_fg_color; }
        .modernime-card-expanded-box {
            border-radius: 6px;
            border: 1px solid @borders;
            background-color: @theme_base_color;
        }
        .modernime-clipboard-reader, .modernime-clipboard-reader text {
            font-size: 14px;
            color: @theme_fg_color;
            background-color: @theme_base_color;
        }
        .modernime-card-code {
            font-family: monospace;
            font-size: 13px;
            color: @theme_fg_color;
        }
        .modernime-toggle-btn, .modernime-card-btn {
            font-size: 12px;
            min-height: 22px;
            padding: 2px 8px;
            border-radius: 5px;
            color: @theme_selected_bg_color;
            border: 1px solid transparent;
            background-image: none;
            background-color: transparent;
            box-shadow: none;
        }
        .modernime-toggle-btn:hover, .modernime-card-btn:hover {
            background-color: @modernime_accent_surface;
            border-color: @modernime_control_border;
        }
        .modernime-keyboard-focus .modernime-toggle-btn:focus,
        .modernime-keyboard-focus .modernime-card-btn:focus {
            border-color: @theme_selected_bg_color;
        }
        .modernime-toggle-btn label, .modernime-card-btn label { color: @theme_selected_bg_color; }
        .modernime-clipboard-toolbar { margin: 4px 0 8px; }

        .modernime-shortcut-btn {
            font-family: monospace, DejaVu Sans Mono, Liberation Mono, sans-serif;
            font-size: 13px;
            font-weight: 600;
            padding: 7px 13px;
            min-width: 140px;
            border-radius: 8px;
            border: 1px solid @borders;
            background-color: @modernime_control_surface;
            color: @theme_fg_color;
            transition: background-color 100ms ease, border-color 100ms ease;
        }

        .modernime-shortcut-btn:hover {
            background-color: @modernime_hover_color;
            border-color: @modernime_control_border;
        }

        .modernime-settings .modernime-shortcut-btn.recording {
            border-color: @theme_selected_bg_color;
            background-color: @modernime_accent_surface;
            color: @modernime_nav_fg_color;
            box-shadow: inset 0 0 0 1px @theme_selected_bg_color;
        }

        /* The production candidate renderer is the focal surface of this workspace. */
        .modernime-preview-card { border: 1px solid @borders; border-radius: 9px; background-color: @modernime_inset_color; box-shadow: none; padding: 14px 18px; margin-bottom: 4px; }
        .modernime-preview-card scrolledwindow,
        .modernime-preview-card viewport,
        .modernime-preview-card drawingarea {
            background-color: transparent;
            border: none;
        }

        .modernime-candidate-workspace,
        .modernime-candidate-workspace viewport,
        .modernime-candidate-controls,
        .modernime-candidate-controls > stack,
        .modernime-candidate-controls scrolledwindow,
        .modernime-candidate-controls viewport {
            background-color: transparent;
            border: none;
            box-shadow: none;
        }
        .modernime-candidate-task { padding: 12px 2px 4px; }
        .modernime-candidate-workspace-wide .modernime-candidate-task { padding: 12px 0 4px 12px; }
        .modernime-candidate-controls > header {
            background-color: transparent;
            background-image: none;
            border: none;
            box-shadow: none;
            padding: 0 0 4px;
        }
        .modernime-candidate-controls > header tabs {
            background-color: @modernime_inset_color;
            border: 1px solid @borders;
            border-radius: 7px;
            padding: 3px;
        }
        .modernime-candidate-controls > header tab {
            background-color: transparent;
            background-image: none;
            border: 1px solid transparent;
            border-radius: 5px;
            box-shadow: none;
            min-height: 22px;
            padding: 4px 14px;
            margin: 0;
            color: @insensitive_fg_color;
            font-size: 13px;
        }
        .modernime-candidate-controls > header tab:checked {
            background-color: @theme_base_color;
            border-color: @modernime_control_border;
            color: @theme_fg_color;
            box-shadow: none;
            font-weight: 600;
        }
        .modernime-candidate-controls > header tab:hover:not(:checked) {
            background-color: @modernime_hover_color;
            color: @theme_fg_color;
        }
        .modernime-keyboard-focus .modernime-candidate-controls > header tab:focus {
            outline: 2px solid @theme_selected_bg_color;
            outline-offset: -2px;
        }
        .modernime-candidate-controls undershoot { background: none; box-shadow: none; }
        .modernime-content-details { background-color: @theme_base_color; border: 1px solid @borders; border-radius: 12px; box-shadow: none; padding: 18px; }
        .modernime-word-detail-title { font-size: 25px; font-weight: 600; margin-bottom: 10px; }
        .modernime-content-detail-empty { color: @insensitive_fg_color; padding: 14px; }
        .modernime-content-detail-empty .modernime-word-detail-title { font-size: 14px; font-weight: 400; }
        .modernime-content-toolbar { margin: 0 0 12px; }
        .modernime-learning-panel {
            background-color: @theme_base_color;
            border: 1px solid @borders;
            border-radius: 9px;
            padding: 12px;
        }
        .modernime-learning-filterbar { padding: 0 2px 4px; }
        .modernime-learning-table {
            border: 1px solid @borders;
            border-radius: 5px;
            background-color: @theme_base_color;
        }
        .modernime-learning-selection {
            border-top: 1px solid @borders;
            padding: 8px 2px 0;
        }
        .modernime-learning-pager { padding-top: 4px; }
        .modernime-learning-storage-state { padding: 0; }
        .modernime-learning-storage-state .modernime-data-summary {
            font-size: 13px; font-weight: 400;
        }
        .modernime-keycap-strip {
            background-color: @modernime_inset_color;
            border: 1px solid @borders;
            border-radius: 6px;
            padding: 6px 10px;
        }
        .modernime-keycap {
            background-color: @modernime_control_surface;
            border: 1px solid @modernime_control_border;
            border-bottom-width: 2px;
            border-radius: 4px;
            padding: 1px 6px;
            color: @theme_fg_color;
            font-family: monospace;
            font-size: 11px;
            font-weight: 600;
        }
        .modernime-keycap-action {
            color: @insensitive_fg_color;
            font-size: 12px;
        }
        .modernime-content-list.view { border: none; }
        .modernime-content-list.view header button {
            background-color: @modernime_inset_color; border: none; border-bottom: 1px solid @borders;
            border-radius: 0; padding: 6px 12px; font-size: 12px; color: @insensitive_fg_color;
        }
        .modernime-settings .modernime-content-list.view:selected { background-color: @modernime_accent_surface; color: @modernime_nav_fg_color; }
        .modernime-settings button.modernime-change-summary,
        .modernime-settings button.modernime-message-button { border-color: transparent; background-color: transparent; min-width: 0; }
        .modernime-settings button.modernime-draft-badge { color: @warning_color; background-color: alpha(@warning_color, 0.08); min-width: 0; }
        .modernime-content-details .modernime-section {
            background-color: transparent;
            border: none;
            padding: 0;
        }

        .modernime-preview-header {
            font-size: 13px;
            font-weight: 600;
            color: @insensitive_fg_color;
            margin-bottom: 6px;
        }

        .modernime-composition-text {
            font-size: 20px;
            font-weight: 500;
            color: @theme_fg_color;
            margin-bottom: 8px;
        }

        .modernime-tip-note {
            font-size: 12px;
            color: @insensitive_fg_color;
            background-color: @modernime_inset_color;
            border-radius: 8px;
            padding: 10px 12px;
            margin-top: 4px;
        }

        .modernime-sidebar-footer { font-size: 11.5px; color: @modernime_sidebar_muted; border-top: 1px solid alpha(@modernime_sidebar_ink, 0.15); padding-top: 14px; }

        button {
            border-radius: 6px;
            background-image: none;
            background-color: @modernime_control_surface;
            box-shadow: none;
            border: 1px solid @borders;
            color: @theme_fg_color;
            min-height: 20px;
            padding: 6px 14px;
            transition: background-color 100ms ease, border-color 100ms ease,
                        color 100ms ease;
        }

        button.suggested-action,
        button.suggested-action:hover,
        button.suggested-action:active,
        button.suggested-action:focus,
        button.suggested-action:focus:hover,
        button.suggested-action:focus:active {
            background-color: @theme_selected_bg_color;
            background-image: none;
            color: @theme_selected_fg_color;
            border-color: @modernime_accent_hover;
            outline-color: @theme_selected_bg_color;
            box-shadow: none;
            font-weight: 600;
        }

        button.suggested-action *,
        button.suggested-action:hover *,
        button.suggested-action:active *,
        button.suggested-action:focus * {
            color: @theme_selected_fg_color;
        }

        .modernime-nav-label { font-size: 14px; }
        .modernime-brand { font-size: 19px; font-weight: 600; color: @modernime_sidebar_ink; }
        .modernime-brand-caption { font-size: 11.5px; color: @insensitive_fg_color; }
        .modernime-settings entry,
        .modernime-settings spinbutton,
        .modernime-settings treeview,
        .modernime-settings textview text {
            background-image: none;
            background-color: @modernime_control_surface;
            color: @theme_fg_color;
            border-color: @modernime_control_border;
        }
        .modernime-settings entry {
            min-height: 20px;
            padding: 6px 10px;
            border: 1px solid @modernime_control_border;
            border-radius: 6px;
            box-shadow: none;
        }
        .modernime-settings entry:disabled,
        .modernime-settings spinbutton:disabled,
        .modernime-settings textview:disabled text {
            background-color: @modernime_inset_color;
            color: @modernime_disabled_fg;
            border-color: @borders;
        }
        .modernime-settings entry selection,
        .modernime-settings textview text selection,
        .modernime-settings treeview:selected {
            background-color: @theme_selected_bg_color;
            color: @theme_selected_fg_color;
        }
        .modernime-settings entry:focus,
        .modernime-settings spinbutton:focus {
            border-color: @theme_selected_bg_color;
            box-shadow: inset 0 0 0 1px alpha(@theme_selected_bg_color, 0.15);
        }
        .modernime-settings button:hover {
            background-color: @modernime_hover_color;
            border-color: @modernime_control_border;
        }
        .modernime-settings button:active {
            background-color: @modernime_pressed_color;
            box-shadow: none;
            transition-duration: 0ms;
        }
        .modernime-settings button:focus,
        .modernime-settings switch:focus,
        .modernime-settings checkbutton:focus check,
        .modernime-settings radiobutton:focus radio {
            outline-width: 0;
        }
        .modernime-settings.modernime-keyboard-focus button:focus {
            outline: 2px solid alpha(@theme_selected_bg_color, 0.6);
            /* Keep the focus stroke inside the control's paint/allocation box.
               An outset ring doubles its border and can survive partial redraws. */
            outline-offset: -2px;
        }
        .modernime-settings button.suggested-action:hover {
            background-color: @modernime_accent_hover;
            border-color: @modernime_accent_pressed;
        }
        .modernime-settings button.suggested-action:active {
            background-color: @modernime_accent_pressed;
            border-color: @modernime_accent_pressed;
            box-shadow: none;
        }
        .modernime-settings button.destructive-action {
            color: @error_color;
            background-color: alpha(@error_color, 0.10);
            border-color: alpha(@error_color, 0.3);
        }
        .modernime-settings button.destructive-action:hover {
            background-color: alpha(@error_color, 0.16);
            border-color: alpha(@error_color, 0.5);
        }
        .modernime-settings button.destructive-action:active {
            background-color: alpha(@error_color, 0.22);
        }
        .modernime-settings button:disabled {
            background-color: @modernime_inset_color;
            border-color: @borders;
            color: @modernime_disabled_fg;
            box-shadow: none;
        }
        .modernime-settings button.suggested-action:disabled {
            background-color: @modernime_inset_color;
            border-color: @borders;
            color: @modernime_disabled_fg;
        }
        .modernime-settings button:disabled label { color: inherit; }
        .modernime-settings .modernime-bottom-bar button { min-width: 84px; }
        .modernime-settings button.modernime-header-action {
            background-color: transparent;
            border-color: transparent;
            color: @insensitive_fg_color;
        }
        .modernime-settings button.modernime-header-action:hover {
            background-color: @modernime_hover_color;
            border-color: @borders;
            color: @theme_fg_color;
        }
        .modernime-settings switch {
            background-image: none;
            background-color: @modernime_muted_control;
            border: 1px solid @modernime_muted_control;
            box-shadow: none;
            border-radius: 16px;
            min-width: 42px;
            min-height: 24px;
            color: transparent;
        }
        .modernime-settings switch:checked {
            background-color: @theme_selected_bg_color;
            border-color: @modernime_accent_hover;
        }
        .modernime-settings switch slider {
            background-image: none;
            background-color: @modernime_switch_thumb;
            border: none;
            border-radius: 50%;
            min-width: 20px;
            min-height: 20px;
            margin: 2px;
            box-shadow: 0 1px 2px alpha(@theme_fg_color, 0.12);
        }
        .modernime-settings switch:checked slider { background-color: @theme_selected_fg_color; }
        .modernime-settings switch:disabled {
            background-color: @modernime_inset_color;
            border-color: @modernime_control_border;
        }
        .modernime-settings switch:disabled slider {
            background-color: @modernime_disabled_fg;
            box-shadow: none;
        }
        .modernime-settings.modernime-keyboard-focus switch:focus,
        .modernime-settings.modernime-keyboard-focus checkbutton:focus check,
        .modernime-settings.modernime-keyboard-focus radiobutton:focus radio {
            outline: 2px solid @theme_selected_bg_color;
            outline-offset: -2px;
        }
        .modernime-settings checkbutton check,
        .modernime-settings radiobutton radio {
            background-image: none;
            background-color: @modernime_control_surface;
            border: 1px solid @modernime_control_border;
            color: @theme_fg_color;
        }
        .modernime-settings checkbutton check:checked,
        .modernime-settings radiobutton radio:checked {
            background-image: none;
            background-color: @theme_selected_bg_color;
            border-color: @theme_selected_bg_color;
            color: @theme_selected_fg_color;
        }

        /* Anchored choices share the application's surface, typography and depth. */
        popover, popover.background, menu {
            background-color: @theme_base_color;
            background-image: none;
            color: @theme_fg_color;
            border: 1px solid @borders;
            border-radius: 12px;
            box-shadow: 0 4px 12px alpha(@modernime_shadow, 0.14);
        }
        popover label, popover modelbutton, menu menuitem { color: @theme_fg_color; }
        popover modelbutton, menu menuitem {
            border-radius: 7px;
            min-height: 24px;
            padding: 7px 12px;
        }
        popover modelbutton:hover, .modernime-keyboard-focus popover modelbutton:focus,
        menu menuitem:hover {
            background-color: @modernime_accent_surface;
            color: @modernime_nav_fg_color;
        }
        popover modelbutton:hover label, .modernime-keyboard-focus popover modelbutton:focus label,
        menu menuitem:hover label { color: @modernime_nav_fg_color; }
        .modernime-keyboard-focus popover button:focus,
        .modernime-keyboard-focus popover modelbutton:focus {
            outline: 2px solid @theme_selected_bg_color;
            outline-offset: -2px;
        }
        popover button:disabled, popover modelbutton:disabled,
        popover button:disabled label, popover modelbutton:disabled label,
        menu menuitem:disabled, menu menuitem:disabled label {
            color: @modernime_disabled_fg;
        }
        popover separator, menu separator { background-color: @borders; }
        popover modelbutton:checked { color: @modernime_nav_fg_color; }
        popover radio, popover check, menu radio, menu check {
            background-image: none;
            background-color: @modernime_control_surface;
            border: 1px solid @modernime_control_border;
            color: @theme_fg_color;
        }
        popover radio:checked, popover check:checked,
        menu radio:checked, menu check:checked {
            background-image: none;
            background-color: @theme_selected_bg_color;
            border-color: @theme_selected_bg_color;
            color: @theme_selected_fg_color;
        }
        .modernime-settings .modernime-choice { min-width: 84px; }
        .modernime-settings .modernime-choice:checked {
            background-color: @modernime_accent_surface;
            border-color: @theme_selected_bg_color;
            box-shadow: none;
        }
        .modernime-choice-popover .modernime-palette-option {
            background-image: none;
            background-color: transparent;
            border: 1px solid transparent;
            box-shadow: none;
            border-radius: 7px;
            padding: 8px 12px;
            min-width: 180px;
        }
        .modernime-choice-popover .modernime-palette-option:hover,
        .modernime-keyboard-focus .modernime-choice-popover .modernime-palette-option:focus {
            background-color: @modernime_hover_color;
        }
        .modernime-choice-popover .modernime-palette-option:checked {
            background-color: @modernime_accent_surface;
            border-color: @theme_selected_bg_color;
        }
        .modernime-choice-popover .modernime-palette-option:checked label {
            color: @modernime_nav_fg_color;
            font-weight: 700;
        }
        .modernime-choice image { color: @insensitive_fg_color; }
        .modernime-settings .modernime-details-button {
            border: 1px solid transparent;
            border-radius: 8px;
            background-image: none;
            outline-offset: -2px;
        }
        .modernime-settings .modernime-details-button:hover,
        .modernime-settings .modernime-details-button:checked {
            background-color: @modernime_hover_color;
            border: 1px solid transparent;
            box-shadow: none;
        }
        .modernime-settings .modernime-details-button:checked image {
            color: @modernime_nav_fg_color;
        }
        .modernime-settings .modernime-details-button:active {
            background-color: @modernime_pressed_color;
            box-shadow: none;
        }
        .modernime-setting-desc { margin-top: 3px; }
        .modernime-settings spinbutton {
            min-height: 38px;
            padding: 0;
            border: 1px solid @modernime_control_border;
            border-radius: 6px;
        }
        .modernime-settings spinbutton entry {
            min-height: 24px;
            padding: 7px 10px;
            border: none;
            border-radius: 8px 0 0 8px;
        }
        .modernime-settings spinbutton button {
            min-height: 24px;
            padding: 7px 8px;
            border: none;
            border-left: 1px solid @modernime_control_border;
            border-radius: 0;
            box-shadow: none;
        }
        .modernime-settings spinbutton button:last-child { border-radius: 0 8px 8px 0; }
        .modernime-settings .modernime-badge-code,
        .modernime-settings .modernime-badge-url,
        .modernime-settings .modernime-badge-multiline,
        .modernime-settings .modernime-badge-text {
            border-radius: 5px;
            padding: 3px 7px;
            font-size: 11px;
            font-weight: 600;
        }
        .modernime-settings .modernime-badge-code {
            background-color: alpha(@warning_color, 0.12); color: @warning_color;
        }
        .modernime-settings .modernime-badge-url {
            background-color: alpha(@success_color, 0.12); color: @success_color;
        }
        .modernime-settings .modernime-badge-text,
        .modernime-settings .modernime-badge-multiline {
            background-color: @modernime_accent_surface; color: @modernime_nav_fg_color;
        }
        .modernime-clipboard-type-icon { color: @insensitive_fg_color; }
        .modernime-card-url { color: @modernime_nav_fg_color; }
        .modernime-clipboard-toolbar {
            border-bottom: 1px solid @borders;
            padding-top: 12px;
            padding-bottom: 12px;
            margin-bottom: 8px;
        }
        .modernime-clipboard-menu button { min-width: 144px; }
        .modernime-action-flow { background-color: transparent; }
        .modernime-action-flow > flowboxchild { padding: 0; outline: none; }
        .modernime-settings .modernime-card-btn,
        .modernime-settings .modernime-toggle-btn {
            background: transparent; border-color: transparent; box-shadow: none;
            color: @modernime_nav_fg_color;
        }
        .modernime-settings .modernime-card-btn:hover,
        .modernime-settings .modernime-toggle-btn:hover {
            background-color: @modernime_accent_surface;
        }
        .modernime-settings .modernime-clipboard-list row:selected .modernime-clipboard-card {
            border-color: @modernime_nav_border_color;
            background-color: @modernime_accent_surface;
            box-shadow: none;
        }
        .modernime-settings scrollbar { background-color: transparent; border: none; }
        .modernime-settings scrollbar slider {
            background-color: alpha(@insensitive_fg_color, 0.45);
            border: 2px solid transparent;
            border-radius: 8px;
            min-width: 5px;
            min-height: 28px;
        }
        .modernime-settings scrollbar slider:hover,
        .modernime-settings scrollbar slider:active { background-color: @insensitive_fg_color; }
        .modernime-settings separator { background-color: @borders; min-height: 1px; }
        .modernime-settings .modernime-status-heading {
            font-size: 22px;
            font-weight: 700;
            color: @theme_fg_color;
        }
        .modernime-settings .modernime-status-hint,
        .modernime-settings .modernime-version-meta,
        .modernime-settings .modernime-check-details-message {
            font-size: 13px;
            font-weight: 400;
            color: @insensitive_fg_color;
        }
        .modernime-status-art {
            color: @modernime_nav_fg_color;
        }
        .modernime-settings .success .modernime-status-art {
            color: @success_color;
        }
        .modernime-settings .warning .modernime-status-art {
            color: @warning_color;
        }
        .modernime-settings .error .modernime-status-art {
            color: @error_color;
        }
        .modernime-settings .modernime-release-version {
            font-size: 28px;
            font-weight: 700;
            color: @theme_fg_color;
        }
        .modernime-settings .modernime-release-status {
            font-size: 13px;
            font-weight: 400;
            color: @insensitive_fg_color;
            margin-top: 4px;
        }
        .modernime-settings .warning .modernime-release-status {
            color: @warning_color;
        }
        .modernime-settings button.modernime-source-link {
            background-color: @modernime_accent_surface;
            border: 1px solid transparent;
            box-shadow: none;
            padding: 8px 14px;
            color: @modernime_nav_fg_color;
        }
        .modernime-settings button.modernime-source-link:hover {
            border-color: alpha(@theme_selected_bg_color, 0.45);
            background-color: @modernime_pressed_color;
        }
        .modernime-settings button.modernime-source-link label,
        .modernime-settings button.modernime-source-link drawingarea { color: inherit; }
        .modernime-settings .modernime-update-details button.modernime-source-link {
            background-color: transparent;
            padding: 8px 10px;
        }
        .modernime-settings .modernime-update-details button.modernime-source-link:hover {
            background-color: @modernime_hover_color;
        }
        .modernime-settings button.modernime-check-button image { margin-right: 6px; }

        /* Application prompts and FontButton windows are separate toplevels. */
        .modernime-dialog {
            border-top-left-radius: 0;
            border-top-right-radius: 0;
        }
        messagedialog.modernime-dialog .titlebar {
            background-color: @theme_bg_color;
            background-image: none;
            border: none;
            border-radius: 12px 12px 0 0;
            box-shadow: none;
            min-height: 12px;
            padding: 0;
            margin: 0;
        }
        .modernime-dialog headerbar {
            background-image: none;
            background-color: @theme_base_color;
            color: @theme_fg_color;
            border-bottom: 1px solid @borders;
            box-shadow: none;
        }
        .modernime-dialog .dialog-action-area {
            padding: 12px 16px;
            border-top: 1px solid @borders;
            background-color: @theme_base_color;
        }
        .modernime-dialog .dialog-action-area button { min-width: 64px; }
        .modernime-dialog .primary { font-size: 17px; font-weight: 600; }
        .modernime-dialog .dim-label { color: @insensitive_fg_color; opacity: 1; }
        .modernime-settings tooltip, tooltip {
            background-image: none;
            background-color: @theme_base_color;
            color: @theme_fg_color;
            border: 1px solid @modernime_control_border;
            border-radius: 6px;
            box-shadow: none;
        }
        tooltip label { color: @theme_fg_color; }
        .modernime-font-dialog headerbar {
            background-image: none;
            background-color: @theme_base_color;
            border-bottom: 1px solid @borders;
            box-shadow: none;
            padding: 8px 10px;
            min-height: 34px;
            color: @theme_fg_color;
        }
        .modernime-font-dialog headerbar .title { font-weight: 700; }
        .modernime-font-dialog .modernime-font-chooser { font-size: 12px; }
        .modernime-font-dialog .modernime-font-search {
            font-size: 13px;
            min-height: 24px;
            padding: 7px 10px;
            margin-bottom: 6px;
            border-radius: 8px;
        }
        .modernime-font-dialog .modernime-font-list {
            background-color: @theme_base_color;
            color: @theme_fg_color;
            -GtkTreeView-vertical-separator: 4;
            -GtkTreeView-horizontal-separator: 12;
        }
        .modernime-font-dialog .modernime-font-list:selected,
        .modernime-font-dialog .modernime-font-list:selected:focus {
            background-color: @modernime_accent_surface;
            color: @modernime_nav_fg_color;
        }
        .modernime-font-dialog .modernime-font-list:hover:not(:selected) {
            background-color: @modernime_hover_color;
        }
        .modernime-font-dialog .frame { border-color: @borders; }
        .modernime-font-dialog .modernime-font-preview {
            font-size: 18px;
            background-color: @modernime_inset_color;
            border: 1px solid @borders;
            border-radius: 10px;
            min-height: 32px;
            padding: 8px 10px;
            margin-top: 6px;
        }
        .modernime-settings .modernime-diagnostics-value {
            border-radius: 6px;
            padding: 5px 9px;
            font-size: 13px;
        }
        .modernime-settings .modernime-diagnostics-value.modernime-badge-green {
            background-color: alpha(@success_color, 0.12); color: @success_color;
        }
        .modernime-settings .modernime-diagnostics-value.modernime-badge-neutral {
            background-color: @modernime_inset_color; color: @insensitive_fg_color;
        }
        .modernime-settings .modernime-diagnostics-value.modernime-badge-amber {
            background-color: alpha(@warning_color, 0.12); color: @warning_color;
        }
        .modernime-settings .modernime-diagnostics-value.modernime-badge-red {
            background-color: alpha(@error_color, 0.12); color: @error_color;
        }
        .modernime-clipboard-type label, .modernime-clipboard-type image { color: inherit; }
        /* The reveal composites complete old/new frames; inner CSS transitions
           would otherwise leave controls halfway between their two palettes. */
        .modernime-settings.modernime-theme-static,
        .modernime-settings.modernime-theme-static *,
        .modernime-settings.modernime-theme-static *:hover,
        .modernime-settings.modernime-theme-static *:active,
        .modernime-settings.modernime-theme-static *:checked,
        .modernime-settings.modernime-theme-static *:focus,
        .modernime-theme-reveal,
        .modernime-theme-reveal *,
        .modernime-settings.modernime-theme-reveal,
        .modernime-settings.modernime-theme-reveal *,
        .modernime-settings.modernime-theme-reveal *:hover,
        .modernime-settings.modernime-theme-reveal *:active,
        .modernime-settings.modernime-theme-reveal *:checked,
        .modernime-settings.modernime-theme-reveal *:focus {
            transition: none;
        }
    )css";
}

std::string_view resolveClientTheme(std::string_view theme) {
    if (theme == "system") {
        return detectSystemDarkTheme() ? "night" : "blue";
    }
    return clientPalette(theme).key;
}

bool isDarkClientTheme(std::string_view theme) {
    return clientPalette(resolveClientTheme(theme)).dark;
}

void installSettingsStyles() { applySettingsTheme("blue"); }

std::array<GdkRGBA, 3> settingsThemeColors(std::string_view theme) {
    if (theme == "system") {
        std::array<GdkRGBA, 3> colors{};
        gdk_rgba_parse(&colors[0], "#f5f6f7");
        gdk_rgba_parse(&colors[1], "#212e3e");
        gdk_rgba_parse(&colors[2], "#3869d4");
        return colors;
    }
    const auto &palette = clientPalette(theme);
    std::array<GdkRGBA, 3> colors{};
    gdk_rgba_parse(&colors[0], palette.surface);
    gdk_rgba_parse(&colors[1], palette.ink);
    gdk_rgba_parse(&colors[2], palette.accent);
    return colors;
}

void applySettingsTheme(std::string_view theme) {
    const auto resolved = resolveClientTheme(theme);
    auto *screen = gdk_screen_get_default();
    if (screen == nullptr) return;
    if (auto *settings = gtk_settings_get_default()) {
        constexpr const char *kOriginalDarkKey = "modernime-original-prefer-dark";
        if (g_object_get_data(G_OBJECT(settings), kOriginalDarkKey) == nullptr) {
            gboolean preferDark = FALSE;
            g_object_get(settings, "gtk-application-prefer-dark-theme", &preferDark, nullptr);
            g_object_set_data(G_OBJECT(settings), kOriginalDarkKey, GINT_TO_POINTER(preferDark ? 2 : 1));
        }
        g_object_set(settings, "gtk-application-prefer-dark-theme",
                     clientPalette(resolved).dark ? TRUE : FALSE, nullptr);
    }
    constexpr const char *providerKey = "modernime-settings-css-provider";
    constexpr const char *cacheKey = "modernime-settings-css-cache";
    constexpr const char *themeKey = "modernime-settings-css-theme";
    const auto *previous = static_cast<const char *>(g_object_get_data(G_OBJECT(screen), themeKey));
    if (previous != nullptr && resolved == previous) return;
    using StyleCache = std::unordered_map<std::string, detail::GObjectHandle<GtkCssProvider>>;
    auto *cache = static_cast<StyleCache *>(g_object_get_data(G_OBJECT(screen), cacheKey));
    if (!cache) {
        cache = new StyleCache;
        g_object_set_data_full(G_OBJECT(screen), cacheKey, cache,
            +[](gpointer data) { delete static_cast<StyleCache *>(data); });
    }
    const auto activate = [&](GtkCssProvider *provider) {
        auto *old = static_cast<GtkCssProvider *>(g_object_get_data(G_OBJECT(screen), providerKey));
        if (old) gtk_style_context_remove_provider_for_screen(screen, GTK_STYLE_PROVIDER(old));
        gtk_style_context_add_provider_for_screen(screen, GTK_STYLE_PROVIDER(provider),
                                                  GTK_STYLE_PROVIDER_PRIORITY_USER);
        g_object_set_data(G_OBJECT(screen), providerKey, provider);
        g_object_set_data_full(G_OBJECT(screen), themeKey, g_strdup(std::string(resolved).c_str()), g_free);
    };
    if (const auto cached = cache->find(std::string(resolved)); cached != cache->end()) {
        activate(cached->second.get());
        return;
    }
    auto provider = detail::GObjectHandle<GtkCssProvider>::adopt(gtk_css_provider_new());
    std::string css(settingsStyles());
    const auto &palette = clientPalette(resolved);
    const auto define = [&](const char *name, const std::string &value) {
        css += "\n@define-color " + std::string(name) + " " + value + ";";
    };
    define("theme_bg_color", palette.canvas);
    define("theme_base_color", palette.surface);
    define("theme_fg_color", palette.ink);
    define("insensitive_fg_color", palette.muted);
    define("borders", palette.border);
    define("theme_selected_bg_color", palette.accent);
    define("theme_selected_fg_color", palette.selectedInk);
    define("modernime_control_border", palette.controlBorder);
    define("modernime_control_surface", palette.control);
    define("modernime_sidebar_color", palette.sidebar);
    define("modernime_sidebar_ink", palette.ink);
    define("modernime_sidebar_muted", palette.muted);
    define("modernime_inset_color", palette.inset);
    define("modernime_accent_surface", "mix(@theme_base_color, @theme_selected_bg_color, 0.09)");
    define("modernime_hover_color", "mix(@modernime_control_surface, @theme_selected_bg_color, 0.045)");
    define("modernime_pressed_color", "mix(@theme_base_color, @theme_selected_bg_color, 0.15)");
    define("modernime_accent_hover", "shade(@theme_selected_bg_color, 0.92)");
    define("modernime_accent_pressed", "shade(@theme_selected_bg_color, 0.84)");
    define("modernime_shadow", palette.ink);
    define("modernime_muted_control", "mix(@modernime_control_border, @insensitive_fg_color, 0.3)");
    define("modernime_disabled_fg", "mix(@insensitive_fg_color, @theme_base_color, 0.18)");
    define("modernime_nav_border_color", "alpha(@theme_selected_bg_color, 0.25)");
    define("modernime_nav_marker_color", "@theme_selected_bg_color");
    define("modernime_focus_hint_fill", "alpha(@theme_selected_bg_color, 0.08)");
    define("modernime_focus_hint_border", "alpha(@theme_selected_bg_color, 0.55)");
    define("modernime_nav_fg_color", palette.dark
        ? "mix(@theme_selected_bg_color, @theme_fg_color, 0.55)" : "@theme_selected_bg_color");
    define("success_color", "#147452");
    define("warning_color", "#805800");
    define("error_color", "#b83042");
    if (palette.dark) {
        define("modernime_shadow", "#070e19");
        define("modernime_switch_thumb", "#edf3fb");
        define("modernime_disabled_fg", "#91a2b9");
        define("modernime_nav_border_color", "alpha(@theme_selected_bg_color, 0.4)");
        define("success_color", "#6bd3af");
        define("warning_color", "#efc16b");
        define("error_color", "#ff9399");
    }
    if (resolved == "contrast") {
        define("modernime_accent_surface", "#252525");
        define("modernime_hover_color", "#303030");
        define("modernime_pressed_color", "#3c3c3c");
        define("modernime_accent_hover", "#ffeb99");
        define("modernime_accent_pressed", "#e6c84f");
        define("modernime_nav_fg_color", "@theme_selected_bg_color");
        define("modernime_nav_border_color", "@theme_selected_bg_color");
        define("modernime_nav_marker_color", "@theme_selected_bg_color");
        define("modernime_focus_hint_fill", "transparent");
        define("modernime_focus_hint_border", "@theme_selected_bg_color");
        define("modernime_muted_control", "#808080");
        define("modernime_disabled_fg", "#bdbdbd");
        define("modernime_switch_thumb", "#ffffff");
        define("success_color", "#72f0bc");
        define("warning_color", "#ffe066");
        define("error_color", "#ff9aab");
        css += R"css(
            .modernime-settings .modernime-section,
            .modernime-settings .modernime-preview-card,
            popover, popover.background, menu { box-shadow: none; border-color: @borders; }
            .modernime-settings.modernime-keyboard-focus button:focus,
            .modernime-keyboard-focus popover button:focus,
            .modernime-keyboard-focus popover modelbutton:focus { outline: 2px solid @theme_selected_bg_color; }
            .modernime-settings entry:focus, .modernime-settings spinbutton:focus {
                box-shadow: inset 0 0 0 1px @theme_selected_bg_color;
            }
            .modernime-settings .modernime-setting-desc, .modernime-settings .modernime-description { opacity: 1; }
            .modernime-settings .modernime-setting-row { border-bottom-color: @borders; }
            .modernime-settings .modernime-status-banner,
            .modernime-settings button.destructive-action,
            .modernime-settings .modernime-badge-green,
            .modernime-settings .modernime-badge-amber,
            .modernime-settings .modernime-badge-red,
            .modernime-settings .modernime-badge-neutral,
            .modernime-settings .modernime-diagnostics-value.modernime-badge-green,
            .modernime-settings .modernime-diagnostics-value.modernime-badge-amber,
            .modernime-settings .modernime-diagnostics-value.modernime-badge-red,
            .modernime-settings .modernime-diagnostics-value.modernime-badge-neutral,
            .modernime-settings .modernime-badge-code,
            .modernime-settings .modernime-badge-url,
            .modernime-settings .modernime-badge-text,
            .modernime-settings .modernime-badge-multiline {
                background-color: @modernime_inset_color;
                border-color: currentColor;
            }
            .modernime-settings .modernime-status-banner.success { border-color: @success_color; }
            .modernime-settings .modernime-status-banner.warning { border-color: @warning_color; }
            .modernime-settings .modernime-status-banner.error { border-color: @error_color; }
            .modernime-settings button:disabled,
            .modernime-settings button.suggested-action:disabled {
                border-color: @borders;
                background-color: @modernime_inset_color;
            }
        )css";
    }
    GError *error = nullptr;
    if (!gtk_css_provider_load_from_data(provider.get(), css.data(), static_cast<gssize>(css.size()), &error)) {
        g_warning("ModernIME theme: %s", error->message);
        g_clear_error(&error);
        return;
    }
    auto *compiled = provider.get();
    cache->emplace(std::string(resolved), std::move(provider));
    activate(compiled);
}

GtkWidget *createPageShell(std::string_view title, std::string_view subtitle,
                           GtkWidget *headerAction) {
    detail::GtkWidgetGuard actionGuard(headerAction);
    detail::GtkWidgetGuard pageGuard(
        gtk_box_new(GTK_ORIENTATION_VERTICAL, 12));
    auto *page = pageGuard.get();
    addStyleClass(page, "modernime-page");
    gtk_widget_set_margin_start(page, 24);
    gtk_widget_set_margin_end(page, 24);
    gtk_widget_set_margin_top(page, 20);
    gtk_widget_set_margin_bottom(page, 18);
    setAccessibleWidgetText(page, title, subtitle);

    auto *headerBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_margin_bottom(headerBox, 6);
    g_object_set_data(G_OBJECT(page), "modernime-page-header", headerBox);

    auto *titlesBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_hexpand(titlesBox, TRUE);

    auto *heading = gtk_label_new(std::string(title).c_str());
    addStyleClass(heading, "modernime-page-title");
    gtk_widget_set_halign(heading, GTK_ALIGN_START);
    setAccessibleWidgetText(heading, title, "页面标题");
    gtk_box_pack_start(GTK_BOX(titlesBox), heading, FALSE, FALSE, 0);

    if (!subtitle.empty()) {
        auto *description = gtk_label_new(std::string(subtitle).c_str());
        addStyleClass(description, "modernime-page-subtitle");
        gtk_widget_set_halign(description, GTK_ALIGN_START);
        gtk_label_set_line_wrap(GTK_LABEL(description), TRUE);
        gtk_label_set_line_wrap_mode(GTK_LABEL(description), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_max_width_chars(GTK_LABEL(description), 1);
        gtk_widget_set_halign(description, GTK_ALIGN_FILL);
        gtk_label_set_xalign(GTK_LABEL(description), 0.0F);
        setAccessibleWidgetText(description, subtitle, "页面说明");
        gtk_box_pack_start(GTK_BOX(titlesBox), description, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(headerBox), titlesBox, TRUE, TRUE, 0);

    if (headerAction != nullptr) {
        if (GTK_IS_BUTTON(headerAction)) addStyleClass(headerAction, "modernime-header-action");
        gtk_widget_set_valign(headerAction, GTK_ALIGN_START);
        gtk_widget_set_halign(headerAction, GTK_ALIGN_END);
        gtk_box_pack_end(GTK_BOX(headerBox), actionGuard.release(), FALSE, FALSE, 0);
    }

    gtk_box_pack_start(GTK_BOX(page), headerBox, FALSE, FALSE, 0);
    return pageGuard.release();
}

void setPageHeaderAction(GtkWidget *page, GtkWidget *action) {
    if (page == nullptr || action == nullptr) {
        return;
    }
    auto *headerBox = static_cast<GtkWidget *>(
        g_object_get_data(G_OBJECT(page), "modernime-page-header"));
    if (headerBox != nullptr && GTK_IS_BOX(headerBox)) {
        if (GTK_IS_BUTTON(action) && !GTK_IS_MENU_BUTTON(action)) {
            addStyleClass(action, "modernime-header-action");
        }
        gtk_widget_set_valign(action, GTK_ALIGN_START);
        gtk_widget_set_halign(action, GTK_ALIGN_END);
        gtk_box_pack_end(GTK_BOX(headerBox), action, FALSE, FALSE, 0);
    }
}

GtkWidget *createSectionCard(std::string_view title,
                             std::string_view description) {
    detail::GtkWidgetGuard cardGuard(
        gtk_box_new(GTK_ORIENTATION_VERTICAL, 0));
    auto *card = cardGuard.get();
    addStyleClass(card, kSettingsSectionClass);
    setAccessibleWidgetText(card, title, description);
    if (!title.empty()) {
        auto *heading = gtk_label_new(std::string(title).c_str());
        addStyleClass(heading, "modernime-section-title");
        gtk_widget_set_halign(heading, GTK_ALIGN_FILL);
        gtk_label_set_xalign(GTK_LABEL(heading), 0.0F);
        gtk_label_set_line_wrap(GTK_LABEL(heading), TRUE);
        gtk_label_set_line_wrap_mode(GTK_LABEL(heading), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_max_width_chars(GTK_LABEL(heading), 1);
        setAccessibleWidgetText(heading, title, "设置分组标题");
        gtk_box_pack_start(GTK_BOX(card), heading, FALSE, FALSE, 0);
    }
    return cardGuard.release();
}

GtkWidget *createScrollablePage(GtkWidget *page) {
    detail::GtkWidgetGuard pageGuard(page);
    detail::GtkWidgetGuard surfaceGuard(gtk_event_box_new());
    auto *surface = surfaceGuard.get();
    addStyleClass(surface, "modernime-page-surface");
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(surface), TRUE);
    gtk_widget_set_hexpand(surface, TRUE);
    gtk_widget_set_vexpand(surface, TRUE);

    gtk_widget_set_hexpand(page, TRUE);
    gtk_widget_set_vexpand(page, TRUE);
    gtk_widget_set_halign(page, GTK_ALIGN_FILL);
    gtk_widget_set_valign(page, GTK_ALIGN_FILL);
    gtk_container_add(GTK_CONTAINER(surface), pageGuard.release());
    g_signal_connect(surface, "size-allocate",
        G_CALLBACK(+[](GtkWidget *container, GtkAllocation *allocation, gpointer) {
            auto *child = gtk_bin_get_child(GTK_BIN(container));
            if (child == nullptr || allocation->width <= 1) return;
            constexpr int kMaxPageContentWidth = 760;
            constexpr int kMinPageMargin = 24;
            const int desiredMargin = std::max(kMinPageMargin, (allocation->width - kMaxPageContentWidth) / 2);
            if (gtk_widget_get_margin_start(child) != desiredMargin) {
                gtk_widget_set_margin_start(child, desiredMargin);
                gtk_widget_set_margin_end(child, desiredMargin);
            }
        }),
        nullptr);
    if (g_object_get_data(G_OBJECT(page), "modernime-page-self-scrolling")) {
        return surfaceGuard.release();
    }

    // Keep the page and its lookup targets in place. Only its body scrolls;
    // the heading and optional task switcher remain available at every offset.
    auto *header = static_cast<GtkWidget *>(g_object_get_data(G_OBJECT(page), "modernime-page-header"));
    auto *fixed = static_cast<GtkWidget *>(g_object_get_data(G_OBJECT(page), "modernime-page-fixed-content"));
    auto *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, gtk_box_get_spacing(GTK_BOX(page)));
    gtk_container_unset_focus_chain(GTK_CONTAINER(page));
    auto *children = gtk_container_get_children(GTK_CONTAINER(page));
    for (auto *item = children; item; item = item->next) {
        auto *child = GTK_WIDGET(item->data);
        if (child == header || child == fixed) continue;
        gboolean expand = FALSE, fill = FALSE;
        guint padding = 0;
        GtkPackType pack = GTK_PACK_START;
        gtk_box_query_child_packing(GTK_BOX(page), child, &expand, &fill, &padding, &pack);
        g_object_ref(child);
        gtk_container_remove(GTK_CONTAINER(page), child);
        gtk_box_pack_start(GTK_BOX(body), child, expand, fill, padding);
        g_object_unref(child);
    }
    g_list_free(children);
    detail::GtkWidgetGuard scrolledGuard(
        gtk_scrolled_window_new(nullptr, nullptr));
    auto *scrolled = scrolledGuard.get();
    addStyleClass(scrolled, "modernime-page-scroller");
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scrolled),
                                        GTK_SHADOW_NONE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_hexpand(scrolled, TRUE);
    gtk_widget_set_vexpand(scrolled, TRUE);
    gtk_container_add(GTK_CONTAINER(scrolled), body);
    gtk_box_pack_start(GTK_BOX(page), scrolled, TRUE, TRUE, 0);
    scrolledGuard.release();
    auto *viewport = gtk_bin_get_child(GTK_BIN(scrolled));
    if (viewport != nullptr) {
        addStyleClass(viewport, "modernime-page-viewport");
    }
    return surfaceGuard.release();
}

GtkWidget *createSettingRow(std::string_view title,
                            std::string_view description,
                            GtkWidget *control) {
    detail::GtkWidgetGuard controlGuard(control);
    detail::GtkWidgetGuard rowGuard(
        gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16));
    auto *row = rowGuard.get();
    addStyleClass(row, "modernime-setting-row");
    setAccessibleWidgetText(row, title, description);

    auto *textVBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_valign(textVBox, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(textVBox, TRUE);

    auto *label = gtk_label_new(std::string(title).c_str());
    addStyleClass(label, "modernime-setting-title");
    gtk_widget_set_halign(label, GTK_ALIGN_FILL);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0F);
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_line_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 1);
    setAccessibleWidgetText(label, title, "设置名称");
    gtk_box_pack_start(GTK_BOX(textVBox), label, FALSE, FALSE, 0);
    if (!description.empty()) {
        auto *desc = gtk_label_new(std::string(description).c_str());
        addStyleClass(desc, "modernime-setting-desc");
        gtk_widget_set_halign(desc, GTK_ALIGN_FILL);
        gtk_label_set_xalign(GTK_LABEL(desc), 0.0F);
        gtk_label_set_line_wrap(GTK_LABEL(desc), TRUE);
        gtk_label_set_line_wrap_mode(GTK_LABEL(desc), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_max_width_chars(GTK_LABEL(desc), 1);
        gtk_box_pack_start(GTK_BOX(textVBox), desc, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(row), textVBox, TRUE, TRUE, 0);

    if (control != nullptr) {
        gtk_widget_set_valign(control, GTK_ALIGN_CENTER);
        gtk_widget_set_halign(control, GTK_ALIGN_END);
        if (GTK_IS_LABEL(control)) {
            // Read-only values must retain their dynamic text as the ATK name.
            setAccessibleWidgetText(control, {}, title);
        } else {
            setAccessibleWidgetText(control, title, description);
            if (!description.empty() && !gtk_widget_get_has_tooltip(control))
                gtk_widget_set_tooltip_text(control, std::string(description).c_str());
        }
        gtk_box_pack_end(GTK_BOX(row), control, FALSE, FALSE, 0);
        controlGuard.release();
    }
    return rowGuard.release();
}

GtkWidget *createStatusPill(std::string_view text) {
    detail::GtkWidgetGuard statusGuard(
        gtk_label_new(std::string(text).c_str()));
    auto *status = statusGuard.get();
    addStyleClass(status, "modernime-status");
    gtk_widget_set_halign(status, GTK_ALIGN_START);
    setAccessibleWidgetText(status, text, "当前状态");
    return statusGuard.release();
}

GtkWidget *createEmptyState(std::string_view title,
                            std::string_view description) {
    detail::GtkWidgetGuard stateGuard(
        gtk_box_new(GTK_ORIENTATION_VERTICAL, 12));
    auto *state = stateGuard.get();
    setAccessibleWidgetText(state, title, description);
    auto *heading = gtk_label_new(std::string(title).c_str());
    gtk_widget_set_halign(heading, GTK_ALIGN_START);
    setAccessibleWidgetText(heading, title, "空状态标题");
    gtk_box_pack_start(GTK_BOX(state), heading, FALSE, FALSE, 0);
    if (!description.empty()) {
        auto *help = gtk_label_new(std::string(description).c_str());
        addStyleClass(help, "modernime-description");
        gtk_widget_set_halign(help, GTK_ALIGN_FILL);
        gtk_label_set_xalign(GTK_LABEL(help), 0);
        gtk_label_set_line_wrap(GTK_LABEL(help), TRUE);
        setAccessibleWidgetText(help, description, "空状态说明");
        gtk_box_pack_start(GTK_BOX(state), help, FALSE, FALSE, 0);
    }
    return stateGuard.release();
}

bool focusWidgetOrFallback(GtkWidget *target, GtkWidget *fallback) {
    const auto focusable = [](GtkWidget *widget) {
        return widget != nullptr && gtk_widget_get_visible(widget) &&
               gtk_widget_is_sensitive(widget) &&
               gtk_widget_get_can_focus(widget);
    };
    const auto grabAndVerify = [](GtkWidget *widget) {
        gtk_widget_grab_focus(widget);
        return gtk_widget_has_focus(widget);
    };

    const auto fallbackAvailable = [](GtkWidget *widget) {
        return widget != nullptr && gtk_widget_get_visible(widget) &&
               gtk_widget_is_sensitive(widget);
    };
    const auto destination = chooseSettingsFocusDestination(
        focusable(target), fallbackAvailable(fallback));
    if (destination == SettingsFocusDestination::Target &&
        grabAndVerify(target)) {
        return true;
    }
    if (fallbackAvailable(fallback)) {
        gtk_widget_set_can_focus(fallback, TRUE);
        addStyleClass(fallback, kSettingsFocusFallbackClass);
        if (grabAndVerify(fallback)) {
            ensureFocusFallbackCleanup(fallback);
            return true;
        }
        restoreFocusFallback(fallback);
    }
    return false;
}

} // namespace modernime::settings
