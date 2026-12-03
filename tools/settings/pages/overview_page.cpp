#include "modernime/settings/pages/overview_page.h"

#include "modernime/settings/detail/gtk_raii.h"
#include "modernime/settings/settings_widgets.h"

#include <gtk/gtk.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

namespace modernime::settings {
namespace {

void addStyleClass(GtkWidget *widget, std::string_view className) {
    gtk_style_context_add_class(gtk_widget_get_style_context(widget),
                                std::string(className).c_str());
}

void removeStyleClass(GtkWidget *widget, std::string_view className) {
    gtk_style_context_remove_class(gtk_widget_get_style_context(widget),
                                   std::string(className).c_str());
}

void setTarget(GtkWidget *widget, std::string_view target) {
    g_object_set_data_full(G_OBJECT(widget), "modernime-settings-target",
                           g_strdup(std::string(target).c_str()), g_free);
}

GtkWidget *label(std::string_view text, std::string_view style) {
    auto *widget = gtk_label_new(std::string(text).c_str());
    gtk_label_set_xalign(GTK_LABEL(widget), 0.0F);
    gtk_label_set_line_wrap(GTK_LABEL(widget), TRUE);
    gtk_label_set_line_wrap_mode(GTK_LABEL(widget), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(widget), 1);
    addStyleClass(widget, style);
    return widget;
}

struct DestinationAction final {
    std::function<void(SettingsPageId)> navigate;
    SettingsPageId destination;
};

void onNavigate(GtkButton *, gpointer data) {
    const auto *action = static_cast<const DestinationAction *>(data);
    if (action->navigate) action->navigate(action->destination);
}

void destroyDestinationAction(gpointer data, GClosure *) {
    delete static_cast<DestinationAction *>(data);
}

GtkWidget *createDestinationButton(
    std::string_view title, SettingsPageId destination,
    const std::function<void(SettingsPageId)> &navigate,
    std::string_view description) {
    auto *button = gtk_button_new_with_label(std::string(title).c_str());
    setAccessibleWidgetText(button, title, description);
    g_signal_connect_data(
        button, "clicked", G_CALLBACK(onNavigate),
        new DestinationAction{navigate, destination},
        destroyDestinationAction, static_cast<GConnectFlags>(0));
    return button;
}

void clearContainer(GtkWidget *container) {
    auto *children = gtk_container_get_children(GTK_CONTAINER(container));
    for (auto *item = children; item; item = item->next)
        gtk_widget_destroy(GTK_WIDGET(item->data));
    g_list_free(children);
}

constexpr std::array<std::string_view, 4> kOnboardingToggleKeys{
    "Ctrl+Shift+Space", "Ctrl+Space", "Shift_L", "Alt+Space"};
constexpr std::array<std::string_view, 4> kOnboardingToggleLabels{
    "Ctrl + Shift + Space", "Ctrl + Space", "左 Shift 单键", "Alt + Space"};

struct OnboardingThemeChoice final {
    core::CandidateTheme theme;
    std::string_view label;
};

constexpr std::array<OnboardingThemeChoice, 4> kOnboardingThemes{{
    {core::CandidateTheme::Light, "浅色"},
    {core::CandidateTheme::Dark, "深色"},
    {core::CandidateTheme::ClassicBlue, "经典蓝"},
    {core::CandidateTheme::Jade, "青竹绿"},
}};

} // namespace

class OverviewPage::Impl final {
public:
    Impl(SettingsWindowModel &modelRef,
         std::function<void()> settingsChangedCallback,
         std::function<void(SettingsPageId)> navigateCallback,
         std::function<void(OverviewSetupAction)> setupCallback,
         std::function<void()> refreshCallback)
        : model(modelRef),
          settingsChanged(std::move(settingsChangedCallback)),
          navigate(std::move(navigateCallback)),
          setup(std::move(setupCallback)),
          refresh(std::move(refreshCallback)) {
        refreshButton = gtk_button_new_from_icon_name("view-refresh-symbolic", GTK_ICON_SIZE_BUTTON);
        setAccessibleWidgetText(refreshButton, "重新检查输入状态", "更新工作台中的运行状态和本地内容");
        gtk_widget_set_tooltip_text(refreshButton, "重新检查输入状态");
        g_signal_connect(refreshButton, "clicked", G_CALLBACK(+[](GtkButton *, gpointer data) {
            auto &self = *static_cast<Impl *>(data);
            if (self.refresh) self.refresh();
        }), this);

        detail::GtkWidgetGuard pageGuard(createPageShell("工作台", "", refreshButton));
        page = pageGuard.get();
        gtk_box_set_spacing(GTK_BOX(page), 10);

        buildOnboardingCard();
        buildHeroCard();

        noticesContainer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_set_no_show_all(noticesContainer, TRUE);
        gtk_box_pack_start(GTK_BOX(page), noticesContainer, FALSE, FALSE, 0);

        buildQuickControlsCard();
        buildDataTiles();
        buildSandboxCard();

        refreshSettings();
        pageGuard.release();
    }

    void buildOnboardingCard() {
        onboardingCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
        addStyleClass(onboardingCard, "modernime-onboarding-card");
        setTarget(onboardingCard, "overview-onboarding");

        auto *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        auto *titleBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        onboardingStepLabel = label("第 1 步，共 3 步 · 检查输入环境", "modernime-onboarding-step");
        auto *heading = label("欢迎使用 ModernIME", "modernime-section-title");
        gtk_widget_set_margin_bottom(heading, 0);
        gtk_box_pack_start(GTK_BOX(titleBox), onboardingStepLabel, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(titleBox), heading, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(top), titleBox, TRUE, TRUE, 0);

        auto *skip = gtk_button_new_with_label("跳过");
        gtk_widget_set_valign(skip, GTK_ALIGN_START);
        setTarget(skip, "overview-onboarding-skip");
        setAccessibleWidgetText(skip, "跳过引导", "隐藏首次引导卡片");
        g_signal_connect(skip, "clicked", G_CALLBACK(+[](GtkButton *, gpointer data) {
            static_cast<Impl *>(data)->completeOnboarding();
        }), this);
        gtk_box_pack_end(GTK_BOX(top), skip, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(onboardingCard), top, FALSE, FALSE, 0);

        onboardingStack = gtk_stack_new();
        gtk_stack_set_homogeneous(GTK_STACK(onboardingStack), FALSE);
        gtk_stack_set_transition_type(GTK_STACK(onboardingStack), GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
        gtk_stack_set_transition_duration(GTK_STACK(onboardingStack), 180);

        // Step 1: Environment
        auto *step1 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
        onboardingEnvStatus = label("正在检查输入法运行状态…", "modernime-setting-title");
        auto *envHint = label("确认输入服务就绪后，切换到任意输入框即可使用 ModernIME。", "modernime-setting-desc");
        gtk_box_pack_start(GTK_BOX(step1), onboardingEnvStatus, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(step1), envHint, FALSE, FALSE, 0);
        onboardingEnvAction = gtk_button_new_with_label("启动输入法");
        addStyleClass(onboardingEnvAction, kSettingsPrimaryButtonClass);
        gtk_widget_set_halign(onboardingEnvAction, GTK_ALIGN_START);
        gtk_widget_set_no_show_all(onboardingEnvAction, TRUE);
        g_signal_connect(onboardingEnvAction, "clicked", G_CALLBACK(+[](GtkButton *, gpointer data) {
            auto &self = *static_cast<Impl *>(data);
            if (self.setup && self.setupAction != OverviewSetupAction::None) {
                self.setup(self.setupAction);
            }
        }), this);
        gtk_box_pack_start(GTK_BOX(step1), onboardingEnvAction, FALSE, FALSE, 0);
        gtk_stack_add_named(GTK_STACK(onboardingStack), step1, "step1");

        // Step 2: Scheme & Toggle key
        auto *step2 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        onboardingScheme = createSettingsChoice();
        for (const auto &scheme : core::kPinyinSchemes) {
            appendSettingsChoice(onboardingScheme, scheme.label);
        }
        g_signal_connect(onboardingScheme, "changed", G_CALLBACK(+[](GtkWidget *, gpointer data) {
            auto &self = *static_cast<Impl *>(data);
            if (self.refreshing) return;
            const int active = settingsChoiceActive(self.onboardingScheme);
            if (active < 0 || static_cast<std::size_t>(active) >= core::kPinyinSchemes.size()) return;
            auto s = self.model.settings();
            s.pinyinScheme = core::kPinyinSchemes[static_cast<std::size_t>(active)].scheme;
            self.model.setSettings(std::move(s));
            self.notifyChanged();
        }), this);
        gtk_box_pack_start(GTK_BOX(step2), createSettingRow(
            "拼音方案", "选择习惯的全拼或双拼布局，随时可在输入习惯中调整。", onboardingScheme), FALSE, FALSE, 0);

        onboardingToggle = createSettingsChoice();
        for (const auto labelText : kOnboardingToggleLabels) {
            appendSettingsChoice(onboardingToggle, labelText);
        }
        g_signal_connect(onboardingToggle, "changed", G_CALLBACK(+[](GtkWidget *, gpointer data) {
            auto &self = *static_cast<Impl *>(data);
            if (self.refreshing) return;
            const int active = settingsChoiceActive(self.onboardingToggle);
            if (active < 0 || static_cast<std::size_t>(active) >= kOnboardingToggleKeys.size()) return;
            auto s = self.model.settings();
            s.toggleKey = std::string(kOnboardingToggleKeys[static_cast<std::size_t>(active)]);
            self.model.setSettings(std::move(s));
            self.notifyChanged();
        }), this);
        gtk_box_pack_start(GTK_BOX(step2), createSettingRow(
            "中英文切换键", "按此快捷键在中文与英文输入之间切换。", onboardingToggle), FALSE, FALSE, 0);
        gtk_stack_add_named(GTK_STACK(onboardingStack), step2, "step2");

        // Step 3: Theme & try
        auto *step3 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
        auto *themeRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        for (std::size_t i = 0; i < kOnboardingThemes.size(); ++i) {
            auto *btn = gtk_radio_button_new_with_label_from_widget(
                i ? GTK_RADIO_BUTTON(onboardingThemeButtons[0]) : nullptr,
                std::string(kOnboardingThemes[i].label).c_str());
            onboardingThemeButtons[i] = btn;
            gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(btn), FALSE);
            addStyleClass(btn, "modernime-theme-tile");
            g_signal_connect(btn, "toggled", G_CALLBACK(+[](GtkToggleButton *button, gpointer data) {
                auto &self = *static_cast<Impl *>(data);
                if (self.refreshing || !gtk_toggle_button_get_active(button)) return;
                for (std::size_t idx = 0; idx < self.onboardingThemeButtons.size(); ++idx) {
                    if (GTK_WIDGET(button) == self.onboardingThemeButtons[idx]) {
                        auto s = self.model.settings();
                        s.candidateTheme = kOnboardingThemes[idx].theme;
                        self.model.setSettings(std::move(s));
                        self.notifyChanged();
                        break;
                    }
                }
            }), this);
            gtk_box_pack_start(GTK_BOX(themeRow), btn, TRUE, TRUE, 0);
        }
        gtk_box_pack_start(GTK_BOX(step3), themeRow, FALSE, FALSE, 0);
        auto *tryEntry = gtk_entry_new();
        addStyleClass(tryEntry, "modernime-sandbox-entry");
        gtk_entry_set_placeholder_text(GTK_ENTRY(tryEntry), "在这里试打几个字（例如 nihao）…");
        gtk_box_pack_start(GTK_BOX(step3), tryEntry, FALSE, FALSE, 0);
        gtk_stack_add_named(GTK_STACK(onboardingStack), step3, "step3");

        gtk_box_pack_start(GTK_BOX(onboardingCard), onboardingStack, FALSE, FALSE, 0);

        auto *footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        onboardingPrev = gtk_button_new_with_label("上一步");
        onboardingNext = gtk_button_new_with_label("下一步");
        addStyleClass(onboardingNext, kSettingsPrimaryButtonClass);
        setTarget(onboardingNext, "overview-onboarding-next");
        g_signal_connect(onboardingPrev, "clicked", G_CALLBACK(+[](GtkButton *, gpointer data) {
            auto &self = *static_cast<Impl *>(data);
            if (self.onboardingStep > 0) self.setOnboardingStep(self.onboardingStep - 1);
        }), this);
        g_signal_connect(onboardingNext, "clicked", G_CALLBACK(+[](GtkButton *, gpointer data) {
            auto &self = *static_cast<Impl *>(data);
            if (self.onboardingStep < 2) self.setOnboardingStep(self.onboardingStep + 1);
            else self.completeOnboarding();
        }), this);
        gtk_box_pack_end(GTK_BOX(footer), onboardingNext, FALSE, FALSE, 0);
        gtk_box_pack_end(GTK_BOX(footer), onboardingPrev, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(onboardingCard), footer, FALSE, FALSE, 0);

        gtk_box_pack_start(GTK_BOX(page), onboardingCard, FALSE, FALSE, 0);
        gtk_widget_show_all(onboardingCard);
        gtk_widget_set_no_show_all(onboardingCard, TRUE);
        setOnboardingStep(0);
    }

    void buildHeroCard() {
        auto *card = createSectionCard("", "");
        addStyleClass(card, "modernime-overview-hero");
        auto *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);

        statusDot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        addStyleClass(statusDot, "modernime-status-dot");
        gtk_widget_set_valign(statusDot, GTK_ALIGN_CENTER);
        gtk_box_pack_start(GTK_BOX(row), statusDot, FALSE, FALSE, 0);

        auto *info = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
        statusTitle = label("正在检查输入状态…", "modernime-overview-status-label");
        statusMeta = label("", "modernime-overview-meta");
        gtk_box_pack_start(GTK_BOX(info), statusTitle, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(info), statusMeta, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), info, TRUE, TRUE, 0);

        setupButton = gtk_button_new_with_label("切换为 ModernIME");
        addStyleClass(setupButton, kSettingsPrimaryButtonClass);
        gtk_widget_set_valign(setupButton, GTK_ALIGN_CENTER);
        gtk_widget_set_no_show_all(setupButton, TRUE);
        setTarget(setupButton, "overview-setup-action");
        g_signal_connect(setupButton, "clicked", G_CALLBACK(+[](GtkButton *, gpointer data) {
            auto &self = *static_cast<Impl *>(data);
            if (self.setup && self.setupAction != OverviewSetupAction::None) {
                self.setup(self.setupAction);
            }
        }), this);
        gtk_box_pack_start(GTK_BOX(row), setupButton, FALSE, FALSE, 0);

        auto *diagnostics = createDestinationButton("诊断", SettingsPageId::Diagnostics, navigate, "查看运行状态与维护");
        gtk_widget_set_valign(diagnostics, GTK_ALIGN_CENTER);
        gtk_box_pack_start(GTK_BOX(row), diagnostics, FALSE, FALSE, 0);

        gtk_box_pack_start(GTK_BOX(card), row, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(page), card, FALSE, FALSE, 0);
    }

    void buildQuickControlsCard() {
        auto *card = createSectionCard("常用开关", "");
        addStyleClass(card, "modernime-compact-card");
        auto *switches = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_box_pack_start(GTK_BOX(card), switches, FALSE, FALSE, 0);

        defaultChinese = gtk_switch_new();
        setTarget(defaultChinese, "overview-default-chinese");
        gtk_box_pack_start(GTK_BOX(switches), createSettingRow(
            "默认中文输入", "打开新应用时默认处于中文状态；关闭则默认英文。", defaultChinese), FALSE, FALSE, 0);

        typoCorrection = gtk_switch_new();
        setTarget(typoCorrection, "overview-typo-correction");
        gtk_box_pack_start(GTK_BOX(switches), createSettingRow(
            "拼音智能纠错", "自动纠正全拼漏键、换位及邻键误触，例如 xanch 选“线程”。", typoCorrection), FALSE, FALSE, 0);

        autoPair = gtk_switch_new();
        setTarget(autoPair, "overview-auto-pair");
        gtk_box_pack_start(GTK_BOX(switches), createSettingRow(
            "自动补全成对标点", "输入括号、书名号和引号时自动成对补全，光标停在中间。", autoPair), FALSE, FALSE, 0);

        clipboardEnabled = gtk_switch_new();
        setTarget(clipboardEnabled, "overview-clipboard-enabled");
        gtk_box_pack_start(GTK_BOX(switches), createSettingRow(
            "剪贴板历史", "在输入框输入触发键快速调出并检索复制过的内容。", clipboardEnabled), FALSE, FALSE, 0);

        for (auto *control : {defaultChinese, typoCorrection, autoPair, clipboardEnabled}) {
            g_signal_connect(control, "notify::active", G_CALLBACK(+[](GObject *, GParamSpec *, gpointer data) {
                auto &self = *static_cast<Impl *>(data);
                if (self.refreshing) return;
                auto s = self.model.settings();
                s.defaultMode = gtk_switch_get_active(GTK_SWITCH(self.defaultChinese))
                    ? core::InputMode::Chinese : core::InputMode::English;
                s.typoCorrectionEnabled = gtk_switch_get_active(GTK_SWITCH(self.typoCorrection));
                s.autoPairPunctuation = gtk_switch_get_active(GTK_SWITCH(self.autoPair));
                s.clipboardEnabled = gtk_switch_get_active(GTK_SWITCH(self.clipboardEnabled));
                self.model.setSettings(std::move(s));
                self.notifyChanged();
            }), this);
        }

        gtk_box_pack_start(GTK_BOX(page), card, FALSE, FALSE, 0);
    }

    void buildSandboxCard() {
        auto *card = createSectionCard("随手试打", "");
        addStyleClass(card, "modernime-compact-card");
        sandboxEntry = gtk_entry_new();
        addStyleClass(sandboxEntry, "modernime-sandbox-entry");
        setTarget(sandboxEntry, "overview-sandbox");
        gtk_entry_set_placeholder_text(GTK_ENTRY(sandboxEntry), "在这里打几个字，直接体验当前输入法与外观…");
        setAccessibleWidgetText(sandboxEntry, "随手试打框", "使用当前输入法直接测试输入体验，不保存内容");
        gtk_box_pack_start(GTK_BOX(card), sandboxEntry, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(page), card, FALSE, FALSE, 0);
    }

    void buildDataTiles() {
        auto *grid = gtk_grid_new();
        gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
        gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
        gtk_widget_set_hexpand(grid, TRUE);

        const auto makeTile = [&](std::string_view title, SettingsPageId destination,
                                  GtkWidget **countLabel) {
            auto *btn = createDestinationButton(title, destination, navigate, title);
            gtk_widget_destroy(gtk_bin_get_child(GTK_BIN(btn)));
            gtk_widget_set_focus_on_click(btn, FALSE);
            gtk_widget_set_hexpand(btn, TRUE);
            addStyleClass(btn, "modernime-overview-tile");

            auto *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
            auto *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
            auto *icon = createSettingsPageIcon(destination, 18);
            auto *name = label(title, "modernime-overview-tile-title");
            auto *arrow = gtk_image_new_from_icon_name("go-next-symbolic", GTK_ICON_SIZE_MENU);
            gtk_box_pack_start(GTK_BOX(top), icon, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(top), name, TRUE, TRUE, 0);
            gtk_box_pack_end(GTK_BOX(top), arrow, FALSE, FALSE, 0);

            *countLabel = label("0 条", "modernime-overview-tile-count");
            gtk_box_pack_start(GTK_BOX(box), top, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(box), *countLabel, FALSE, FALSE, 0);
            gtk_container_add(GTK_CONTAINER(btn), box);
            return btn;
        };

        gtk_grid_attach(GTK_GRID(grid), makeTile("我的词语", SettingsPageId::Dictionary, &dictCount), 0, 0, 1, 1);
        gtk_grid_attach(GTK_GRID(grid), makeTile("学习记录", SettingsPageId::Learning, &learningCount), 1, 0, 1, 1);
        gtk_grid_attach(GTK_GRID(grid), makeTile("剪贴板", SettingsPageId::Clipboard, &clipboardCount), 2, 0, 1, 1);
        gtk_box_pack_start(GTK_BOX(page), grid, FALSE, FALSE, 0);
    }

    void setOnboardingStep(int step) {
        onboardingStep = std::clamp(step, 0, 2);
        static constexpr std::array<const char *, 3> names{"step1", "step2", "step3"};
        static constexpr std::array<const char *, 3> titles{
            "第 1 步，共 3 步 · 检查输入环境",
            "第 2 步，共 3 步 · 选择输入习惯",
            "第 3 步，共 3 步 · 选择候选外观并试打"};
        gtk_stack_set_visible_child_name(GTK_STACK(onboardingStack), names[onboardingStep]);
        gtk_label_set_text(GTK_LABEL(onboardingStepLabel), titles[onboardingStep]);
        gtk_widget_set_visible(onboardingPrev, onboardingStep > 0);
        gtk_button_set_label(GTK_BUTTON(onboardingNext), onboardingStep == 2 ? "开始使用" : "下一步");
    }

    void completeOnboarding() {
        auto s = model.settings();
        if (!s.onboardingCompleted) {
            s.onboardingCompleted = true;
            model.setSettings(std::move(s));
            notifyChanged();
        }
        gtk_widget_hide(onboardingCard);
    }

    void reopenOnboarding() {
        setOnboardingStep(0);
        gtk_widget_show(onboardingCard);
        gtk_widget_set_visible(onboardingPrev, FALSE);
    }

    void refreshSettings() {
        refreshing = true;
        const auto &s = model.settings();
        gtk_switch_set_active(GTK_SWITCH(defaultChinese), s.defaultMode == core::InputMode::Chinese);
        gtk_switch_set_active(GTK_SWITCH(typoCorrection), s.typoCorrectionEnabled);
        gtk_switch_set_active(GTK_SWITCH(autoPair), s.autoPairPunctuation);
        gtk_switch_set_active(GTK_SWITCH(clipboardEnabled), s.clipboardEnabled);

        for (std::size_t i = 0; i < core::kPinyinSchemes.size(); ++i) {
            if (core::kPinyinSchemes[i].scheme == s.pinyinScheme) {
                setSettingsChoiceActive(onboardingScheme, static_cast<int>(i));
                break;
            }
        }
        for (std::size_t i = 0; i < kOnboardingToggleKeys.size(); ++i) {
            if (kOnboardingToggleKeys[i] == s.toggleKey) {
                setSettingsChoiceActive(onboardingToggle, static_cast<int>(i));
                break;
            }
        }
        for (std::size_t i = 0; i < kOnboardingThemes.size(); ++i) {
            if (kOnboardingThemes[i].theme == s.candidateTheme) {
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(onboardingThemeButtons[i]), TRUE);
                break;
            }
        }
        if (s.onboardingCompleted) {
            gtk_widget_hide(onboardingCard);
        } else {
            gtk_widget_show(onboardingCard);
            gtk_widget_set_visible(onboardingPrev, onboardingStep > 0);
        }
        refreshing = false;
    }

    void setSnapshot(const OverviewSnapshot &snapshot) {
        setupAction = snapshot.setupAction;
        gtk_label_set_text(GTK_LABEL(statusTitle), snapshot.runtimeSummary.c_str());

        const std::string meta = snapshot.schemeLabel + " · " + snapshot.toggleKey + " · " + snapshot.punctuationLabel;
        gtk_label_set_text(GTK_LABEL(statusMeta), meta.c_str());

        removeStyleClass(statusDot, "warning");
        removeStyleClass(statusDot, "error");
        if (snapshot.health == OverviewHealth::Warning) addStyleClass(statusDot, "warning");
        else if (snapshot.health == OverviewHealth::Error) addStyleClass(statusDot, "error");

        gtk_button_set_label(GTK_BUTTON(setupButton), snapshot.setupActionLabel.c_str());
        gtk_widget_set_tooltip_text(setupButton, snapshot.setupDescription.c_str());
        gtk_widget_set_visible(setupButton, setupAction != OverviewSetupAction::None);

        gtk_label_set_text(GTK_LABEL(onboardingEnvStatus), snapshot.runtimeSummary.c_str());
        gtk_button_set_label(GTK_BUTTON(onboardingEnvAction), snapshot.setupActionLabel.c_str());
        gtk_widget_set_visible(onboardingEnvAction, setupAction != OverviewSetupAction::None);

        gtk_label_set_text(GTK_LABEL(dictCount), (std::to_string(snapshot.dictionaryEntries) + " 词条").c_str());
        gtk_label_set_text(GTK_LABEL(learningCount), (std::to_string(snapshot.learningEntries) + " 条").c_str());
        gtk_label_set_text(GTK_LABEL(clipboardCount), (std::to_string(snapshot.clipboardEntries) + " 条").c_str());

        clearContainer(noticesContainer);
        if (!snapshot.notices.empty()) {
            auto *notices = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
            addStyleClass(notices, "modernime-overview-notices");
            for (const auto &notice : snapshot.notices) {
                auto *button = createDestinationButton("查看需处理的问题", notice.destination,
                    navigate, notice.message);
                gtk_widget_destroy(gtk_bin_get_child(GTK_BIN(button)));
                addStyleClass(button, "modernime-overview-notice");
                auto *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
                gtk_box_pack_start(GTK_BOX(row), gtk_image_new_from_icon_name(
                    "dialog-information-symbolic", GTK_ICON_SIZE_MENU), FALSE, FALSE, 0);
                gtk_box_pack_start(GTK_BOX(row), label(notice.message, "modernime-setting-desc"), TRUE, TRUE, 0);
                gtk_box_pack_end(GTK_BOX(row), gtk_image_new_from_icon_name(
                    "go-next-symbolic", GTK_ICON_SIZE_MENU), FALSE, FALSE, 0);
                gtk_container_add(GTK_CONTAINER(button), row);
                gtk_box_pack_start(GTK_BOX(notices), button, FALSE, FALSE, 0);
            }
            gtk_box_pack_start(GTK_BOX(noticesContainer), notices, FALSE, FALSE, 0);
            gtk_widget_show_all(noticesContainer);
        } else {
            gtk_widget_hide(noticesContainer);
        }
    }

    void setSetupBusy(bool busy) {
        gtk_widget_set_sensitive(setupButton, !busy);
        gtk_widget_set_sensitive(onboardingEnvAction, !busy);
        gtk_widget_set_sensitive(refreshButton, !busy);
    }

    void notifyChanged() {
        if (settingsChanged) settingsChanged();
    }

    SettingsWindowModel &model;
    std::function<void()> settingsChanged;
    std::function<void(SettingsPageId)> navigate;
    std::function<void(OverviewSetupAction)> setup;
    std::function<void()> refresh;
    OverviewSetupAction setupAction = OverviewSetupAction::None;
    bool refreshing = false;
    int onboardingStep = 0;

    GtkWidget *page = nullptr;
    GtkWidget *refreshButton = nullptr;
    GtkWidget *onboardingCard = nullptr;
    GtkWidget *onboardingStepLabel = nullptr;
    GtkWidget *onboardingStack = nullptr;
    GtkWidget *onboardingEnvStatus = nullptr;
    GtkWidget *onboardingEnvAction = nullptr;
    GtkWidget *onboardingScheme = nullptr;
    GtkWidget *onboardingToggle = nullptr;
    std::array<GtkWidget *, 4> onboardingThemeButtons{};
    GtkWidget *onboardingPrev = nullptr;
    GtkWidget *onboardingNext = nullptr;

    GtkWidget *statusDot = nullptr;
    GtkWidget *statusTitle = nullptr;
    GtkWidget *statusMeta = nullptr;
    GtkWidget *setupButton = nullptr;
    GtkWidget *noticesContainer = nullptr;

    GtkWidget *defaultChinese = nullptr;
    GtkWidget *typoCorrection = nullptr;
    GtkWidget *autoPair = nullptr;
    GtkWidget *clipboardEnabled = nullptr;
    GtkWidget *sandboxEntry = nullptr;
    GtkWidget *dictCount = nullptr;
    GtkWidget *learningCount = nullptr;
    GtkWidget *clipboardCount = nullptr;
};

OverviewPage::OverviewPage(SettingsWindowModel &model,
                           std::function<void()> settingsChanged,
                           std::function<void(SettingsPageId)> navigate,
                           std::function<void(OverviewSetupAction)> setup,
                           std::function<void()> refresh)
    : impl_(std::make_unique<Impl>(model, std::move(settingsChanged),
                                   std::move(navigate), std::move(setup),
                                   std::move(refresh))) {}

OverviewPage::~OverviewPage() = default;

GtkWidget *OverviewPage::widget() const { return impl_->page; }
void OverviewPage::setSnapshot(const OverviewSnapshot &snapshot) { impl_->setSnapshot(snapshot); }
void OverviewPage::setSetupBusy(bool busy) { impl_->setSetupBusy(busy); }
void OverviewPage::refreshSettings() { impl_->refreshSettings(); }
void OverviewPage::reopenOnboarding() { impl_->reopenOnboarding(); }

} // namespace modernime::settings
