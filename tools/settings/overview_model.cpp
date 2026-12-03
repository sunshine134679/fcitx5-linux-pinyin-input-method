#include "modernime/settings/overview_model.h"

#include "modernime/settings/clipboard_history_model.h"
#include "modernime/settings/data_controller.h"

#include <fstream>
#include <string>
#include <string_view>
#include <utility>

namespace modernime::settings {
namespace {

std::string runtimeSummary(const RuntimeStatus &runtime) {
    if (runtime.modernimeActive) {
        return "ModernIME 正在运行";
    }
    if (!runtime.available) {
        return "无法检测输入法";
    }
    if (!runtime.running) {
        return "输入法服务未启动";
    }
    if (!runtime.modernimeAvailable) {
        return "ModernIME 插件未加载";
    }
    if (!runtime.inputContextAvailable) {
        return "ModernIME 已就绪";
    }
    return "ModernIME 未在当前应用激活";
}

std::string schemeDisplayLabel(core::PinyinScheme scheme) {
    for (const auto &option : core::kPinyinSchemes) {
        if (option.scheme == scheme) {
            return std::string(option.label);
        }
    }
    return "全拼 / 简拼";
}

void addDiagnosticsNotice(OverviewSnapshot &snapshot, std::string message) {
    snapshot.notices.push_back(
        {SettingsPageId::Diagnostics, std::move(message)});
}

bool canReadExistingFile(const std::filesystem::path &path,
                         std::string_view label,
                         OverviewSnapshot &snapshot) {
    if (path.empty()) {
        addDiagnosticsNotice(snapshot,
                             std::string(label) + "路径未配置");
        return false;
    }

    std::error_code error;
    const bool exists = std::filesystem::exists(path, error);
    if (error) {
        addDiagnosticsNotice(snapshot, "无法检查" + std::string(label) +
                                           "：" + error.message());
        return false;
    }
    if (!exists) {
        return false;
    }
    if (!std::filesystem::is_regular_file(path, error) || error) {
        addDiagnosticsNotice(snapshot, "无法读取" + std::string(label));
        return false;
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        addDiagnosticsNotice(snapshot, "无法读取" + std::string(label));
        return false;
    }
    return true;
}

void addRuntimeNotice(const RuntimeStatus &runtime,
                      OverviewSnapshot &snapshot) {
    if (runtime.modernimeActive ||
        (runtime.running && runtime.modernimeAvailable &&
         !runtime.inputContextAvailable)) {
        return;
    }
    if (!runtime.message.empty()) {
        addDiagnosticsNotice(snapshot, runtime.message);
    } else {
        addDiagnosticsNotice(snapshot, snapshot.runtimeSummary);
    }
}

} // namespace

OverviewSnapshot collectOverviewSnapshot(
    const core::SettingsPaths &paths,
    const core::ModernIMESettings &settings,
    const RuntimeStatus &runtime) {
    OverviewSnapshot snapshot;
    snapshot.runtimeSummary = runtimeSummary(runtime);
    snapshot.running = runtime.running && runtime.modernimeAvailable;
    if (!settings.inputEnabled) {
        snapshot.health = OverviewHealth::Warning;
        snapshot.setupAction = OverviewSetupAction::Configure;
        snapshot.setupActionLabel = "去开启输入";
        snapshot.setupDescription = "输入总开关已关闭";
    } else if (!runtime.available) {
        snapshot.health = OverviewHealth::Error;
        snapshot.setupAction = OverviewSetupAction::Install;
        snapshot.setupActionLabel = "检查安装";
        snapshot.setupDescription = "无法连接输入法服务";
    } else if (!runtime.running) {
        snapshot.health = OverviewHealth::Warning;
        snapshot.setupAction = OverviewSetupAction::Start;
        snapshot.setupActionLabel = "启动输入法";
        snapshot.setupDescription = "输入法服务尚未启动";
    } else if (!runtime.modernimeAvailable) {
        snapshot.health = OverviewHealth::Warning;
        snapshot.setupAction = OverviewSetupAction::Reload;
        snapshot.setupActionLabel = "重新加载";
        snapshot.setupDescription = "ModernIME 尚未加载";
    } else if (runtime.desktopPanel.state != DesktopPanelState::NotApplicable &&
               runtime.desktopPanel.state != DesktopPanelState::Active) {
        snapshot.health = OverviewHealth::Warning;
        snapshot.setupAction = OverviewSetupAction::DesktopPanel;
        snapshot.setupActionLabel = "检查候选面板";
        snapshot.setupDescription = runtime.desktopPanel.title.empty()
            ? "候选面板待检查" : runtime.desktopPanel.title;
    } else if (runtime.inputContextAvailable && !runtime.modernimeActive) {
        snapshot.health = OverviewHealth::Warning;
        snapshot.setupAction = OverviewSetupAction::Activate;
        snapshot.setupActionLabel = "切换为 ModernIME";
        snapshot.setupDescription = "当前焦点未使用 ModernIME";
    } else {
        snapshot.health = OverviewHealth::Healthy;
        snapshot.setupAction = OverviewSetupAction::None;
        snapshot.setupDescription = snapshot.runtimeSummary;
    }
    snapshot.clipboardShortcut = settings.clipboardEnabled
        ? "输入 " + settings.clipboardTrigger + " 打开历史" : "剪贴板已关闭";
    snapshot.defaultMode = settings.defaultMode == core::InputMode::Chinese
                               ? "中文"
                               : "英文";
    snapshot.toggleKey = settings.toggleKey;
    snapshot.schemeLabel = schemeDisplayLabel(settings.pinyinScheme);
    snapshot.punctuationLabel = settings.punctuationEnabled ? "中文标点" : "英文标点";
    addRuntimeNotice(runtime, snapshot);

    if (canReadExistingFile(paths.userDictionary, "个人词典", snapshot)) {
        snapshot.dictionaryEntries =
            DataController::loadDictionary(paths.userDictionary).size();
    }

    ClipboardHistoryModel clipboard(paths.clipboardHistory);
    std::string error;
    if (clipboard.reload(&error)) {
        snapshot.clipboardEntries = clipboard.entries().size();
    } else {
        addDiagnosticsNotice(
            snapshot, error.empty() ? "无法读取剪贴板历史"
                                    : "无法读取剪贴板历史：" + error);
    }

    error.clear();
    snapshot.learningEntries =
        DataController::learningEntryCount(paths.learningStore, &error);
    if (!error.empty()) {
        addDiagnosticsNotice(snapshot, "无法读取学习记录：" + error);
    }
    return snapshot;
}

} // namespace modernime::settings
