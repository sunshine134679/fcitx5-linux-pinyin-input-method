#include "modernime/core/settings.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

namespace {

void assertTrue(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << "settings test failed: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

std::filesystem::path testDirectory() {
    std::string pattern = (std::filesystem::temp_directory_path() /
                           "modernime-settings-test-XXXXXX").string();
    char *createdDir = ::mkdtemp(pattern.data());
    assertTrue(createdDir != nullptr, "mkdtemp creates isolated test directory");
    return std::filesystem::path(pattern);
}

void testPaths() {
    const auto paths = modernime::core::SettingsPaths::fromEnvironment(
        "/tmp/cfg", "/tmp/data", "/tmp/home");
    assertTrue(paths.settingsFile == "/tmp/cfg/modernime/settings.conf",
               "settings path uses config home");
    assertTrue(paths.userDictionary ==
                   "/tmp/data/modernime/user-dictionary.txt",
               "dictionary path uses data home");
    assertTrue(paths.learningStore == "/tmp/data/modernime/learning.sqlite3",
               "learning path uses data home");
    assertTrue(paths.clipboardHistory ==
                   "/tmp/data/modernime/clipboard-history.bin",
               "clipboard history path uses data home");
}

void testDefaultsAndRoundTrip() {
    const auto directory = testDirectory();
    const auto path = directory / "settings.conf";
    const auto missing = modernime::core::SettingsStore::load(path);
    const auto defaults = modernime::core::defaultSettings();
    assertTrue(missing.settings.inputEnabled == defaults.inputEnabled,
               "missing file uses input default");
    assertTrue(missing.settings.defaultMode == defaults.defaultMode,
               "missing file uses mode default");
    assertTrue(missing.settings.toggleKey == defaults.toggleKey,
               "missing file uses toggle default");
    assertTrue(missing.settings.candidatePageSize == defaults.candidatePageSize,
               "missing file uses candidate page size default");
    assertTrue(missing.settings.candidateFontSize == defaults.candidateFontSize,
               "missing file uses candidate font size default");
    assertTrue(missing.settings.clipboardEnabled == defaults.clipboardEnabled,
               "missing file uses clipboard enabled default");
    assertTrue(missing.settings.clipboardTrigger == defaults.clipboardTrigger,
               "missing file uses clipboard trigger default");
    assertTrue(missing.settings.typoCorrectionEnabled &&
                   missing.settings.dynamicPreeditSeparator,
               "missing file enables typo correction and dynamic preedit separator by default");

    auto expected = defaults;
    expected.inputEnabled = false;
    expected.defaultMode = modernime::core::InputMode::English;
    expected.toggleKey = "Alt+Space";
    expected.candidatePageSize = 5;
    expected.candidateFontSize = 24;
    expected.candidateFontFamily = "DejaVu Sans";
    expected.candidateTheme = modernime::core::CandidateTheme::Dark;
    expected.candidateSpacing = modernime::core::CandidateSpacing::Compact;
    expected.numberSelection = false;
    expected.arrowNavigation = false;
    expected.pageNavigation = false;
    expected.learningEnabled = false;
    expected.contextLearningEnabled = false;
    expected.clipboardEnabled = false;
    expected.clipboardTrigger = "B+7";
    expected.characterExtractionEnabled = false;
    expected.typoCorrectionEnabled = false;
    expected.dynamicPreeditSeparator = false;
    std::string error;
    assertTrue(modernime::core::SettingsStore::save(path, expected, &error),
               "settings save succeeds: " + error);

    const auto loaded = modernime::core::SettingsStore::load(path);
    assertTrue(loaded.settings.inputEnabled == expected.inputEnabled,
               "input flag round-trips");
    assertTrue(loaded.settings.defaultMode == expected.defaultMode,
               "mode round-trips");
    assertTrue(loaded.settings.toggleKey == expected.toggleKey,
               "toggle key round-trips");
    assertTrue(loaded.settings.candidatePageSize == expected.candidatePageSize,
               "candidate page size round-trips");
    assertTrue(loaded.settings.candidateFontSize == expected.candidateFontSize,
               "candidate font size round-trips");
    assertTrue(loaded.settings.candidateFontFamily == expected.candidateFontFamily &&
                   loaded.settings.candidateTheme == expected.candidateTheme &&
                   loaded.settings.candidateSpacing == expected.candidateSpacing,
               "candidate font, theme and spacing round-trip");
    assertTrue(loaded.settings.numberSelection == expected.numberSelection &&
                   loaded.settings.arrowNavigation == expected.arrowNavigation &&
                   loaded.settings.pageNavigation == expected.pageNavigation,
               "candidate flags round-trip");
    assertTrue(loaded.settings.learningEnabled == expected.learningEnabled &&
                   loaded.settings.contextLearningEnabled ==
                       expected.contextLearningEnabled,
               "learning flags round-trip");
    assertTrue(loaded.settings.clipboardEnabled == expected.clipboardEnabled &&
                   loaded.settings.clipboardTrigger ==
                       expected.clipboardTrigger,
               "clipboard settings round-trip");
    assertTrue(loaded.settings.characterExtractionEnabled ==
                   expected.characterExtractionEnabled,
               "character extraction round-trips");
    assertTrue(loaded.settings.typoCorrectionEnabled ==
                       expected.typoCorrectionEnabled &&
                   loaded.settings.dynamicPreeditSeparator ==
                       expected.dynamicPreeditSeparator,
               "typo correction and dynamic preedit separator round-trip");
}

void testClientThemeRoundTrip() {
    const auto path = testDirectory() / "settings.conf";
    for (const auto *style : {"minimal", "standard", "textured"}) {
        std::ofstream(path) << "candidate.style=" << style << '\n';
        const auto preset = modernime::core::SettingsStore::load(path);
        assertTrue(preset.diagnostics.empty(), "candidate style is a supported appearance setting");
    }
    {
        std::ofstream input(path);
        input << "appearance.client_theme=jade\n";
    }
    const auto loaded = modernime::core::SettingsStore::load(path);
    assertTrue(loaded.diagnostics.empty(), "client theme is a supported setting");
    assertTrue(loaded.settings.clientTheme == "jade", "client theme loads the selected palette");
    assertTrue(loaded.settings.candidateStyle == modernime::core::CandidateStyle::Standard,
               "old configuration retains the standard candidate style");
    std::string error;
    assertTrue(modernime::core::SettingsStore::save(path, loaded.settings, &error),
               "client theme saves through the settings store");
    std::ifstream output(path);
    const std::string saved((std::istreambuf_iterator<char>(output)), {});
    assertTrue(saved.find("appearance.client_theme=jade") != std::string::npos,
               "client theme survives save and reload");
    for (std::size_t i = 0; i < modernime::core::kCandidateThemes.size(); ++i) {
        auto settings = modernime::core::defaultSettings();
        settings.clientTheme = modernime::core::kClientThemes[i % modernime::core::kClientThemes.size()].key;
        settings.candidateTheme = modernime::core::kCandidateThemes[i].value;
        settings.candidateShape = modernime::core::kCandidateShapes[i % modernime::core::kCandidateShapes.size()].value;
        settings.candidateStyle = modernime::core::kCandidateStyles[i % modernime::core::kCandidateStyles.size()].value;
        assertTrue(modernime::core::SettingsStore::save(path, settings, &error), "appearance preset saves");
        const auto reloaded = modernime::core::SettingsStore::load(path);
        assertTrue(reloaded.diagnostics.empty() && reloaded.settings == settings,
                   "every preset and shape survives real settings serialization");
    }
    auto shaped = modernime::core::defaultSettings();
    const auto originalHash = modernime::core::computeSettingsHash(shaped);
    shaped.candidateShape = modernime::core::CandidateShape::Capsule;
    assertTrue(originalHash != modernime::core::computeSettingsHash(shaped),
               "shape participates in save and runtime application identity");
    shaped = modernime::core::defaultSettings();
    shaped.candidateStyle = modernime::core::CandidateStyle::Textured;
    assertTrue(originalHash != modernime::core::computeSettingsHash(shaped),
               "candidate style participates in runtime application identity");
    shaped.candidateStyle = static_cast<modernime::core::CandidateStyle>(99);
    assertTrue(!modernime::core::validateSettings(shaped).valid, "unknown candidate style cannot be saved");

    auto systemTheme = modernime::core::defaultSettings();
    systemTheme.clientTheme = "system";
    systemTheme.syncCandidateTheme = true;
    systemTheme.onboardingCompleted = true;
    assertTrue(modernime::core::validateSettings(systemTheme).valid,
               "system theme and appearance sync settings validate");
    assertTrue(modernime::core::SettingsStore::save(path, systemTheme, &error),
               "system theme saves: " + error);
    const auto reloadedSystem = modernime::core::SettingsStore::load(path);
    assertTrue(reloadedSystem.isSuccess() && reloadedSystem.settings == systemTheme,
               "system theme, syncCandidateTheme and onboardingCompleted round-trip");

    const auto legacyPath = testDirectory() / "legacy-settings.conf";
    {
        std::ofstream legacyOut(legacyPath);
        legacyOut << "appearance.client_theme=blue\n";
    }
    const auto legacyLoaded = modernime::core::SettingsStore::load(legacyPath);
    assertTrue(legacyLoaded.isSuccess() && legacyLoaded.settings.onboardingCompleted,
               "existing config without client.onboarding_completed defaults onboardingCompleted to true");
}

void testDiagnosticsAndPerKeyFallback() {
    const auto directory = testDirectory();
    const auto path = directory / "settings.conf";
    std::ofstream output(path);
    output << "input.enabled=not-a-bool\n"
           << "input.default_mode=english\n"
           << "input.toggle_key=\n"
           << "learning.enabled=false\n"
           << "clipboard.enabled=false\n"
           << "clipboard.trigger=bad-trigger\n"
           << "unknown.option=true\n";
    output.close();

    const auto loaded = modernime::core::SettingsStore::load(path);
    const auto defaults = modernime::core::defaultSettings();
    assertTrue(loaded.settings.inputEnabled == defaults.inputEnabled,
               "invalid boolean falls back independently");
    assertTrue(loaded.settings.defaultMode ==
                   modernime::core::InputMode::English,
               "valid mode remains applied");
    assertTrue(loaded.settings.toggleKey == defaults.toggleKey,
               "invalid key falls back independently");
    assertTrue(!loaded.settings.learningEnabled,
               "valid learning value remains applied");
    assertTrue(!loaded.settings.clipboardEnabled,
               "valid clipboard flag remains applied");
    assertTrue(loaded.settings.clipboardTrigger == defaults.clipboardTrigger,
               "invalid clipboard trigger falls back independently");
    assertTrue(loaded.diagnostics.size() >= 3,
               "invalid and unknown lines produce diagnostics");
}

void testFailedSavePreservesExistingTarget() {
    const auto directory = testDirectory();
    const auto blockedTarget = directory / "settings.conf";
    std::filesystem::create_directory(blockedTarget);
    const auto marker = blockedTarget / "marker";
    std::ofstream(marker) << "preserve";

    std::string error;
    assertTrue(!modernime::core::SettingsStore::save(
                   blockedTarget, modernime::core::defaultSettings(), &error),
               "save reports replacement failure");
    std::ifstream input(marker);
    std::string content;
    std::getline(input, content);
    assertTrue(content == "preserve", "failed save preserves target data");
}

void testShiftShortcutsRoundTrip() {
    const auto directory = testDirectory();
    const auto path = directory / "shift-settings.conf";
    for (const auto *key : {"Shift_L", "Shift_R"}) {
        auto settings = modernime::core::defaultSettings();
        settings.toggleKey = key;
        std::string error;
        assertTrue(modernime::core::SettingsStore::save(path, settings, &error),
                   "single Shift setting saves: " + error);
        const auto loaded = modernime::core::SettingsStore::load(path);
        assertTrue(loaded.diagnostics.empty(), "Shift reload has no diagnostic");
        assertTrue(loaded.settings.toggleKey == key, "both Shift keys round-trip");
    }
}

void testSharedValidationAcceptsOnlyRuntimeToggleKeys() {
    for (const auto *toggleKey : {"Ctrl+Space", "Alt+Space", "Super+Space",
                                  "Ctrl+Shift+Space", "Shift_L", "Shift_R"}) {
        auto settings = modernime::core::defaultSettings();
        settings.toggleKey = toggleKey;
        const auto validation = modernime::core::validateSettings(settings);
        assertTrue(validation.valid,
                   std::string("runtime toggle key is accepted: ") + toggleKey);
    }

    auto settings = modernime::core::defaultSettings();
    settings.toggleKey = "Ctrl+A";
    const auto unsupported = modernime::core::validateSettings(settings);
    assertTrue(!unsupported.valid, "unsupported runtime toggle key is rejected");
    assertTrue(unsupported.issues.size() == 1,
               "unsupported toggle key produces one validation issue");
    assertTrue(unsupported.issues.front().key == "input.toggle_key",
               "unsupported toggle key identifies its settings field");
    assertTrue(unsupported.issues.front().message.find("仅支持") !=
                   std::string::npos,
               "unsupported toggle key explains the supported choices");
}

void testSharedValidationRejectsInvalidValues() {
    auto settings = modernime::core::defaultSettings();
    settings.toggleKey = "Ctrl Space";
    const auto invalidToggle =
        modernime::core::validateSettings(settings);
    assertTrue(!invalidToggle.valid, "invalid toggle key is rejected");
    assertTrue(invalidToggle.issues.size() == 1,
               "toggle key validation explains the error");
    assertTrue(invalidToggle.issues.front().key == "input.toggle_key",
               "toggle key validation identifies its settings field");

    settings = modernime::core::defaultSettings();
    settings.candidatePageSize = 2;
    const auto invalidPageSize = modernime::core::validateSettings(settings);
    assertTrue(!invalidPageSize.valid, "invalid candidate page size is rejected");

    settings = modernime::core::defaultSettings();
    settings.candidateFontSize = 10;
    const auto invalidFontSize = modernime::core::validateSettings(settings);
    assertTrue(!invalidFontSize.valid, "invalid candidate font size is rejected");

    settings = modernime::core::defaultSettings();
    settings.clipboardTrigger = "bad-trigger";
    const auto invalidClipboard =
        modernime::core::validateSettings(settings);
    assertTrue(!invalidClipboard.valid,
               "invalid clipboard trigger is rejected");
    assertTrue(invalidClipboard.issues.size() == 1,
               "clipboard validation explains the error");
    assertTrue(invalidClipboard.issues.front().key == "clipboard.trigger",
               "clipboard validation identifies its settings field");
}

void testPreserveUnknownKeysAndCommentsAndConflict() {
    const auto directory = testDirectory();
    const auto path = directory / "preserved-settings.conf";
    {
        std::ofstream out(path);
        out << "# A custom user comment\n"
            << "input.enabled=true\n"
            << "unknown.custom_flag=hello_world\n";
    }

    const auto loaded = modernime::core::SettingsStore::load(path);
    assertTrue(!loaded.contentHash.empty(), "content hash is computed on load");
    assertTrue(loaded.rawLines.size() == 3, "raw lines are captured");

    auto updated = loaded.settings;
    updated.inputEnabled = false;

    // Test conflict check with invalid expected hash
    std::string conflictError;
    const bool conflictFailed = modernime::core::SettingsStore::save(
        path, updated, &conflictError, "stale-hash-123456", &loaded.rawLines);
    assertTrue(!conflictFailed, "save fails when expected hash does not match");
    assertTrue(!conflictError.empty(), "conflict error message is returned");

    // Test save with matching hash and rawLines preservation
    std::string saveError;
    const bool saveSuccess = modernime::core::SettingsStore::save(
        path, updated, &saveError, loaded.contentHash, &loaded.rawLines);
    assertTrue(saveSuccess, "save succeeds with matching expected hash: " + saveError);

    // Verify disk content contains the comment and unknown key
    std::ifstream in(path);
    std::string line;
    bool foundComment = false;
    bool foundUnknown = false;
    bool foundUpdatedInput = false;
    while (std::getline(in, line)) {
        if (line.find("# A custom user comment") != std::string::npos) {
            foundComment = true;
        }
        if (line.find("unknown.custom_flag=hello_world") != std::string::npos) {
            foundUnknown = true;
        }
        if (line.find("input.enabled=false") != std::string::npos) {
            foundUpdatedInput = true;
        }
    }
    assertTrue(foundComment, "comments are preserved across save");
    assertTrue(foundUnknown, "unknown keys are preserved across save");
    assertTrue(foundUpdatedInput, "known settings are updated");

    // Test computeSettingsHash sensitivity
    const auto hash1 = modernime::core::computeSettingsHash(loaded.settings);
    const auto hash2 = modernime::core::computeSettingsHash(updated);
    assertTrue(hash1 != hash2, "computeSettingsHash distinguishes modified settings");
}

void testOversizedIntegersAreRejectedWithoutWrapping() {
    const auto directory = testDirectory();
    const auto path = directory / "settings.conf";
    std::ofstream(path) << "candidate.page_size=4294967301\n"
                        << "candidate.font_size=4294967312\n"
                        << "candidate.page_size=9999999999999999999999999999999999999999\n";
    const auto loaded = modernime::core::SettingsStore::load(path);
    const auto defaults = modernime::core::defaultSettings();
    assertTrue(loaded.settings.candidatePageSize == defaults.candidatePageSize &&
                   loaded.settings.candidateFontSize == defaults.candidateFontSize,
               "oversized integers cannot wrap into valid settings values");
    assertTrue(loaded.diagnostics.size() == 3,
               "each oversized integer reports an invalid value");
}

void testSettingsFileStampAndSameMtimeReplacement() {
    const auto directory = testDirectory();
    const auto path = directory / "stamp-test.conf";
    {
        std::ofstream out(path);
        out << "input.enabled=true\n";
    }

    const auto stamp1 = modernime::core::SettingsFileStamp::fromPath(path);
    assertTrue(stamp1.exists, "stamp1 indicates file exists");
    assertTrue(stamp1.inode != 0, "stamp1 has valid inode");
    assertTrue(stamp1.size > 0, "stamp1 has positive size");

    // Load stamp via SettingsStore::load
    const auto load1 = modernime::core::SettingsStore::load(path);
    assertTrue(load1.stamp == stamp1, "load1.stamp matches stamp1");

    // Perform atomic replacement with identical mtime
    const auto tmpPath = directory / "stamp-test.conf.tmp";
    {
        std::ofstream out(tmpPath);
        out << "input.enabled=false\n";
    }
    // Set tmpPath mtime to match path mtime
    std::error_code ec;
    const auto origMtime = std::filesystem::last_write_time(path, ec);
    assertTrue(!ec, "read original last_write_time");
    std::filesystem::last_write_time(tmpPath, origMtime, ec);
    assertTrue(!ec, "set tmp last_write_time");

    // Atomic rename
    std::filesystem::rename(tmpPath, path, ec);
    assertTrue(!ec, "atomic rename succeeds");

    const auto stamp2 = modernime::core::SettingsFileStamp::fromPath(path);
    assertTrue(stamp2.exists, "stamp2 indicates file exists");
    assertTrue(stamp1 != stamp2, "stamp1 and stamp2 differ even with identical mtime");
    assertTrue(stamp1.inode != stamp2.inode, "atomic replacement changed inode");
    assertTrue(stamp1.mtimeSec == stamp2.mtimeSec, "mtime seconds match");

    const auto load2 = modernime::core::SettingsStore::load(path);
    assertTrue(load2.stamp == stamp2, "load2.stamp matches stamp2");
    assertTrue(load2.contentHash != load1.contentHash, "load2 contentHash reflects new content");
    assertTrue(!load2.settings.inputEnabled, "load2 reflects new settings value");

    // Delete file
    std::filesystem::remove(path, ec);
    assertTrue(!ec, "file removed");
    const auto stamp3 = modernime::core::SettingsFileStamp::fromPath(path);
    assertTrue(!stamp3.exists, "stamp3 indicates file missing");
    assertTrue(stamp3 != stamp2, "missing stamp differs from previous stamp");

    const auto load3 = modernime::core::SettingsStore::load(path);
    assertTrue(load3.isMissing(), "load3 reports isMissing after deletion");
    assertTrue(load3.stamp == stamp3, "load3.stamp matches missing stamp");
    assertTrue(load3.contentHash.empty(), "load3 contentHash is empty");

    // Recreate file
    {
        std::ofstream out(path);
        out << "input.enabled=true\n";
    }
    const auto stamp4 = modernime::core::SettingsFileStamp::fromPath(path);
    assertTrue(stamp4.exists, "recreated file has exists=true");
    assertTrue(stamp4 != stamp3, "recreated file differs from missing stamp");

    const auto load4 = modernime::core::SettingsStore::load(path);
    assertTrue(load4.isSuccess(), "load4 reports isSuccess after recreation");
    assertTrue(load4.stamp == stamp4, "load4.stamp matches recreated stamp");
    assertTrue(!load4.contentHash.empty(), "load4 contentHash is non-empty");
    assertTrue(load4.settings.inputEnabled, "load4 reflects recreated settings");
}

void testSettingsApplicationVersion() {
    modernime::core::SettingsApplicationVersion v1{"hash_alpha", 1};
    modernime::core::SettingsApplicationVersion v2{"hash_alpha", 1};
    modernime::core::SettingsApplicationVersion v3{"hash_beta", 1};
    modernime::core::SettingsApplicationVersion v4{"hash_alpha", 2};

    assertTrue(v1 == v2, "identical hash and generation compare equal");
    assertTrue(v1 != v3, "differing hash compares not equal");
    assertTrue(v1 != v4, "differing generation compares not equal");
}

void testSpacePathHandlingAndXdgBoundary() {
    const auto pathsWithSpaces = modernime::core::SettingsPaths::fromEnvironment(
        "/opt/modern ime/custom cfg",
        "/opt/modern ime/custom data",
        "/home/wsl/user with spaces");

    assertTrue(pathsWithSpaces.settingsFile ==
                   "/opt/modern ime/custom cfg/modernime/settings.conf",
               "settingsFile preserves spaces in XDG_CONFIG_HOME");
    assertTrue(pathsWithSpaces.userDictionary ==
                   "/opt/modern ime/custom data/modernime/user-dictionary.txt",
               "userDictionary preserves spaces in XDG_DATA_HOME");
    assertTrue(pathsWithSpaces.learningStore ==
                   "/opt/modern ime/custom data/modernime/learning.sqlite3",
               "learningStore preserves spaces in XDG_DATA_HOME");
    assertTrue(pathsWithSpaces.runtimeState ==
                   "/opt/modern ime/custom cfg/modernime/runtime.state",
               "runtimeState preserves spaces in XDG_CONFIG_HOME");

    const auto fallbackPaths = modernime::core::SettingsPaths::fromEnvironment(
        "", "", "/home/wsl/user with spaces");
    assertTrue(fallbackPaths.settingsFile ==
                   "/home/wsl/user with spaces/.config/modernime/settings.conf",
               "empty XDG_CONFIG_HOME falls back to home/.config");
    assertTrue(fallbackPaths.learningStore ==
                   "/home/wsl/user with spaces/.local/share/modernime/learning.sqlite3",
               "empty XDG_DATA_HOME falls back to home/.local/share");
}

void testConsistentSingleSnapshotRead() {
    const auto directory = testDirectory();
    const auto path = directory / "settings_snapshot.conf";
    {
        std::ofstream out(path);
        out << "input.enabled=false\n"
            << "candidate.font_size=24\n"
            << "candidate.page_size=7\n";
    }
    const auto res = modernime::core::SettingsStore::load(path);
    assertTrue(res.isSuccess(), "consistent read is successful");
    assertTrue(res.status == modernime::core::SettingsLoadStatus::Success, "status is Success");
    assertTrue(!res.contentHash.empty(), "contentHash is not empty");
    assertTrue(res.contentHash == modernime::core::computeFileContentHash(path), "hash matches computeFileContentHash");
    assertTrue(res.stamp == modernime::core::SettingsFileStamp::fromPath(path), "stamp matches file stamp");
    assertTrue(!res.settings.inputEnabled, "inputEnabled is false");
    assertTrue(res.settings.candidateFontSize == 24, "font size is 24");
    assertTrue(res.settings.candidatePageSize == 7, "page size is 7");
}

void testIoErrorAndMissingFileDifferentiated() {
    const auto directory = testDirectory();
    const auto missingPath = directory / "missing_target.conf";
    const auto missing = modernime::core::SettingsStore::load(missingPath);
    assertTrue(missing.isMissing(), "missing file reports isMissing");
    assertTrue(!missing.isSuccess() && !missing.isIoError(), "missing is neither success nor io error");
    assertTrue(!missing.stamp.exists, "missing stamp exists is false");
    assertTrue(missing.contentHash.empty(), "missing contentHash is empty");

    const auto unreadablePath = directory / "unreadable_target.conf";
    {
        std::ofstream out(unreadablePath);
        out << "input.enabled=false\n";
    }
    ::chmod(unreadablePath.c_str(), 0000);
    const auto ioErr = modernime::core::SettingsStore::load(unreadablePath);
    ::chmod(unreadablePath.c_str(), 0600); // restore for cleanup
    assertTrue(ioErr.isIoError(), "unreadable file reports isIoError");
    assertTrue(!ioErr.isSuccess() && !ioErr.isMissing(), "io error is neither success nor missing");
    assertTrue(ioErr.contentHash.empty(), "io error contentHash is empty");
    assertTrue(!ioErr.diagnostics.empty(), "io error has diagnostics");
}

void testUnknownKeysReturnSuccessWithDiagnostics() {
    const auto directory = testDirectory();
    const auto path = directory / "unknown_keys.conf";
    {
        std::ofstream out(path);
        out << "# A comment line\n"
            << "input.enabled=true\n"
            << "custom_unknown_key=custom_value\n"
            << "candidate.font_size=18\n";
    }
    const auto res = modernime::core::SettingsStore::load(path);
    assertTrue(res.isSuccess(), "file with unknown keys still reports isSuccess");
    assertTrue(!res.contentHash.empty(), "contentHash is generated");
    assertTrue(!res.diagnostics.empty(), "diagnostics record unknown key warning");
    assertTrue(res.settings.inputEnabled, "known settings parsed properly");
    assertTrue(res.settings.candidateFontSize == 18, "font size parsed properly");
    assertTrue(res.rawLines.size() == 4, "all raw lines preserved");
}

void testSettingsStoreSaveWithResultTruthReceipt() {
    using namespace modernime::core;

    const auto directory = testDirectory();
    const auto path = directory / "receipt_test.conf";

    auto settings = defaultSettings();
    settings.candidatePageSize = 7;
    settings.toggleKey = "Ctrl+Shift+Space";

    // 1. Initial save with result
    const auto receipt1 = SettingsStore::saveWithResult(path, settings);
    assertTrue(receipt1.status == SettingsSaveStatus::Saved, "initial save succeeds with Saved status");
    assertTrue(!receipt1.contentHash.empty(), "receipt returns non-empty contentHash");
    assertTrue(receipt1.contentHash == computeFileContentHash(path), "receipt hash matches file content hash");
    assertTrue(receipt1.settings.candidatePageSize == 7, "receipt returns matching settings");
    assertTrue(!receipt1.rawLines.empty(), "receipt returns raw lines");
    assertTrue(receipt1.stamp.exists, "receipt stamp exists");

    // 2. Modify disk externally
    {
        std::ofstream ext(path, std::ios::app);
        ext << "# external modification\n";
    }
    const auto externalDiskHash = computeFileContentHash(path);
    assertTrue(externalDiskHash != receipt1.contentHash, "external hash differs from original");

    // 3. Save with old expected hash -> Conflict
    auto draft = settings;
    draft.candidatePageSize = 5;
    const auto conflictReceipt = SettingsStore::saveWithResult(path, draft, receipt1.contentHash);
    assertTrue(conflictReceipt.status == SettingsSaveStatus::Conflict, "conflict detected when expectedHash does not match");
    assertTrue(!conflictReceipt.error.empty(), "conflict returns error message");
    assertTrue(conflictReceipt.currentDiskHash == externalDiskHash, "conflict receipt returns current disk hash");
    assertTrue(!conflictReceipt.currentDiskRawLines.empty(), "conflict receipt returns current disk raw lines");

    // Verify disk content was NOT overwritten
    const auto diskAfterConflict = SettingsStore::load(path);
    assertTrue(diskAfterConflict.settings.candidatePageSize == 7, "disk still retains previous settings, not draft");
    assertTrue(diskAfterConflict.contentHash == externalDiskHash, "disk retains external hash");
}

} // namespace

void testFuzzyPinyinRoundTrip() {
    const auto directory = testDirectory();
    const auto file = directory / "settings.conf";
    auto defaults = modernime::core::defaultSettings();
    for (const auto &scheme : modernime::core::kPinyinSchemes) {
        auto edited = defaults;
        edited.pinyinScheme = scheme.scheme;
        assertTrue(modernime::core::SettingsStore::save(file, edited), "save pinyin scheme");
        assertTrue(modernime::core::SettingsStore::load(file).settings == edited, "pinyin scheme roundtrip");
    }
    std::ofstream(file) << "input.enabled=true\n";
    assertTrue(modernime::core::SettingsStore::load(file).settings.fuzzyPinyin == defaults.fuzzyPinyin,
               "old settings retain all six fuzzy groups");
    for (const auto &option : modernime::core::kFuzzyPinyinOptions) {
        auto edited = defaults;
        edited.fuzzyPinyin.*option.member = false;
        assertTrue(modernime::core::computeSettingsHash(edited) != modernime::core::computeSettingsHash(defaults),
                   "each fuzzy option participates in settings identity");
        assertTrue(modernime::core::SettingsStore::save(file, edited), "save fuzzy option");
        assertTrue(modernime::core::SettingsStore::load(file).settings == edited,
                   "each fuzzy option survives save and reopen independently");
    }
    std::ofstream(file) << "pinyin.fuzzy_z_zh=invalid\npinyin.fuzzy_l_n=false\n";
    const auto invalid = modernime::core::SettingsStore::load(file);
    assertTrue(!invalid.diagnostics.empty() && invalid.settings.fuzzyPinyin.zZh &&
                   !invalid.settings.fuzzyPinyin.lN,
               "invalid fuzzy value falls back per key without losing valid settings");
    std::filesystem::remove_all(directory);
}

void testTypingSettings() {
    const auto directory = testDirectory();
    const auto path = directory / "settings.conf";
    auto settings = modernime::core::defaultSettings();
    settings.autoPairPunctuation = false;
    settings.smartPunctuation = false;
    settings.underscoreStyle = modernime::core::UnderscoreStyle::Ascii;
    settings.punctuationOverrides = {{'_', "_"}, {'/', "/"}, {'=', "="}};
    settings.appInputModes = {{"org.gnome.TextEditor", modernime::core::InputMode::Chinese},
                              {"code", modernime::core::InputMode::English}};
    settings.rememberModePerApp = true;
    settings.undoCommitEnabled = false;
    settings.temporaryEnglishEnabled = false;
    settings.componentLookupEnabled = false;
    settings.calculatorEnabled = false;
    settings.symbolSearchEnabled = false;
    settings.symbolFavorites = {"→", "℃", "="};
    settings.candidatePins = {{modernime::core::PinyinScheme::Full, "shi", "试", "shi"},
                              {modernime::core::PinyinScheme::Xiaohe, "ui", "是", "shi"}};
    assertTrue(modernime::core::SettingsStore::save(path, settings), "save typing settings");
    const auto loaded = modernime::core::SettingsStore::load(path);
    assertTrue(loaded.diagnostics.empty() && loaded.settings == settings, "typing settings round-trip with exact app identifiers and literal equals");
    auto edited = loaded.settings;
    edited.appInputModes.erase("code"); edited.punctuationOverrides.erase('_');
    edited.candidatePins.erase(edited.candidatePins.begin());
    edited.symbolFavorites.erase("→");
    const auto saved = modernime::core::SettingsStore::saveWithResult(path, edited,
        modernime::core::SettingsExpectedBaseline::fromLoadResult(loaded), &loaded.rawLines);
    assertTrue(saved.status == modernime::core::SettingsSaveStatus::Saved &&
                   modernime::core::SettingsStore::load(path).settings == edited,
               "deleting dynamic rules removes preserved old lines");
    auto duplicate = edited;
    duplicate.candidatePins.push_back(duplicate.candidatePins.front());
    assertTrue(!modernime::core::validateSettings(duplicate).valid, "duplicate pin scope rejected");
    edited.punctuationOverrides['_'] = "bad\ntext";
    assertTrue(!modernime::core::validateSettings(edited).valid, "multiline punctuation rejected");
    std::ofstream(path) << "punctuation.map.95=_\npunctuation.map.65=字\ninput.app.code=invalid\npunctuation.underscore=wrong\n";
    const auto invalid = modernime::core::SettingsStore::load(path);
    assertTrue(invalid.settings.punctuationOverrides.at('_') == "_" && invalid.settings.appInputModes.empty() &&
                   invalid.diagnostics.size() == 3, "bad rules do not discard valid punctuation map");
    std::filesystem::remove_all(directory);
}

int main() {
    testTypingSettings();
    testFuzzyPinyinRoundTrip();
    testOversizedIntegersAreRejectedWithoutWrapping();
    testPaths();
    testDefaultsAndRoundTrip();
    testClientThemeRoundTrip();
    testDiagnosticsAndPerKeyFallback();
    testFailedSavePreservesExistingTarget();
    testSharedValidationAcceptsOnlyRuntimeToggleKeys();
    testShiftShortcutsRoundTrip();
    testSharedValidationRejectsInvalidValues();
    testPreserveUnknownKeysAndCommentsAndConflict();
    testSettingsFileStampAndSameMtimeReplacement();
    testSettingsApplicationVersion();
    testSpacePathHandlingAndXdgBoundary();
    testConsistentSingleSnapshotRead();
    testIoErrorAndMissingFileDifferentiated();
    testUnknownKeysReturnSuccessWithDiagnostics();
    testSettingsStoreSaveWithResultTruthReceipt();
    return EXIT_SUCCESS;
}
