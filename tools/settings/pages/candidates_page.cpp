#include "modernime/settings/pages/candidates_page.h"
#include "modernime/settings/candidate_pin_dialog.h"
#include "modernime/settings/candidate_font_chooser.h"

#include "modernime/settings/detail/gtk_raii.h"
#include "modernime/settings/settings_widgets.h"
#include "modernime/ui/cairo_render_surface.h"
#include "modernime/ui/candidate_pagination.h"

#include <gtk/gtk.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace modernime::settings {
namespace {

void addStyleClass(GtkWidget *widget, std::string_view className) {
    gtk_style_context_add_class(gtk_widget_get_style_context(widget),
                                std::string(className).c_str());
}

void setTarget(GtkWidget *widget, std::string_view target) {
    g_object_set_data_full(G_OBJECT(widget), "modernime-settings-target",
                           g_strdup(std::string(target).c_str()), g_free);
}

core::CandidateTheme matchedCandidateThemeForClient(std::string_view clientTheme) {
    const auto resolved = resolveClientTheme(clientTheme);
    if (resolved == "blue") {
        return clientTheme == "system" ? core::CandidateTheme::Light : core::CandidateTheme::ClassicBlue;
    }
    if (resolved == "jade") return core::CandidateTheme::Jade;
    if (resolved == "night") {
        return clientTheme == "system" ? core::CandidateTheme::Dark : core::CandidateTheme::Midnight;
    }
    if (resolved == "amber") return core::CandidateTheme::Amber;
    if (resolved == "rose") return core::CandidateTheme::Rose;
    if (resolved == "lavender") return core::CandidateTheme::Lavender;
    if (resolved == "contrast") return core::CandidateTheme::HighContrast;
    return core::CandidateTheme::Light;
}

GtkWidget *createThemeSwatchPreview(core::CandidateTheme theme) {
    auto sample = core::defaultSettings();
    sample.candidateTheme = theme;
    const auto palette = ui::RenderStyle::fromSettings(sample);
    auto *canvas = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 36, 20);
    auto *cr = cairo_create(canvas);

    auto setColor = [cr](const ui::Color &c) {
        cairo_set_source_rgba(cr, c.red, c.green, c.blue, c.alpha);
    };
    setColor(palette.panel);
    cairo_paint(cr);

    setColor(palette.border);
    cairo_set_line_width(cr, 1.0);
    cairo_rectangle(cr, 0.5, 0.5, 35.0, 19.0);
    cairo_stroke(cr);

    setColor(palette.selected);
    cairo_rectangle(cr, 3.0, 3.0, 11.0, 14.0);
    cairo_fill(cr);

    setColor(palette.text);
    cairo_rectangle(cr, 17.0, 6.0, 14.0, 2.0);
    cairo_rectangle(cr, 17.0, 11.5, 10.0, 2.0);
    cairo_fill(cr);

    auto *pixbuf = gdk_pixbuf_get_from_surface(canvas, 0, 0, 36, 20);
    cairo_destroy(cr);
    cairo_surface_destroy(canvas);
    auto *image = gtk_image_new_from_pixbuf(pixbuf);
    g_object_unref(pixbuf);
    return image;
}

void finishPanelPreferences(GWeakRef *status, GError *error) {
    if (auto *label = g_weak_ref_get(status)) {
        const auto message = error == nullptr ? std::string("已打开 GNOME 面板设置，修改立即生效")
            : std::string("无法打开 GNOME 面板设置：") + error->message;
        gtk_label_set_text(GTK_LABEL(label), message.c_str());
        g_object_unref(label);
    }
    g_clear_error(&error);
    g_weak_ref_clear(status);
    delete status;
}

void openPanelPreferences(GtkButton *, gpointer label) {
    gtk_widget_show(GTK_WIDGET(label));
    gtk_label_set_text(GTK_LABEL(label), "正在打开面板设置…");
    auto *status = new GWeakRef;
    g_weak_ref_init(status, label);
    g_bus_get(G_BUS_TYPE_SESSION, nullptr, +[](GObject *, GAsyncResult *result, gpointer data) {
        GError *error = nullptr;
        auto *connection = g_bus_get_finish(result, &error);
        auto *pendingStatus = static_cast<GWeakRef *>(data);
        if (connection == nullptr) {
            finishPanelPreferences(pendingStatus, error);
            return;
        }
        g_dbus_connection_call(connection, "org.gnome.Shell.Extensions",
            "/org/gnome/Shell/Extensions", "org.gnome.Shell.Extensions", "OpenExtensionPrefs",
            g_variant_new("(ss@a{sv})", "modernime-panel@sunshine134679.github.io", "",
                          g_variant_new_array(G_VARIANT_TYPE("{sv}"), nullptr, 0)),
            nullptr, G_DBUS_CALL_FLAGS_NONE, 5000, nullptr,
            +[](GObject *source, GAsyncResult *reply, gpointer state) {
                GError *callError = nullptr;
                auto *value = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), reply, &callError);
                if (value != nullptr) g_variant_unref(value);
                finishPanelPreferences(static_cast<GWeakRef *>(state), callError);
            }, pendingStatus);
        g_object_unref(connection);
    }, status);
}

double previewMix(double from, double to, double progress) {
    return from + (to - from) * progress;
}

ui::Rect previewMix(const ui::Rect &from, const ui::Rect &to, double progress) {
    return {previewMix(from.x, to.x, progress), previewMix(from.y, to.y, progress),
            previewMix(from.width, to.width, progress),
            previewMix(from.height, to.height, progress)};
}

ui::Color previewMix(const ui::Color &from, const ui::Color &to, double progress) {
    return {previewMix(from.red, to.red, progress), previewMix(from.green, to.green, progress),
            previewMix(from.blue, to.blue, progress), previewMix(from.alpha, to.alpha, progress)};
}

double previewProgress(gint64 elapsed, double duration) {
    const double remaining = 1.0 - std::clamp(static_cast<double>(elapsed) / duration, 0.0, 1.0);
    return 1.0 - remaining * remaining * remaining;
}

class PreviewRenderSurface final : public ui::RenderSurface {
public:
    PreviewRenderSurface(cairo_t *context, const ui::Rect &clip)
        : context_(context), surface_(context), clip_(clip) {}

    void roundedRect(const ui::Rect &bounds, double radius, const ui::Color &color,
                     bool fill) override {
        surface_.roundedRect(bounds, radius, color, fill);
    }
    void gradientRoundedRect(const ui::Rect &bounds, double radius, const ui::Color &top,
                             const ui::Color &bottom, bool fill) override {
        surface_.gradientRoundedRect(bounds, radius, top, bottom, fill);
    }
    void illuminatedRoundedRect(const ui::Rect &bounds, double radius, const ui::Color &top,
                                const ui::Color &bottom, const ui::Color &light) override {
        surface_.illuminatedRoundedRect(bounds, radius, top, bottom, light);
    }
    void shadowRoundedRect(const ui::Rect &bounds, double radius, const ui::Color &color,
                           double blurRadius) override {
        surface_.shadowRoundedRect(bounds, radius, color, blurRadius);
    }
    ui::TextMetrics textMetrics(std::string_view value, const ui::TextStyle &style) const override {
        return surface_.textMetrics(value, style);
    }
    void text(std::string_view value, double x, double baseline, const ui::TextStyle &style,
              const ui::Color &color) override {
        cairo_save(context_);
        cairo_rectangle(context_, clip_.x, clip_.y, clip_.width, clip_.height);
        cairo_clip(context_);
        surface_.text(value, x, baseline, style, color);
        cairo_restore(context_);
    }

private:
    cairo_t *context_;
    ui::CairoRenderSurface surface_;
    ui::Rect clip_;
};

} // namespace

class CandidatesPage::Impl final {
public:
    Impl(SettingsWindowModel &modelRef, std::function<void()> changedCallback)
        : model(modelRef), changed(std::move(changedCallback)) {
        buildUi();
    }

    ~Impl() {
        if (pinDialog) gtk_widget_destroy(pinDialog);
        finishPreviewTransition();
        if (candidatePreview != nullptr) {
            g_object_set_data(G_OBJECT(candidatePreview), "modernime-preview-owner", nullptr);
            g_signal_handlers_disconnect_by_data(candidatePreview, this);
        }
    }

    GtkWidget *widget() const { return page; }

    void refresh() {
        if (pinRules) {
            const auto text = "管理规则 · " + std::to_string(model.settings().candidatePins.size()) + " 条";
            gtk_button_set_label(GTK_BUTTON(pinRules), text.c_str());
        }
        refreshing = true;
        const auto &settings = model.settings();
        for (std::size_t i = 0; i < core::kClientThemes.size(); ++i)
            if (core::kClientThemes[i].key == settings.clientTheme)
                setSettingsChoiceActive(clientTheme, static_cast<int>(i));
        gtk_switch_set_active(GTK_SWITCH(syncCandidateTheme), settings.syncCandidateTheme);
        setSettingsChoiceActive(candidatePageSize,
                                 settings.candidatePageSize - core::kMinimumCandidatePageSize);
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(candidateFontSize),
                                  settings.candidateFontSize);
        auto *font = pango_font_description_new();
        pango_font_description_set_family(font, settings.candidateFontFamily.c_str());
        gtk_font_chooser_set_font_desc(GTK_FONT_CHOOSER(candidateFontFamily), font);
        pango_font_description_free(font);
        for (std::size_t i = 0; i < core::kCandidateThemes.size(); ++i) {
            if (core::kCandidateThemes[i].value == settings.candidateTheme) {
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(candidateThemeTiles[i]), TRUE);
            }
        }
        for (std::size_t i = 0; i < core::kCandidateSpacings.size(); ++i) {
            if (core::kCandidateSpacings[i].value == settings.candidateSpacing)
                setSettingsChoiceActive(candidateSpacing, static_cast<int>(i));
        }
        for (std::size_t i = 0; i < core::kCandidateShapes.size(); ++i)
            if (core::kCandidateShapes[i].value == settings.candidateShape)
                setSettingsChoiceActive(candidateShape, static_cast<int>(i));
        for (std::size_t i = 0; i < core::kCandidateStyles.size(); ++i)
            if (core::kCandidateStyles[i].value == settings.candidateStyle)
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(candidateStyles[i]), TRUE);
        gtk_switch_set_active(GTK_SWITCH(numberSelection), settings.numberSelection);
        gtk_switch_set_active(GTK_SWITCH(arrowNavigation), settings.arrowNavigation);
        gtk_switch_set_active(GTK_SWITCH(pageNavigation), settings.pageNavigation);
        gtk_switch_set_active(GTK_SWITCH(englishDefinition), settings.englishDefinitionEnabled);
        updatePreview();
        refreshing = false;
    }

    bool focusTarget(std::string_view target) {
        const bool selection = target == "candidate.pin" || target == "candidate-filter" ||
            target == "number-selection" || target == "english-definition" ||
            target == "arrow-navigation" || target == "page-navigation";
        gtk_stack_set_visible_child_name(GTK_STACK(controlStack), selection ? "selection" : "appearance");
        if (target == "candidate.pin") return focusWidgetOrFallback(pinRules, pinRulesRow);
        if (target == "candidate-filter") {
            filterFocusPending = true;
            gtk_widget_queue_allocate(candidateFilterRow);
            return focusWidgetOrFallback(nullptr, candidateFilterRow);
        }
        if (target == "client-theme") return focusWidgetOrFallback(clientTheme);
        if (target == "sync-candidate-theme") return focusWidgetOrFallback(syncCandidateTheme);
        if (target == "candidate-page-size") {
            return focusWidgetOrFallback(candidatePageSize, candidatePageSizeFallback);
        }
        if (target == "candidate-font-size") {
            return focusWidgetOrFallback(candidateFontSize, candidateFontSizeFallback);
        }
        if (target == "candidate-font-family")
            return focusWidgetOrFallback(candidateFontFamily, candidateFontSizeFallback);
        if (target == "candidate-theme") {
            for (auto *tile : candidateThemeTiles) {
                if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(tile)))
                    return focusWidgetOrFallback(tile, candidateThemeGrid);
            }
        }
        if (target == "candidate-spacing")
            return focusWidgetOrFallback(candidateSpacing, candidateSpacingFallback);
        if (target == "candidate-shape")
            return focusWidgetOrFallback(candidateShape, candidateShapeFallback);
        if (target == "candidate-style") {
            for (auto *button : candidateStyles)
                if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(button)))
                    return focusWidgetOrFallback(button, previewCard);
        }
        if (target == "number-selection") {
            return focusWidgetOrFallback(numberSelection, numberSelectionFallback);
        }
        if (target == "arrow-navigation") {
            return focusWidgetOrFallback(arrowNavigation, arrowNavigationFallback);
        }
        if (target == "page-navigation") {
            return focusWidgetOrFallback(pageNavigation, pageNavigationFallback);
        }
        if (target == "english-definition") {
            return focusWidgetOrFallback(englishDefinition, englishDefinitionFallback);
        }
        return false;
    }

private:
    void buildUi() {
        detail::GtkWidgetGuard pageGuard(createPageShell("候选与外观", ""));
        page = pageGuard.get();

        buildClientAppearance();

        auto *switcher = gtk_stack_switcher_new();
        addStyleClass(switcher, "modernime-dictionary-switcher");
        gtk_widget_set_halign(switcher, GTK_ALIGN_START);
        setAccessibleWidgetText(switcher, "候选与外观分类", "在候选外观与选词操作之间切换");
        gtk_box_pack_start(GTK_BOX(page), switcher, FALSE, FALSE, 0);
        g_object_set_data(G_OBJECT(page), "modernime-page-fixed-content", switcher);

        buildPreviewCard();

        controlStack = gtk_stack_new();
        gtk_stack_set_homogeneous(GTK_STACK(controlStack), FALSE);
        gtk_stack_set_transition_type(GTK_STACK(controlStack), GTK_STACK_TRANSITION_TYPE_NONE);
        gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(switcher), GTK_STACK(controlStack));
        gtk_widget_set_hexpand(controlStack, TRUE);

        settingsContent = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
        operationContent = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
        setTarget(settingsContent, "candidate-appearance");
        setTarget(operationContent, "candidate-selection");
        gtk_stack_add_titled(GTK_STACK(controlStack), settingsContent, "appearance", "外观");
        gtk_stack_add_titled(GTK_STACK(controlStack), operationContent, "selection", "选词与置顶");
        gtk_box_pack_start(GTK_BOX(page), controlStack, FALSE, FALSE, 0);

        buildSettingsCard();

        auto *pins = createSectionCard("候选置顶", "");
        pinRules = gtk_button_new_with_label("管理规则");
        setTarget(pinRules, "candidate.pin");
        gtk_widget_set_tooltip_text(pinRules, "为指定输入选择首选词；取消置顶保留词条和学习记录");
        pinRulesRow = createSettingRow(
            "置顶规则", "为指定拼音固定首选词条，不影响正常词频学习。", pinRules);
        gtk_box_pack_start(GTK_BOX(pins), pinRulesRow, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(operationContent), pins, FALSE, FALSE, 0);
        g_signal_connect(pinRules, "clicked", G_CALLBACK(+[](GtkButton *, gpointer p) {
            auto &o = *static_cast<Impl *>(p);
            if (o.pinDialog) { gtk_window_present(GTK_WINDOW(o.pinDialog)); return; }
            auto *top = gtk_widget_get_toplevel(o.page);
            o.pinDialog = createCandidatePinDialog(GTK_IS_WINDOW(top) ? GTK_WINDOW(top) : nullptr, o.model.settings(), [&o](std::vector<core::CandidatePin> rules) {
                auto settings = o.model.settings(); settings.candidatePins = std::move(rules); o.model.setSettings(std::move(settings));
                o.refresh(); o.changed();
            });
            g_signal_connect(o.pinDialog, "destroy", G_CALLBACK(+[](GtkWidget *, gpointer data) { static_cast<Impl *>(data)->pinDialog = nullptr; }), &o);
            gtk_widget_show_all(o.pinDialog);
        }), this);

        setSettingsFocusChain(
            page, {clientTheme, switcher, previewExample, syncCandidateTheme,
                   candidateThemeGrid, candidateShape, candidateStyles[0], candidateStyles[1], candidateStyles[2],
                   nativePanelSettings, candidatePageSize, candidateFontFamily, candidateFontSize, candidateSpacing,
                   numberSelection, englishDefinition, arrowNavigation, pageNavigation, pinRules});
        refresh();
        pageGuard.release();
    }

    void buildPreviewCard() {
        previewCard = createSectionCard("", "");
        addStyleClass(previewCard, "modernime-preview-card");
        gtk_widget_set_valign(previewCard, GTK_ALIGN_START);
        gtk_widget_set_hexpand(previewCard, TRUE);
        gtk_box_pack_start(GTK_BOX(page), previewCard, FALSE, FALSE, 0);

        auto *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        compositionLabel = gtk_label_new(nullptr);
        addStyleClass(compositionLabel, "modernime-composition-text");
        gtk_widget_set_halign(compositionLabel, GTK_ALIGN_START);
        gtk_widget_set_valign(compositionLabel, GTK_ALIGN_CENTER);
        gtk_box_pack_start(GTK_BOX(header), compositionLabel, TRUE, TRUE, 0);

        previewExample = createSettingsChoice();
        for (const auto *text : {"日常单字", "日常词语", "混合词组", "长词", "英文释义", "读音提示"}) {
            appendSettingsChoice(previewExample, text);
        }
        setSettingsChoiceActive(previewExample, 1);
        setTarget(previewExample, "candidate-preview-example");
        setAccessibleWidgetText(previewExample, "预览示例", "切换预览示例，不影响实际学习记录");
        gtk_box_pack_end(GTK_BOX(header), previewExample, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(previewCard), header, FALSE, FALSE, 0);

        candidatePreview = gtk_drawing_area_new();
        gtk_widget_set_has_window(candidatePreview, FALSE);
        setTarget(candidatePreview, "candidate-preview");
        gtk_widget_set_hexpand(candidatePreview, TRUE);
        gtk_box_pack_start(GTK_BOX(previewCard), candidatePreview, FALSE, FALSE, 0);
        g_signal_connect(candidatePreview, "draw", G_CALLBACK(onPreviewDraw), this);
        g_signal_connect(candidatePreview, "size-allocate",
                         G_CALLBACK(+[](GtkWidget *, GtkAllocation *allocation, gpointer data) {
                             auto *self = static_cast<Impl *>(data);
                             if (self->previewAllocatedWidth != allocation->width) {
                                 self->previewAllocatedWidth = allocation->width;
                                 self->finishPreviewTransition();
                             }
                         }), this);
        g_signal_connect(candidatePreview, "unmap", G_CALLBACK(+[](GtkWidget *, gpointer data) {
            static_cast<Impl *>(data)->finishPreviewTransition();
        }), this);
        g_signal_connect(candidatePreview, "notify::scale-factor",
                         G_CALLBACK(+[](GObject *, GParamSpec *, gpointer data) {
                             static_cast<Impl *>(data)->finishPreviewTransition();
                         }), this);
        g_signal_connect(candidatePreview, "destroy", G_CALLBACK(+[](GtkWidget *preview, gpointer data) {
            auto *self = static_cast<Impl *>(data);
            self->finishPreviewTransition();
            g_object_set_data(G_OBJECT(preview), "modernime-preview-owner", nullptr);
            self->candidatePreview = nullptr;
        }), this);
        g_object_set_data(G_OBJECT(candidatePreview), "modernime-preview-owner", this);
        g_signal_connect_object(gtk_widget_get_settings(candidatePreview), "notify::gtk-enable-animations",
            G_CALLBACK(+[](GObject *, GParamSpec *, GtkWidget *preview) {
                auto *self = static_cast<Impl *>(g_object_get_data(
                    G_OBJECT(preview), "modernime-preview-owner"));
                if (self != nullptr && !self->previewAnimationsEnabled()) self->finishPreviewTransition();
            }), candidatePreview, static_cast<GConnectFlags>(0));
        g_signal_connect(previewExample, "changed", G_CALLBACK(onExampleChanged), this);

        definitionPreview = gtk_label_new("");
        addStyleClass(definitionPreview, "modernime-description");
        gtk_widget_set_halign(definitionPreview, GTK_ALIGN_START);
        gtk_widget_set_margin_top(definitionPreview, 4);
        gtk_widget_set_no_show_all(definitionPreview, TRUE);
        gtk_box_pack_start(GTK_BOX(previewCard), definitionPreview, FALSE, FALSE, 0);

        if (g_strcmp0(g_getenv("XDG_SESSION_TYPE"), "wayland") == 0 ||
            g_getenv("WAYLAND_DISPLAY") != nullptr) {
            const auto *desktop = g_getenv("XDG_CURRENT_DESKTOP");
            if (desktop != nullptr && std::string_view(desktop).find("GNOME") != std::string_view::npos) {
                auto *panelBar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
                gtk_widget_set_margin_top(panelBar, 8);
                auto *panelNote = gtk_label_new("Wayland 下候选窗由 GNOME 面板渲染，样式可在此同步");
                addStyleClass(panelNote, "modernime-description");
                gtk_label_set_xalign(GTK_LABEL(panelNote), 0.0F);
                gtk_box_pack_start(GTK_BOX(panelBar), panelNote, TRUE, TRUE, 0);

                auto *nativeHint = gtk_label_new("");
                gtk_widget_set_no_show_all(nativeHint, TRUE);
                addStyleClass(nativeHint, "modernime-description");
                gtk_label_set_xalign(GTK_LABEL(nativeHint), 0.0F);

                nativePanelSettings = gtk_button_new_with_label("面板设置");
                setTarget(nativePanelSettings, "native-panel-settings");
                g_signal_connect(nativePanelSettings, "clicked", G_CALLBACK(openPanelPreferences), nativeHint);
                gtk_box_pack_end(GTK_BOX(panelBar), nativePanelSettings, FALSE, FALSE, 0);
                gtk_box_pack_start(GTK_BOX(previewCard), panelBar, FALSE, FALSE, 0);
                gtk_box_pack_start(GTK_BOX(previewCard), nativeHint, FALSE, FALSE, 0);
            }
        }
    }

    void buildSettingsCard() {
        appearanceActions = createSectionCard("配色与风格", "");
        gtk_box_pack_start(GTK_BOX(settingsContent), appearanceActions, FALSE, FALSE, 0);

        syncCandidateTheme = gtk_switch_new();
        setTarget(syncCandidateTheme, "sync-candidate-theme");
        gtk_box_pack_start(GTK_BOX(appearanceActions), createSettingRow(
            "候选配色跟随界面主题", "切换界面主题时，自动匹配同色系候选栏配色。", syncCandidateTheme), FALSE, FALSE, 0);
        g_signal_connect(syncCandidateTheme, "notify::active", G_CALLBACK(+[](GObject *, GParamSpec *, gpointer data) {
            auto *self = static_cast<Impl *>(data);
            if (self == nullptr || self->refreshing) return;
            auto settings = self->model.settings();
            settings.syncCandidateTheme = gtk_switch_get_active(GTK_SWITCH(self->syncCandidateTheme));
            if (settings.syncCandidateTheme) {
                settings.candidateTheme = matchedCandidateThemeForClient(settings.clientTheme);
            }
            self->model.setSettings(std::move(settings));
            self->refresh();
            self->changed();
        }), this);

        auto *paletteHeader = gtk_label_new("候选栏配色");
        addStyleClass(paletteHeader, "modernime-setting-title");
        gtk_widget_set_halign(paletteHeader, GTK_ALIGN_START);
        gtk_widget_set_margin_top(paletteHeader, 12);
        gtk_widget_set_margin_bottom(paletteHeader, 8);
        gtk_box_pack_start(GTK_BOX(appearanceActions), paletteHeader, FALSE, FALSE, 0);

        candidateThemeGrid = gtk_flow_box_new();
        addStyleClass(candidateThemeGrid, "modernime-theme-grid");
        setTarget(candidateThemeGrid, "candidate-theme");
        gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(candidateThemeGrid), GTK_SELECTION_NONE);
        gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(candidateThemeGrid), TRUE);
        gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(candidateThemeGrid), 3);
        gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(candidateThemeGrid), 5);
        gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(candidateThemeGrid), 8);
        gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(candidateThemeGrid), 8);
        gtk_widget_set_margin_bottom(candidateThemeGrid, 10);
        setAccessibleWidgetText(candidateThemeGrid, "候选栏配色", "点击色卡直接切换候选栏配色，立即预览");

        for (std::size_t i = 0; i < core::kCandidateThemes.size(); ++i) {
            const auto &option = core::kCandidateThemes[i];
            auto *tile = gtk_radio_button_new_from_widget(
                i ? GTK_RADIO_BUTTON(candidateThemeTiles[0]) : nullptr);
            candidateThemeTiles[i] = tile;
            gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(tile), FALSE);
            addStyleClass(tile, "modernime-theme-tile");
            setTarget(tile, "candidate-theme-" + std::string(option.key));
            setAccessibleWidgetText(tile, option.label, "切换候选栏配色为" + std::string(option.label));

            auto *content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
            gtk_box_pack_start(GTK_BOX(content), createThemeSwatchPreview(option.value), FALSE, FALSE, 0);
            auto *text = gtk_label_new(std::string(option.label).c_str());
            gtk_label_set_xalign(GTK_LABEL(text), 0.0F);
            gtk_box_pack_start(GTK_BOX(content), text, TRUE, TRUE, 0);
            gtk_container_add(GTK_CONTAINER(tile), content);

            g_object_set_data(G_OBJECT(tile), "modernime-theme-index", GINT_TO_POINTER(static_cast<int>(i)));
            g_signal_connect(tile, "toggled", G_CALLBACK(+[](GtkToggleButton *button, gpointer data) {
                auto *self = static_cast<Impl *>(data);
                if (self == nullptr || self->refreshing || !gtk_toggle_button_get_active(button)) return;
                const int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "modernime-theme-index"));
                if (idx < 0 || static_cast<std::size_t>(idx) >= core::kCandidateThemes.size()) return;
                auto settings = self->model.settings();
                const auto chosen = core::kCandidateThemes[static_cast<std::size_t>(idx)].value;
                settings.candidateTheme = chosen;
                if (settings.syncCandidateTheme &&
                    chosen != matchedCandidateThemeForClient(settings.clientTheme)) {
                    settings.syncCandidateTheme = false;
                }
                self->model.setSettings(std::move(settings));
                self->refreshing = true;
                gtk_switch_set_active(GTK_SWITCH(self->syncCandidateTheme), self->model.settings().syncCandidateTheme);
                self->refreshing = false;
                self->updatePreview();
                if (self->changed) self->changed();
            }), this);

            auto *child = gtk_flow_box_child_new();
            gtk_widget_set_can_focus(child, FALSE);
            gtk_container_add(GTK_CONTAINER(child), tile);
            gtk_container_add(GTK_CONTAINER(candidateThemeGrid), child);
        }
        gtk_box_pack_start(GTK_BOX(appearanceActions), candidateThemeGrid, FALSE, FALSE, 0);

        candidateShape = createSettingsChoice();
        for (const auto &option : core::kCandidateShapes)
            appendSettingsChoice(candidateShape, option.label);
        setTarget(candidateShape, "candidate-shape");
        candidateShapeFallback = createSettingRow(
            "候选轮廓", "选择圆润、方正或胶囊外框圆角形状。", candidateShape);
        gtk_box_pack_start(GTK_BOX(appearanceActions), candidateShapeFallback, FALSE, FALSE, 0);

        auto *selector = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
        addStyleClass(selector, "modernime-style-selector");
        setTarget(selector, "candidate-style");
        gtk_widget_set_halign(selector, GTK_ALIGN_START);
        for (std::size_t i = 0; i < core::kCandidateStyles.size(); ++i) {
            const auto &option = core::kCandidateStyles[i];
            auto *button = gtk_radio_button_new_with_label_from_widget(
                i ? GTK_RADIO_BUTTON(candidateStyles[0]) : nullptr, std::string(option.label).c_str());
            candidateStyles[i] = button;
            gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(button), FALSE);
            addStyleClass(button, "modernime-style-option");
            setTarget(button, "candidate-style-" + std::string(option.key));
            setAccessibleWidgetText(button, "候选风格：" + std::string(option.label), styleDescription(i));
            gtk_widget_set_tooltip_text(button, styleDescription(i));
            gtk_box_pack_start(GTK_BOX(selector), button, FALSE, FALSE, 0);
            g_signal_connect(button, "toggled", G_CALLBACK(+[](GtkToggleButton *control, gpointer data) {
                if (gtk_toggle_button_get_active(control)) onSpinChanged(GTK_WIDGET(control), data);
            }), this);
        }
        gtk_box_pack_start(GTK_BOX(appearanceActions), createSettingRow(
            "候选风格", "控制边框质感、阴影深度与选中胶囊光效。", selector), FALSE, FALSE, 0);

        auto *card = createSectionCard("字体与容量", "");
        gtk_box_pack_start(GTK_BOX(settingsContent), card, FALSE, FALSE, 0);

        candidatePageSize = createSettingsChoice();
        for (int value = core::kMinimumCandidatePageSize;
             value <= core::kMaximumCandidatePageSize; ++value) {
            appendSettingsChoice(candidatePageSize, (std::to_string(value) + " 个").c_str());
        }
        setTarget(candidatePageSize, "candidate-page-size");
        candidatePageSizeFallback = createSettingRow(
            "候选栏长度", "按单字容量设置每页显示词数，长词组自动分页。", candidatePageSize);
        gtk_box_pack_start(GTK_BOX(card), candidatePageSizeFallback, FALSE, FALSE, 0);

        auto *fontControl = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        candidateFontFamily = createCandidateFontButton();
        setTarget(candidateFontFamily, "candidate-font-family");
        setAccessibleWidgetText(candidateFontFamily, "候选字体", "选择系统中已安装的字体");
        gtk_box_pack_start(GTK_BOX(fontControl), candidateFontFamily, FALSE, FALSE, 0);
        candidateFontSize = gtk_spin_button_new_with_range(
            core::kMinimumCandidateFontSize, core::kMaximumCandidateFontSize, 1.0);
        gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(candidateFontSize), TRUE);
        gtk_widget_set_tooltip_text(candidateFontSize, "候选字号，14–28 pt");
        gtk_entry_set_width_chars(GTK_ENTRY(candidateFontSize), 2);
        setTarget(candidateFontSize, "candidate-font-size");
        gtk_box_pack_start(GTK_BOX(fontControl), candidateFontSize, FALSE, FALSE, 0);
        auto *unit = gtk_label_new("pt");
        addStyleClass(unit, "modernime-description");
        gtk_box_pack_start(GTK_BOX(fontControl), unit, FALSE, FALSE, 0);
        candidateFontSizeFallback = createSettingRow(
            "候选字体与字号", "选择候选中文字体及显示大小（14–28 pt）。", fontControl);
        gtk_box_pack_start(GTK_BOX(card), candidateFontSizeFallback, FALSE, FALSE, 0);

        candidateSpacing = createSettingsChoice();
        for (const auto &option : core::kCandidateSpacings)
            appendSettingsChoice(candidateSpacing, option.label);
        setTarget(candidateSpacing, "candidate-spacing");
        candidateSpacingFallback = createSettingRow(
            "候选间距", "调整候选词条之间的横向间隔密度。", candidateSpacing);
        gtk_box_pack_start(GTK_BOX(card), candidateSpacingFallback, FALSE, FALSE, 0);

        numberSelection = gtk_switch_new();
        setTarget(numberSelection, "number-selection");
        numberSelectionFallback = createSettingRow(
            "数字键选词", "空格确认首选，按对应数字键快速选词上屏。", numberSelection);
        auto *selection = createSectionCard("选词", "");
        gtk_box_pack_start(GTK_BOX(operationContent), selection, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(selection), numberSelectionFallback, FALSE, FALSE, 0);

        englishDefinition = gtk_switch_new();
        setTarget(englishDefinition, "english-definition");
        englishDefinitionFallback = createSettingRow(
            "显示英文释义", "输入英文单词时附注词性与简明中文释义。", englishDefinition);
        gtk_box_pack_start(GTK_BOX(selection), englishDefinitionFallback, FALSE, FALSE, 0);

        auto *navigation = createSectionCard("候选操作", "");
        gtk_box_pack_start(GTK_BOX(operationContent), navigation, FALSE, FALSE, 0);
        arrowNavigation = gtk_switch_new();
        pageNavigation = gtk_switch_new();
        setTarget(arrowNavigation, "arrow-navigation");
        setTarget(pageNavigation, "page-navigation");
        arrowNavigationFallback = createSettingRow(
            "方向键编辑与选词", "左右键选择候选，上下键翻页（Ctrl+左右移动拼音光标）。", arrowNavigation);
        pageNavigationFallback = createSettingRow(
            "候选翻页快捷键", "使用 PageUp / PageDown 和 + / = 翻页。", pageNavigation);
        gtk_box_pack_start(GTK_BOX(navigation), arrowNavigationFallback, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(navigation), pageNavigationFallback, FALSE, FALSE, 0);
        candidateFilterRow = createSettingRow(
            "按笔画找字", "输入拼音时按 Esc 下方的 ` 键按笔画筛选生僻字，Esc 返回。", nullptr);
        setTarget(candidateFilterRow, "candidate-filter");
        gtk_box_pack_start(GTK_BOX(navigation), candidateFilterRow, FALSE, FALSE, 0);
        g_signal_connect_object(candidateFilterRow, "size-allocate", G_CALLBACK(+[](GtkWidget *row, GtkAllocation *allocation, GtkWidget *preview) {
            auto *owner = static_cast<Impl *>(g_object_get_data(G_OBJECT(preview), "modernime-preview-owner"));
            if (!owner || !owner->filterFocusPending || allocation->height <= 1) return;
            auto *scroll = gtk_widget_get_ancestor(row, GTK_TYPE_SCROLLED_WINDOW);
            if (!scroll) return;
            auto *body = gtk_bin_get_child(GTK_BIN(scroll));
            if (GTK_IS_VIEWPORT(body)) body = gtk_bin_get_child(GTK_BIN(body));
            gint x = 0;
            gint y = 0;
            if (!body || !gtk_widget_translate_coordinates(row, body, 0, 0, &x, &y)) return;
            owner->filterFocusPending = false;
            gtk_adjustment_clamp_page(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroll)),
                                      y, y + allocation->height);
        }), candidatePreview, static_cast<GConnectFlags>(0));

        g_signal_connect(candidatePageSize, "changed", G_CALLBACK(onSpinChanged), this);
        g_signal_connect(candidateFontSize, "value-changed", G_CALLBACK(onSpinChanged), this);
        g_signal_connect(candidateFontFamily, "font-set", G_CALLBACK(onSpinChanged), this);
        g_signal_connect(candidateShape, "changed", G_CALLBACK(onSpinChanged), this);
        g_signal_connect(candidateSpacing, "changed", G_CALLBACK(onSpinChanged), this);

        for (auto *control : {numberSelection, arrowNavigation, pageNavigation, englishDefinition}) {
            g_signal_connect(control, "notify::active", G_CALLBACK(onSwitchChanged), this);
        }
    }

    void buildClientAppearance() {
        clientTheme = createSettingsChoice();
        for (const auto &option : core::kClientThemes)
            appendSettingsPaletteChoice(clientTheme, option.label, settingsThemeColors(option.key));
        setTarget(clientTheme, "client-theme");
        setAccessibleWidgetText(clientTheme, "界面主题", "即时切换设置窗口配色，可选择跟随系统深浅色");
        auto *themeControl = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        auto *themeLabel = gtk_label_new("界面主题");
        addStyleClass(themeLabel, "modernime-description");
        gtk_label_set_mnemonic_widget(GTK_LABEL(themeLabel), clientTheme);
        gtk_widget_set_valign(themeLabel, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(clientTheme, GTK_ALIGN_CENTER);
        gtk_box_pack_start(GTK_BOX(themeControl), themeLabel, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(themeControl), clientTheme, FALSE, FALSE, 0);
        setPageHeaderAction(page, themeControl);
        g_signal_connect(clientTheme, "changed", G_CALLBACK(+[](GtkWidget *, gpointer data) {
            auto *self = static_cast<Impl *>(data);
            if (self->refreshing) return;
            auto settings = self->model.settings();
            const int selected = settingsChoiceActive(self->clientTheme);
            if (selected < 0 || static_cast<std::size_t>(selected) >= core::kClientThemes.size()) return;
            settings.clientTheme = core::kClientThemes[static_cast<std::size_t>(selected)].key;
            if (settings.syncCandidateTheme) {
                settings.candidateTheme = matchedCandidateThemeForClient(settings.clientTheme);
            }
            self->model.setSettings(std::move(settings));
            if (self->model.settings().syncCandidateTheme) {
                self->refresh();
            }
            if (self->changed) self->changed();
        }), this);
    }

    void updatePreview() {
        if (candidatePreview == nullptr) return;
        static constexpr std::array single{
            "你", "尼", "呢", "泥", "拟", "逆", "妮", "倪", "腻"};
        static constexpr std::array doubleWords{
            "你好", "你号", "拟好", "拟合", "霓虹", "倪皓", "逆号", "泥壕", "妮好"};
        static constexpr std::array mixed{
            "你好", "你号", "拟好", "你好啊", "你好呀", "你好吗", "你还好", "你好吧", "你好哇"};
        static constexpr std::array longWords{
            "中华人民共和国", "中华人民共和国国歌", "中华人民", "中华", "中华文化", "中华民族", "中华儿女", "中华大地", "中"};
        static constexpr std::array english{
            "hello", "help", "hello world", "helper", "helpful", "helicopter", "helm", "held", "hell"};
        static constexpr std::array readings{
            "卡住", "卡壳", "卡口", "卡子", "卡片", "卡车", "卡通", "卡包", "卡"};
        const int example = settingsChoiceActive(previewExample);
        const auto &samples = example == 0 ? single : example == 1 ? doubleWords :
            example == 2 ? mixed : example == 3 ? longWords : example == 4 ? english : readings;
        const auto settings = controlSettings();
        gtk_label_set_text(GTK_LABEL(definitionPreview),
            example == 4 && !settings.englishDefinitionEnabled ? "英文释义当前已关闭，可在「选词与置顶」中开启" : "");
        gtk_widget_set_visible(definitionPreview, example == 4 && !settings.englishDefinitionEnabled);
        const bool fontChanged = previewSettings.candidateFontSize != settings.candidateFontSize ||
            previewSettings.candidateFontFamily != settings.candidateFontFamily;
        const bool shapeChanged = previewSettings.candidateShape != settings.candidateShape;
        const bool appearanceChanged = !previewInitialized || fontChanged || shapeChanged ||
            previewSettings.candidateStyle != settings.candidateStyle ||
            previewSettings.candidateTheme != settings.candidateTheme ||
            previewSettings.candidateSpacing != settings.candidateSpacing ||
            previewSettings.candidatePageSize != settings.candidatePageSize ||
            previewSettings.englishDefinitionEnabled != settings.englishDefinitionEnabled ||
            previewSample != example;
        if (!appearanceChanged) return;

        const bool animate = previewInitialized && !fontChanged && previewSample == example &&
            gtk_widget_get_mapped(candidatePreview) && previewAnimationsEnabled();
        if (previewTick != 0) advancePreview(g_get_monotonic_time());
        previewFromLayout = displayedLayout;
        previewFromStyle = displayedStyle;
        previewFromWidth = displayedCanvasWidth;
        previewSettings = settings;
        previewSample = example;
        metrics = ui::CandidateBarMetrics::fromSettings(settings);
        renderStyle = ui::RenderStyle::fromSettings(settings);
        core::CandidatePage candidatePage;
        for (const auto *sample : samples) {
            core::CandidateItem item;
            item.text = sample;
            if (example == 4 && settings.englishDefinitionEnabled) {
                static constexpr std::array definitions{
                    "你好", "帮助", "你好，世界", "助手", "有帮助的", "直升机", "掌舵", "握住", "地狱"};
                item.annotation = definitions[candidatePage.items.size()];
            }
            if (example == 5 && candidatePage.items.size() < 4) {
                item.readingHint = "qiǎ";
                item.readingHintAfterCharIndex = 1;
            }
            candidatePage.items.push_back(std::move(item));
        }
        auto *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
        {
            ui::CairoRenderSurface measure(surface);
            const auto textWidth = [&](std::string_view value) {
                const auto separator = value.find('.');
                if (separator == std::string_view::npos) {
                    return measure.textWidth(value, renderStyle.candidateText);
                }
                return measure.textWidth(value.substr(0, separator + 1), renderStyle.candidateNumberText) +
                       measure.textWidth(value.substr(separator + 1), renderStyle.candidateText);
            };
            const auto boundaries = ui::CandidatePagination::partition(candidatePage.items, metrics, textWidth);
            if (!boundaries.empty()) candidatePage.items.resize(boundaries.front().end);
            previewLayout = ui::CandidateBarLayout::measure(candidatePage, metrics, textWidth);
        }
        cairo_surface_destroy(surface);
        previewInitialized = true;
        if (animate) {
            previewStarted = g_get_monotonic_time();
            previewDuration = previewFromStyle.panelRadius != renderStyle.panelRadius ||
                previewFromStyle.selectedRadius != renderStyle.selectedRadius ? 220000 : 180000;
            if (previewTick == 0)
                previewTick = gtk_widget_add_tick_callback(candidatePreview, onPreviewTick, this, nullptr);
        } else {
            finishPreviewTransition();
        }
        updatePreviewViewport();
        static constexpr std::array compositions{
            "ni<b>|</b>", "nihao<b>|</b>", "nihao<b>|</b>",
            "zhonghuarenmin<b>|</b>", "hello<b>|</b>", "kazhu<b>|</b>"};
        gtk_label_set_markup(GTK_LABEL(compositionLabel), compositions[std::clamp(example, 0, 5)]);
        std::string accessibleCandidates;
        for (const auto &candidate : previewLayout.candidates) {
            if (!accessibleCandidates.empty()) accessibleCandidates += " · ";
            accessibleCandidates += candidate.displayText;
            if (!candidate.annotation.empty()) accessibleCandidates += candidate.annotation;
            if (!candidate.hint.empty()) accessibleCandidates += "（" + candidate.hint + "）";
        }
        setAccessibleWidgetText(candidatePreview, "候选栏预览", accessibleCandidates);
        gtk_widget_queue_draw(candidatePreview);
    }

    bool previewAnimationsEnabled() const {
        gboolean enabled = FALSE;
        if (candidatePreview != nullptr)
            g_object_get(gtk_widget_get_settings(candidatePreview), "gtk-enable-animations", &enabled, nullptr);
        return enabled;
    }

    void finishPreviewTransition() {
        if (previewTick != 0 && candidatePreview != nullptr)
            gtk_widget_remove_tick_callback(candidatePreview, previewTick);
        previewTick = 0;
        displayedLayout = previewLayout;
        displayedStyle = renderStyle;
        displayedCanvasWidth = metrics.canvasWidth;
        previewFrame.reset();
        if (candidatePreview != nullptr) gtk_widget_queue_draw(candidatePreview);
    }

    void advancePreview(gint64 now) {
        const gint64 elapsed = std::max<gint64>(0, now - previewStarted);
        const double progress = previewProgress(elapsed, 180000.0);
        const double shapeProgress = previewProgress(elapsed, 220000.0);
        displayedLayout = previewLayout;
        displayedLayout.panel = previewMix(previewFromLayout.panel, previewLayout.panel, progress);
        displayedLayout.selectedPill = previewMix(previewFromLayout.selectedPill,
                                                  previewLayout.selectedPill, progress);
        displayedCanvasWidth = previewMix(previewFromWidth, metrics.canvasWidth, progress);
        if (progress < 1.0) {
            const auto count = std::max(previewFromLayout.candidates.size(), previewLayout.candidates.size());
            displayedLayout.candidates.resize(count);
            for (std::size_t index = 0; index < count; ++index) {
                const bool hasFrom = index < previewFromLayout.candidates.size();
                const bool hasTo = index < previewLayout.candidates.size();
                const auto &candidate = hasTo ? previewLayout.candidates[index]
                                             : previewFromLayout.candidates[index];
                auto from = hasFrom ? previewFromLayout.candidates[index].bounds : candidate.bounds;
                auto to = hasTo ? previewLayout.candidates[index].bounds : candidate.bounds;
                if (!hasFrom)
                    from.x = std::max(from.x, previewFromLayout.panel.x + previewFromLayout.panel.width);
                if (!hasTo)
                    to.x = std::max(to.x, previewLayout.panel.x + previewLayout.panel.width);
                displayedLayout.candidates[index] = candidate;
                displayedLayout.candidates[index].bounds = previewMix(from, to, progress);
            }
        }
        displayedStyle = renderStyle;
        for (const auto color : {&ui::RenderStyle::shadow, &ui::RenderStyle::panel,
                                 &ui::RenderStyle::border, &ui::RenderStyle::selected,
                                 &ui::RenderStyle::text, &ui::RenderStyle::selectedText,
                                 &ui::RenderStyle::preedit, &ui::RenderStyle::annotation,
                                 &ui::RenderStyle::selectedAnnotation,
                                 &ui::RenderStyle::panelTop, &ui::RenderStyle::panelBottom,
                                 &ui::RenderStyle::borderTop, &ui::RenderStyle::borderBottom,
                                 &ui::RenderStyle::selectedTop, &ui::RenderStyle::selectedBottom,
                                 &ui::RenderStyle::selectedEdgeTop, &ui::RenderStyle::selectedEdgeBottom,
                                 &ui::RenderStyle::selectedShadow,
                                 &ui::RenderStyle::panelLight, &ui::RenderStyle::selectedLight}) {
            displayedStyle.*color = previewMix(previewFromStyle.*color, renderStyle.*color, progress);
        }
        displayedStyle.panelRadius = previewMix(previewFromStyle.panelRadius,
                                                 renderStyle.panelRadius, shapeProgress);
        displayedStyle.selectedRadius = previewMix(previewFromStyle.selectedRadius,
                                                    renderStyle.selectedRadius, shapeProgress);
    }

    static gboolean onPreviewTick(GtkWidget *widget, GdkFrameClock *clock, gpointer data) {
        auto *self = static_cast<Impl *>(data);
        const auto now = gdk_frame_clock_get_frame_time(clock);
        if (!self->previewAnimationsEnabled() || now - self->previewStarted >= self->previewDuration) {
            self->previewTick = 0;
            self->finishPreviewTransition();
            return G_SOURCE_REMOVE;
        }
        self->advancePreview(now);
        gtk_widget_queue_draw(widget);
        return G_SOURCE_CONTINUE;
    }

    void updatePreviewViewport() {
        if (candidatePreview == nullptr) return;
        const int height = static_cast<int>(std::ceil(metrics.canvasHeight));
        gtk_widget_set_size_request(candidatePreview, 1, height);
        previewFrame.reset();
        gtk_widget_queue_draw(candidatePreview);
    }

    static gboolean onPreviewDraw(GtkWidget *, cairo_t *context, gpointer data) {
        auto *impl = static_cast<Impl *>(data);
        const double scale = std::min(1.0, gtk_widget_get_allocated_width(impl->candidatePreview) /
                                       std::max(1.0, impl->displayedCanvasWidth));
        cairo_save(context);
        if (impl->previewTick != 0) {
            cairo_scale(context, scale, scale);
            auto clip = impl->displayedLayout.panel;
            clip.x += impl->metrics.horizontalPadding;
            clip.width = std::max(0.0, clip.width - 2.0 * impl->metrics.horizontalPadding);
            PreviewRenderSurface surface(context, clip);
            ui::CandidateBarRenderer::render(surface, impl->displayedLayout, impl->displayedStyle);
        } else {
            const int deviceScale = gtk_widget_get_scale_factor(impl->candidatePreview);
            const int width = gtk_widget_get_allocated_width(impl->candidatePreview) * deviceScale;
            const int height = gtk_widget_get_allocated_height(impl->candidatePreview) * deviceScale;
            if (!impl->previewFrame || cairo_image_surface_get_width(impl->previewFrame.get()) != width ||
                cairo_image_surface_get_height(impl->previewFrame.get()) != height) {
                impl->previewFrame.reset(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height));
                cairo_surface_set_device_scale(impl->previewFrame.get(), deviceScale, deviceScale);
                auto *frame = cairo_create(impl->previewFrame.get());
                cairo_scale(frame, scale, scale);
                {
                    ui::CairoRenderSurface surface(frame);
                    ui::CandidateBarRenderer::render(surface, impl->previewLayout, impl->renderStyle);
                }
                cairo_destroy(frame);
            }
            cairo_set_source_surface(context, impl->previewFrame.get(), 0, 0);
            cairo_paint(context);
        }
        cairo_restore(context);
        return FALSE;
    }

    static void onExampleChanged(GtkWidget *, gpointer data) {
        static_cast<Impl *>(data)->updatePreview();
    }

    static void onSpinChanged(GtkWidget *, gpointer data) {
        auto *impl = static_cast<Impl *>(data);
        if (impl == nullptr || impl->refreshing) return;
        impl->updatePreview();
        impl->applyToModel();
    }

    static void onSwitchChanged(GObject *, GParamSpec *, gpointer data) {
        auto *impl = static_cast<Impl *>(data);
        if (impl == nullptr || impl->refreshing) return;
        impl->updatePreview();
        impl->applyToModel();
    }

    core::ModernIMESettings controlSettings() const {
        auto settings = model.settings();
        settings.syncCandidateTheme = gtk_switch_get_active(GTK_SWITCH(syncCandidateTheme));
        settings.candidatePageSize = settingsChoiceActive(candidatePageSize) + core::kMinimumCandidatePageSize;
        settings.candidateFontSize = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(candidateFontSize));
        if (auto *font = gtk_font_chooser_get_font_desc(GTK_FONT_CHOOSER(candidateFontFamily))) {
            if (const auto *family = pango_font_description_get_family(font)) settings.candidateFontFamily = family;
            pango_font_description_free(font);
        }
        for (std::size_t i = 0; i < core::kCandidateThemes.size(); ++i) {
            if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(candidateThemeTiles[i]))) {
                settings.candidateTheme = core::kCandidateThemes[i].value;
                break;
            }
        }
        const int shape = settingsChoiceActive(candidateShape);
        if (shape >= 0 && static_cast<std::size_t>(shape) < core::kCandidateShapes.size())
            settings.candidateShape = core::kCandidateShapes[static_cast<std::size_t>(shape)].value;
        for (std::size_t i = 0; i < core::kCandidateStyles.size(); ++i)
            if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(candidateStyles[i])))
                settings.candidateStyle = core::kCandidateStyles[i].value;
        const int spacing = settingsChoiceActive(candidateSpacing);
        if (spacing >= 0 && static_cast<std::size_t>(spacing) < core::kCandidateSpacings.size())
            settings.candidateSpacing = core::kCandidateSpacings[static_cast<std::size_t>(spacing)].value;
        settings.numberSelection = gtk_switch_get_active(GTK_SWITCH(numberSelection));
        settings.arrowNavigation = gtk_switch_get_active(GTK_SWITCH(arrowNavigation));
        settings.pageNavigation = gtk_switch_get_active(GTK_SWITCH(pageNavigation));
        settings.englishDefinitionEnabled = gtk_switch_get_active(GTK_SWITCH(englishDefinition));
        return settings;
    }

    void applyToModel() {
        model.setSettings(controlSettings());
        if (changed) {
            changed();
        }
    }

    static const char *styleDescription(std::size_t index) {
        static constexpr std::array descriptions{
            "细腻哑光、轻薄边缘与淡彩选中", "清晰边界、实色选中与柔和阴影", "柔光磨砂、微光内缘与悬浮选中"};
        return descriptions[index];
    }

    SettingsWindowModel &model;
    std::function<void()> changed;
    bool refreshing = false;

    GtkWidget *page = nullptr;
    GtkWidget *controlStack = nullptr;
    GtkWidget *settingsContent = nullptr;
    GtkWidget *operationContent = nullptr;
    GtkWidget *clientTheme = nullptr;
    GtkWidget *syncCandidateTheme = nullptr;
    GtkWidget *previewCard = nullptr;
    GtkWidget *appearanceActions = nullptr;
    GtkWidget *candidatePreview = nullptr;
    GtkWidget *previewExample = nullptr;
    GtkWidget *compositionLabel = nullptr;
    GtkWidget *nativePanelSettings = nullptr;
    GtkWidget *candidateFilterRow = nullptr;
    bool filterFocusPending = false;
    ui::CandidateBarMetrics metrics;
    ui::CandidateBarLayout previewLayout;
    ui::RenderStyle renderStyle;
    ui::CandidateBarLayout displayedLayout;
    ui::RenderStyle displayedStyle;
    ui::CandidateBarLayout previewFromLayout;
    ui::RenderStyle previewFromStyle;
    core::ModernIMESettings previewSettings;
    double displayedCanvasWidth = 1.0;
    double previewFromWidth = 1.0;
    gint64 previewStarted = 0;
    gint64 previewDuration = 0;
    guint previewTick = 0;
    std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)> previewFrame{nullptr, cairo_surface_destroy};
    int previewSample = -1;
    int previewAllocatedWidth = 0;
    bool previewInitialized = false;
    GtkWidget *definitionPreview = nullptr;

    GtkWidget *candidatePageSize = nullptr;
    GtkWidget *candidatePageSizeFallback = nullptr;

    GtkWidget *candidateFontSize = nullptr;
    GtkWidget *candidateFontSizeFallback = nullptr;

    GtkWidget *candidateFontFamily = nullptr;
    GtkWidget *candidateThemeGrid = nullptr;
    std::array<GtkWidget *, core::kCandidateThemes.size()> candidateThemeTiles{};
    GtkWidget *candidateShape = nullptr;
    GtkWidget *candidateShapeFallback = nullptr;
    std::array<GtkWidget *, 3> candidateStyles{};
    GtkWidget *candidateSpacing = nullptr;
    GtkWidget *candidateSpacingFallback = nullptr;
    GtkWidget *numberSelection = nullptr;
    GtkWidget *numberSelectionFallback = nullptr;
    GtkWidget *arrowNavigation = nullptr;
    GtkWidget *arrowNavigationFallback = nullptr;
    GtkWidget *pageNavigation = nullptr;
    GtkWidget *pageNavigationFallback = nullptr;
    GtkWidget *englishDefinition = nullptr;
    GtkWidget *englishDefinitionFallback = nullptr;
    GtkWidget *pinRules = nullptr, *pinRulesRow = nullptr, *pinDialog = nullptr;
};

CandidatesPage::CandidatesPage(SettingsWindowModel &model,
                               std::function<void()> changed)
    : impl_(std::make_unique<Impl>(model, std::move(changed))) {}

CandidatesPage::~CandidatesPage() = default;

GtkWidget *CandidatesPage::widget() const {
    return impl_->widget();
}

void CandidatesPage::refresh() {
    impl_->refresh();
}

bool CandidatesPage::focusTarget(std::string_view target) {
    return impl_->focusTarget(target);
}

} // namespace modernime::settings
