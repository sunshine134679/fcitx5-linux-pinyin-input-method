#pragma once

#include "modernime/core/settings.h"
#include "modernime/settings/page_registry.h"
#include "modernime/settings/runtime_controller.h"

#include <cstddef>
#include <string>
#include <vector>

namespace modernime::settings {

enum class OverviewSetupAction { None, Configure, Install, Start, Reload, Activate, DesktopPanel };
enum class OverviewHealth { Healthy, Warning, Error };

struct OverviewNotice final {
    SettingsPageId destination;
    std::string message;
};

struct OverviewSnapshot final {
    std::string runtimeSummary;
    OverviewHealth health = OverviewHealth::Healthy;
    OverviewSetupAction setupAction = OverviewSetupAction::None;
    std::string setupDescription;
    std::string setupActionLabel;
    std::string clipboardShortcut;
    std::string defaultMode;
    std::string toggleKey;
    std::string schemeLabel;
    std::string punctuationLabel;
    bool running = false;
    std::size_t dictionaryEntries = 0;
    std::size_t clipboardEntries = 0;
    std::size_t learningEntries = 0;
    std::vector<OverviewNotice> notices;
};

OverviewSnapshot collectOverviewSnapshot(
    const core::SettingsPaths &paths,
    const core::ModernIMESettings &settings,
    const RuntimeStatus &runtime);

} // namespace modernime::settings
