import QtQuick
import QtQuick.Layouts
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.components as PlasmaComponents
import org.kde.kirigami as Kirigami
import org.kde.notification
import com.github.loofi.aiusagemonitor 1.0

PlasmoidItem {
    id: root

    switchWidth: Kirigami.Units.gridUnit * 12
    switchHeight: Kirigami.Units.gridUnit * 12

    toolTipMainText: i18n("AI Usage Monitor")
    toolTipSubText: {
        var lines = [];
        var providers = root.allProviders;
        for (var i = 0; i < providers.length; i++) {
            var p = providers[i];
            if (p.enabled && p.backend.connected) {
                var info = p.name + ": ";
                if (p.configKey === "loofi") {
                    info += (p.backend.activeModel || i18n("No model")) + " | ";
                    info += (p.backend.trainingStage || i18n("idle")) + " | ";
                    info += i18n("GPU %1%", Math.round(Math.max(0, p.backend.gpuMemoryPct || 0))) + " | ";
                    info += i18n("%1 req/24h", formatCompactMetric(p.backend.requestCount || 0));
                } else {
                    if (p.backend.cost > 0)
                        info += "$" + p.backend.cost.toFixed(2) + " | ";
                    info += p.backend.rateLimitRequestsRemaining + " req left";
                }
                lines.push(info);
            }
        }
        return lines.length > 0 ? lines.join("\n") : i18n("Click to configure providers");
    }

    // Expose backends to child QML components
    property alias openai: openaiBackend
    property alias anthropic: anthropicBackend
    property alias google: googleBackend
    property alias mistral: mistralBackend
    property alias deepseek: deepseekBackend
    property alias groq: groqBackend
    property alias xai: xaiBackend
    property alias openrouter: openrouterBackend
    property alias together: togetherBackend
    property alias cohere: cohereBackend
    property alias googleveo: googleveoBackend
    property alias azure: azureBackend
    property alias loofi: loofiBackend
    property alias ollama: ollamaBackend
    property alias usageDb: usageDatabase

    // Subscription tool monitors
    property alias claudeCode: claudeCodeMonitor
    property alias openCode: openCodeMonitor
    property alias codexCli: codexCliMonitor
    property alias copilot: copilotMonitor
    property alias antigravity: antigravityMonitor
    property alias cursor: cursorMonitor
    property alias windsurf: windsurfMonitor

    readonly property string brandedNotificationIcon: "com.github.loofi.aiusagemonitor"
    readonly property string warningNotificationIcon: "dialog-warning"
    readonly property string errorNotificationIcon: "dialog-error"

    // Mirror per-applet configuration to/from SharedSettings (~/.config/plasma_ai_usage_monitorrc)
    SettingsMirror {
        id: settingsMirror
        configuration: Plasmoid.configuration
    }

    // Notification de-duplication. See NotificationGate.qml: an alert fires once
    // per occurrence and only re-arms when the condition clears.
    NotificationGate {
        id: gate
        cooldownMinutes: plasmoid.configuration.notificationCooldownMinutes
        dndStartHour: plasmoid.configuration.dndStartHour
        dndEndHour: plasmoid.configuration.dndEndHour
    }

    // ── Secrets Manager (KWallet) ──
    SecretsManager {
        id: secrets

        onWalletOpenChanged: {
            if (walletOpen) {
                loadApiKeys();
            }
        }
    }

    // ── Usage Database (SQLite) ──
    UsageDatabase {
        id: usageDatabase
        enabled: plasmoid.configuration.historyEnabled
        retentionDays: plasmoid.configuration.historyRetentionDays
    }

    // ── C++ Provider Backends ──

    OpenAIProvider {
        id: openaiBackend
        model: plasmoid.configuration.openaiModel
        projectId: plasmoid.configuration.openaiProjectId
        customBaseUrl: plasmoid.configuration.openaiCustomBaseUrl
        dailyBudget: plasmoid.configuration.openaiDailyBudget / 100.0
        monthlyBudget: plasmoid.configuration.openaiMonthlyBudget / 100.0
        budgetWarningPercent: plasmoid.configuration.budgetWarningPercent
    }

    AzureOpenAIProvider {
        id: azureBackend
        model: plasmoid.configuration.azureModel
        deploymentId: plasmoid.configuration.azureDeploymentId
        customBaseUrl: plasmoid.configuration.azureCustomBaseUrl
        dailyBudget: plasmoid.configuration.azureDailyBudget / 100.0
        monthlyBudget: plasmoid.configuration.azureMonthlyBudget / 100.0
        budgetWarningPercent: plasmoid.configuration.budgetWarningPercent
    }

    AnthropicProvider {
        id: anthropicBackend
        model: plasmoid.configuration.anthropicModel
        customBaseUrl: plasmoid.configuration.anthropicCustomBaseUrl
        dailyBudget: plasmoid.configuration.anthropicDailyBudget / 100.0
        monthlyBudget: plasmoid.configuration.anthropicMonthlyBudget / 100.0
        budgetWarningPercent: plasmoid.configuration.budgetWarningPercent
    }

    GoogleProvider {
        id: googleBackend
        model: plasmoid.configuration.googleModel
        tier: plasmoid.configuration.googleTier
        customBaseUrl: plasmoid.configuration.googleCustomBaseUrl
        dailyBudget: plasmoid.configuration.googleDailyBudget / 100.0
        monthlyBudget: plasmoid.configuration.googleMonthlyBudget / 100.0
        budgetWarningPercent: plasmoid.configuration.budgetWarningPercent
    }

    MistralProvider {
        id: mistralBackend
        model: plasmoid.configuration.mistralModel
        customBaseUrl: plasmoid.configuration.mistralCustomBaseUrl
        dailyBudget: plasmoid.configuration.mistralDailyBudget / 100.0
        monthlyBudget: plasmoid.configuration.mistralMonthlyBudget / 100.0
        budgetWarningPercent: plasmoid.configuration.budgetWarningPercent
    }

    DeepSeekProvider {
        id: deepseekBackend
        model: plasmoid.configuration.deepseekModel
        customBaseUrl: plasmoid.configuration.deepseekCustomBaseUrl
        dailyBudget: plasmoid.configuration.deepseekDailyBudget / 100.0
        monthlyBudget: plasmoid.configuration.deepseekMonthlyBudget / 100.0
        budgetWarningPercent: plasmoid.configuration.budgetWarningPercent
    }

    GroqProvider {
        id: groqBackend
        model: plasmoid.configuration.groqModel
        customBaseUrl: plasmoid.configuration.groqCustomBaseUrl
        dailyBudget: plasmoid.configuration.groqDailyBudget / 100.0
        monthlyBudget: plasmoid.configuration.groqMonthlyBudget / 100.0
        budgetWarningPercent: plasmoid.configuration.budgetWarningPercent
    }

    XAIProvider {
        id: xaiBackend
        model: plasmoid.configuration.xaiModel
        customBaseUrl: plasmoid.configuration.xaiCustomBaseUrl
        dailyBudget: plasmoid.configuration.xaiDailyBudget / 100.0
        monthlyBudget: plasmoid.configuration.xaiMonthlyBudget / 100.0
        budgetWarningPercent: plasmoid.configuration.budgetWarningPercent
    }

    OpenRouterProvider {
        id: openrouterBackend
        model: plasmoid.configuration.openrouterModel
        customBaseUrl: plasmoid.configuration.openrouterCustomBaseUrl
        dailyBudget: plasmoid.configuration.openrouterDailyBudget / 100.0
        monthlyBudget: plasmoid.configuration.openrouterMonthlyBudget / 100.0
        budgetWarningPercent: plasmoid.configuration.budgetWarningPercent
    }

    TogetherProvider {
        id: togetherBackend
        model: plasmoid.configuration.togetherModel
        customBaseUrl: plasmoid.configuration.togetherCustomBaseUrl
        dailyBudget: plasmoid.configuration.togetherDailyBudget / 100.0
        monthlyBudget: plasmoid.configuration.togetherMonthlyBudget / 100.0
        budgetWarningPercent: plasmoid.configuration.budgetWarningPercent
    }

    CohereProvider {
        id: cohereBackend
        model: plasmoid.configuration.cohereModel
        customBaseUrl: plasmoid.configuration.cohereCustomBaseUrl
        dailyBudget: plasmoid.configuration.cohereDailyBudget / 100.0
        monthlyBudget: plasmoid.configuration.cohereMonthlyBudget / 100.0
        budgetWarningPercent: plasmoid.configuration.budgetWarningPercent
    }

    GoogleVeoProvider {
        id: googleveoBackend
        model: plasmoid.configuration.googleveoModel
        tier: plasmoid.configuration.googleveoTier
        customBaseUrl: plasmoid.configuration.googleveoCustomBaseUrl
        dailyBudget: plasmoid.configuration.googleveoDailyBudget / 100.0
        monthlyBudget: plasmoid.configuration.googleveoMonthlyBudget / 100.0
        budgetWarningPercent: plasmoid.configuration.budgetWarningPercent
    }

    LoofiServerProvider {
        id: loofiBackend
        customBaseUrl: plasmoid.configuration.loofiServerUrl
    }

    OllamaProvider {
        id: ollamaBackend
        customBaseUrl: plasmoid.configuration.ollamaServerUrl
    }

    // ── Subscription Tool Monitors ──

    // Browser cookie extractor for sync
    BrowserCookieExtractor {
        id: browserCookies
        browserType: plasmoid.configuration.browserSyncBrowser
        selectedFirefoxProfile: plasmoid.configuration.browserSyncProfile
    }

    // Browser sync timer
    Timer {
        id: browserSyncTimer
        interval: Math.max(60, plasmoid.configuration.browserSyncInterval) * 1000
        running: plasmoid.configuration.browserSyncEnabled
        repeat: true
        onTriggered: performBrowserSync()
    }

    ClaudeCodeMonitor {
        id: claudeCodeMonitor
        enabled: plasmoid.configuration.claudeCodeEnabled
        usageLimit: plasmoid.configuration.claudeCodeCustomLimit

        Component.onCompleted: {
            checkToolInstalled();
            syncEnabled = Qt.binding(function() { return plasmoid.configuration.browserSyncEnabled; });
            // Set plan from config index
            var plans = availablePlans();
            var idx = plasmoid.configuration.claudeCodePlan;
            if (idx >= 0 && idx < plans.length) {
                planTier = plans[idx];
                if (usageLimit === 0) usageLimit = defaultLimitForPlan(plans[idx]);
                if (hasSecondaryLimit) secondaryUsageLimit = defaultSecondaryLimitForPlan(plans[idx]);
            }
        }

        onLimitWarning: function(tool, percent) {
            handleToolLimitWarning(tool, percent);
        }
        onLimitReached: function(tool) {
            handleToolLimitReached(tool);
        }
        onSyncDiagnostic: function(toolName, code, message) {
            handleToolSyncDiagnostic(toolName, code, message);
        }
        onSyncCompleted: function(success, message) {
            handleToolSyncCompleted(claudeCodeMonitor, success);
        }
        onUsageUpdated: {
            recordToolUsageSnapshot(claudeCodeMonitor);
        }
    }

    OpenCodeMonitor {
        id: openCodeMonitor
        enabled: plasmoid.configuration.openCodeEnabled
        usageLimit: plasmoid.configuration.openCodeCustomLimit

        Component.onCompleted: {
            checkToolInstalled();
            syncEnabled = Qt.binding(function() { return plasmoid.configuration.browserSyncEnabled; });
            var plans = availablePlans();
            var idx = plasmoid.configuration.openCodePlan;
            if (idx >= 0 && idx < plans.length) {
                planTier = plans[idx];
                if (usageLimit === 0) usageLimit = defaultLimitForPlan(plans[idx]);
                if (hasSecondaryLimit) secondaryUsageLimit = defaultSecondaryLimitForPlan(plans[idx]);
            }
        }

        onLimitWarning: function(tool, percent) {
            handleToolLimitWarning(tool, percent);
        }
        onLimitReached: function(tool) {
            handleToolLimitReached(tool);
        }
        onUsageUpdated: {
            recordToolUsageSnapshot(openCodeMonitor);
        }
    }

    CodexCliMonitor {
        id: codexCliMonitor
        enabled: plasmoid.configuration.codexEnabled

        property Binding configuredLimit: Binding {
            target: codexCliMonitor
            property: "usageLimit"
            value: plasmoid.configuration.codexCustomLimit > 0
                ? plasmoid.configuration.codexCustomLimit : codexCliMonitor.defaultLimitForPlan(codexCliMonitor.planTier)
            when: isNaN(codexCliMonitor.lastSyncTime.getTime())
            restoreMode: Binding.RestoreNone
        }

        Component.onCompleted: {
            checkToolInstalled();
            syncEnabled = Qt.binding(function() { return plasmoid.configuration.browserSyncEnabled; });
            var plans = availablePlans();
            var idx = plasmoid.configuration.codexPlan;
            if (idx >= 0 && idx < plans.length) {
                planTier = plans[idx];
                if (usageLimit === 0) usageLimit = defaultLimitForPlan(plans[idx]);
                if (hasSecondaryLimit) secondaryUsageLimit = defaultSecondaryLimitForPlan(plans[idx]);
            }
        }

        onLimitWarning: function(tool, percent) {
            handleToolLimitWarning(tool, percent);
        }
        onLimitReached: function(tool) {
            handleToolLimitReached(tool);
        }
        onSyncDiagnostic: function(toolName, code, message) {
            handleToolSyncDiagnostic(toolName, code, message);
        }
        onSyncCompleted: function(success, message) {
            handleToolSyncCompleted(codexCliMonitor, success);
        }
        onUsageUpdated: {
            recordToolUsageSnapshot(codexCliMonitor);
        }
    }

    CopilotMonitor {
        id: copilotMonitor
        enabled: plasmoid.configuration.copilotEnabled
        usageLimit: plasmoid.configuration.copilotCustomLimit
        orgName: plasmoid.configuration.copilotOrgName

        Component.onCompleted: {
            checkToolInstalled();
            var plans = availablePlans();
            var idx = plasmoid.configuration.copilotPlan;
            if (idx >= 0 && idx < plans.length) {
                planTier = plans[idx];
                if (usageLimit === 0) usageLimit = defaultLimitForPlan(plans[idx]);
            }
            // Load GitHub token from KWallet
            if (secrets.walletOpen && secrets.hasKey("copilot_github")) {
                githubToken = secrets.getKey("copilot_github");
            }
            // Fetch org metrics if configured
            fetchOrgMetrics();
        }

        onLimitWarning: function(tool, percent) {
            handleToolLimitWarning(tool, percent);
        }
        onLimitReached: function(tool) {
            handleToolLimitReached(tool);
        }
        onSyncDiagnostic: function(toolName, code, message) {
            handleToolSyncDiagnostic(toolName, code, message);
        }
        onSyncCompleted: function(success, message) {
            handleToolSyncCompleted(copilotMonitor, success);
        }
        onUsageUpdated: {
            recordToolUsageSnapshot(copilotMonitor);
        }
    }

    CursorMonitor {
        id: cursorMonitor
        enabled: plasmoid.configuration.cursorEnabled
        usageLimit: plasmoid.configuration.cursorCustomLimit

        Component.onCompleted: {
            checkToolInstalled();
            var plans = availablePlans();
            var idx = plasmoid.configuration.cursorPlan;
            if (idx >= 0 && idx < plans.length) {
                planTier = plans[idx];
                if (usageLimit === 0) usageLimit = defaultLimitForPlan(plans[idx]);
            }
        }

        onLimitWarning: function(tool, percent) {
            handleToolLimitWarning(tool, percent);
        }
        onLimitReached: function(tool) {
            handleToolLimitReached(tool);
        }
        onUsageUpdated: {
            recordToolUsageSnapshot(cursorMonitor);
        }
    }

    WindsurfMonitor {
        id: windsurfMonitor
        enabled: plasmoid.configuration.windsurfEnabled
        usageLimit: plasmoid.configuration.windsurfCustomLimit

        Component.onCompleted: {
            checkToolInstalled();
            var plans = availablePlans();
            var idx = plasmoid.configuration.windsurfPlan;
            if (idx >= 0 && idx < plans.length) {
                planTier = plans[idx];
                if (usageLimit === 0) usageLimit = defaultLimitForPlan(plans[idx]);
            }
        }

        onLimitWarning: function(tool, percent) {
            handleToolLimitWarning(tool, percent);
        }
        onLimitReached: function(tool) {
            handleToolLimitReached(tool);
        }
        onUsageUpdated: {
            recordToolUsageSnapshot(windsurfMonitor);
        }
    }

    AntigravityMonitor {
        id: antigravityMonitor
        enabled: plasmoid.configuration.antigravityEnabled

        Component.onCompleted: {
            checkToolInstalled();
            var plans = availablePlans();
            var idx = plasmoid.configuration.antigravityPlan;
            if (idx >= 0 && idx < plans.length) {
                planTier = plans[idx];
            }
        }

        onLimitWarning: function(tool, percent) {
            handleToolLimitWarning(tool, percent);
        }
        onLimitReached: function(tool) {
            handleToolLimitReached(tool);
        }
        onSyncDiagnostic: function(toolName, code, message) {
            handleToolSyncDiagnostic(toolName, code, message);
        }
        onSyncCompleted: function(success, message) {
            handleToolSyncCompleted(antigravityMonitor, success);
        }
        onUsageUpdated: {
            recordToolUsageSnapshot(antigravityMonitor);
        }
    }

    // ── Subscription Notification ──

    Notification {
        id: subscriptionNotification
        componentName: "plasma_applet_com.github.loofi.aiusagemonitor"
        eventId: "quotaWarning"
        title: i18n("AI Usage Monitor - Subscription")
        iconName: root.warningNotificationIcon
    }

    // ── KDE Notifications ──

    Notification {
        id: warningNotification
        componentName: "plasma_applet_com.github.loofi.aiusagemonitor"
        eventId: "quotaWarning"
        title: i18n("AI Usage Monitor")
        iconName: root.warningNotificationIcon
    }

    Notification {
        id: errorNotification
        componentName: "plasma_applet_com.github.loofi.aiusagemonitor"
        eventId: "apiError"
        title: i18n("AI Usage Monitor")
        iconName: root.errorNotificationIcon
    }

    Notification {
        id: budgetNotification
        componentName: "plasma_applet_com.github.loofi.aiusagemonitor"
        eventId: "budgetWarning"
        title: i18n("AI Usage Monitor - Budget")
        iconName: root.brandedNotificationIcon
    }

    Notification {
        id: connectionNotification
        componentName: "plasma_applet_com.github.loofi.aiusagemonitor"
        eventId: "providerDisconnected"
        title: i18n("AI Usage Monitor")
        iconName: root.brandedNotificationIcon
    }

    // ── UI Representations ──

    compactRepresentation: CompactRepresentation {}
    fullRepresentation: FullRepresentation {}

    // ── Refresh Timers ──

    // Helper to get effective interval for a provider (0 = use global)
    function effectiveInterval(providerInterval) {
        return (providerInterval > 0 ? providerInterval : plasmoid.configuration.refreshInterval) * 1000;
    }

    function canRefreshBackend(backend, requiresApiKey) {
        return backend && (!requiresApiKey || backend.hasApiKey());
    }

    // Per-provider refresh timers
    Timer {
        id: openaiRefreshTimer
        interval: effectiveInterval(plasmoid.configuration.openaiRefreshInterval)
        running: plasmoid.configuration.openaiEnabled
        repeat: true
        onTriggered: {
            if (canRefreshBackend(openaiBackend, true)) openaiBackend.refresh();
        }
    }
    Timer {
        id: anthropicRefreshTimer
        interval: effectiveInterval(plasmoid.configuration.anthropicRefreshInterval)
        running: plasmoid.configuration.anthropicEnabled
        repeat: true
        onTriggered: {
            if (canRefreshBackend(anthropicBackend, true)) anthropicBackend.refresh();
        }
    }
    Timer {
        id: googleRefreshTimer
        interval: effectiveInterval(plasmoid.configuration.googleRefreshInterval)
        running: plasmoid.configuration.googleEnabled
        repeat: true
        onTriggered: {
            if (canRefreshBackend(googleBackend, true)) googleBackend.refresh();
        }
    }
    Timer {
        id: mistralRefreshTimer
        interval: effectiveInterval(plasmoid.configuration.mistralRefreshInterval)
        running: plasmoid.configuration.mistralEnabled
        repeat: true
        onTriggered: {
            if (canRefreshBackend(mistralBackend, true)) mistralBackend.refresh();
        }
    }
    Timer {
        id: deepseekRefreshTimer
        interval: effectiveInterval(plasmoid.configuration.deepseekRefreshInterval)
        running: plasmoid.configuration.deepseekEnabled
        repeat: true
        onTriggered: {
            if (canRefreshBackend(deepseekBackend, true)) deepseekBackend.refresh();
        }
    }
    Timer {
        id: groqRefreshTimer
        interval: effectiveInterval(plasmoid.configuration.groqRefreshInterval)
        running: plasmoid.configuration.groqEnabled
        repeat: true
        onTriggered: {
            if (canRefreshBackend(groqBackend, true)) groqBackend.refresh();
        }
    }
    Timer {
        id: xaiRefreshTimer
        interval: effectiveInterval(plasmoid.configuration.xaiRefreshInterval)
        running: plasmoid.configuration.xaiEnabled
        repeat: true
        onTriggered: {
            if (canRefreshBackend(xaiBackend, true)) xaiBackend.refresh();
        }
    }
    Timer {
        id: openrouterRefreshTimer
        interval: effectiveInterval(plasmoid.configuration.openrouterRefreshInterval)
        running: plasmoid.configuration.openrouterEnabled
        repeat: true
        onTriggered: {
            if (canRefreshBackend(openrouterBackend, true)) openrouterBackend.refresh();
        }
    }
    Timer {
        id: togetherRefreshTimer
        interval: effectiveInterval(plasmoid.configuration.togetherRefreshInterval)
        running: plasmoid.configuration.togetherEnabled
        repeat: true
        onTriggered: {
            if (canRefreshBackend(togetherBackend, true)) togetherBackend.refresh();
        }
    }
    Timer {
        id: cohereRefreshTimer
        interval: effectiveInterval(plasmoid.configuration.cohereRefreshInterval)
        running: plasmoid.configuration.cohereEnabled
        repeat: true
        onTriggered: {
            if (canRefreshBackend(cohereBackend, true)) cohereBackend.refresh();
        }
    }
    Timer {
        id: googleveoRefreshTimer
        interval: effectiveInterval(plasmoid.configuration.googleveoRefreshInterval)
        running: plasmoid.configuration.googleveoEnabled
        repeat: true
        onTriggered: {
            if (canRefreshBackend(googleveoBackend, true)) googleveoBackend.refresh();
        }
    }
    Timer {
        id: azureRefreshTimer
        interval: effectiveInterval(plasmoid.configuration.azureRefreshInterval)
        running: plasmoid.configuration.azureEnabled
        repeat: true
        onTriggered: {
            if (canRefreshBackend(azureBackend, true)) azureBackend.refresh();
        }
    }
    Timer {
        id: loofiRefreshTimer
        interval: effectiveInterval(plasmoid.configuration.loofiRefreshInterval)
        running: plasmoid.configuration.loofiEnabled
        repeat: true
        onTriggered: {
            if (canRefreshBackend(loofiBackend, false)) loofiBackend.refresh();
        }
    }
    Timer {
        id: ollamaRefreshTimer
        interval: (plasmoid.configuration.ollamaRefreshInterval || 30) * 1000
        running: plasmoid.configuration.ollamaEnabled
        repeat: true
        onTriggered: {
            if (canRefreshBackend(ollamaBackend, false)) ollamaBackend.refresh();
        }
    }

    // Daily prune timer (runs once every 24h)
    Timer {
        id: pruneTimer
        interval: 24 * 60 * 60 * 1000 // 24 hours
        running: true
        repeat: true
        onTriggered: usageDatabase.pruneOldData()
    }

    // Antigravity CLI quota refresh (independent of Firefox Browser Sync)
    Timer {
        id: antigravityRefreshTimer
        interval: Math.max(60, plasmoid.configuration.refreshInterval) * 1000
        running: plasmoid.configuration.antigravityEnabled
        repeat: true
        onTriggered: antigravityMonitor.refreshQuota()
    }

    // Copilot org metrics refresh (runs once every hour)
    Timer {
        id: copilotOrgTimer
        interval: 60 * 60 * 1000 // 1 hour
        running: plasmoid.configuration.copilotEnabled && copilotMonitor.githubToken !== "" && copilotMonitor.orgName !== ""
        repeat: true
        onTriggered: copilotMonitor.fetchOrgMetrics()
    }

    // ── Context Menu Actions ──

    Plasmoid.contextualActions: [
        PlasmaCore.Action {
            text: i18n("Refresh All")
            icon.name: "view-refresh"
            onTriggered: root.refreshAll()
        }
    ]

    // ── Helper: all provider info ──

    readonly property var allProviders: [
        { name: "Ollama", dbName: "Ollama", configKey: "ollama", backend: ollamaBackend, enabled: plasmoid.configuration.ollamaEnabled, color: "#9B9B9B", requiresApiKey: false },
        { name: "Loofi Server", dbName: "LoofiServer", configKey: "loofi", backend: loofiBackend, enabled: plasmoid.configuration.loofiEnabled, color: "#FF6B35", requiresApiKey: false },
        { name: "OpenAI", dbName: "OpenAI", configKey: "openai", backend: openaiBackend, enabled: plasmoid.configuration.openaiEnabled, color: "#10A37F" },
        { name: "Anthropic", dbName: "Anthropic", configKey: "anthropic", backend: anthropicBackend, enabled: plasmoid.configuration.anthropicEnabled, color: "#D4A574" },
        { name: "Google Gemini", dbName: "Google", configKey: "google", backend: googleBackend, enabled: plasmoid.configuration.googleEnabled, color: "#4285F4" },
        { name: "Mistral AI", dbName: "Mistral", configKey: "mistral", backend: mistralBackend, enabled: plasmoid.configuration.mistralEnabled, color: "#FF7000" },
        { name: "DeepSeek", dbName: "DeepSeek", configKey: "deepseek", backend: deepseekBackend, enabled: plasmoid.configuration.deepseekEnabled, color: "#5B6EE1" },
        { name: "Groq", dbName: "Groq", configKey: "groq", backend: groqBackend, enabled: plasmoid.configuration.groqEnabled, color: "#F55036" },
        { name: "xAI / Grok", dbName: "xAI", configKey: "xai", backend: xaiBackend, enabled: plasmoid.configuration.xaiEnabled, color: "#1DA1F2" },
        { name: "OpenRouter", dbName: "OpenRouter", configKey: "openrouter", backend: openrouterBackend, enabled: plasmoid.configuration.openrouterEnabled, color: "#6366F1" },
        { name: "Together AI", dbName: "Together", configKey: "together", backend: togetherBackend, enabled: plasmoid.configuration.togetherEnabled, color: "#0EA5E9" },
        { name: "Cohere", dbName: "Cohere", configKey: "cohere", backend: cohereBackend, enabled: plasmoid.configuration.cohereEnabled, color: "#39D353" },
        { name: "Google Veo", dbName: "GoogleVeo", configKey: "googleveo", backend: googleveoBackend, enabled: plasmoid.configuration.googleveoEnabled, color: "#EA4335" },
        { name: "Azure OpenAI", dbName: "AzureOpenAI", configKey: "azure", backend: azureBackend, enabled: plasmoid.configuration.azureEnabled, color: "#0078D4" }
    ]

    readonly property var allSubscriptionTools: [
        { name: "Claude Code", monitor: claudeCodeMonitor, enabled: plasmoid.configuration.claudeCodeEnabled, notify: plasmoid.configuration.claudeCodeNotifications },
        { name: "OpenCode", monitor: openCodeMonitor, enabled: plasmoid.configuration.openCodeEnabled, notify: plasmoid.configuration.openCodeNotifications },
        { name: "Codex CLI", monitor: codexCliMonitor, enabled: plasmoid.configuration.codexEnabled, notify: plasmoid.configuration.codexNotifications },
        { name: "GitHub Copilot", monitor: copilotMonitor, enabled: plasmoid.configuration.copilotEnabled, notify: plasmoid.configuration.copilotNotifications },
        { name: "Antigravity", monitor: antigravityMonitor, enabled: plasmoid.configuration.antigravityEnabled, notify: plasmoid.configuration.antigravityNotifications },
        { name: "Cursor AI", monitor: cursorMonitor, enabled: plasmoid.configuration.cursorEnabled, notify: plasmoid.configuration.cursorNotifications },
        { name: "Windsurf", monitor: windsurfMonitor, enabled: plasmoid.configuration.windsurfEnabled, notify: plasmoid.configuration.windsurfNotifications }
    ]

    readonly property int enabledToolCount: {
        var count = 0;
        for (var i = 0; i < allSubscriptionTools.length; i++) {
            if (allSubscriptionTools[i].enabled) count++;
        }
        return count;
    }

    readonly property int connectedCount: {
        var count = 0;
        for (var i = 0; i < allProviders.length; i++) {
            if (allProviders[i].enabled && allProviders[i].backend.connected) count++;
        }
        return count;
    }

    readonly property double totalCost: {
        var total = 0;
        for (var i = 0; i < allProviders.length; i++) {
            if (allProviders[i].enabled && allProviders[i].backend.connected)
                total += allProviders[i].backend.cost;
        }
        for (var j = 0; j < allSubscriptionTools.length; j++) {
            if (allSubscriptionTools[j].enabled
                && allSubscriptionTools[j].monitor
                && allSubscriptionTools[j].monitor.hasSubscriptionCost) {
                total += allSubscriptionTools[j].monitor.subscriptionCost;
            }
        }
        return total;
    }

    readonly property double totalMonthlyCost: {
        var total = 0;
        for (var i = 0; i < allProviders.length; i++) {
            if (allProviders[i].enabled && allProviders[i].backend.connected)
                total += allProviders[i].backend.monthlyCost;
        }
        return total;
    }

    property double totalMonthlyProjection: 0.0

    // ── Functions ──

    function formatCompactMetric(value) {
        if (value >= 1000000)
            return (value / 1000000).toFixed(1) + "M";
        if (value >= 1000)
            return (value / 1000).toFixed(1) + "K";
        return value.toString();
    }

    function refreshAll() {
        for (var i = 0; i < allProviders.length; i++) {
            var provider = allProviders[i];
            if (provider.enabled && canRefreshBackend(provider.backend, provider.requiresApiKey !== false)) {
                allProviders[i].backend.refresh();
            }
        }
        if (plasmoid.configuration.antigravityEnabled) {
            antigravityMonitor.refreshQuota();
        }
    }

    function loadApiKeys() {
        for (var i = 0; i < allProviders.length; i++) {
            if (allProviders[i].enabled && allProviders[i].requiresApiKey !== false) {
                var key = secrets.getKey(allProviders[i].configKey);
                if (key) allProviders[i].backend.setApiKey(key);
            }
        }

        // Trigger initial refresh after loading keys
        refreshAll();
    }

    function recordProviderSnapshot(providerName, backend) {
        if (!usageDatabase.enabled) return;
        usageDatabase.recordSnapshot(
            providerName,
            backend.inputTokens,
            backend.outputTokens,
            backend.requestCount,
            backend.cost,
            backend.dailyCost,
            backend.monthlyCost,
            backend.rateLimitRequests,
            backend.rateLimitRequestsRemaining,
            backend.rateLimitTokens,
            backend.rateLimitTokensRemaining
        );
    }

    function calculateMonthlyProjection() {
        if (!usageDatabase.enabled) return;

        var now = new Date();
        var sevenDaysAgo = new Date(now.getTime() - 7 * 24 * 60 * 60 * 1000);

        var avgDailySum = 0;
        var providers = allProviders;

        for (var i = 0; i < providers.length; i++) {
            if (providers[i].enabled) {
                var summary = usageDatabase.getSummary(providers[i].dbName, sevenDaysAgo, now);
                if (summary && summary.avgDailyCost) {
                    avgDailySum += summary.avgDailyCost;
                }
            }
        }

        // Days remaining in month
        var lastDay = new Date(now.getFullYear(), now.getMonth() + 1, 0).getDate();
        var daysRemaining = Math.max(0, lastDay - now.getDate());

        totalMonthlyProjection = totalMonthlyCost + (avgDailySum * daysRemaining);
    }

    // Connect common signal handlers for all providers (avoids 7× copy-paste)
    function connectProviderSignals() {
        for (var i = 0; i < allProviders.length; i++) {
            var p = allProviders[i];
            var b = p.backend;
            // First 4 signals pass provider name, so direct connection works
            b.quotaWarning.connect(handleQuotaWarning);
            b.budgetWarning.connect(handleBudgetWarning);
            b.budgetExceeded.connect(handleBudgetExceeded);
            b.providerDisconnected.connect(handleProviderDisconnected);
            b.providerReconnected.connect(handleProviderReconnected);
            // Error & snapshot need per-provider closure
            b.errorChanged.connect(makeErrorHandler(p.name, p.configKey, b));
            b.dataUpdated.connect(makeSnapshotHandler(p.dbName, b));
        }
    }

    function makeErrorHandler(displayName, configKey, backend) {
        var title = i18n("%1 Error", displayName);
        return function() {
            // errorChanged also fires on recovery; that is what re-arms the alert.
            if (!backend.error) {
                clearNotification("error_" + title);
                return;
            }
            if (plasmoid.configuration.notifyOnError
                && plasmoid.configuration[configKey + "NotificationsEnabled"]) {
                sendNotification(title, backend.error);
            }
        };
    }

    function makeSnapshotHandler(dbName, backend) {
        return function() {
            recordProviderSnapshot(dbName, backend);
            resetProviderNotificationState(backend);
            calculateMonthlyProjection(); // Trigger update
        };
    }

    // Re-arms a provider's threshold alerts once it drops back into a healthy
    // range, so the next breach is reported again.
    function resetProviderNotificationState(backend) {
        var provider = backend.name;

        if (backend.rateLimitRequests > 0) {
            var usedPercent = 100 - (backend.rateLimitRequestsRemaining * 100 / backend.rateLimitRequests);
            if (usedPercent < plasmoid.configuration.warningThreshold) {
                clearNotification("quota_" + provider);
            }
        }

        var warningFraction = backend.budgetWarningPercent / 100.0;
        if (backend.dailyBudget > 0 && backend.dailyCost < backend.dailyBudget * warningFraction) {
            clearNotification("budgetwarn_" + provider + "_daily");
            clearNotification("budget_" + provider + "_daily");
        }
        if (backend.monthlyBudget > 0 && backend.monthlyCost < backend.monthlyBudget * warningFraction) {
            clearNotification("budgetwarn_" + provider + "_monthly");
            clearNotification("budget_" + provider + "_monthly");
        }
    }

    function providerConfigKey(providerName) {
        for (var i = 0; i < allProviders.length; i++) {
            var p = allProviders[i];
            if (p.name === providerName
                || p.dbName === providerName
                || p.name.indexOf(providerName) === 0
                || providerName.indexOf(p.name) === 0) {
                return p.configKey;
            }
        }
        return "";
    }

    function isProviderNotificationEnabled(providerName) {
        var key = providerConfigKey(providerName);
        if (key === "") return true;
        return plasmoid.configuration[key + "NotificationsEnabled"];
    }

    // Thin delegates onto the gate, kept so call sites read as intent.
    function canNotify(eventKey, signature) { return gate.canNotify(eventKey, signature); }
    function clearNotification(eventKey) { gate.clear(eventKey); }
    function clearNotifications(prefix) { gate.clearPrefix(prefix); }
    function withinCooldown(key) { return gate.withinCooldown(key); }

    function handleQuotaWarning(provider, percentUsed) {
        if (!plasmoid.configuration.alertsEnabled) return;
        if (!isProviderNotificationEnabled(provider)) return;

        var isCritical = percentUsed >= plasmoid.configuration.criticalThreshold;
        var isWarning = percentUsed >= plasmoid.configuration.warningThreshold;

        // History is sampled on its own schedule: the notification latch below
        // fires once per breach, which would otherwise leave gaps in the record.
        if (isCritical || isWarning) {
            if (!withinCooldown("quotarecord_" + provider)) {
                usageDatabase.recordRateLimitEvent(provider,
                    isCritical ? "critical" : "warning", percentUsed);
            }
        }

        if (!isCritical && !isWarning) return;
        // Escalating from warning to critical is a new alert, not a reminder.
        if (!canNotify("quota_" + provider, isCritical ? "critical" : "warning")) return;

        if (isCritical) {
            warningNotification.text = i18n("%1: CRITICAL - %2% of rate limit used!", provider, percentUsed);
            warningNotification.urgency = Notification.CriticalUrgency;
            warningNotification.sendEvent();
        } else {
            warningNotification.text = i18n("%1: Warning - %2% of rate limit used", provider, percentUsed);
            warningNotification.urgency = Notification.NormalUrgency;
            warningNotification.sendEvent();
        }
    }

    function handleBudgetWarning(provider, period, spent, budget) {
        if (!plasmoid.configuration.alertsEnabled) return;
        if (!plasmoid.configuration.notifyOnBudgetWarning) return;
        if (!isProviderNotificationEnabled(provider)) return;
        if (!canNotify("budgetwarn_" + provider + "_" + period)) return;

        budgetNotification.text = i18n("%1: %2 budget at %3% — $%4 / $%5",
            provider, period, Math.round(spent / budget * 100),
            spent.toFixed(2), budget.toFixed(2));
        budgetNotification.urgency = Notification.NormalUrgency;
        budgetNotification.sendEvent();
    }

    function handleBudgetExceeded(provider, period, spent, budget) {
        if (!plasmoid.configuration.alertsEnabled) return;
        if (!plasmoid.configuration.notifyOnBudgetWarning) return;
        if (!isProviderNotificationEnabled(provider)) return;
        if (!canNotify("budget_" + provider + "_" + period)) return;

        budgetNotification.text = i18n("%1: %2 budget exceeded! $%3 / $%4",
            provider, period, spent.toFixed(2), budget.toFixed(2));
        budgetNotification.urgency = Notification.CriticalUrgency;
        budgetNotification.sendEvent();
    }

    function handleProviderDisconnected(provider) {
        // Re-arm the opposite edge first: without this the latch would swallow
        // every outage after the first one.
        clearNotification("reconnect_" + provider);
        if (!plasmoid.configuration.notifyOnDisconnect) return;
        if (!isProviderNotificationEnabled(provider)) return;
        if (!canNotify("disconnect_" + provider)) return;

        connectionNotification.eventId = "providerDisconnected";
        connectionNotification.iconName = root.brandedNotificationIcon;
        connectionNotification.text = i18n("%1 has disconnected", provider);
        connectionNotification.urgency = Notification.NormalUrgency;
        connectionNotification.sendEvent();
    }

    function handleProviderReconnected(provider) {
        clearNotification("disconnect_" + provider);
        if (!plasmoid.configuration.notifyOnReconnect) return;
        if (!isProviderNotificationEnabled(provider)) return;
        if (!canNotify("reconnect_" + provider)) return;

        connectionNotification.eventId = "providerReconnected";
        connectionNotification.iconName = root.brandedNotificationIcon;
        connectionNotification.text = i18n("%1 has reconnected", provider);
        connectionNotification.urgency = Notification.LowUrgency;
        connectionNotification.sendEvent();
    }

    function sendNotification(title, message) {
        // The message is the signature, so a different failure still gets
        // through while the same one is never repeated.
        if (!canNotify("error_" + title, message)) return;
        errorNotification.title = title;
        errorNotification.text = message;
        errorNotification.sendEvent();
    }

    function handleToolLimitWarning(toolName, percentUsed) {
        if (!plasmoid.configuration.alertsEnabled) return;
        // Check per-tool notification setting
        var tools = allSubscriptionTools;
        for (var i = 0; i < tools.length; i++) {
            if (tools[i].name === toolName && !tools[i].notify) return;
        }
        if (!canNotify("tool_warning_" + toolName)) return;

        subscriptionNotification.text = i18n("%1: %2% of usage limit reached", toolName, Math.round(percentUsed));
        subscriptionNotification.urgency = percentUsed >= 95 ? Notification.CriticalUrgency : Notification.NormalUrgency;
        subscriptionNotification.sendEvent();
    }

    function handleToolLimitReached(toolName) {
        if (!plasmoid.configuration.alertsEnabled) return;
        var tools = allSubscriptionTools;
        for (var i = 0; i < tools.length; i++) {
            if (tools[i].name === toolName && !tools[i].notify) return;
        }
        if (!canNotify("tool_limit_" + toolName)) return;

        subscriptionNotification.text = i18n("%1: Usage limit reached!", toolName);
        subscriptionNotification.urgency = Notification.CriticalUrgency;
        subscriptionNotification.sendEvent();
    }

    function isToolNotificationEnabled(toolName) {
        var tools = allSubscriptionTools;
        for (var i = 0; i < tools.length; i++) {
            if (tools[i].name === toolName) {
                return tools[i].notify;
            }
        }
        return true;
    }

    function handleToolSyncDiagnostic(toolName, code, message) {
        if (!plasmoid.configuration.alertsEnabled) return;
        if (!isToolNotificationEnabled(toolName)) return;
        if (code === "not_logged_in" || code === "cookies_not_found" || code === "not_installed") return;
        if (!canNotify("tool_sync_" + toolName + "_" + code, message)) return;

        var severity = Notification.LowUrgency;
        if (code === "session_expired" || code === "format_changed" || code === "organization_missing") {
            severity = Notification.CriticalUrgency;
        } else if (code === "network_error" || code === "invalid_response" || code === "unsupported_browser") {
            severity = Notification.NormalUrgency;
        }

        subscriptionNotification.text = i18n("%1 sync: %2", toolName, message);
        subscriptionNotification.urgency = severity;
        subscriptionNotification.sendEvent();
    }

    // A successful sync re-arms that tool's sync diagnostics, so the next time
    // the session really breaks the user is told once more.
    function handleToolSyncCompleted(monitor, success) {
        if (success) clearNotifications("tool_sync_" + monitor.toolName + "_");
    }

    // Re-arms a tool's threshold alerts once usage falls back under the limit,
    // which is what happens when the billing period rolls over.
    function resetToolNotificationState(monitor) {
        var toolName = monitor.toolName;
        if (!monitor.limitReached) clearNotification("tool_limit_" + toolName);
        if (monitor.percentUsed < plasmoid.configuration.warningThreshold) {
            clearNotification("tool_warning_" + toolName);
        }
    }

    function recordToolUsageSnapshot(monitor) {
        resetToolNotificationState(monitor);
        if (!usageDatabase.enabled) return;
        usageDatabase.recordToolSnapshot(
            monitor.toolName,
            monitor.usageCount,
            monitor.usageLimit,
            monitor.periodLabel,
            monitor.planTier,
            monitor.limitReached
        );
    }

    // ── Browser Sync ──

    function performBrowserSync() {
        if (!plasmoid.configuration.browserSyncEnabled) return;

        // Sync Claude Code (claude.ai cookies)
        if (plasmoid.configuration.claudeCodeEnabled && claudeCodeMonitor.installed) {
            var claudeHeader = browserCookies.getCookieHeader("claude.ai");
            claudeCodeMonitor.syncFromBrowser(claudeHeader, plasmoid.configuration.browserSyncBrowser);
        }

        // Sync OpenCode (claude.ai cookies — same subscription)
        if (plasmoid.configuration.openCodeEnabled && openCodeMonitor.installed) {
            var openCodeHeader = browserCookies.getCookieHeader("claude.ai");
            if (openCodeHeader.length > 0) {
                openCodeMonitor.syncFromBrowser(openCodeHeader, plasmoid.configuration.browserSyncBrowser);
            }
        }

        // Sync Codex CLI (chatgpt.com cookies)
        if (plasmoid.configuration.codexEnabled && codexCliMonitor.installed) {
            var codexHeader = browserCookies.getCookieHeader("chatgpt.com");
            codexCliMonitor.syncFromBrowser(codexHeader, plasmoid.configuration.browserSyncBrowser);
        }
    }

    // ── Lifecycle ──

    Component.onCompleted: {
        // Wire up shared signal handlers for all providers
        connectProviderSignals();

        // Eagerly initialize database (avoids blocking on first write)
        usageDatabase.init();

        // Delay data fetching slightly to not block UI loading
        startupTimer.start();

        // Delay initial prune
        initialPruneTimer.start();

        // Initial browser sync after a short delay
        if (plasmoid.configuration.browserSyncEnabled) {
            initialSyncTimer.start();
        }
    }

    Timer {
        id: startupTimer
        interval: 200 // 200ms delay for startup data fetch
        repeat: false
        onTriggered: {
            if (secrets.walletOpen) {
                loadApiKeys();
            } else {
                refreshAll();
            }
        }
    }

    Timer {
        id: initialPruneTimer
        interval: 2000 // 2 second delay for initial prune
        repeat: false
        onTriggered: usageDatabase.pruneOldData()
    }

    Timer {
        id: initialSyncTimer
        interval: 5000 // 5 second delay for sync
        repeat: false
        onTriggered: performBrowserSync()
    }

    Timer {
        id: projectionStartupTimer
        interval: 1000
        running: true
        repeat: false
        onTriggered: calculateMonthlyProjection()
    }

    // React to config changes
    Connections {
        target: plasmoid.configuration

        function onOpenaiEnabledChanged() { loadApiKeys(); }
        function onAnthropicEnabledChanged() { loadApiKeys(); }
        function onGoogleEnabledChanged() { loadApiKeys(); }
        function onMistralEnabledChanged() { loadApiKeys(); }
        function onDeepseekEnabledChanged() { loadApiKeys(); }
        function onGroqEnabledChanged() { loadApiKeys(); }
        function onXaiEnabledChanged() { loadApiKeys(); }
        function onGoogleveoEnabledChanged() { loadApiKeys(); }
        function onAzureEnabledChanged() { loadApiKeys(); }
        function onLoofiEnabledChanged() { refreshAll(); }
        function onOllamaEnabledChanged() { refreshAll(); }
        function onLoofiServerUrlChanged() {
            if (plasmoid.configuration.loofiEnabled) loofiBackend.refresh();
        }
        function onOllamaServerUrlChanged() {
            if (plasmoid.configuration.ollamaEnabled) ollamaBackend.refresh();
        }
        function onBrowserSyncProfileChanged() {
            browserCookies.selectedFirefoxProfile = plasmoid.configuration.browserSyncProfile;
        }

        function onOpenaiModelChanged() { openaiBackend.model = plasmoid.configuration.openaiModel; }
        function onAnthropicModelChanged() { anthropicBackend.model = plasmoid.configuration.anthropicModel; }
        function onGoogleModelChanged() { googleBackend.model = plasmoid.configuration.googleModel; }
        function onMistralModelChanged() { mistralBackend.model = plasmoid.configuration.mistralModel; }
        function onDeepseekModelChanged() { deepseekBackend.model = plasmoid.configuration.deepseekModel; }
        function onGroqModelChanged() { groqBackend.model = plasmoid.configuration.groqModel; }
        function onXaiModelChanged() { xaiBackend.model = plasmoid.configuration.xaiModel; }
        function onGoogleveoModelChanged() { googleveoBackend.model = plasmoid.configuration.googleveoModel; }
        function onAzureModelChanged() { azureBackend.model = plasmoid.configuration.azureModel; }
        function onAzureDeploymentIdChanged() { azureBackend.deploymentId = plasmoid.configuration.azureDeploymentId; }

        function onRefreshIntervalChanged() {
            // The per-provider Timer declarations use declarative bindings
            // on effectiveInterval(), so they auto-update when the global
            // refreshInterval changes.  No imperative re-assignment needed.
        }

        // Subscription tool config changes
        function onClaudeCodeEnabledChanged() {
            claudeCodeMonitor.enabled = plasmoid.configuration.claudeCodeEnabled;
            if (claudeCodeMonitor.enabled) claudeCodeMonitor.checkToolInstalled();
        }
        function onOpenCodeEnabledChanged() {
            openCodeMonitor.enabled = plasmoid.configuration.openCodeEnabled;
            if (openCodeMonitor.enabled) openCodeMonitor.checkToolInstalled();
        }
        function onCodexEnabledChanged() {
            codexCliMonitor.enabled = plasmoid.configuration.codexEnabled;
            if (codexCliMonitor.enabled) codexCliMonitor.checkToolInstalled();
        }
        function onCopilotEnabledChanged() {
            copilotMonitor.enabled = plasmoid.configuration.copilotEnabled;
            if (copilotMonitor.enabled) copilotMonitor.checkToolInstalled();
        }
        function onCursorEnabledChanged() {
            cursorMonitor.enabled = plasmoid.configuration.cursorEnabled;
            if (cursorMonitor.enabled) cursorMonitor.checkToolInstalled();
        }
        function onWindsurfEnabledChanged() {
            windsurfMonitor.enabled = plasmoid.configuration.windsurfEnabled;
            if (windsurfMonitor.enabled) windsurfMonitor.checkToolInstalled();
        }
        function onAntigravityEnabledChanged() {
            antigravityMonitor.enabled = plasmoid.configuration.antigravityEnabled;
            if (antigravityMonitor.enabled) {
                antigravityMonitor.checkToolInstalled();
                antigravityMonitor.refreshQuota();
            }
        }
        function onAntigravityPlanChanged() {
            var plans = antigravityMonitor.availablePlans();
            var idx = plasmoid.configuration.antigravityPlan;
            if (idx >= 0 && idx < plans.length) {
                antigravityMonitor.planTier = plans[idx];
            }
        }
    }
}
