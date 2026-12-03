#include "modernime/settings/settings_shell.h"
#include "modernime/settings/settings_window.h"
#include "modernime/settings/settings_widgets.h"
#include "modernime/settings/pages/updates_page.h"
#include "modernime/settings/update_controller.h"
#include "modernime/core/learning_store.h"
#include "modernime/core/clipboard_history.h"
#include "modernime/settings/data_controller.h"
#include <libime/pinyin/pinyindictionary.h>

#include <gtk/gtk.h>
#include <sys/stat.h>

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <thread>
#include <iostream>
#include <unistd.h>

namespace {

void drainEvents() {
    while (g_main_context_iteration(nullptr, FALSE)) {}
}

void dispatchKey(GtkWidget *window, guint keyval, GdkModifierType state) {
    static guint32 lastEventTime = 0;
    assert(GTK_IS_WINDOW(window));
    auto *focus = gtk_window_get_focus(GTK_WINDOW(window));
    assert(focus != nullptr);
    auto *eventWindow = gtk_widget_get_window(window);
    assert(eventWindow != nullptr);
    auto *display = gtk_widget_get_display(window);
    auto *keymap = gdk_keymap_get_for_display(display);
    auto *seat = gdk_display_get_default_seat(display);
    assert(seat != nullptr);
    auto *keyboard = gdk_seat_get_keyboard(seat);
    assert(keyboard != nullptr);
    const auto sendEvent = [&](GdkEventType type, guint eventKeyval,
                               GdkModifierType eventState,
                               bool isModifier) {
        GdkKeymapKey *keys = nullptr;
        gint keyCount = 0;
        assert(gdk_keymap_get_entries_for_keyval(keymap, eventKeyval, &keys,
                                                 &keyCount));
        assert(keys != nullptr && keyCount > 0);
        assert(keys[0].keycode <= G_MAXUINT16);
        assert(keys[0].group >= 0 && keys[0].group <= G_MAXUINT8);
        auto *event = gdk_event_new(type);
        event->key.window = GDK_WINDOW(g_object_ref(eventWindow));
        event->key.send_event = TRUE;
        auto eventTime =
            static_cast<guint32>(g_get_monotonic_time() / 1000);
        if (eventTime <= lastEventTime) {
            eventTime = lastEventTime + 1;
        }
        event->key.time = eventTime;
        lastEventTime = eventTime;
        event->key.state = eventState;
        event->key.keyval = eventKeyval;
        event->key.hardware_keycode = static_cast<guint16>(keys[0].keycode);
        event->key.group = static_cast<guint8>(keys[0].group);
        event->key.is_modifier = isModifier;
        event->key.length = 0;
        event->key.string = nullptr;
        gdk_event_set_device(event, keyboard);
        gdk_event_set_source_device(event, keyboard);
        gtk_main_do_event(event);
        gdk_event_free(event);
        g_free(keys);
    };
    struct ModifierKey final {
        GdkModifierType mask;
        guint keyval;
    };
    constexpr ModifierKey modifierKeys[] = {
        {GDK_SHIFT_MASK, GDK_KEY_Shift_L},
        {GDK_CONTROL_MASK, GDK_KEY_Control_L},
        {GDK_MOD1_MASK, GDK_KEY_Alt_L},
    };
    for (const auto &modifier : modifierKeys) {
        if ((state & modifier.mask) != 0) {
            sendEvent(GDK_KEY_PRESS, modifier.keyval, GdkModifierType{}, true);
        }
    }
    sendEvent(GDK_KEY_PRESS, keyval, state, false);
    sendEvent(GDK_KEY_RELEASE, keyval, state, false);
    for (auto item = std::rbegin(modifierKeys);
         item != std::rend(modifierKeys); ++item) {
        if ((state & item->mask) != 0) {
            sendEvent(GDK_KEY_RELEASE, item->keyval, state, true);
        }
    }
    drainEvents();
}

void traverseFocus(GtkWidget *window, bool reverse) {
    assert(gtk_widget_child_focus(
        window, reverse ? GTK_DIR_TAB_BACKWARD : GTK_DIR_TAB_FORWARD));
    drainEvents();
}

GtkWidget *findTarget(GtkWidget *widget, std::string_view target) {
    const auto *id = static_cast<const char *>(g_object_get_data(
        G_OBJECT(widget), "modernime-settings-target"));
    if (id != nullptr && target == id) {
        return widget;
    }
    if (!GTK_IS_CONTAINER(widget)) {
        return nullptr;
    }
    struct Search { std::string_view target; GtkWidget *result = nullptr; } search{target};
    gtk_container_forall(GTK_CONTAINER(widget), +[](GtkWidget *child, gpointer data) {
        auto &state = *static_cast<Search *>(data);
        if (state.result == nullptr) state.result = findTarget(child, state.target);
    }, &search);
    return search.result;
}

GtkWidget *findAccessibleWidget(GtkWidget *widget, GType type,
                                std::string_view name) {
    if (g_type_is_a(G_OBJECT_TYPE(widget), type)) {
        auto *accessible = gtk_widget_get_accessible(widget);
        const auto *accessibleName = atk_object_get_name(accessible);
        if (accessibleName != nullptr && name == accessibleName) {
            return widget;
        }
    }
    if (GTK_IS_MENU_BUTTON(widget)) {
        auto *menu = gtk_menu_button_get_popover(GTK_MENU_BUTTON(widget));
        if (menu) if (auto *result = findAccessibleWidget(GTK_WIDGET(menu), type, name)) return result;
    }
    if (!GTK_IS_CONTAINER(widget)) {
        return nullptr;
    }
    auto *children = gtk_container_get_children(GTK_CONTAINER(widget));
    GtkWidget *result = nullptr;
    for (auto *item = children; item != nullptr && result == nullptr;
         item = item->next) {
        result = findAccessibleWidget(GTK_WIDGET(item->data), type, name);
    }
    g_list_free(children);
    return result;
}

GtkWidget *findLabelText(GtkWidget *widget, std::string_view text) {
    if (GTK_IS_LABEL(widget)) {
        const auto *value = gtk_label_get_text(GTK_LABEL(widget));
        if (value != nullptr && text == value) {
            return widget;
        }
    }
    if (!GTK_IS_CONTAINER(widget)) {
        return nullptr;
    }
    auto *children = gtk_container_get_children(GTK_CONTAINER(widget));
    GtkWidget *result = nullptr;
    for (auto *item = children; item != nullptr && result == nullptr;
         item = item->next) {
        result = findLabelText(GTK_WIDGET(item->data), text);
    }
    g_list_free(children);
    return result;
}

struct WidgetTypeSearch final {
    GType type;
    GtkWidget *result = nullptr;
};

GtkWidget *findWidgetByType(GtkWidget *widget, GType type);

void findWidgetByTypeChild(GtkWidget *child, gpointer data) {
    auto *search = static_cast<WidgetTypeSearch *>(data);
    if (search->result == nullptr) {
        search->result = findWidgetByType(child, search->type);
    }
}

GtkWidget *findWidgetByType(GtkWidget *widget, GType type) {
    if (g_type_is_a(G_OBJECT_TYPE(widget), type)) {
        return widget;
    }
    if (!GTK_IS_CONTAINER(widget)) {
        return nullptr;
    }
    WidgetTypeSearch search{type};
    gtk_container_forall(GTK_CONTAINER(widget), findWidgetByTypeChild,
                         &search);
    return search.result;
}

template <typename Predicate>
bool waitUntil(Predicate predicate,
               std::chrono::milliseconds timeout = std::chrono::seconds(5)) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        drainEvents();
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    drainEvents();
    return predicate();
}

std::size_t lineCount(const std::filesystem::path &path) {
    std::ifstream input(path);
    std::size_t count = 0;
    std::string line;
    while (std::getline(input, line)) {
        ++count;
    }
    return count;
}

bool hasFocusWithin(GtkWidget *window, GtkWidget *widget) {
    auto *focused = gtk_window_get_focus(GTK_WINDOW(window));
    return focused == widget ||
           (focused != nullptr && gtk_widget_is_ancestor(focused, widget));
}

struct KeyPressObservation final {
    std::size_t count = 0;
    guint keyval = 0;
    GdkModifierType modifiers{};
};

gboolean observeKeyPress(GtkWidget *, GdkEventKey *event, gpointer data) {
    auto *observation = static_cast<KeyPressObservation *>(data);
    ++observation->count;
    observation->keyval = event->keyval;
    observation->modifiers = static_cast<GdkModifierType>(
        event->state & gtk_accelerator_get_default_mod_mask());
    return FALSE;
}

gboolean observeControllerKey(GtkEventControllerKey *, guint keyval, guint,
                              GdkModifierType state, gpointer data) {
    auto *observation = static_cast<KeyPressObservation *>(data);
    ++observation->count;
    observation->keyval = keyval;
    observation->modifiers = static_cast<GdkModifierType>(
        state & gtk_accelerator_get_default_mod_mask());
    return FALSE;
}

struct DictionaryDialogProbe final {
    bool ran = false;
    bool editing = false;
    std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(5);
};

gboolean inspectDictionaryDialog(gpointer data) {
    auto *probe = static_cast<DictionaryDialogProbe *>(data);
    auto *windows = gtk_window_list_toplevels();
    GtkWidget *dialog = nullptr;
    for (auto *item = windows; item != nullptr; item = item->next) {
        auto *candidate = GTK_WIDGET(item->data);
        const auto *title = GTK_IS_WINDOW(candidate)
                                ? gtk_window_get_title(GTK_WINDOW(candidate))
                                : nullptr;
        if (GTK_IS_DIALOG(candidate) && gtk_widget_get_visible(candidate) &&
            gtk_widget_get_mapped(candidate) &&
            title != nullptr && std::string_view(title) ==
                (probe->editing ? "编辑用户词条" : "添加用户词条")) {
            dialog = candidate;
            break;
        }
    }
    g_list_free(windows);
    if (dialog == nullptr) {
        assert(std::chrono::steady_clock::now() < probe->deadline);
        return G_SOURCE_CONTINUE;
    }

    auto *cancel = gtk_dialog_get_widget_for_response(GTK_DIALOG(dialog),
                                                      GTK_RESPONSE_CANCEL);
    auto *save = gtk_dialog_get_widget_for_response(GTK_DIALOG(dialog),
                                                    GTK_RESPONSE_ACCEPT);
    assert(cancel != nullptr && save != nullptr);
    assert(std::string_view(atk_object_get_description(
               gtk_widget_get_accessible(cancel))) ==
           "关闭对话框且不保存词条修改");
    assert(std::string_view(atk_object_get_description(
               gtk_widget_get_accessible(save))) ==
           "校验通过后保存当前词条");

    auto *pinyin = findAccessibleWidget(dialog, GTK_TYPE_ENTRY, "输入键");
    auto *phrase = findAccessibleWidget(dialog, GTK_TYPE_ENTRY, "词条");
    auto *weight =
        findAccessibleWidget(dialog, GTK_TYPE_SPIN_BUTTON, "权重");
    assert(pinyin != nullptr && phrase != nullptr && weight != nullptr);
    auto *advanced = findAccessibleWidget(dialog, GTK_TYPE_EXPANDER, "高级设置");
    auto *automatic = findTarget(dialog, "dictionary-suggest-pinyin");
    assert(advanced != nullptr && automatic != nullptr);
    assert(!gtk_widget_get_mapped(weight));
    if (probe->editing) {
        assert(std::string_view(gtk_entry_get_text(GTK_ENTRY(pinyin))) == "zhongqing");
        assert(gtk_spin_button_get_value(GTK_SPIN_BUTTON(weight)) == 42.125);
        assert(waitUntil([automatic] { return gtk_widget_get_sensitive(automatic); }));
        assert(std::string_view(gtk_entry_get_text(GTK_ENTRY(pinyin))) == "zhongqing");
        gtk_expander_set_expanded(GTK_EXPANDER(advanced), TRUE);
        assert(waitUntil([weight] { return gtk_widget_get_mapped(weight); }));
        // Real dialog content must grow through the shared disclosure, rather
        // than appearing in a single allocation and moving the action buttons.
        auto *reveal = gtk_widget_get_ancestor(weight, GTK_TYPE_REVEALER);
        assert(reveal != nullptr);
        assert(waitUntil([reveal] {
            return gtk_revealer_get_child_revealed(GTK_REVEALER(reveal));
        }));
        gtk_expander_set_expanded(GTK_EXPANDER(advanced), FALSE);
        assert(waitUntil([weight] { return !gtk_widget_get_mapped(weight); }));
        assert(gtk_widget_get_sensitive(save));
        probe->ran = true;
        gtk_dialog_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
        return G_SOURCE_REMOVE;
    }
    assert(gtk_spin_button_get_value(GTK_SPIN_BUTTON(weight)) == 0.0);
    assert(!gtk_widget_get_sensitive(save));
    assert(gtk_window_get_focus(GTK_WINDOW(dialog)) == phrase);
    auto *oldError = findLabelText(dialog, "拼音、词条或权重格式不合法");
    assert(oldError == nullptr || !gtk_widget_get_visible(oldError));
    gtk_entry_set_text(GTK_ENTRY(phrase), "重庆");
    assert(waitUntil([pinyin, save] {
        return std::string_view(gtk_entry_get_text(GTK_ENTRY(pinyin))) == "chong'qing" &&
               gtk_widget_get_sensitive(save);
    }));
    gtk_entry_set_text(GTK_ENTRY(pinyin), "zhong'qing");
    gtk_entry_set_text(GTK_ENTRY(pinyin), "zhong3qing");
    assert(!gtk_widget_get_sensitive(save));
    gtk_entry_set_text(GTK_ENTRY(pinyin), "zhong'qing");
    gtk_entry_set_text(GTK_ENTRY(phrase), "重庆城");
    assert(std::string_view(gtk_entry_get_text(GTK_ENTRY(pinyin))) == "zhong'qing");
    gtk_entry_set_text(GTK_ENTRY(phrase), "重庆");
    gtk_button_clicked(GTK_BUTTON(automatic));
    assert(std::string_view(gtk_entry_get_text(GTK_ENTRY(pinyin))) == "chong'qing");

    // Mapping precedes window activation, especially without a window manager.
    // Dispatch keyboard events only after the modal dialog owns keyboard focus;
    // GtkButton's focus traversal requires an active toplevel.
    gtk_window_present(GTK_WINDOW(dialog));
    gtk_window_set_focus(GTK_WINDOW(dialog), phrase);
    assert(waitUntil([dialog, phrase] {
        return gtk_widget_get_mapped(dialog) &&
               gtk_window_is_active(GTK_WINDOW(dialog)) &&
               gtk_widget_has_focus(phrase);
    }));
    assert(hasFocusWithin(dialog, phrase));
    dispatchKey(dialog, GDK_KEY_Tab, GdkModifierType{});
    assert(hasFocusWithin(dialog, pinyin));
    dispatchKey(dialog, GDK_KEY_Tab, GdkModifierType{});
    assert(hasFocusWithin(dialog, automatic));
    dispatchKey(dialog, GDK_KEY_Tab, GdkModifierType{});
    assert(hasFocusWithin(dialog, advanced));
    dispatchKey(dialog, GDK_KEY_Tab, GdkModifierType{});
    assert(hasFocusWithin(dialog, cancel));
    auto *actionArea = gtk_widget_get_parent(cancel);
    assert(actionArea != nullptr &&
           actionArea == gtk_widget_get_parent(save));
    GList *actionChain = nullptr;
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    assert(gtk_container_get_focus_chain(GTK_CONTAINER(actionArea),
                                         &actionChain));
    G_GNUC_END_IGNORE_DEPRECATIONS
    assert(g_list_length(actionChain) == 2);
    assert(actionChain->data == cancel);
    assert(actionChain->next->data == save);
    g_list_free(actionChain);
    KeyPressObservation cancelKeyEvents;
    KeyPressObservation saveKeyEvents;
    g_signal_connect(cancel, "key-press-event", G_CALLBACK(observeKeyPress),
                     &cancelKeyEvents);
    g_signal_connect(save, "key-press-event", G_CALLBACK(observeKeyPress),
                     &saveKeyEvents);
    dispatchKey(dialog, GDK_KEY_Tab, GdkModifierType{});
    assert(cancelKeyEvents.count == 1);
    assert(hasFocusWithin(dialog, save));
    dispatchKey(dialog, GDK_KEY_ISO_Left_Tab, GDK_SHIFT_MASK);
    assert(saveKeyEvents.count > 0);
    assert(saveKeyEvents.keyval == GDK_KEY_ISO_Left_Tab);
    assert(saveKeyEvents.modifiers == GDK_SHIFT_MASK);
    assert(hasFocusWithin(dialog, cancel));

    probe->ran = true;
    gtk_dialog_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
    return G_SOURCE_REMOVE;
}

struct ConfirmationProbe final {
    bool ran = false;
    std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(5);
};

gboolean confirmVisibleMessageDialog(gpointer data) {
    auto *probe = static_cast<ConfirmationProbe *>(data);
    auto *windows = gtk_window_list_toplevels();
    GtkWidget *dialog = nullptr;
    for (auto *item = windows; item != nullptr; item = item->next) {
        auto *candidate = GTK_WIDGET(item->data);
        if (GTK_IS_MESSAGE_DIALOG(candidate) &&
            gtk_widget_get_visible(candidate) &&
            gtk_widget_get_mapped(candidate)) {
            dialog = candidate;
            break;
        }
    }
    g_list_free(windows);
    if (dialog == nullptr) {
        assert(std::chrono::steady_clock::now() < probe->deadline);
        return G_SOURCE_CONTINUE;
    }
    probe->ran = true;
    gtk_dialog_response(GTK_DIALOG(dialog), GTK_RESPONSE_YES);
    return G_SOURCE_REMOVE;
}

struct CloseApplicationProbe final {
    modernime::core::SettingsPaths paths;
    std::unique_ptr<modernime::settings::SettingsShell> shell;
    GtkApplication *application = nullptr;
    guint watchdog = 0;
    bool activated = false;
    bool watchdogFired = false;
};

gboolean closeSettingsWindow(gpointer data) {
    auto *probe = static_cast<CloseApplicationProbe *>(data);
    gtk_window_close(GTK_WINDOW(probe->shell->window()));
    return G_SOURCE_REMOVE;
}

gboolean closeApplicationWatchdog(gpointer data) {
    auto *probe = static_cast<CloseApplicationProbe *>(data);
    probe->watchdogFired = true;
    g_application_quit(G_APPLICATION(probe->application));
    return G_SOURCE_REMOVE;
}

void activateCloseApplication(GtkApplication *application, gpointer data) {
    auto *probe = static_cast<CloseApplicationProbe *>(data);
    probe->application = application;
    probe->activated = true;
    probe->shell = std::make_unique<modernime::settings::SettingsShell>(
        application, probe->paths);
    probe->shell->present();
    g_idle_add(closeSettingsWindow, probe);
    probe->watchdog = g_timeout_add(1500, closeApplicationWatchdog, probe);
}

} // namespace

int main(int argc, char **argv) {
    if (!gtk_init_check(&argc, &argv)) {
        return 77;
    }

    const auto root = std::filesystem::temp_directory_path() /
                      ("modernime-settings-shell-gtk-" +
                       std::to_string(static_cast<long long>(getpid())));
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root / "bin", error);
    assert(!error);
    const auto fcitxLog = root / "fcitx5.log";
    const auto activationState = root / "activated";
    const auto remote = root / "bin/fcitx5-remote";
    const auto fcitx = root / "bin/fcitx5";
    {
        std::ofstream script(remote);
        script << "#!/bin/sh\n"
                  "case \"$1\" in\n"
                  "  -n) printf 'modernime\\n';;\n"
                  "  -m) printf 'modernime\\n';;\n"
                  "  -s) touch \"" << activationState.string() << "\";;\n"
                  "  -o) :;;\n"
                  "  *) if test -f \"" << activationState.string()
               << "\"; then printf '2\\n'; else printf '1\\n'; fi;;\n"
                  "esac\n";
    }
    {
        std::ofstream script(fcitx);
        script << "#!/bin/sh\n"
                  "printf 'attempt\\n' >> \""
               << fcitxLog.string()
               << "\"\n"
                  "sleep 0.35\n"
                  "exit 0\n";
    }
    std::filesystem::permissions(
        remote, std::filesystem::perms::owner_all,
        std::filesystem::perm_options::replace, error);
    assert(!error);
    std::filesystem::permissions(
        fcitx, std::filesystem::perms::owner_all,
        std::filesystem::perm_options::replace, error);
    assert(!error);
    const auto *oldPath = std::getenv("PATH");
    const auto path = (root / "bin").string() + ":" +
                      (oldPath == nullptr ? "" : oldPath);
    assert(g_setenv("PATH", path.c_str(), TRUE));
    // Upgrade-copy focus requires an identified installation channel.
    std::ofstream(root / "install-channel.txt") << "channel=deb\n";
    assert(g_setenv("MODERNIME_INSTALL_CHANNEL_FILE",
                    (root / "install-channel.txt").c_str(), TRUE));
    {
        libime::PinyinDictionary dictionary;
        dictionary.addWord(0, "chong'qing", "重庆");
        dictionary.save(0, (root / "pronunciation.dict").c_str(), libime::PinyinDictFormat::Binary);
    }
    assert(g_setenv("MODERNIME_PINYIN_DICT", (root / "pronunciation.dict").c_str(), TRUE));

    auto *application = gtk_application_new(
        nullptr, static_cast<GApplicationFlags>(G_APPLICATION_NON_UNIQUE));
    GError *registerError = nullptr;
    assert(g_application_register(G_APPLICATION(application), nullptr,
                                  &registerError));
    assert(registerError == nullptr);

    modernime::core::SettingsPaths paths{
        root / "config/settings.conf", root / "data/user.dict",
        root / "data/learning.db", root / "data/clipboard.history",
        root / "config/runtime.state"};
    const std::string longClipboardText = std::string(8192, 'x') + "\n完整结尾";
    {
        modernime::core::ClipboardHistory clipboardHistory;
        clipboardHistory.observe(longClipboardText);
        assert(clipboardHistory.save(paths.clipboardHistory));
    }
    {
        modernime::core::LearningStore learning(paths.learningStore);
        assert(learning.open());
        assert(learning.recordSelection("你好", "nihao", {}, {}, 1000));
        learning.close();
    }
    {
        modernime::settings::SettingsShell shell(application, paths);
        auto *window = shell.window();
        assert(window != nullptr && !gtk_widget_get_mapped(window));
        int width = 0;
        int height = 0;
        gtk_window_get_default_size(GTK_WINDOW(window), &width, &height);
        assert(width == 980 && height == 720);
        gtk_window_resize(GTK_WINDOW(window), 720, 520);
        shell.present();
        drainEvents();
        assert(gtk_widget_get_mapped(window));
        gtk_window_get_size(GTK_WINDOW(window), &width, &height);
        assert(width == 720 && height == 520);


        auto *search =
            findAccessibleWidget(window, GTK_TYPE_SEARCH_ENTRY, "搜索设置");
        assert(search != nullptr);
        assert(!gtk_widget_has_focus(search));
        assert(findAccessibleWidget(window, GTK_TYPE_BUTTON, "保存设置") == nullptr);

        // Fresh users see the 3-step onboarding card and can skip it persistently.
        auto *onboardingCard = findTarget(window, "overview-onboarding");
        auto *onboardingSkip = findTarget(window, "overview-onboarding-skip");
        assert(onboardingCard && onboardingSkip && gtk_widget_get_visible(onboardingCard));
        gtk_button_clicked(GTK_BUTTON(onboardingSkip));
        assert(waitUntil([&] {
            return !gtk_widget_get_visible(onboardingCard) &&
                   std::filesystem::exists(paths.settingsFile) &&
                   modernime::core::SettingsStore::load(paths.settingsFile).settings.onboardingCompleted;
        }));

        // The overview activates an already loaded method without restarting it.
        GtkWidget *activate = nullptr;
        assert(waitUntil([&] {
            activate = findTarget(window, "overview-setup-action");
            return activate && gtk_widget_get_mapped(activate) && gtk_widget_get_sensitive(activate);
        }));
        gtk_button_clicked(GTK_BUTTON(activate));
        assert(waitUntil([&] {
            return std::filesystem::exists(activationState) &&
                   findLabelText(window, "ModernIME 正在运行") != nullptr;
        }));
        assert(!std::filesystem::exists(fcitxLog));
        assert(findTarget(window, "overview-sandbox") != nullptr);
        assert(findAccessibleWidget(window, GTK_TYPE_ENTRY, "试输入") == nullptr);
        auto *refreshOverview = findAccessibleWidget(window, GTK_TYPE_BUTTON, "重新检查输入状态");
        assert(refreshOverview != nullptr);
        std::filesystem::remove(activationState);
        gtk_button_clicked(GTK_BUTTON(refreshOverview));
        assert(waitUntil([window] {
            return findLabelText(window, "ModernIME 未在当前应用激活") != nullptr;
        }));
        gtk_button_clicked(GTK_BUTTON(activate));
        assert(waitUntil([&] {
            return std::filesystem::exists(activationState) &&
                   findLabelText(window, "ModernIME 正在运行") != nullptr;
        }));
        assert(findTarget(window, "overview-sandbox") != nullptr);

        // Selected navigation text remains readable on its solid plate on focus and hover.
        shell.show(modernime::settings::SettingsPageId::Overview);
        auto *overviewNav = findAccessibleWidget(window, GTK_TYPE_BUTTON, "工作台");
        assert(overviewNav != nullptr);
        gtk_widget_grab_focus(overviewNav);
        assert(waitUntil([overviewNav] { return gtk_widget_has_focus(overviewNav); }));
        auto *navLabel = findWidgetByType(overviewNav, GTK_TYPE_LABEL);
        assert(navLabel != nullptr);
        const auto checkNavColor = [navLabel] {
            GdkRGBA color{};
            gtk_style_context_get_color(gtk_widget_get_style_context(navLabel),
                                        gtk_widget_get_state_flags(navLabel), &color);
            GdkRGBA expected{};
            assert(gtk_style_context_lookup_color(gtk_widget_get_style_context(navLabel),
                                                   "modernime_sidebar_selected_fg", &expected));
            assert(std::abs(color.red - expected.red) < 0.01);
            assert(std::abs(color.green - expected.green) < 0.01);
            assert(std::abs(color.blue - expected.blue) < 0.01);
        };
        // Let CSS transitions settle before checking the focused descendant.
        std::this_thread::sleep_for(std::chrono::milliseconds(180));
        drainEvents();
        checkNavColor();
        gtk_widget_set_state_flags(overviewNav, GTK_STATE_FLAG_PRELIGHT, FALSE);
        drainEvents();
        checkNavColor();
        gtk_widget_unset_state_flags(overviewNav, GTK_STATE_FLAG_PRELIGHT);

        shell.show(modernime::settings::SettingsPageId::Input);
        drainEvents();
        auto *initialInput = findTarget(window, "input-enabled");
        assert(initialInput && gtk_widget_get_mapped(initialInput));
        auto *initialRuntime = findTarget(window, "diagnostics-refresh");
        shell.show(modernime::settings::SettingsPageId::Updates);
        drainEvents();
        assert(gtk_widget_get_mapped(findTarget(window, "updates-check")));
        shell.show(modernime::settings::SettingsPageId::Diagnostics);
        drainEvents();
        assert(initialRuntime && gtk_widget_get_mapped(initialRuntime));
        assert(!gtk_widget_get_mapped(findTarget(window, "updates-check")));
        shell.show(modernime::settings::SettingsPageId::Learning);
        drainEvents();
        shell.show(modernime::settings::SettingsPageId::Dictionary);
        drainEvents();
        assert(gtk_widget_get_mapped(findTarget(window, "dictionary-search")));
        shell.show(modernime::settings::SettingsPageId::Input,
                   "input-enabled");
        drainEvents();
        auto *inputEnabled = findTarget(window, "input-enabled");
        auto *defaultMode = findTarget(window, "default-mode");
        auto *more = findTarget(window, "maintenance-more");
        auto *inputCategories = findAccessibleWidget(window, GTK_TYPE_STACK_SWITCHER, "输入习惯分类");
        assert(more && inputCategories);
        assert(inputEnabled != nullptr);
        if (!waitUntil([inputEnabled] {
                return gtk_widget_has_focus(inputEnabled);
            })) {
            drainEvents();
            return 77;
        }
        // Every searchable candidate setting must be a visible, usable control.
        shell.show(modernime::settings::SettingsPageId::Candidates);
        drainEvents();
        auto *candidateFont = findTarget(window, "candidate-font-size");
        assert(candidateFont != nullptr && GTK_IS_SPIN_BUTTON(candidateFont));
        shell.show(modernime::settings::SettingsPageId::Candidates,
                   "candidate-font-size");
        assert(gtk_widget_get_mapped(candidateFont));
        assert(waitUntil([window, candidateFont] {
            return hasFocusWithin(window, candidateFont);
        }));
        for (const auto target : {"arrow-navigation", "page-navigation"}) {
            auto *control = findTarget(window, target);
            assert(control != nullptr && GTK_IS_SWITCH(control));
            shell.show(modernime::settings::SettingsPageId::Candidates, target);
            assert(gtk_widget_get_mapped(control));
            assert(waitUntil([window, control] {
                return hasFocusWithin(window, control);
            }));
        }

        shell.show(modernime::settings::SettingsPageId::Candidates, "number-selection");
        drainEvents();
        for (const auto target : {"english-definition", "arrow-navigation", "page-navigation"}) {
            traverseFocus(window, false);
            assert(hasFocusWithin(window, findTarget(window, target)));
        }

        auto *pageSize = findTarget(window, "candidate-page-size");
        auto *preview = findTarget(window, "candidate-preview");
        auto *numbers = findTarget(window, "number-selection");
        auto *definitionHelp = findAccessibleWidget(
            window, GTK_TYPE_EVENT_BOX, "显示英文释义说明");
        assert(definitionHelp == nullptr);
        assert(findLabelText(window, "中文状态下，常用中文与用户明确选择优先") == nullptr);
        assert(pageSize != nullptr && GTK_IS_MENU_BUTTON(pageSize));
        assert(preview != nullptr && GTK_IS_DRAWING_AREA(preview));
        auto *example = findTarget(window, "candidate-preview-example");
        auto *roseTile = findTarget(window, "candidate-theme-rose");
        auto *syncTheme = findTarget(window, "sync-candidate-theme");
        assert(example != nullptr && roseTile != nullptr && syncTheme != nullptr);
        const int originalSize = modernime::settings::settingsChoiceActive(pageSize);
        const int originalFont = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(candidateFont));
        const bool originalNumbers = gtk_switch_get_active(GTK_SWITCH(numbers));
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(candidateFont), 20);
        modernime::settings::setSettingsChoiceActive(pageSize, 6);
        modernime::settings::setSettingsChoiceActive(example, 0);
        drainEvents();
        assert(waitUntil([preview] {
            return gtk_widget_get_mapped(preview) && gtk_widget_get_allocated_width(preview) > 1;
        }));
        const int singleWidth = gtk_widget_get_allocated_width(preview);
        assert(singleWidth < 614);
        gtk_window_resize(GTK_WINDOW(window), 980, 720);
        assert(waitUntil([preview] {
            return gtk_widget_get_allocated_width(preview) >= 614;
        }));
        assert(gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(candidateFont)) == 20);
        assert(modernime::settings::settingsChoiceActive(pageSize) == 6);
        gtk_window_resize(GTK_WINDOW(window), 720, 520);
        assert(waitUntil([preview, singleWidth] {
            return gtk_widget_get_allocated_width(preview) == singleWidth;
        }));
        modernime::settings::setSettingsChoiceActive(example, 1);
        drainEvents();
        assert(gtk_widget_get_allocated_width(preview) == singleWidth);
        const auto *description = atk_object_get_description(gtk_widget_get_accessible(preview));
        assert(description != nullptr && std::string_view(description).find("7.逆号") != std::string_view::npos);
        assert(std::string_view(description).find("8.") == std::string_view::npos);
        modernime::settings::setSettingsChoiceActive(pageSize, 0);
        modernime::settings::setSettingsChoiceActive(pageSize, 6);
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(candidateFont), 28);
        gtk_switch_set_active(GTK_SWITCH(numbers), FALSE);
        // Number selection changes keyboard behavior, not the real bar's labels.
        modernime::settings::setSettingsChoiceActive(pageSize, originalSize);
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(candidateFont), originalFont);
        gtk_switch_set_active(GTK_SWITCH(numbers), originalNumbers);

        // Select through the swatch grid and sync toggle, then restore.
        gtk_button_clicked(GTK_BUTTON(roseTile));
        assert(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(roseTile)));
        gtk_switch_set_active(GTK_SWITCH(syncTheme), TRUE);
        assert(waitUntil([&] {
            const auto loaded = modernime::core::SettingsStore::load(paths.settingsFile);
            return loaded.isSuccess() && loaded.settings.syncCandidateTheme;
        }));
        gtk_switch_set_active(GTK_SWITCH(syncTheme), FALSE);
        assert(waitUntil([&] {
            const auto loaded = modernime::core::SettingsStore::load(paths.settingsFile);
            return loaded.isSuccess() && !loaded.settings.syncCandidateTheme;
        }));

        // Select through the actual popover, not only its programmatic value API.
        modernime::settings::setSettingsChoiceActive(example, 1);
        auto *choicePopover = GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(example)));
        gtk_widget_grab_focus(example);
        drainEvents();
        gtk_button_clicked(GTK_BUTTON(example));
        assert(waitUntil([choicePopover] { return gtk_widget_get_mapped(choicePopover); }));
        auto *singleCharacter = findAccessibleWidget(choicePopover, GTK_TYPE_MODEL_BUTTON, "日常单字");
        assert(singleCharacter != nullptr);
        gtk_button_clicked(GTK_BUTTON(singleCharacter));
        assert(modernime::settings::settingsChoiceActive(example) == 0);
        assert(waitUntil([choicePopover] { return !gtk_widget_get_mapped(choicePopover); }));
        modernime::settings::setSettingsChoiceActive(example, 1);

        // Details stay collapsed until opened; search must reveal hidden targets.
        shell.show(modernime::settings::SettingsPageId::Updates);
        drainEvents();
        auto *versionDetails = findTarget(window, "updates-version-details");
        auto *releaseDetails = findTarget(window, "updates-release-details");
        auto *upgradeDetails = findTarget(window, "updates-upgrade-details");
        assert(GTK_IS_TOGGLE_BUTTON(versionDetails) && GTK_IS_TOGGLE_BUTTON(releaseDetails) &&
               GTK_IS_TOGGLE_BUTTON(upgradeDetails));
        assert(!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(versionDetails)));
        assert(!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(releaseDetails)));
        assert(!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(upgradeDetails)));
        auto *updateStatus = findTarget(window, "updates-status");
        auto *sourceJump = findTarget(window, "updates-source-jump");
        assert(updateStatus != nullptr && gtk_widget_get_mapped(updateStatus));
        assert(sourceJump != nullptr);
        // Verify visible content growth rather than internal mapping flags.
        auto *versionRow = gtk_widget_get_parent(versionDetails);
        const int collapsedHeight = gtk_widget_get_allocated_height(versionRow);
        gtk_button_clicked(GTK_BUTTON(versionDetails));
        assert(waitUntil([versionDetails, versionRow, collapsedHeight] {
            return gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(versionDetails)) &&
                   gtk_widget_get_allocated_height(versionRow) > collapsedHeight;
        }));
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(versionDetails), FALSE);
        shell.show(modernime::settings::SettingsPageId::Updates, "updates-source");
        assert(waitUntil([window, sourceJump] { return hasFocusWithin(window, sourceJump); }));
        shell.show(modernime::settings::SettingsPageId::Updates, "updates-copy-command");
        auto *copyUpgrade = findTarget(window, "updates-copy-command");
        assert(waitUntil([window, copyUpgrade] { return hasFocusWithin(window, copyUpgrade); }));

        // Return to the original focus route before input-page traversal checks.
        shell.show(modernime::settings::SettingsPageId::Input, "input-enabled");
        drainEvents();
        assert(defaultMode != nullptr && inputCategories != nullptr);
        traverseFocus(window, true);
        assert(hasFocusWithin(window, inputCategories));
        traverseFocus(window, false);
        assert(gtk_widget_has_focus(inputEnabled));
        traverseFocus(window, false);
        assert(hasFocusWithin(window, defaultMode));

        auto *shiftPreset = findTarget(window, "toggle-key-shift");
        auto *toggleKey = findTarget(window, "toggle-key");
        assert(shiftPreset == nullptr && toggleKey != nullptr);
        shell.show(modernime::settings::SettingsPageId::Input, "toggle-key");
        assert(gtk_widget_get_mapped(toggleKey));
        gtk_button_clicked(GTK_BUTTON(toggleKey));
        gtk_widget_grab_focus(toggleKey);
        dispatchKey(window, GDK_KEY_Shift_L, GdkModifierType{});
        assert(std::string_view(gtk_button_get_label(GTK_BUTTON(toggleKey))) == "Shift");
        assert(!gtk_style_context_has_class(gtk_widget_get_style_context(toggleKey), "error"));
        assert(waitUntil([&] {
            return modernime::core::SettingsStore::load(paths.settingsFile).settings.toggleKey == "Shift_L";
        }));
        shell.show(modernime::settings::SettingsPageId::Input, "toggle-key");
        assert(std::string_view(gtk_button_get_label(GTK_BUTTON(toggleKey))) == "Shift");
        // Restore the default combination through the real recording control.
        gtk_button_clicked(GTK_BUTTON(toggleKey));
        gtk_widget_grab_focus(toggleKey);
        dispatchKey(window, GDK_KEY_space, GdkModifierType(GDK_CONTROL_MASK | GDK_SHIFT_MASK));
        assert(std::string_view(gtk_button_get_label(GTK_BUTTON(toggleKey))) == "Ctrl+Shift+Space");
        assert(waitUntil([&] {
            return modernime::core::SettingsStore::load(paths.settingsFile).settings.toggleKey == "Ctrl+Shift+Space";
        }));

        const bool initialInputEnabled = gtk_switch_get_active(GTK_SWITCH(inputEnabled));
        gtk_switch_set_active(GTK_SWITCH(inputEnabled), FALSE);
        shell.show(modernime::settings::SettingsPageId::Input,
                   "default-mode");
        drainEvents();
        auto *defaultModeFallback = gtk_widget_get_parent(defaultMode);
        assert(defaultModeFallback != nullptr);
        assert(gtk_widget_has_focus(defaultModeFallback));
        assert(gtk_widget_get_can_focus(defaultModeFallback));
        assert(gtk_style_context_has_class(
            gtk_widget_get_style_context(defaultModeFallback),
            std::string(modernime::settings::kSettingsFocusFallbackClass)
                .c_str()));
        traverseFocus(window, false);
        assert(!gtk_widget_get_can_focus(defaultModeFallback));
        assert(!gtk_style_context_has_class(
            gtk_widget_get_style_context(defaultModeFallback),
            std::string(modernime::settings::kSettingsFocusFallbackClass)
                .c_str()));
        gtk_switch_set_active(GTK_SWITCH(inputEnabled),
                                     initialInputEnabled);

        // Disabling the default-mode control can clear the window's focus;
        // explicitly restore it before sending synthetic keyboard events.
        gtk_widget_grab_focus(inputEnabled);
        assert(waitUntil([inputEnabled] {
            return gtk_widget_has_focus(inputEnabled);
        }));
        dispatchKey(window, GDK_KEY_f, GDK_CONTROL_MASK);
        assert(gtk_widget_has_focus(search));
        gtk_entry_set_text(GTK_ENTRY(search), "a");
        auto *popover = findTarget(window, "settings-search-popover");
        assert(popover != nullptr);
        assert(waitUntil(
            [popover] { return gtk_widget_get_visible(popover); }));
        assert(gtk_widget_has_focus(search));
        gtk_entry_set_text(GTK_ENTRY(search), "不存在设置xyz");
        assert(waitUntil([popover] {
            auto *empty = findLabelText(popover, "未找到匹配的设置");
            return empty != nullptr && gtk_widget_get_mapped(empty);
        }));
        assert(gtk_widget_has_focus(search));
        gtk_editable_set_position(GTK_EDITABLE(search), -1);
        dispatchKey(window, GDK_KEY_x, GdkModifierType{});
        assert(std::string_view(gtk_entry_get_text(GTK_ENTRY(search))) == "不存在设置xyzx");
        assert(gtk_widget_has_focus(search));
        dispatchKey(window, GDK_KEY_Escape, GdkModifierType{});
        assert(waitUntil([popover] { return !gtk_widget_get_visible(popover); }));
        gtk_entry_set_text(GTK_ENTRY(search), " \t ");
        assert(waitUntil([popover] {
            return !gtk_widget_get_visible(popover) &&
                findLabelText(popover, "未找到匹配的设置") == nullptr;
        }));
        gtk_entry_set_text(GTK_ENTRY(search), "a");
        assert(waitUntil([popover] {
            return gtk_widget_get_visible(popover) &&
                findLabelText(popover, "未找到匹配的设置") == nullptr;
        }));
        dispatchKey(window, GDK_KEY_Tab, GdkModifierType{});
        assert(gtk_widget_is_ancestor(gtk_window_get_focus(GTK_WINDOW(window)), popover));
        dispatchKey(window, GDK_KEY_f, GDK_CONTROL_MASK);
        dispatchKey(window, GDK_KEY_Down, GdkModifierType{});
        assert(gtk_widget_is_ancestor(gtk_window_get_focus(GTK_WINDOW(window)), popover));
        gtk_widget_grab_focus(inputEnabled);
        assert(waitUntil([popover] { return !gtk_widget_get_visible(popover); }));
        dispatchKey(window, GDK_KEY_f, GDK_CONTROL_MASK);
        gtk_entry_set_text(GTK_ENTRY(search), "候选");
        assert(waitUntil([popover] { return gtk_widget_get_visible(popover); }));
        KeyPressObservation escapeObservation;
        auto *escapeController = gtk_event_controller_key_new(window);
        gtk_event_controller_set_propagation_phase(escapeController,
                                                   GTK_PHASE_CAPTURE);
        g_signal_connect(escapeController, "key-pressed",
                         G_CALLBACK(observeControllerKey), &escapeObservation);
        dispatchKey(window, GDK_KEY_Escape, GDK_CONTROL_MASK);
        assert(escapeObservation.count > 0);
        assert(escapeObservation.keyval == GDK_KEY_Escape);
        assert(escapeObservation.modifiers == GDK_CONTROL_MASK);
        assert(gtk_widget_get_visible(popover));
        g_object_unref(escapeController);
        gtk_entry_set_text(GTK_ENTRY(search), "");
        assert(waitUntil([popover] {
            return !gtk_widget_get_visible(popover) &&
                   !gtk_widget_get_mapped(popover);
        }));
        gtk_entry_set_text(GTK_ENTRY(search), "a");
        assert(waitUntil(
            [popover] { return gtk_widget_get_visible(popover); }));
        escapeObservation = {};
        escapeController = gtk_event_controller_key_new(window);
        gtk_event_controller_set_propagation_phase(escapeController,
                                                   GTK_PHASE_CAPTURE);
        g_signal_connect(escapeController, "key-pressed",
                         G_CALLBACK(observeControllerKey), &escapeObservation);
        dispatchKey(window, GDK_KEY_Escape, GDK_MOD1_MASK);
        assert(escapeObservation.count > 0);
        assert(escapeObservation.keyval == GDK_KEY_Escape);
        assert(escapeObservation.modifiers == GDK_MOD1_MASK);
        assert(gtk_widget_get_visible(popover));
        g_object_unref(escapeController);
        dispatchKey(window, GDK_KEY_Escape, GdkModifierType{});
        assert(waitUntil(
            [popover] {
                return !gtk_widget_get_visible(popover) &&
                       !gtk_widget_get_mapped(popover);
            }));

        // A queued GtkSearchEntry search-changed must not reopen a dismissed
        // popup. Observe the real delayed signal, not an assumed sleep interval.
        // Reduced-motion desktops close immediately, exposing this ordering
        // instead of masking it behind the longer popdown animation.
        auto *gtkSettings = gtk_widget_get_settings(window);
        gboolean animationsEnabled = TRUE;
        g_object_get(gtkSettings, "gtk-enable-animations", &animationsEnabled, nullptr);
        g_object_set(gtkSettings, "gtk-enable-animations", FALSE, nullptr);
        int delayedSearchChanges = 0;
        const auto changedObserver = g_signal_connect(
            search, "search-changed", G_CALLBACK(+[](GtkSearchEntry *, gpointer data) {
                ++*static_cast<int *>(data);
            }), &delayedSearchChanges);
        gtk_entry_set_text(GTK_ENTRY(search), "候选");
        assert(waitUntil([&] { return delayedSearchChanges == 1; }));
        gtk_entry_set_text(GTK_ENTRY(search), "学习");
        dispatchKey(window, GDK_KEY_Escape, GdkModifierType{});
        assert(waitUntil([&] { return delayedSearchChanges == 2; }));
        const bool stayedClosedAfterEscape = waitUntil(
            [popover] { return !gtk_widget_get_visible(popover); });
        gtk_entry_set_text(GTK_ENTRY(search), "候选");
        assert(waitUntil([&] { return delayedSearchChanges == 3; }));
        gtk_entry_set_text(GTK_ENTRY(search), "拼音");
        gtk_widget_grab_focus(inputEnabled);
        assert(waitUntil([&] { return delayedSearchChanges == 4; }));
        const bool stayedClosedAfterFocus = waitUntil(
            [popover] { return !gtk_widget_get_visible(popover); });
        g_signal_handler_disconnect(search, changedObserver);
        g_object_set(gtkSettings, "gtk-enable-animations", animationsEnabled, nullptr);
        std::cerr << "Search dismissal: Escape=" << stayedClosedAfterEscape
                  << ", focus=" << stayedClosedAfterFocus << '\n';
        assert(stayedClosedAfterEscape && stayedClosedAfterFocus);
        dispatchKey(window, GDK_KEY_f, GDK_CONTROL_MASK);

        gtk_entry_set_text(GTK_ENTRY(search), "刷新状态");
        assert(waitUntil(
            [popover] { return gtk_widget_get_visible(popover); }));
        auto *refreshSearchResult = findAccessibleWidget(
            popover, GTK_TYPE_BUTTON, "刷新状态");
        assert(refreshSearchResult != nullptr);
        gtk_button_clicked(GTK_BUTTON(refreshSearchResult));
        auto *searchedRefresh = findTarget(window, "diagnostics-refresh");
        assert(searchedRefresh != nullptr);
        assert(waitUntil([searchedRefresh] {
            return gtk_widget_get_sensitive(searchedRefresh) &&
                   gtk_widget_has_focus(searchedRefresh);
        }));

        shell.show(modernime::settings::SettingsPageId::Input,
                   "input-enabled");
        drainEvents();

        gtk_switch_set_active(GTK_SWITCH(inputEnabled),
                                     !initialInputEnabled);
        assert(waitUntil([&] {
            return std::filesystem::exists(paths.settingsFile) &&
                   modernime::core::SettingsStore::load(paths.settingsFile).settings.inputEnabled ==
                       !initialInputEnabled;
        }));
        gtk_widget_grab_focus(inputEnabled);
        assert(gtk_widget_has_focus(inputEnabled));

        shell.show(modernime::settings::SettingsPageId::Diagnostics);
        auto *raceReload = findTarget(window, "diagnostics-reload");
        assert(raceReload != nullptr);
        assert(waitUntil(
            [raceReload] { return gtk_widget_get_sensitive(raceReload); }));
        gtk_button_clicked(GTK_BUTTON(raceReload));
        assert(!gtk_widget_get_sensitive(raceReload));
        shell.show(modernime::settings::SettingsPageId::Input,
                   "input-enabled");
        gtk_switch_set_active(GTK_SWITCH(inputEnabled),
                                     initialInputEnabled);
        assert(waitUntil([&] {
            return modernime::core::SettingsStore::load(paths.settingsFile).settings.inputEnabled ==
                   initialInputEnabled;
        }));
        assert(waitUntil(
            [raceReload] { return gtk_widget_get_sensitive(raceReload); }));

        // Maintenance menu: restore defaults + toast undo + reopen onboarding.
        auto *moreButton = findTarget(window, "maintenance-more");
        assert(moreButton != nullptr && GTK_IS_MENU_BUTTON(moreButton));
        auto *morePopover = GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(moreButton)));
        assert(morePopover != nullptr);
        auto *restoreDefaults = findAccessibleWidget(morePopover, GTK_TYPE_MODEL_BUTTON, "恢复默认设置");
        auto *reopenGuide = findAccessibleWidget(morePopover, GTK_TYPE_MODEL_BUTTON, "重新打开新手引导");
        assert(restoreDefaults != nullptr && reopenGuide != nullptr);
        gtk_button_clicked(GTK_BUTTON(moreButton));
        assert(waitUntil([morePopover] { return gtk_widget_get_mapped(morePopover); }));
        ConfirmationProbe defaultsConfirm;
        g_timeout_add(10, confirmVisibleMessageDialog, &defaultsConfirm);
        gtk_button_clicked(GTK_BUTTON(restoreDefaults));
        assert(defaultsConfirm.ran);
        assert(waitUntil([&] {
            return findLabelText(window, "已恢复默认设置") != nullptr &&
                   !modernime::core::SettingsStore::load(paths.settingsFile).settings.onboardingCompleted;
        }));
        auto *toastAction = findTarget(window, "settings-toast-action");
        assert(toastAction != nullptr && gtk_widget_get_visible(toastAction));
        gtk_button_clicked(GTK_BUTTON(toastAction));
        assert(waitUntil([&] {
            return findLabelText(window, "已撤销恢复默认") != nullptr &&
                   modernime::core::SettingsStore::load(paths.settingsFile).settings.onboardingCompleted;
        }));
        gtk_button_clicked(GTK_BUTTON(moreButton));
        assert(waitUntil([morePopover] { return gtk_widget_get_mapped(morePopover); }));
        gtk_button_clicked(GTK_BUTTON(reopenGuide));
        assert(waitUntil([&] {
            return gtk_widget_get_visible(findTarget(window, "overview-onboarding"));
        }));
        gtk_button_clicked(GTK_BUTTON(findTarget(window, "overview-onboarding-skip")));
        assert(waitUntil([&] {
            return !gtk_widget_get_visible(findTarget(window, "overview-onboarding")) &&
                   modernime::core::SettingsStore::load(paths.settingsFile).settings.onboardingCompleted;
        }));

        shell.show(modernime::settings::SettingsPageId::Dictionary);
        drainEvents();
        auto *add = findTarget(window, "dictionary-add");
        assert(add != nullptr);
        assert(waitUntil([add] { return gtk_widget_get_sensitive(add); }));
        DictionaryDialogProbe dialogProbe;
        g_timeout_add(10, inspectDictionaryDialog, &dialogProbe);
        gtk_button_clicked(GTK_BUTTON(add));
        assert(dialogProbe.ran);
        assert(waitUntil([&] {
            const auto added = modernime::settings::DataController::loadDictionary(paths.userDictionary);
            return added.size() == 1 && added.front().phrase == "重庆" &&
                   added.front().pinyin == "chongqing" && added.front().weight == 0.0F;
        }));
        assert(modernime::settings::DataController::saveDictionary(
            paths.userDictionary, {{"zhongqing", "重庆", 42.125F}}));
        shell.show(modernime::settings::SettingsPageId::Dictionary);
        auto *dictionaryView = findAccessibleWidget(window, GTK_TYPE_TREE_VIEW, "个人词典词条列表");
        assert(dictionaryView != nullptr);
        assert(waitUntil([dictionaryView] {
            // Reload may replace the view's model; a borrowed pointer must not
            // outlive the event-loop iteration that supplied it.
            auto *dictModel = gtk_tree_view_get_model(GTK_TREE_VIEW(dictionaryView));
            GtkTreeIter iter;
            if (!gtk_tree_model_get_iter_first(dictModel, &iter)) {
                return false;
            }
            gchar *py = nullptr;
            gtk_tree_model_get(dictModel, &iter, 0, &py, -1);
            const bool match = py != nullptr && std::string_view(py) == "zhongqing";
            g_free(py);
            return match;
        }));
        auto *firstWord = gtk_tree_path_new_from_indices(0, -1);
        gtk_tree_view_set_cursor(GTK_TREE_VIEW(dictionaryView), firstWord, nullptr, FALSE);
        gtk_tree_path_free(firstWord);
        auto *edit = findAccessibleWidget(window, GTK_TYPE_BUTTON, "编辑");
        assert(waitUntil([edit] { return edit != nullptr && gtk_widget_get_sensitive(edit); }));
        DictionaryDialogProbe editProbe;
        editProbe.editing = true;
        g_timeout_add(10, inspectDictionaryDialog, &editProbe);
        gtk_button_clicked(GTK_BUTTON(edit));
        assert(editProbe.ran);
        assert(waitUntil([&] {
            const auto edited = modernime::settings::DataController::loadDictionary(paths.userDictionary);
            return edited.size() == 1 && edited.front().pinyin == "zhongqing" && edited.front().weight == 42.125F;
        }));

        shell.show(modernime::settings::SettingsPageId::Learning);
        auto *clearLearning = findTarget(window, "learning-clear");
        assert(clearLearning != nullptr &&
               gtk_widget_get_sensitive(clearLearning));
        ConfirmationProbe confirmation;
        g_timeout_add(10, confirmVisibleMessageDialog, &confirmation);
        gtk_button_clicked(GTK_BUTTON(clearLearning));
        assert(confirmation.ran);
        assert(!gtk_widget_get_sensitive(clearLearning));

        shell.show(modernime::settings::SettingsPageId::Diagnostics);
        auto *refresh = findTarget(window, "diagnostics-refresh");
        auto *reload = findTarget(window, "diagnostics-reload");
        assert(refresh != nullptr && reload != nullptr);
        assert(waitUntil([reload] { return gtk_widget_get_sensitive(reload); }));
        auto *diagnosticsPage = findAccessibleWidget(
            window, GTK_TYPE_BOX, "维护");
        auto *serviceStatus = findLabelText(diagnosticsPage, "正在运行");
        assert(serviceStatus != nullptr);
        assert(std::string_view(atk_object_get_name(
                   gtk_widget_get_accessible(serviceStatus))) == "正在运行");
        for (std::size_t attempt = 2; attempt <= 3; ++attempt) {
            gtk_button_clicked(GTK_BUTTON(reload));
            assert(!gtk_widget_get_sensitive(refresh));
            assert(!gtk_widget_get_sensitive(reload));
            assert(waitUntil(
                [reload] { return gtk_widget_get_sensitive(reload); }));
            assert(lineCount(fcitxLog) == attempt);
        }

        // Full clipboard text is loaded on demand into a bounded reading area.
        shell.show(modernime::settings::SettingsPageId::Clipboard);
        auto *historyList = findTarget(window, "clipboard-history");
        assert(historyList != nullptr);
        assert(waitUntil([historyList] {
            return gtk_list_box_get_row_at_index(GTK_LIST_BOX(historyList), 0) != nullptr;
        }));
        auto *firstHistoryRow = GTK_WIDGET(gtk_list_box_get_row_at_index(
            GTK_LIST_BOX(historyList), 0));
        assert(firstHistoryRow != nullptr);
        assert(findWidgetByType(firstHistoryRow, GTK_TYPE_TEXT_VIEW) == nullptr);
        auto *expandHistory = findAccessibleWidget(firstHistoryRow, GTK_TYPE_BUTTON, "展开");
        assert(expandHistory != nullptr);
        gtk_button_clicked(GTK_BUTTON(expandHistory));
        drainEvents();
        auto *historyReader = findWidgetByType(firstHistoryRow, GTK_TYPE_TEXT_VIEW);
        assert(historyReader != nullptr);
        assert(waitUntil([historyReader] { return gtk_widget_get_mapped(historyReader); }));
        auto *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(historyReader));
        GtkTextIter begin, end;
        gtk_text_buffer_get_bounds(buffer, &begin, &end);
        auto *fullText = gtk_text_buffer_get_text(buffer, &begin, &end, FALSE);
        assert(longClipboardText == fullText);
        g_free(fullText);
        assert(!gtk_text_view_get_editable(GTK_TEXT_VIEW(historyReader)));
        auto *readingScroll = gtk_widget_get_ancestor(historyReader, GTK_TYPE_SCROLLED_WINDOW);
        assert(readingScroll != nullptr);
        assert(gtk_widget_get_allocated_height(readingScroll) <= 220);
        gtk_button_clicked(GTK_BUTTON(expandHistory));
        drainEvents();
        assert(waitUntil([historyReader] { return !gtk_widget_get_mapped(historyReader); }));
        assert(gtk_list_box_row_get_index(gtk_list_box_get_selected_row(
                   GTK_LIST_BOX(historyList))) == 0);

        // AR16 regression: full 30 entries (kMaxEntries) with ~900KB entry, batch rendering & async refresh
        {
            modernime::core::ClipboardHistory fullHistory;
            const std::string hugeEntry = std::string(900 * 1024, 'a') + "\n巨大历史";
            fullHistory.observe(hugeEntry);
            for (int i = 1; i < 30; ++i) {
                fullHistory.observe("条目 " + std::to_string(i));
            }
            assert(fullHistory.entries().size() == 30);
            assert(fullHistory.save(paths.clipboardHistory));

            auto *refreshBtn = findAccessibleWidget(window, GTK_TYPE_BUTTON, "刷新历史");
            assert(refreshBtn != nullptr);
            gtk_button_clicked(GTK_BUTTON(refreshBtn));

            // Wait until the 30th item is rendered in the list box via idle batching
            assert(waitUntil([historyList] {
                return gtk_list_box_get_row_at_index(GTK_LIST_BOX(historyList), 29) != nullptr;
            }));

            // Verify row 0 is auto-selected
            assert(gtk_list_box_row_get_index(gtk_list_box_get_selected_row(
                       GTK_LIST_BOX(historyList))) == 0);

            // Verify action buttons are enabled
            auto *copyBtn = findAccessibleWidget(window, GTK_TYPE_BUTTON, "复制选中");
            auto *deleteBtn = findAccessibleWidget(window, GTK_TYPE_BUTTON, "删除选中");
            auto *clearBtn = findAccessibleWidget(window, GTK_TYPE_BUTTON, "清空历史");
            assert(copyBtn != nullptr && gtk_widget_get_sensitive(copyBtn));
            assert(deleteBtn != nullptr && gtk_widget_get_sensitive(deleteBtn));
            assert(clearBtn != nullptr && gtk_widget_get_sensitive(clearBtn));

            // Expand the huge entry (row 29) on demand
            auto *hugeRow = GTK_WIDGET(gtk_list_box_get_row_at_index(GTK_LIST_BOX(historyList), 29));
            assert(hugeRow != nullptr);
            auto *expandHuge = findAccessibleWidget(hugeRow, GTK_TYPE_BUTTON, "展开");
            assert(expandHuge != nullptr);
            gtk_button_clicked(GTK_BUTTON(expandHuge));
            drainEvents();
            auto *hugeReader = findWidgetByType(hugeRow, GTK_TYPE_TEXT_VIEW);
            assert(hugeReader != nullptr);
            assert(waitUntil([hugeReader] { return gtk_widget_get_mapped(hugeReader); }));
            auto *hugeBuf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(hugeReader));
            GtkTextIter hStart, hEnd;
            gtk_text_buffer_get_bounds(hugeBuf, &hStart, &hEnd);
            auto *hugeReadText = gtk_text_buffer_get_text(hugeBuf, &hStart, &hEnd, FALSE);
            assert(hugeEntry == hugeReadText);
            g_free(hugeReadText);
            gtk_button_clicked(GTK_BUTTON(expandHuge));
            drainEvents();
            assert(waitUntil([hugeReader] { return !gtk_widget_get_mapped(hugeReader); }));
        }
    }

    // Real GTK UpdatesPage / SettingsShell Lifecycle During Active Package Operation (R2)
    {
        using namespace modernime::settings;
        UpdateController::resetPackageOperationStateForTesting();

        const auto pkgRoot = root / "pkg_lifecycle";
        std::filesystem::create_directories(pkgRoot / "bin");
        const auto spawnCountFile = pkgRoot / "spawn_count.txt";
        const auto barrierStart = pkgRoot / "barrier_start.txt";
        const auto barrierRelease = pkgRoot / "barrier_release.txt";
        std::filesystem::remove(spawnCountFile);
        std::filesystem::remove(barrierStart);
        std::filesystem::remove(barrierRelease);

        // Setup fake pkexec and apt-get with bounded watchdog loop (max 5s)
        {
            std::ofstream pk(pkgRoot / "bin/pkexec");
            pk << "#!/bin/sh\n"
               << "printf 'spawn\\n' >> \"" << spawnCountFile.string() << "\"\n"
               << "touch \"" << barrierStart.string() << "\"\n"
               << "count=0\n"
               << "while [ ! -f \"" << barrierRelease.string() << "\" ]; do\n"
               << "  sleep 0.05\n"
               << "  count=$((count + 1))\n"
               << "  if [ $count -gt 100 ]; then\n"
               << "    break\n"
               << "  fi\n"
               << "done\n"
               << "exit 0\n";
            pk.close();
            chmod((pkgRoot / "bin/pkexec").c_str(), 0755);

            std::ofstream apt(pkgRoot / "bin/apt-get");
            apt << "#!/bin/sh\nexit 0\n";
            apt.close();
            chmod((pkgRoot / "bin/apt-get").c_str(), 0755);
        }

        const auto mockLock = pkgRoot / "mock.lock";
        UpdateStatus aptStatus;
        aptStatus.manager = PackageManagerKind::Apt;
        Environment pkgEnv{
            {"PATH", (pkgRoot / "bin").string()},
            {"MODERNIME_PACKAGE_MANAGER_LOCK_FILE", mockLock.string()}
        };

        std::thread worker([&]() {
            const auto res = UpdateController::refreshPackageCache(aptStatus, pkgEnv);
            if (!res.success) {
                std::cerr << "settings_shell_gtk_test: worker refreshPackageCache failed:\n"
                          << "  res.message: " << res.message << "\n"
                          << "  isPackageManagerLocked: " << UpdateController::isPackageManagerLocked(pkgEnv) << "\n";
            }
            assert(res.success);
        });

        // Wait with a bounded timeout (max 3s) for fake pkexec to reach barrier
        for (int i = 0; i < 300 && !std::filesystem::exists(barrierStart); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        assert(std::filesystem::exists(barrierStart));

        // Package operation is now active and in Running phase
        assert(UpdateController::hasActivePackageOperation());
        assert(UpdateController::currentPackageOperationPhase() == PackageOperationPhase::Running);
        const auto activeOpId = UpdateController::currentPackageOperationId();
        assert(activeOpId.has_value() && *activeOpId > 0);

        // 1. Create real UpdatesPage widget under GTK
        {
            auto updatesPage = std::make_unique<UpdatesPage>(
                pkgEnv, [](std::string) {});
            assert(updatesPage->widget() != nullptr);
            assert(GTK_IS_WIDGET(updatesPage->widget()));
            drainEvents();

            // Active operation is preserved while page is active
            assert(UpdateController::hasActivePackageOperation());
            assert(UpdateController::currentPackageOperationId() == activeOpId);

            // Destroy UpdatesPage: simulates closing/destroying page
            updatesPage.reset();
            drainEvents();
        }

        // Operation MUST NOT be released by page destruction!
        assert(UpdateController::hasActivePackageOperation());
        assert(UpdateController::currentPackageOperationId() == activeOpId);
        assert(UpdateController::currentPackageOperationPhase() == PackageOperationPhase::Running);

        // 2. Re-create real UpdatesPage: simulates reopening page
        {
            auto updatesPage2 = std::make_unique<UpdatesPage>(
                pkgEnv, [](std::string) {});
            assert(updatesPage2->widget() != nullptr);
            drainEvents();

            // Operation ID and slot remain identical
            assert(UpdateController::hasActivePackageOperation());
            assert(UpdateController::currentPackageOperationId() == activeOpId);
        }

        // 3. Create SettingsShell, navigate to Updates page, then destroy shell
        {
            modernime::settings::SettingsShell shell2(application, paths);
            shell2.present();
            drainEvents();
            shell2.show(modernime::settings::SettingsPageId::Updates);
            drainEvents();
            assert(UpdateController::hasActivePackageOperation());
            assert(UpdateController::currentPackageOperationId() == activeOpId);

            shell2.show(modernime::settings::SettingsPageId::Overview);
            drainEvents();
            assert(UpdateController::hasActivePackageOperation());
            assert(UpdateController::currentPackageOperationId() == activeOpId);
        }
        drainEvents();

        // After SettingsShell destruction, operation slot and ID are STILL preserved!
        assert(UpdateController::hasActivePackageOperation());
        assert(UpdateController::currentPackageOperationId() == activeOpId);
        assert(UpdateController::currentPackageOperationPhase() == PackageOperationPhase::Running);

        // 4. Concurrent package operations MUST be rejected while active
        const auto dupRefresh = UpdateController::refreshPackageCache(aptStatus, pkgEnv);
        assert(!dupRefresh.success);
        assert(dupRefresh.message.find("未完成的系统包管理器事务正在运行") != std::string::npos);

        const auto dupUpgrade = UpdateController::runSystemUpgrade(aptStatus, pkgEnv);
        assert(!dupUpgrade.success);
        assert(dupUpgrade.message.find("未完成的系统包管理器事务正在运行") != std::string::npos);

        // Check spawn count: MUST remain exactly 1
        {
            std::ifstream spawnIn(spawnCountFile);
            int spawnCount = 0;
            std::string line;
            while (std::getline(spawnIn, line)) {
                if (!line.empty()) ++spawnCount;
            }
            assert(spawnCount == 1);
        }

        // 5. Release barrier and allow operation to finish normally
        {
            std::ofstream rel(barrierRelease);
            rel << "release\n";
            rel.close();
        }
        worker.join();

        // Must now be back to Idle
        assert(!UpdateController::hasActivePackageOperation());
        assert(UpdateController::currentPackageOperationPhase() == PackageOperationPhase::Idle);

        // Final spawn count check: STILL exactly 1
        {
            std::ifstream spawnIn(spawnCountFile);
            int spawnCount = 0;
            std::string line;
            while (std::getline(spawnIn, line)) {
                if (!line.empty()) ++spawnCount;
            }
            assert(spawnCount == 1);
        }
    }

    // T18: SettingsWindow Unified Page Navigation, Candidates/Overview routing,
    // wrappers delegation, and diagnostic error presentation.
    {
        modernime::settings::SettingsWindow window(application, paths);
        auto *winWidget = window.window();
        assert(winWidget != nullptr && !gtk_widget_get_mapped(winWidget));
        window.present();
        drainEvents();
        assert(gtk_widget_get_mapped(winWidget));

        auto *stack = findWidgetByType(winWidget, GTK_TYPE_STACK);
        assert(stack != nullptr);

        // 1. Universal show() entry across all 8 pages
        const struct PageCheck {
            modernime::settings::SettingsPageId id;
            const char *expectedName;
        } kAllPages[] = {
            {modernime::settings::SettingsPageId::Overview, "overview"},
            {modernime::settings::SettingsPageId::Input, "input"},
            {modernime::settings::SettingsPageId::Candidates, "candidates"},
            {modernime::settings::SettingsPageId::Dictionary, "dictionary"},
            {modernime::settings::SettingsPageId::Clipboard, "clipboard"},
            {modernime::settings::SettingsPageId::Learning, "dictionary"},
            {modernime::settings::SettingsPageId::Updates, "diagnostics"},
            {modernime::settings::SettingsPageId::Diagnostics, "diagnostics"},
        };

        for (const auto &p : kAllPages) {
            window.show(p.id);
            drainEvents();
            assert(std::string_view(gtk_stack_get_visible_child_name(GTK_STACK(stack))) == p.expectedName);
        }

        // 2. Specific fix: showCandidatePage() MUST route to Candidates (not Input)
        window.showBasicPage();
        drainEvents();
        assert(std::string_view(gtk_stack_get_visible_child_name(GTK_STACK(stack))) == "input");

        window.showCandidatePage();
        drainEvents();
        assert(std::string_view(gtk_stack_get_visible_child_name(GTK_STACK(stack))) == "candidates");

        window.showOverviewPage();
        drainEvents();
        assert(std::string_view(gtk_stack_get_visible_child_name(GTK_STACK(stack))) == "overview");

        window.showClipboardPage();
        drainEvents();
        assert(std::string_view(gtk_stack_get_visible_child_name(GTK_STACK(stack))) == "clipboard");

        window.showLearningPage();
        drainEvents();
        assert(std::string_view(gtk_stack_get_visible_child_name(GTK_STACK(stack))) == "dictionary");

        window.showDictionaryPage();
        drainEvents();
        assert(std::string_view(gtk_stack_get_visible_child_name(GTK_STACK(stack))) == "dictionary");

        window.showStatusPage();
        drainEvents();
        assert(std::string_view(gtk_stack_get_visible_child_name(GTK_STACK(stack))) == "diagnostics");

        window.showUpdatesPage();
        drainEvents();
        assert(std::string_view(gtk_stack_get_visible_child_name(GTK_STACK(stack))) == "diagnostics");

        // 3. Sub-target navigation via show(page, target)
        window.show(modernime::settings::SettingsPageId::Candidates, "candidate-font-size");
        drainEvents();
        auto *fontSpin = findTarget(winWidget, "candidate-font-size");
        assert(fontSpin != nullptr);
        assert(waitUntil([winWidget, fontSpin] {
            return hasFocusWithin(winWidget, fontSpin);
        }));

        window.show(modernime::settings::SettingsPageId::Input, "input-enabled");
        drainEvents();
        auto *inputToggle = findTarget(winWidget, "input-enabled");
        assert(inputToggle != nullptr);
        assert(waitUntil([winWidget, inputToggle] {
            return hasFocusWithin(winWidget, inputToggle);
        }));

        // 4. Diagnostic error presentation does not switch visible page to invalid child
        window.show(modernime::settings::SettingsPageId::Candidates);
        drainEvents();
        assert(std::string_view(gtk_stack_get_visible_child_name(GTK_STACK(stack))) == "candidates");
        window.presentError("Unknown settings page: bogus_page");
        drainEvents();
        assert(std::string_view(gtk_stack_get_visible_child_name(GTK_STACK(stack))) == "candidates");
        const std::string longError = "下载未完成：\nusage: update-helper.py download\n" + std::string(600, 'x');
        window.presentError(longError);
        drainEvents();
        auto *toastText = findTarget(winWidget, "settings-toast-text");
        assert(GTK_IS_LABEL(toastText));
        assert(gtk_widget_get_visible(toastText));
        assert(gtk_label_get_single_line_mode(GTK_LABEL(toastText)));
        assert(std::string_view(gtk_label_get_text(GTK_LABEL(toastText))).find('\n') == std::string_view::npos);
        assert(!std::string_view(gtk_label_get_text(GTK_LABEL(toastText))).empty());
        window.presentError("");
        assert(waitUntil([toastText] {
            return !gtk_widget_is_visible(toastText);
        }));
    }

    CloseApplicationProbe closeProbe;
    closeProbe.paths = paths;
    g_signal_connect(application, "activate",
                     G_CALLBACK(activateCloseApplication), &closeProbe);
    assert(g_application_run(G_APPLICATION(application), 0, nullptr) == 0);
    assert(closeProbe.activated);
    if (!closeProbe.watchdogFired) {
        g_source_remove(closeProbe.watchdog);
    }
    assert(!closeProbe.watchdogFired);
    closeProbe.shell.reset();
    g_object_unref(application);
    std::filesystem::remove_all(root, error);
    return 0;
}
