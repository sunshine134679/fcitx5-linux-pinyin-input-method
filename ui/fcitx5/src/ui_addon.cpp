#include "modernime/ui/ui_addon.h"
#include "modernime/core/settings.h"
#include <chrono>
#include <filesystem>

#include "modernime/fcitx5/fcitx_engine.h"
#include "modernime/fcitx5/settings_shortcuts.h"
#include "modernime/ui/cairo_render_surface.h"
#include "modernime/ui/candidate_bar_layout.h"
#include "modernime/ui/candidate_pagination.h"
#include "modernime/ui/candidate_bar_renderer.h"
#include "modernime/ui/status_indicator.h"
#include "modernime/ui/window_anchor.h"

#include <fcitx/addonfactory.h>
#include <fcitx/addonmanager.h>
#include <fcitx/candidatelist.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <fcitx/event.h>
#include <fcitx-utils/trackableobject.h>
#include <fcitx-utils/event.h>

#include <dlfcn.h>
#include <fcitx/action.h>
#include <fcitx/statusarea.h>
#include <fcitx/userinterfacemanager.h>
#include <gtk/gtk.h>
#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/gdkwayland.h>
#endif
#include <pango/pango.h>

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <optional>
#include <vector>
#include <string>
#include <unordered_map>

namespace modernime::ui {

enum AppIndicatorCategory {
    APP_INDICATOR_CATEGORY_APPLICATION_STATUS = 0,
    APP_INDICATOR_CATEGORY_COMMUNICATIONS,
    APP_INDICATOR_CATEGORY_SYSTEM_SERVICES,
    APP_INDICATOR_CATEGORY_HARDWARE,
    APP_INDICATOR_CATEGORY_OTHER
};

enum AppIndicatorStatus {
    APP_INDICATOR_STATUS_PASSIVE = 0,
    APP_INDICATOR_STATUS_ACTIVE,
    APP_INDICATOR_STATUS_ATTENTION
};

struct _AppIndicator;
using AppIndicator = struct _AppIndicator;

struct AppIndicatorAPI {
    AppIndicator *(*app_indicator_new)(const char *, const char *, AppIndicatorCategory) = nullptr;
    void (*app_indicator_set_status)(AppIndicator *, AppIndicatorStatus) = nullptr;
    void (*app_indicator_set_icon)(AppIndicator *, const char *) = nullptr;
    void (*app_indicator_set_label)(AppIndicator *, const char *, const char *) = nullptr;
    void (*app_indicator_set_title)(AppIndicator *, const char *) = nullptr;
    void (*app_indicator_set_menu)(AppIndicator *, GtkMenu *) = nullptr;
    void *handle = nullptr;

    bool init() {
        if (handle != nullptr) {
            return true;
        }
        static const char *const libNames[] = {
            "libayatana-appindicator3.so.1",
            "libappindicator3.so.1",
            "libayatana-appindicator3.so",
            "libappindicator3.so"
        };
        for (const char *name : libNames) {
            handle = dlopen(name, RTLD_LAZY | RTLD_LOCAL);
            if (handle != nullptr) {
                break;
            }
        }
        if (handle == nullptr) {
            return false;
        }
        app_indicator_new = reinterpret_cast<decltype(app_indicator_new)>(
            dlsym(handle, "app_indicator_new"));
        app_indicator_set_status = reinterpret_cast<decltype(app_indicator_set_status)>(
            dlsym(handle, "app_indicator_set_status"));
        app_indicator_set_icon = reinterpret_cast<decltype(app_indicator_set_icon)>(
            dlsym(handle, "app_indicator_set_icon"));
        app_indicator_set_label = reinterpret_cast<decltype(app_indicator_set_label)>(
            dlsym(handle, "app_indicator_set_label"));
        app_indicator_set_title = reinterpret_cast<decltype(app_indicator_set_title)>(
            dlsym(handle, "app_indicator_set_title"));
        app_indicator_set_menu = reinterpret_cast<decltype(app_indicator_set_menu)>(
            dlsym(handle, "app_indicator_set_menu"));

        if (!app_indicator_new || !app_indicator_set_status || !app_indicator_set_label ||
            !app_indicator_set_title || !app_indicator_set_menu) {
            dlclose(handle);
            handle = nullptr;
            return false;
        }
        return true;
    }

    ~AppIndicatorAPI() {
        handle = nullptr;
    }
};

static AppIndicatorAPI g_appIndicator;

namespace {

std::string outputText(fcitx::Instance *instance, fcitx::InputContext *context,
                       const fcitx::Text &text) {
    return instance ? instance->outputFilter(context, text).toString()
                    : text.toString();
}

} // namespace

struct ModernIMEUserInterface::Impl final {
    fcitx::Instance *instance = nullptr;
    GtkWidget *window = nullptr;
    GtkWidget *drawingArea = nullptr;
    AppIndicator *indicator = nullptr;
    GtkWidget *indicatorMenu = nullptr;

    struct CandidateFrame {
        struct Binding {
            const fcitx::CandidateWord *word;
            // ModernIME words are immutable. Generic Fcitx words may edit their
            // text in place, so keep their original text as well.
            std::optional<std::string> mutableText;
            std::string displayText;
            std::string displayAnnotation;
        };
        CandidateBarLayout layout;
        int scale = 1;
        fcitx::Instance *instance = nullptr;
        fcitx::TrackableObjectReference<fcitx::InputContext> context;
        std::weak_ptr<fcitx::CandidateList> list;
        std::vector<Binding> bindings;

        std::shared_ptr<fcitx::CandidateList> currentList() const {
            auto *ic = context.get();
            if (!ic || !ic->hasFocus()) {
                return {};
            }
            auto saved = list.lock();
            if (!saved || saved != ic->inputPanel().candidateList() ||
                saved->size() != static_cast<int>(bindings.size()) ||
                outputText(instance, ic, ic->inputPanel().preedit()) !=
                    layout.preedit) {
                return {};
            }
            for (std::size_t i = 0; i < bindings.size(); ++i) {
                const auto &word = saved->candidate(static_cast<int>(i));
                if (&word != bindings[i].word ||
                    (bindings[i].mutableText &&
                     word.text().toString() != *bindings[i].mutableText) ||
                    outputText(instance, ic, word.text()) !=
                        bindings[i].displayText) {
                    return {};
                }
                if (const auto *modernWord =
                        dynamic_cast<const fcitx5::FcitxCandidateWord *>(&word);
                    modernWord &&
                    outputText(instance, ic, fcitx::Text(modernWord->annotation())) !=
                        bindings[i].displayAnnotation) {
                    return {};
                }
            }
            return saved;
        }
    };
    // An update is not a paint. Only the last completed draw supplies hit-test
    // geometry, together with the exact list/page and owner that produced it.
    std::shared_ptr<const CandidateFrame> pendingFrame;
    std::shared_ptr<const CandidateFrame> paintedFrame;
    std::shared_ptr<const CandidateFrame> drawnFrame;
    guint frameReadySource = 0;
    guint scaleRefreshIdleId = 0;
    std::vector<std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>>>
        contextWatchers;

    void invalidateFrame() {
        if (frameReadySource != 0) {
            g_source_remove(frameReadySource);
            frameReadySource = 0;
        }
        pendingFrame.reset();
        paintedFrame.reset();
        drawnFrame.reset();
    }

    void finishDraw(std::shared_ptr<const CandidateFrame> frame) {
        if (frame == paintedFrame || frame == drawnFrame) {
            return;
        }
        // GTK pauses event delivery during paint, then resumes it afterwards.
        // A button queued before this draw must not be interpreted on the new
        // page. Revoke clicks now and arm only after higher-priority GDK events
        // (GDK_PRIORITY_EVENTS) and redraw/resume phases have drained.
        paintedFrame.reset();
        drawnFrame = std::move(frame);
        if (frameReadySource == 0) {
            frameReadySource = g_idle_add_full(G_PRIORITY_DEFAULT_IDLE,
                [](gpointer data) -> gboolean {
                    auto *impl = static_cast<Impl *>(data);
                    impl->frameReadySource = 0;
                    if (impl->drawnFrame && impl->drawnFrame->currentList()) {
                        impl->paintedFrame = std::move(impl->drawnFrame);
                    } else {
                        impl->drawnFrame.reset();
                    }
                    return G_SOURCE_REMOVE;
                }, this, nullptr);
        }
    }
    WindowAnchor windowAnchor;
    core::ModernIMESettings appearance = core::defaultSettings();
    RenderStyle style = RenderStyle::fromSettings(appearance);
    CandidateBarMetrics metrics = CandidateBarMetrics::fromSettings(appearance);
    double configuredPanelWidth = metrics.panelWidth;
    bool gtkAvailable = false;
    bool suspended = false;
    bool wayland = false;
    std::unique_ptr<fcitx::EventSourceTime> gtkEventSource;
    // 测量缓存：textWidth 在每次按键的布局/分页路径上对全部候选反复调用，
    // 原实现每次都新建再销毁 PangoLayout 和字体描述，并重复测量相同文本。
    // 复用单个布局对象 + 按样式缓存字体描述 + 按文本缓存测量结果。
    mutable PangoLayout *sharedTextLayout = nullptr;
    mutable std::unordered_map<std::string, PangoFontDescription *>
        sharedFontCache;
    mutable std::unordered_map<std::string, double> sharedWidthCache;
    // AppIndicator 的 set_label/set_title 每次调用都会触发 DBus 属性通知，
    // 值未变化时跳过，避免每键一次 DBus 往返。
    std::string lastIndicatorLabel;
    std::string lastIndicatorTitle;
    // 最近一次下发的窗口尺寸：布局尺寸不变时跳过 resize，避免每键
    // 一次 XConfigureWindow 往返。
    int lastWindowWidth = -1;
    int lastWindowHeight = -1;

    std::chrono::steady_clock::time_point lastSettingsCheckTime{};
    core::SettingsFileStamp lastSettingsStamp{};
    std::string lastContentHash;
    std::uint64_t layoutGeneration = 0;
    bool loadFailed = false;
    int retryCount = 0;

    void refreshSettingsIfNeeded(bool force = false) {
        const auto now = std::chrono::steady_clock::now();
        if (!force && lastSettingsCheckTime.time_since_epoch().count() > 0 &&
            (now - lastSettingsCheckTime) < std::chrono::milliseconds(1500)) {
            return;
        }
        lastSettingsCheckTime = now;
        const auto *xdgConfigHome = std::getenv("XDG_CONFIG_HOME");
        const auto *xdgDataHome = std::getenv("XDG_DATA_HOME");
        const auto *home = std::getenv("HOME");
        const auto path = core::SettingsPaths::fromEnvironment(
            xdgConfigHome == nullptr ? std::string_view{} : std::string_view(xdgConfigHome),
            xdgDataHome == nullptr ? std::string_view{} : std::string_view(xdgDataHome),
            home == nullptr ? std::string_view{} : std::string_view(home)).settingsFile;

        const auto currentStamp = core::SettingsFileStamp::fromPath(path);
        const bool stampChanged = (currentStamp != lastSettingsStamp);
        bool shouldRetry = false;
        if (stampChanged) {
            shouldRetry = true;
        } else if (loadFailed) {
            if (retryCount < 5) {
                shouldRetry = true;
            } else if ((retryCount - 5) % 2 == 0) {
                shouldRetry = true;
            }
        }
        if (loadFailed) {
            ++retryCount;
        }
        if (shouldRetry) {
            if (currentStamp.exists) {
                const auto loadResult = core::SettingsStore::load(path);
                if (loadResult.isSuccess()) {
                    loadFailed = false;
                    retryCount = 0;
                    lastSettingsStamp = loadResult.stamp;
                    if (loadResult.contentHash != lastContentHash) {
                        lastContentHash = loadResult.contentHash;
                        const auto &loaded = loadResult.settings;
                        if (loaded.candidateFontSize != appearance.candidateFontSize ||
                            loaded.candidatePageSize != appearance.candidatePageSize ||
                            loaded.candidateFontFamily != appearance.candidateFontFamily ||
                            loaded.candidateTheme != appearance.candidateTheme ||
                            loaded.candidateShape != appearance.candidateShape ||
                            loaded.candidateStyle != appearance.candidateStyle ||
                            loaded.candidateSpacing != appearance.candidateSpacing) {
                            appearance = loaded;
                            ++layoutGeneration;
                            metrics = CandidateBarMetrics::fromSettings(appearance);
                            style = RenderStyle::fromSettings(appearance);
                            configuredPanelWidth = metrics.panelWidth;
                            metrics.layoutGeneration = layoutGeneration;
                            for (auto &[key, font] : sharedFontCache) pango_font_description_free(font);
                            sharedFontCache.clear();
                            sharedWidthCache.clear();
                            lastWindowWidth = -1;
                            lastWindowHeight = -1;
                            invalidateFrame();
                        }
                    }
                } else if (loadResult.isIoError()) {
                    loadFailed = true;
                    lastSettingsStamp = currentStamp;
                } else if (loadResult.isMissing()) {
                    lastSettingsStamp = currentStamp;
                    loadFailed = false;
                    retryCount = 0;
                }
            } else {
                lastSettingsStamp = currentStamp;
                loadFailed = false;
                retryCount = 0;
            }
        }
    }

    static constexpr double originX = 0.0;
    static constexpr double originY = 0.0;

    void setWindowSize() {
        const int width = windowWidth();
        const int height = windowHeight();
        if (width == lastWindowWidth && height == lastWindowHeight) {
            return;
        }
        lastWindowWidth = width;
        lastWindowHeight = height;
        gtk_widget_set_size_request(drawingArea, width, height);
        gtk_window_resize(GTK_WINDOW(window), width, height);
    }

    // 立刻派发已就绪的 GTK 事件。update() 里的 queue_draw/show/hide 只
    // 标记请求，真正送到 X server 要等 GTK 主循环运转；这里同步泵一次，
    // 让候选窗在本键处理内就完成显示/隐藏/重绘请求的下发，而不是等
    // 下一个周期泵（活跃期 8ms、空闲期 50ms）。
    void pumpPendingGtkEvents() {
        int iterations = 32;
        while (iterations-- > 0 && g_main_context_iteration(nullptr, FALSE)) {}
        if (auto *disp = gdk_display_get_default()) {
            gdk_display_flush(disp);
        }
    }

    // 窗口与绘制内容共用逻辑坐标；GTK3 在 HiDPI 显示器上会自动按设备
    // 缩放放大（绘制上下文已应用 scale），这里不能再乘 scaleFactor，
    // 否则会双重缩放导致面板尺寸和位置全面错位。
    int windowWidth() const {
        const auto &layout = pendingFrame->layout;
        return static_cast<int>(std::ceil(
            layout.panel.x + layout.panel.width + style.shadowSpread -
            originX));
    }

    int windowHeight() const {
        const auto &layout = pendingFrame->layout;
        return static_cast<int>(std::ceil(
            layout.panel.y + layout.panel.height + style.shadowSpread -
            originY + style.shadowOffsetY));
    }

    GdkRectangle logicalCursor(fcitx::InputContext *inputContext) const {
        const auto &cursor = inputContext->cursorRect();
        const auto scale = static_cast<double>(gtk_widget_get_scale_factor(window));
        // X11 frontends publish physical root coordinates (including clients
        // at a different toolkit scale). Convert with this GTK UI's scale,
        // not InputContext::scaleFactor(), which may remain 1 on X11.
        return {static_cast<int>(std::floor(cursor.left() / scale)),
                static_cast<int>(std::floor(cursor.top() / scale)),
                static_cast<int>(std::ceil(cursor.width() / scale)),
                static_cast<int>(std::ceil(cursor.height() / scale))};
    }

    std::optional<GdkRectangle> workareaFor(fcitx::InputContext *inputContext) const {
        auto *display = gtk_widget_get_display(window);
        if (!inputContext || !display) {
            return std::nullopt;
        }
        const auto cursor = logicalCursor(inputContext);
        auto *monitor = gdk_display_get_monitor_at_point(
            display, cursor.x, cursorAnchorBottom(cursor.y, cursor.height));
        if (!monitor) {
            monitor = gdk_display_get_primary_monitor(display);
        }
        if (!monitor) {
            monitor = gdk_display_get_monitor(display, 0);
        }
        if (!monitor) {
            return std::nullopt;
        }
        GdkRectangle workarea{};
        gdk_monitor_get_workarea(monitor, &workarea);
        return workarea;
    }

    bool constrainWidth(fcitx::InputContext *inputContext) {
        double width = configuredPanelWidth;
        if (const auto workarea = workareaFor(inputContext)) {
            // Workarea and GTK geometry are logical pixels. Reserve the outer
            // panel/shadow extents before the existing page planner measures.
            width = std::min(width, std::max(1.0,
                workarea->width - metrics.panelX - style.shadowSpread + originX));
        }
        if (width == metrics.panelWidth) {
            return false;
        }
        metrics.canvasWidth += width - metrics.panelWidth;
        metrics.panelWidth = width;
        metrics.layoutGeneration = ++layoutGeneration;
        invalidateFrame();
        return true;
    }

    // 把候选栏锚定到输入光标下方；光标所在显示器放不下时翻到光标上方，
    // 并把窗口完全钳制在工作区内。
    // Wayland 会话由 Fcitx5 的原生桌面面板负责，本窗口仅用于 X11。
    void positionWindow(fcitx::InputContext *inputContext) {
        if (inputContext == nullptr || !pendingFrame) {
            return;
        }
        const auto &rawCursor = inputContext->cursorRect();
        if (rawCursor.left() == 0 && rawCursor.top() == 0 &&
            rawCursor.width() <= 0 && rawCursor.height() <= 0 &&
            windowAnchor.valid) {
            return;
        }
        const auto cursor = logicalCursor(inputContext);
        int desiredX = cursor.x;
        int desiredY = cursorAnchorBottom(cursor.y, cursor.height);
        const auto panelWidth = windowWidth();
        const auto panelHeight = windowHeight();
        if (const auto area = workareaFor(inputContext)) {
            const auto &workarea = *area;
            const auto maxX = std::max(
                workarea.x, workarea.x + workarea.width - panelWidth);
            desiredX = std::clamp(desiredX, workarea.x, maxX);
            if (desiredY + panelHeight > workarea.y + workarea.height) {
                desiredY = cursor.y - panelHeight;
            }
            const auto maxY = std::max(
                workarea.y, workarea.y + workarea.height - panelHeight);
            desiredY = std::clamp(desiredY, workarea.y, maxY);
        }
        if (windowAnchor.capture(desiredX, desiredY)) {
            gtk_window_move(GTK_WINDOW(window), windowAnchor.x,
                            windowAnchor.y);
        }
    }

    // 复用单个 PangoLayout 测量文本；布局对象在首次测量时创建，
    // 之后仅更新字体与文本，避免每候选每键一次 layout 创建销毁。
    PangoLayout *acquireTextLayout() const {
        if (sharedTextLayout == nullptr) {
            PangoContext *context = gtk_widget_get_pango_context(drawingArea);
            sharedTextLayout = pango_layout_new(context);
        }
        return sharedTextLayout;
    }

    const PangoFontDescription *fontForStyle(
        const TextStyle &textStyle) const {
        std::string key = textStyle.family;
        key += '|';
        key += std::to_string(textStyle.size);
        key += '|';
        key += std::to_string(textStyle.weight);
        if (const auto found = sharedFontCache.find(key);
            found != sharedFontCache.end()) {
            return found->second;
        }
        PangoFontDescription *font = pango_font_description_new();
        pango_font_description_set_family(font, textStyle.family.c_str());
        pango_font_description_set_absolute_size(
            font, textStyle.size * PANGO_SCALE);
        pango_font_description_set_weight(
            font, textStyle.weight >= 700 ? PANGO_WEIGHT_BOLD
                                          : PANGO_WEIGHT_NORMAL);
        sharedFontCache.emplace(std::move(key), font);
        return font;
    }

    double textWidth(std::string_view value,
                     const TextStyle &textStyle) const {
        PangoLayout *textLayout = acquireTextLayout();
        pango_layout_set_font_description(textLayout,
                                          fontForStyle(textStyle));
        pango_layout_set_text(textLayout, value.data(),
                              static_cast<int>(value.size()));
        int width = 0;
        int height = 0;
        pango_layout_get_pixel_size(textLayout, &width, &height);
        (void)height;
        return static_cast<double>(width);
    }

    double textWidth(std::string_view value) const {
        // 按完整文本缓存测量结果：同一次组合里布局与分页会反复测量
        // 相同候选，缓存命中时完全跳过 Pango。缓存超限时整体清空，
        // 防止长会话下无限增长（候选串空间有限，通常远达不到上限）。
        const std::string cacheKey(value);
        if (const auto found = sharedWidthCache.find(cacheKey);
            found != sharedWidthCache.end()) {
            return found->second;
        }
        double width = 0.0;
        const auto separator = value.find('.');
        if (separator == std::string_view::npos) {
            width = textWidth(value, style.candidateText);
        } else {
            width = textWidth(value.substr(0, separator + 1),
                              style.candidateNumberText) +
                    textWidth(value.substr(separator + 1),
                              style.candidateText);
        }
        if (sharedWidthCache.size() >= 4096) {
            sharedWidthCache.clear();
        }
        sharedWidthCache.emplace(cacheKey, width);
        return width;
    }

    GDBusConnection *sessionBus = nullptr;

    void updateIndicator(fcitx::InputContext *inputContext) {
        if (indicator == nullptr || instance == nullptr || inputContext == nullptr) {
            return;
        }
        std::string label;
        std::string title;
        const auto actions =
            inputContext->statusArea().actions(fcitx::StatusGroup::InputMethod);
        if (!actions.empty()) {
            label = actions.front()->shortText(inputContext);
            title = actions.front()->longText(inputContext);
        }
        if (label.empty()) {
            const auto inputMethod = instance->inputMethod(inputContext);
            label = std::string(StatusIndicator::labelForInputMethod(inputMethod));
            title = std::string(StatusIndicator::titleForInputMethod(inputMethod));
        }
        bool labelChanged = false;
        bool titleChanged = false;
        if (label != lastIndicatorLabel) {
            g_appIndicator.app_indicator_set_label(indicator, label.c_str(), "");
            lastIndicatorLabel = std::move(label);
            labelChanged = true;
        }
        if (title != lastIndicatorTitle) {
            g_appIndicator.app_indicator_set_title(indicator, title.c_str());
            lastIndicatorTitle = std::move(title);
            titleChanged = true;
        }
        if ((labelChanged || titleChanged) && sessionBus != nullptr) {
            GVariantBuilder changedBuilder;
            g_variant_builder_init(&changedBuilder, G_VARIANT_TYPE("a{sv}"));
            if (labelChanged) {
                g_variant_builder_add(&changedBuilder, "{sv}", "XAyatanaLabel",
                                      g_variant_new_string(lastIndicatorLabel.c_str()));
            }
            if (titleChanged) {
                g_variant_builder_add(&changedBuilder, "{sv}", "Title",
                                      g_variant_new_string(lastIndicatorTitle.c_str()));
            }
            GVariantBuilder invalidatedBuilder;
            g_variant_builder_init(&invalidatedBuilder, G_VARIANT_TYPE("as"));
            g_dbus_connection_emit_signal(
                sessionBus,
                nullptr,
                "/org/ayatana/NotificationItem/modernime_fcitx5",
                "org.freedesktop.DBus.Properties",
                "PropertiesChanged",
                g_variant_new("(sa{sv}as)",
                              "org.kde.StatusNotifierItem",
                              &changedBuilder,
                              &invalidatedBuilder),
                nullptr);
        }
    }
};

namespace {

void toggleInputMethod(GtkMenuItem *, gpointer data) {
    if (auto *instance = static_cast<fcitx::Instance *>(data);
        instance != nullptr) {
        auto *context = instance->lastFocusedInputContext();
        auto *action = instance->userInterfaceManager().lookupAction("modernime-mode");
        if (context && instance->inputMethod(context) == "modernime" && action) {
            action->activate(context);
        } else {
            instance->toggle();
        }
    }
}

void togglePunctuation(GtkMenuItem *, gpointer) {
    const auto *xdgConfigHome = std::getenv("XDG_CONFIG_HOME");
    const auto *xdgDataHome = std::getenv("XDG_DATA_HOME");
    const auto *home = std::getenv("HOME");
    const auto path = core::SettingsPaths::fromEnvironment(
        xdgConfigHome == nullptr ? std::string_view{} : std::string_view(xdgConfigHome),
        xdgDataHome == nullptr ? std::string_view{} : std::string_view(xdgDataHome),
        home == nullptr ? std::string_view{} : std::string_view(home)).settingsFile;
    const auto loaded = core::SettingsStore::load(path);
    if (loaded.isIoError()) {
        return;
    }
    auto updated = loaded.settings;
    updated.punctuationEnabled = !updated.punctuationEnabled;
    core::SettingsStore::saveWithResult(
        path, updated,
        core::SettingsExpectedBaseline::fromLoadResult(loaded),
        &loaded.rawLines);
}

void toggleTraditionalScript(GtkMenuItem *, gpointer data) {
    if (auto *instance = static_cast<fcitx::Instance *>(data);
        instance != nullptr) {
        auto *context = instance->lastFocusedInputContext();
        auto *action = instance->userInterfaceManager().lookupAction("chttrans");
        if (!action) {
            instance->addonManager().addon("chttrans", true);
            action = instance->userInterfaceManager().lookupAction("chttrans");
        }
        if (action && context) {
            action->activate(context);
        }
    }
}

void openSettings(GtkMenuItem *, gpointer data) {
    static const char moduleAnchor = 0;
    const auto *shortcut = static_cast<const fcitx5::SettingsShortcut *>(data);
    fcitx5::openSettingsPage(shortcut->page, &moduleAnchor, shortcut->target);
}

gboolean drawCallback(GtkWidget *, cairo_t *context, gpointer data) {
    static_cast<ModernIMEUserInterface *>(data)->draw(context);
    return FALSE;
}

gboolean buttonPressCallback(GtkWidget *, GdkEventButton *event, gpointer data) {
    if (event->type != GDK_BUTTON_PRESS || event->button != 1) {
        return FALSE;
    }
    auto *ui = static_cast<ModernIMEUserInterface *>(data);
    if (ui != nullptr) {
        return ui->handleButtonPress(event->x, event->y) ? TRUE : FALSE;
    }
    return FALSE;
}

void configureWindow(GtkWidget *window) {
    gtk_window_set_decorated(GTK_WINDOW(window), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(window), FALSE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(window), TRUE);
    gtk_window_set_accept_focus(GTK_WINDOW(window), FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(window), GDK_WINDOW_TYPE_HINT_POPUP_MENU);
    gtk_widget_set_app_paintable(window, TRUE);

    GdkScreen *screen = gtk_widget_get_screen(window);
    if (screen != nullptr && gdk_screen_is_composited(screen)) {
        GdkVisual *visual = gdk_screen_get_rgba_visual(screen);
        if (visual != nullptr) {
            gtk_widget_set_visual(window, visual);
        }
    }
}

core::CandidateItem projectCandidateItem(const fcitx::CandidateWord &candidate,
                                         std::size_t sourceIndex,
                                         fcitx::Instance *instance,
                                         fcitx::InputContext *context) {
    core::CandidateItem item;
    // Output filters (including chttrans) affect only this display projection.
    // CandidateWord and its selection request retain the original identity.
    item.text = outputText(instance, context, candidate.text());
    if (const auto *word =
            dynamic_cast<const fcitx5::FcitxCandidateWord *>(&candidate)) {
        item.annotation = outputText(instance, context,
                                     fcitx::Text(word->annotation()));
        // 易错音内联读音提示（卡qiǎ住）必须随候选词重建回页面
        // （2026-10-25 实机事故：该字段曾在此丢失导致提示不显示）。
        item.readingHint = word->readingHint();
        item.readingHintAfterCharIndex = word->readingHintAfterCharIndex();
    }
    item.sourceIndex = sourceIndex;
    return item;
}

core::CandidatePage pageFromInputPanel(
    fcitx::InputContext *context, fcitx::Instance *instance,
    const std::vector<core::CandidateItem> *allItems = nullptr) {
    const auto &panel = context->inputPanel();
    core::CandidatePage page;
    page.preedit = outputText(instance, context, panel.preedit());
    const auto candidates = panel.candidateList();
    if (candidates == nullptr) {
        return page;
    }
    const int cursor = candidates->cursorIndex();
    page.cursor = cursor >= 0 ? static_cast<std::size_t>(cursor) : 0;
    page.mode = candidates->layoutHint() == fcitx::CandidateLayoutHint::Vertical
                    ? core::CandidatePageMode::Clipboard
                    : core::CandidatePageMode::Pinyin;
    const auto *variableCandidates =
        dynamic_cast<const fcitx5::FcitxCandidateList *>(candidates.get());
    if (variableCandidates != nullptr) {
        page.pageBoundaries = variableCandidates->pageBoundaries();
        page.hasMoreCandidates = variableCandidates->hasMoreCandidates();
    }
    const auto pageBegin = variableCandidates == nullptr
                               ? std::size_t{0}
                               : variableCandidates->pageBegin();
    for (int index = 0; index < candidates->size(); ++index) {
        const auto globalIndex = pageBegin + static_cast<std::size_t>(index);
        page.items.push_back(allItems
            ? (*allItems)[globalIndex]
            : projectCandidateItem(candidates->candidate(index), globalIndex,
                                   instance, context));
    }
    return page;
}

} // namespace

ModernIMEUserInterface::ModernIMEUserInterface(fcitx::Instance *instance)
    : impl_(std::make_unique<Impl>()) {
    impl_->instance = instance;
    impl_->gtkAvailable = gtk_init_check(nullptr, nullptr);
    if (!impl_->gtkAvailable) {
        return;
    }
#ifdef GDK_WINDOWING_WAYLAND
    impl_->wayland = GDK_IS_WAYLAND_DISPLAY(gdk_display_get_default());
#endif
    // A Wayland session may explicitly start GTK through XWayland. Its popup
    // still cannot reliably follow native application cursors across surfaces.
    impl_->wayland = impl_->wayland ||
        g_strcmp0(g_getenv("XDG_SESSION_TYPE"), "wayland") == 0;
    if (impl_->wayland) {
        g_message("ModernIME: using the desktop's native candidate panel on Wayland");
        return;
    }
    impl_->refreshSettingsIfNeeded();
    impl_->sessionBus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
    impl_->window = gtk_window_new(GTK_WINDOW_POPUP);
    configureWindow(impl_->window);
    if (g_appIndicator.init()) {
        impl_->indicator = g_appIndicator.app_indicator_new(
            "modernime-fcitx5", std::string(StatusIndicator::iconName()).c_str(),
            APP_INDICATOR_CATEGORY_APPLICATION_STATUS);
        g_appIndicator.app_indicator_set_title(
            impl_->indicator, std::string(StatusIndicator::title()).c_str());
        g_appIndicator.app_indicator_set_status(
            impl_->indicator, APP_INDICATOR_STATUS_ACTIVE);
        const auto initialLabel =
            std::string(StatusIndicator::labelForInputMethod("modernime"));
        g_appIndicator.app_indicator_set_label(
            impl_->indicator, initialLabel.c_str(), "");
        impl_->lastIndicatorLabel = initialLabel;
        impl_->lastIndicatorTitle = std::string(StatusIndicator::title());

        impl_->indicatorMenu = gtk_menu_new();
        auto *indicatorItem = gtk_menu_item_new_with_label("切换中英文");
        g_signal_connect(indicatorItem, "activate",
                         G_CALLBACK(toggleInputMethod), instance);
        gtk_menu_shell_append(GTK_MENU_SHELL(impl_->indicatorMenu), indicatorItem);

        auto *punctuationItem = gtk_menu_item_new_with_label("切换中文标点");
        g_signal_connect(punctuationItem, "activate",
                         G_CALLBACK(togglePunctuation), nullptr);
        gtk_menu_shell_append(GTK_MENU_SHELL(impl_->indicatorMenu), punctuationItem);

        const auto *chttransInfo =
            instance ? instance->addonManager().addonInfo("chttrans") : nullptr;
        if (instance && (instance->userInterfaceManager().lookupAction("chttrans") ||
                         (chttransInfo != nullptr && chttransInfo->isEnabled()))) {
            auto *scriptItem = gtk_menu_item_new_with_label("切换简繁体");
            g_signal_connect(scriptItem, "activate",
                             G_CALLBACK(toggleTraditionalScript), instance);
            gtk_menu_shell_append(GTK_MENU_SHELL(impl_->indicatorMenu), scriptItem);
        }

        gtk_menu_shell_append(GTK_MENU_SHELL(impl_->indicatorMenu), gtk_separator_menu_item_new());
        for (std::size_t i = 0; i < fcitx5::settingsShortcuts.size(); ++i) {
            const auto &shortcut = fcitx5::settingsShortcuts[i];
            if (i == 4) {
                gtk_menu_shell_append(GTK_MENU_SHELL(impl_->indicatorMenu), gtk_separator_menu_item_new());
            }
            auto *item = gtk_menu_item_new_with_label(shortcut.label);
            g_signal_connect(item, "activate", G_CALLBACK(openSettings),
                             const_cast<fcitx5::SettingsShortcut *>(&shortcut));
            gtk_menu_shell_append(GTK_MENU_SHELL(impl_->indicatorMenu), item);
        }
        gtk_widget_show_all(impl_->indicatorMenu);
        g_appIndicator.app_indicator_set_menu(
            impl_->indicator, GTK_MENU(impl_->indicatorMenu));
    }
    impl_->drawingArea = gtk_drawing_area_new();
    gtk_widget_add_events(impl_->drawingArea,
                          GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK |
                              GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
    gtk_widget_add_events(impl_->window,
                          GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK);
    gtk_container_add(GTK_CONTAINER(impl_->window), impl_->drawingArea);
    g_signal_connect(impl_->drawingArea, "draw", G_CALLBACK(drawCallback), this);
    g_signal_connect(impl_->drawingArea, "button-press-event",
                     G_CALLBACK(buttonPressCallback), this);
    g_signal_connect(
        impl_->drawingArea, "scroll-event",
        G_CALLBACK(+[](GtkWidget *, GdkEventScroll *event, gpointer data) -> gboolean {
            auto *impl = static_cast<Impl *>(data);
            if (impl == nullptr || impl->suspended || event == nullptr) {
                return FALSE;
            }
            const auto frame = impl->paintedFrame;
            const auto list = frame ? frame->currentList() : nullptr;
            auto *pageable = list ? list->toPageable() : nullptr;
            if (!pageable) {
                return FALSE;
            }
            bool prev = false;
            bool next = false;
            if (event->direction == GDK_SCROLL_UP) {
                prev = true;
            } else if (event->direction == GDK_SCROLL_DOWN) {
                next = true;
            } else if (event->direction == GDK_SCROLL_SMOOTH) {
                if (event->delta_y < -0.1) {
                    prev = true;
                } else if (event->delta_y > 0.1) {
                    next = true;
                }
            }
            if (prev) {
                if (!pageable->hasPrev()) {
                    return FALSE;
                }
                pageable->prev();
            } else if (next) {
                if (!pageable->hasNext()) {
                    return FALSE;
                }
                pageable->next();
            } else {
                return FALSE;
            }
            if (auto *ic = frame->context.get(); ic && ic->hasFocus()) {
                ic->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel, true);
            }
            return TRUE;
        }),
        impl_.get());
    gtk_widget_set_size_request(impl_->drawingArea, 1, 1);
    gtk_widget_realize(impl_->window);
    g_signal_connect(impl_->window, "notify::scale-factor",
        G_CALLBACK(+[](GObject *, GParamSpec *, gpointer data) {
            static_cast<ModernIMEUserInterface *>(data)->refreshDisplayScale();
        }), this);
    // 预热 Pango 布局与 Fontconfig 字体库缓存，消除首键测量中文字体的冷启动开销
    impl_->textWidth("你好世界");
    impl_->textWidth("1234567890");
    if (instance != nullptr) {
        for (const auto type : {fcitx::EventType::InputContextFocusOut,
                                fcitx::EventType::InputContextDestroyed}) {
            impl_->contextWatchers.push_back(instance->watchEvent(
                type, fcitx::EventWatcherPhase::PreInputMethod,
                [this](fcitx::Event &event) {
                    auto *ic = static_cast<fcitx::InputContextEvent &>(event).inputContext();
                    if ((impl_->pendingFrame && impl_->pendingFrame->context.get() == ic) ||
                        (impl_->paintedFrame && impl_->paintedFrame->context.get() == ic) ||
                        (impl_->drawnFrame && impl_->drawnFrame->context.get() == ic)) {
                        impl_->invalidateFrame();
                        gtk_widget_hide(impl_->window);
                        impl_->windowAnchor.reset();
                    }
                }));
        }
        impl_->contextWatchers.push_back(instance->watchEvent(
            fcitx::EventType::InputContextCursorRectChanged,
            fcitx::EventWatcherPhase::PostInputMethod,
            [this](fcitx::Event &event) {
                auto *ic = static_cast<fcitx::InputContextEvent &>(event).inputContext();
                if (!impl_->pendingFrame || impl_->pendingFrame->context.get() != ic) {
                    return;
                }
                if (impl_->constrainWidth(ic)) {
                    update(fcitx::UserInterfaceComponent::InputPanel, ic);
                } else {
                    impl_->positionWindow(ic);
                    impl_->pumpPendingGtkEvents();
                }
            }));
        impl_->gtkEventSource = instance->eventLoop().addTimeEvent(
            CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + 30000, 30000,
            [this](fcitx::EventSourceTime *source, uint64_t) {
                int iterations = 16;
                while (iterations-- > 0 && g_main_context_iteration(nullptr, FALSE)) {}
                // 候选窗可见（正在打字）时用 8ms 快泵，及时处理 X 的异步
                // 回包（expose/configure 等）；空闲时退到 50ms 慢泵保底
                // 处理托盘菜单等零星 GTK 事件，避免高频空转。
                const bool typing = impl_->window != nullptr &&
                                    gtk_widget_get_visible(impl_->window);
                source->setNextInterval(typing ? 8000 : 50000);
                source->setEnabled(true);
                return true;
            });
    }
}

ModernIMEUserInterface::~ModernIMEUserInterface() {
    if (impl_->scaleRefreshIdleId != 0) {
        g_source_remove(impl_->scaleRefreshIdleId);
        impl_->scaleRefreshIdleId = 0;
    }
    if (impl_->drawingArea) {
        g_signal_handlers_disconnect_by_data(impl_->drawingArea, this);
        g_signal_handlers_disconnect_by_data(impl_->drawingArea, impl_.get());
    }
    if (impl_->window) {
        g_signal_handlers_disconnect_by_data(impl_->window, this);
    }
    impl_->invalidateFrame();
    impl_->contextWatchers.clear();
    impl_->gtkEventSource.reset();
    if (impl_->sharedTextLayout != nullptr) {
        g_object_unref(impl_->sharedTextLayout);
    }
    for (const auto &[key, font] : impl_->sharedFontCache) {
        (void)key;
        pango_font_description_free(font);
    }
    if (impl_->window != nullptr) {
        gtk_widget_destroy(impl_->window);
    }
    if (impl_->indicatorMenu != nullptr) {
        gtk_widget_destroy(impl_->indicatorMenu);
    }
    if (impl_->indicator != nullptr) {
        g_object_unref(impl_->indicator);
    }
    if (impl_->sessionBus != nullptr) {
        g_object_unref(impl_->sessionBus);
        impl_->sessionBus = nullptr;
    }
}

void ModernIMEUserInterface::draw(cairo_t *context) {
    const auto frame = impl_->pendingFrame;
    if (frame && frame->scale != gtk_widget_get_scale_factor(impl_->window)) {
        if (impl_->scaleRefreshIdleId == 0) {
            impl_->scaleRefreshIdleId = g_idle_add(
                +[](gpointer data) -> gboolean {
                    auto *self = static_cast<ModernIMEUserInterface *>(data);
                    self->impl_->scaleRefreshIdleId = 0;
                    self->refreshDisplayScale();
                    return G_SOURCE_REMOVE;
                },
                this);
        }
        return;
    }
    if (impl_->suspended || !frame || !frame->currentList()) {
        return;
    }
    cairo_save(context);
    cairo_translate(context, -Impl::originX, -Impl::originY);
    CairoRenderSurface surface(context);
    CandidateBarRenderer::render(surface, frame->layout, impl_->style);
    cairo_restore(context);
    if (cairo_status(context) == CAIRO_STATUS_SUCCESS) {
        impl_->finishDraw(frame);
    }
}

void ModernIMEUserInterface::refreshDisplayScale() {
    const auto frame = impl_->pendingFrame;
    impl_->invalidateFrame();
    impl_->windowAnchor.reset();
    impl_->sharedWidthCache.clear();
    if (impl_->sharedTextLayout) {
        pango_layout_context_changed(impl_->sharedTextLayout);
    }
    impl_->metrics.layoutGeneration = ++impl_->layoutGeneration;
    impl_->lastWindowWidth = -1;
    impl_->lastWindowHeight = -1;
    if (frame && frame->currentList()) {
        update(fcitx::UserInterfaceComponent::InputPanel, frame->context.get());
    }
}

void ModernIMEUserInterface::update(fcitx::UserInterfaceComponent component,
                                    fcitx::InputContext *inputContext) {
    if (!available() || inputContext == nullptr) {
        return;
    }
    impl_->refreshSettingsIfNeeded();
    impl_->updateIndicator(inputContext);
    if (component == fcitx::UserInterfaceComponent::InputPanel) {
        auto &panel = inputContext->inputPanel();
        const auto list = panel.candidateList();
        if (list == nullptr || list->empty()) {
            impl_->invalidateFrame();
            gtk_widget_hide(impl_->window);
            impl_->windowAnchor.reset();
            impl_->pumpPendingGtkEvents();
            return;
        }
        impl_->constrainWidth(inputContext);

        const auto mode =
            list->layoutHint() == fcitx::CandidateLayoutHint::Vertical
                ? core::CandidatePageMode::Clipboard
                : core::CandidatePageMode::Pinyin;
        const auto textWidth = candidateTextWidthForMode(
            mode,
            [impl = impl_.get()](std::string_view value) {
                return impl->textWidth(value);
            },
            [impl = impl_.get()](std::string_view value) {
                return impl->textWidth(value, impl->style.clipboardText);
            });
        std::vector<core::CandidateItem> allItems;
        bool projectedAllItems = false;
        if (mode == core::CandidatePageMode::Pinyin) {
            if (auto *variableCandidates =
                    dynamic_cast<fcitx5::FcitxCandidateList *>(list.get());
                variableCandidates != nullptr) {
                const auto *bulk = list->toBulk();
                const auto total = bulk == nullptr ? 0 : bulk->totalSize();
                allItems.reserve(static_cast<std::size_t>(std::max(0, total)));
                for (int index = 0; index < total; ++index) {
                    const auto &cand = bulk->candidateFromAll(index);
                    allItems.push_back(
                        projectCandidateItem(cand, static_cast<std::size_t>(index),
                                             impl_->instance, inputContext));
                }
                projectedAllItems = true;
                variableCandidates->setPageBoundaries(
                    CandidatePagination::partition(allItems, impl_->metrics,
                                                   textWidth));
            }
        }
        // Reuse the exact projection that determined physical page boundaries
        // for measurement, painting and the frame's hit-test authorization.
        const auto page = pageFromInputPanel(inputContext, impl_->instance,
                                             projectedAllItems ? &allItems : nullptr);
        auto frame = std::make_shared<Impl::CandidateFrame>();
        frame->scale = gtk_widget_get_scale_factor(impl_->window);
        frame->instance = impl_->instance;
        frame->layout = CandidateBarLayout::measure(page, impl_->metrics, textWidth);
        frame->context = inputContext->watch();
        frame->list = list;
        frame->bindings.reserve(static_cast<std::size_t>(list->size()));
        for (int index = 0; index < list->size(); ++index) {
            const auto &word = list->candidate(index);
            const auto &item = page.items[static_cast<std::size_t>(index)];
            Impl::CandidateFrame::Binding binding{
                &word, std::nullopt, item.text, item.annotation};
            if (!dynamic_cast<const fcitx5::FcitxCandidateWord *>(&word)) {
                binding.mutableText = word.text().toString();
            }
            frame->bindings.push_back(std::move(binding));
        }
        impl_->pendingFrame = std::move(frame);
        impl_->setWindowSize();
        impl_->positionWindow(inputContext);
        gtk_widget_queue_draw(impl_->drawingArea);
        if (!impl_->suspended) {
            gtk_widget_show_all(impl_->window);
            if (impl_->gtkEventSource) {
                impl_->gtkEventSource->setNextInterval(8000);
                impl_->gtkEventSource->setEnabled(true);
            }
        }
        impl_->pumpPendingGtkEvents();
        return;
    }
    // 光标移动（CursorRect）通知也重新跟随光标定位；
    // 无效光标时保留上次位置。
    impl_->positionWindow(inputContext);
    impl_->pumpPendingGtkEvents();
}

bool ModernIMEUserInterface::available() { return impl_->gtkAvailable && !impl_->wayland; }

void ModernIMEUserInterface::suspend() {
    impl_->suspended = true;
    impl_->invalidateFrame();
    if (impl_->window != nullptr) {
        gtk_widget_hide(impl_->window);
    }
}

void ModernIMEUserInterface::resume() { impl_->suspended = false; }

bool ModernIMEUserInterface::handleButtonPress(double x, double y) {
    if (impl_->suspended) {
        return false;
    }
    impl_->refreshSettingsIfNeeded();
    const auto frame = impl_->paintedFrame;
    if (frame && frame->scale != gtk_widget_get_scale_factor(impl_->window)) {
        refreshDisplayScale();
        return false;
    }
    const auto list = frame ? frame->currentList() : nullptr;
    if (!list) {
        return false;
    }
    const int index = hitTestCandidate(frame->layout, impl_->metrics, x, y);
    if (index >= 0 && index < list->size()) {
        // Keep the list alive through select, but never keep its InputContext
        // alive or fall back to another context after a focus/lifetime change.
        list->candidate(index).select(frame->context.get());
        if (auto *ic = frame->context.get(); ic && ic->hasFocus()) {
            ic->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel, true);
        }
        return true;
    }
    return true;
}


} // namespace modernime::ui

namespace {

class ModernIMEUIAddonFactory final : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance *create(fcitx::AddonManager *manager) override {
        return new modernime::ui::ModernIMEUserInterface(
            manager != nullptr ? manager->instance() : nullptr);
    }
};

} // namespace

FCITX_ADDON_FACTORY(ModernIMEUIAddonFactory)
