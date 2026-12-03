#include "modernime/settings/settings_widgets.h"

#include <gtk/gtk.h>

#include <cassert>
#include <chrono>
#include <string>
#include <string_view>
#include <thread>

namespace {

void drainEvents() {
    while (gtk_events_pending()) {
        gtk_main_iteration();
    }
}

template <typename Predicate>
bool waitUntil(Predicate predicate) {
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::seconds(5);
    do {
        drainEvents();
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    } while (std::chrono::steady_clock::now() < deadline);
    return false;
}

void dispatchTab(GtkWidget *window, bool reverse) {
    assert(gtk_widget_child_focus(
        window, reverse ? GTK_DIR_TAB_BACKWARD : GTK_DIR_TAB_FORWARD));
    drainEvents();
}

void assertFocusChainsUseDirectChildren(GtkWidget *widget) {
    if (!GTK_IS_CONTAINER(widget)) {
        return;
    }
    GList *chain = nullptr;
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    const bool hasChain =
        gtk_container_get_focus_chain(GTK_CONTAINER(widget), &chain);
    G_GNUC_END_IGNORE_DEPRECATIONS
    if (hasChain) {
        for (auto *item = chain; item != nullptr; item = item->next) {
            assert(gtk_widget_get_parent(GTK_WIDGET(item->data)) == widget);
        }
    }
    g_list_free(chain);

    auto *children = gtk_container_get_children(GTK_CONTAINER(widget));
    for (auto *item = children; item != nullptr; item = item->next) {
        assertFocusChainsUseDirectChildren(GTK_WIDGET(item->data));
    }
    g_list_free(children);
}

} // namespace

int main(int argc, char **argv) {
    if (!gtk_init_check(&argc, &argv)) {
        return 77;
    }

    using namespace modernime::settings;

    auto *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    auto *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    auto *target = gtk_entry_new();
    auto *fallback = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    auto *next = gtk_button_new_with_label("下一个控件");
    setAccessibleWidgetText(next, "下一个控件", "将焦点移动到下一个控件");
    auto *nextAccessible = gtk_widget_get_accessible(next);
    assert(std::string_view(atk_object_get_name(nextAccessible)) ==
           "下一个控件");
    assert(std::string_view(atk_object_get_description(nextAccessible)) ==
           "将焦点移动到下一个控件");
    gtk_container_add(GTK_CONTAINER(window), box);
    gtk_box_pack_start(GTK_BOX(box), target, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), fallback, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), next, FALSE, FALSE, 0);
    gtk_widget_show_all(window);
    gtk_window_present(GTK_WINDOW(window));
    drainEvents();
    gtk_widget_grab_focus(next);
    if (!waitUntil([next] { return gtk_widget_has_focus(next); })) {
        gtk_widget_destroy(window);
        drainEvents();
        return 77;
    }

    gtk_widget_set_sensitive(target, FALSE);
    assert(!gtk_widget_get_can_focus(fallback));
    assert(focusWidgetOrFallback(target, fallback));
    assert(gtk_widget_has_focus(fallback));
    assert(gtk_widget_get_can_focus(fallback));
    assert(gtk_style_context_has_class(
        gtk_widget_get_style_context(fallback),
        std::string(kSettingsFocusFallbackClass).c_str()));

    gtk_widget_grab_focus(next);
    drainEvents();
    assert(gtk_widget_has_focus(next));
    assert(!gtk_widget_get_can_focus(fallback));
    assert(!gtk_style_context_has_class(
        gtk_widget_get_style_context(fallback),
        std::string(kSettingsFocusFallbackClass).c_str()));

    gtk_widget_set_sensitive(target, TRUE);
    assert(focusWidgetOrFallback(target, fallback));
    assert(gtk_widget_has_focus(target));
    assert(!gtk_widget_get_can_focus(fallback));

    gtk_widget_grab_focus(next);
    auto *unattachedTarget = gtk_entry_new();
    gtk_widget_show(unattachedTarget);
    assert(gtk_widget_get_visible(unattachedTarget));
    assert(gtk_widget_is_sensitive(unattachedTarget));
    assert(gtk_widget_get_can_focus(unattachedTarget));
    assert(!gtk_widget_get_mapped(unattachedTarget));
    assert(focusWidgetOrFallback(unattachedTarget, fallback));
    assert(gtk_widget_has_focus(fallback));
    assert(gtk_widget_get_can_focus(fallback));

    g_object_ref_sink(unattachedTarget);
    gtk_widget_destroy(unattachedTarget);
    g_object_unref(unattachedTarget);

    gtk_widget_destroy(window);

    auto *nestedWindow = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    auto *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    auto *firstGroup = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    auto *secondGroup = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    auto *first = gtk_entry_new();
    auto *second = gtk_button_new_with_label("第二项");
    auto *more = gtk_button_new_with_label("更多");
    auto *third = gtk_button_new_with_label("第三项");
    gtk_container_add(GTK_CONTAINER(nestedWindow), root);
    gtk_box_pack_start(GTK_BOX(root), firstGroup, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), more, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), secondGroup, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(firstGroup), first, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(firstGroup), second, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(secondGroup), third, FALSE, FALSE, 0);
    setSettingsFocusChain(root, {first, second, more, third});
    gtk_widget_show_all(nestedWindow);
    gtk_window_present(GTK_WINDOW(nestedWindow));
    drainEvents();

    assertFocusChainsUseDirectChildren(root);
    gtk_widget_grab_focus(first);
    // The window manager grants activation asynchronously after present().
    assert(waitUntil([first] { return gtk_widget_has_focus(first); }));
    assert(gtk_widget_has_focus(first));
    dispatchTab(nestedWindow, false);
    assert(gtk_widget_has_focus(second));
    dispatchTab(nestedWindow, false);
    assert(gtk_widget_has_focus(more));
    dispatchTab(nestedWindow, false);
    assert(gtk_widget_has_focus(third));
    dispatchTab(nestedWindow, true);
    assert(gtk_widget_has_focus(more));

    gtk_widget_destroy(nestedWindow);

    auto *dialog = gtk_message_dialog_new(
        nullptr, GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING, GTK_BUTTONS_YES_NO,
        "继续操作吗？");
    setDialogResponseAccessibility(GTK_DIALOG(dialog), GTK_RESPONSE_YES,
                                   "继续", "确认并执行当前操作");
    setDialogResponseAccessibility(GTK_DIALOG(dialog), GTK_RESPONSE_NO,
                                   "取消", "关闭对话框且不执行操作");
    const auto assertResponseAccessibility = [dialog](
                                                 int response,
                                                 std::string_view name,
                                                 std::string_view description) {
        auto *button = gtk_dialog_get_widget_for_response(GTK_DIALOG(dialog),
                                                          response);
        assert(button != nullptr);
        auto *accessible = gtk_widget_get_accessible(button);
        assert(std::string_view(atk_object_get_name(accessible)) == name);
        assert(std::string_view(atk_object_get_description(accessible)) ==
               description);
    };
    assertResponseAccessibility(GTK_RESPONSE_YES, "继续",
                                "确认并执行当前操作");
    assertResponseAccessibility(GTK_RESPONSE_NO, "取消",
                                "关闭对话框且不执行操作");
    installSettingsStyles();
    g_object_set(gtk_settings_get_default(), "gtk-enable-animations", FALSE, nullptr);
    gtk_widget_show_all(dialog);
    gtk_window_present(GTK_WINDOW(dialog));
    auto *response = gtk_dialog_get_widget_for_response(GTK_DIALOG(dialog), GTK_RESPONSE_NO);
    gtk_widget_grab_focus(response);
    assert(waitUntil([&] { return gtk_widget_has_focus(response); }));
    const auto outlineWidth = [&] {
        drainEvents();
        int width = 0;
        gtk_style_context_get(gtk_widget_get_style_context(response),
                              gtk_widget_get_state_flags(response),
                              "outline-width", &width, nullptr);
        return width;
    };
    // Mouse interaction retains the logical focus without a persistent ring.
    // Returning to keyboard navigation must reveal that same focus immediately.
    gtk_window_set_focus_visible(GTK_WINDOW(dialog), FALSE);
    assert(outlineWidth() == 0 && gtk_widget_has_focus(response));
    gtk_window_set_focus_visible(GTK_WINDOW(dialog), TRUE);
    assert(outlineWidth() >= 2 && gtk_widget_has_focus(response));
    gtk_window_set_focus_visible(GTK_WINDOW(dialog), FALSE);
    assert(outlineWidth() == 0 && gtk_widget_has_focus(response));
    gtk_widget_destroy(dialog);

    auto *chooser = gtk_file_chooser_dialog_new(
        "选择文件", nullptr, GTK_FILE_CHOOSER_ACTION_OPEN, "取消",
        GTK_RESPONSE_CANCEL, "打开", GTK_RESPONSE_ACCEPT, nullptr);
    setDialogResponseAccessibility(GTK_DIALOG(chooser), GTK_RESPONSE_CANCEL,
                                   "取消", "关闭文件选择器且不选择文件");
    setDialogResponseAccessibility(GTK_DIALOG(chooser), GTK_RESPONSE_ACCEPT,
                                   "打开", "打开当前选中的文件");
    auto *chooserCancel = gtk_dialog_get_widget_for_response(
        GTK_DIALOG(chooser), GTK_RESPONSE_CANCEL);
    auto *chooserAccept = gtk_dialog_get_widget_for_response(
        GTK_DIALOG(chooser), GTK_RESPONSE_ACCEPT);
    assert(chooserCancel != nullptr && chooserAccept != nullptr);
    assert(std::string_view(atk_object_get_description(
               gtk_widget_get_accessible(chooserCancel))) ==
           "关闭文件选择器且不选择文件");
    assert(std::string_view(atk_object_get_description(
               gtk_widget_get_accessible(chooserAccept))) ==
           "打开当前选中的文件");
    gtk_widget_destroy(chooser);

    // Tab switcher focus sync + clearing keyboard focus style on pointer press.
    auto *tabWindow = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_style_context_add_class(gtk_widget_get_style_context(tabWindow), "modernime-settings");
    bindSettingsFocusVisibility(GTK_WINDOW(tabWindow));
    auto *tabBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    auto *tabStack = gtk_stack_new();
    auto *tabA = gtk_label_new("A");
    auto *tabB = gtk_label_new("B");
    gtk_stack_add_titled(GTK_STACK(tabStack), tabA, "a", "第一页");
    gtk_stack_add_titled(GTK_STACK(tabStack), tabB, "b", "第二页");
    auto *switcher = gtk_stack_switcher_new();
    gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(switcher), GTK_STACK(tabStack));
    configureSettingsTabSwitcher(switcher, GTK_STACK(tabStack));
    gtk_box_pack_start(GTK_BOX(tabBox), switcher, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tabBox), tabStack, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(tabWindow), tabBox);
    gtk_widget_show_all(tabWindow);
    gtk_window_present(GTK_WINDOW(tabWindow));
    drainEvents();

    auto *tabs = gtk_container_get_children(GTK_CONTAINER(switcher));
    assert(tabs && tabs->next);
    auto *btnA = GTK_WIDGET(tabs->data);
    auto *btnB = GTK_WIDGET(tabs->next->data);
    g_list_free(tabs);
    gtk_window_set_focus_visible(GTK_WINDOW(tabWindow), TRUE);
    gtk_widget_grab_focus(btnA);
    assert(waitUntil([btnA] { return gtk_widget_has_focus(btnA); }));
    assert(gtk_style_context_has_class(gtk_widget_get_style_context(tabWindow), "modernime-keyboard-focus"));

    gtk_stack_set_visible_child_name(GTK_STACK(tabStack), "b");
    drainEvents();
    assert(!gtk_widget_has_focus(btnA) && gtk_widget_has_focus(btnB));

    auto *pressEvent = gdk_event_new(GDK_BUTTON_PRESS);
    pressEvent->button.window = GDK_WINDOW(g_object_ref(gtk_widget_get_window(tabWindow)));
    pressEvent->button.button = 1;
    pressEvent->button.send_event = TRUE;
    gboolean handled = FALSE;
    g_signal_emit_by_name(tabWindow, "button-press-event", &pressEvent->button, &handled);
    gdk_event_free(pressEvent);
    drainEvents();
    assert(!gtk_window_get_focus_visible(GTK_WINDOW(tabWindow)));
    assert(!gtk_style_context_has_class(gtk_widget_get_style_context(tabWindow), "modernime-keyboard-focus"));
    gtk_widget_destroy(tabWindow);
}
