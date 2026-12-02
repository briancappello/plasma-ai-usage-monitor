pragma Singleton
import QtQuick
import org.kde.ki18n
import org.kde.notification
import com.github.loofi.aiusagemonitor 1.0

Item {
    id: hub
    visible: false

    readonly property var settings: SharedSettings.settings
    property alias guard: hubGuard
    readonly property bool primary: hubGuard.primary
    property alias l10n: l10nContext

    function i18n(message, ...args) {
        return l10nContext.i18n(message, ...args);
    }

    // Expose backends and monitors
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

    HubGuard {
        id: hubGuard
        onPrimaryChanged: {
            if (hubGuard.primary) {
                hub.activatePrimaryBackend();
            }
        }
    }

    KI18nContext {
        id: l10nContext
        translationDomain: "plasma_applet_com.github.loofi.aiusagemonitor"
    }

    // Notification de-duplication. An alert fires once per occurrence and only
    // re-arms when the condition clears.
    NotificationGate {
        id: gate
        cooldownMinutes: hub.settings.notificationCooldownMinutes
        dndStartHour: hub.settings.dndStartHour
        dndEndHour: hub.settings.dndEndHour
    }

    // ── Secrets Manager (KWallet) ──
    SecretsManager {
        id: secrets

        onWalletOpenChanged: {
            if (walletOpen && hub.primary) {
                hub.loadApiKeys();
            }
        }
    }

    // ── Usage Database (SQLite) ──
    UsageDatabase {
        id: usageDatabase
        enabled: hub.primary && Boolean(hub.settings.historyEnabled)
        retentionDays: hub.settings.historyRetentionDays
    }

    // ── C++ Provider Backends ──

    OpenAIProvider {
        id: openaiBackend
        model: hub.settings.openaiModel
        projectId: hub.settings.openaiProjectId
        customBaseUrl: hub.settings.openaiCustomBaseUrl
        dailyBudget: hub.settings.openaiDailyBudget / 100.0
        monthlyBudget: hub.settings.openaiMonthlyBudget / 100.0
        budgetWarningPercent: hub.settings.budgetWarningPercent
    }

    AzureOpenAIProvider {
        id: azureBackend
        model: hub.settings.azureModel
        deploymentId: hub.settings.azureDeploymentId
        customBaseUrl: hub.settings.azureCustomBaseUrl
        dailyBudget: hub.settings.azureDailyBudget / 100.0
        monthlyBudget: hub.settings.azureMonthlyBudget / 100.0
        budgetWarningPercent: hub.settings.budgetWarningPercent
    }

    AnthropicProvider {
        id: anthropicBackend
        model: hub.settings.anthropicModel
        customBaseUrl: hub.settings.anthropicCustomBaseUrl
        dailyBudget: hub.settings.anthropicDailyBudget / 100.0
        monthlyBudget: hub.settings.anthropicMonthlyBudget / 100.0
        budgetWarningPercent: hub.settings.budgetWarningPercent
    }

    GoogleProvider {
        id: googleBackend
        model: hub.settings.googleModel
        tier: hub.settings.googleTier
        customBaseUrl: hub.settings.googleCustomBaseUrl
        dailyBudget: hub.settings.googleDailyBudget / 100.0
        monthlyBudget: hub.settings.googleMonthlyBudget / 100.0
        budgetWarningPercent: hub.settings.budgetWarningPercent
    }

    MistralProvider {
        id: mistralBackend
        model: hub.settings.mistralModel
        customBaseUrl: hub.settings.mistralCustomBaseUrl
        dailyBudget: hub.settings.mistralDailyBudget / 100.0
        monthlyBudget: hub.settings.mistralMonthlyBudget / 100.0
        budgetWarningPercent: hub.settings.budgetWarningPercent
    }

    DeepSeekProvider {
        id: deepseekBackend
        model: hub.settings.deepseekModel
        customBaseUrl: hub.settings.deepseekCustomBaseUrl
        dailyBudget: hub.settings.deepseekDailyBudget / 100.0
        monthlyBudget: hub.settings.deepseekMonthlyBudget / 100.0
        budgetWarningPercent: hub.settings.budgetWarningPercent
    }

    GroqProvider {
        id: groqBackend
        model: hub.settings.groqModel
        customBaseUrl: hub.settings.groqCustomBaseUrl
        dailyBudget: hub.settings.groqDailyBudget / 100.0
        monthlyBudget: hub.settings.groqMonthlyBudget / 100.0
        budgetWarningPercent: hub.settings.budgetWarningPercent
    }

    XAIProvider {
        id: xaiBackend
        model: hub.settings.xaiModel
        customBaseUrl: hub.settings.xaiCustomBaseUrl
        dailyBudget: hub.settings.xaiDailyBudget / 100.0
        monthlyBudget: hub.settings.xaiMonthlyBudget / 100.0
        budgetWarningPercent: hub.settings.budgetWarningPercent
    }

    OpenRouterProvider {
        id: openrouterBackend
        model: hub.settings.openrouterModel
        customBaseUrl: hub.settings.openrouterCustomBaseUrl
        dailyBudget: hub.settings.openrouterDailyBudget / 100.0
        monthlyBudget: hub.settings.openrouterMonthlyBudget / 100.0
        budgetWarningPercent: hub.settings.budgetWarningPercent
    }

    TogetherProvider {
        id: togetherBackend
        model: hub.settings.togetherModel
        customBaseUrl: hub.settings.togetherCustomBaseUrl
        dailyBudget: hub.settings.togetherDailyBudget / 100.0
        monthlyBudget: hub.settings.togetherMonthlyBudget / 100.0
        budgetWarningPercent: hub.settings.budgetWarningPercent
    }

    CohereProvider {
        id: cohereBackend
        model: hub.settings.cohereModel
        customBaseUrl: hub.settings.cohereCustomBaseUrl
        dailyBudget: hub.settings.cohereDailyBudget / 100.0
        monthlyBudget: hub.settings.cohereMonthlyBudget / 100.0
        budgetWarningPercent: hub.settings.budgetWarningPercent
    }

    GoogleVeoProvider {
        id: googleveoBackend
        model: hub.settings.googleveoModel
        tier: hub.settings.googleveoTier
        customBaseUrl: hub.settings.googleveoCustomBaseUrl
        dailyBudget: hub.settings.googleveoDailyBudget / 100.0
        monthlyBudget: hub.settings.googleveoMonthlyBudget / 100.0
        budgetWarningPercent: hub.settings.budgetWarningPercent
    }

    LoofiServerProvider {
        id: loofiBackend
        customBaseUrl: hub.settings.loofiServerUrl
    }

    OllamaProvider {
        id: ollamaBackend
        customBaseUrl: hub.settings.ollamaServerUrl
    }

    // ── Subscription Tool Monitors ──

    BrowserCookieExtractor {
        id: browserCookies
        browserType: hub.settings.browserSyncBrowser
        selectedFirefoxProfile: hub.settings.browserSyncProfile
    }

    Timer {
        id: browserSyncTimer
        interval: Math.max(60, hub.settings.browserSyncInterval) * 1000
        running: hub.primary && Boolean(hub.settings.browserSyncEnabled)
        repeat: true
        onTriggered: hub.performBrowserSync()
    }

    ClaudeCodeMonitor {
        id: claudeCodeMonitor
        enabled: hub.primary && Boolean(hub.settings.claudeCodeEnabled)
        usageLimit: hub.settings.claudeCodeCustomLimit
        syncEnabled: Boolean(hub.settings.browserSyncEnabled)
        syncProfile: hub.settings.browserSyncProfile

        Component.onCompleted: {
            if (hub.primary) checkToolInstalled();
            hub.applyPlanByIndex(claudeCodeMonitor, hub.settings.claudeCodePlan, true);
        }

        onLimitWarning: function(tool, percent) { hub.handleToolLimitWarning(tool, percent); }
        onLimitReached: function(tool) { hub.handleToolLimitReached(tool); }
        onSyncDiagnostic: function(toolName, code, message) { hub.handleToolSyncDiagnostic(toolName, code, message); }
        onSyncCompleted: function(success, message) { hub.handleToolSyncCompleted(claudeCodeMonitor, success); }
        onUsageUpdated: { hub.recordToolUsageSnapshot(claudeCodeMonitor); }
    }

    OpenCodeMonitor {
        id: openCodeMonitor
        enabled: hub.primary && Boolean(hub.settings.openCodeEnabled)
        usageLimit: hub.settings.openCodeCustomLimit
        syncEnabled: Boolean(hub.settings.browserSyncEnabled)
        syncProfile: hub.settings.browserSyncProfile

        Component.onCompleted: {
            if (hub.primary) checkToolInstalled();
            hub.applyPlanByIndex(openCodeMonitor, hub.settings.openCodePlan, true);
        }

        onLimitWarning: function(tool, percent) { hub.handleToolLimitWarning(tool, percent); }
        onLimitReached: function(tool) { hub.handleToolLimitReached(tool); }
        onUsageUpdated: { hub.recordToolUsageSnapshot(openCodeMonitor); }
    }

    CodexCliMonitor {
        id: codexCliMonitor
        enabled: hub.primary && Boolean(hub.settings.codexEnabled)
        syncEnabled: Boolean(hub.settings.browserSyncEnabled)
        syncProfile: hub.settings.browserSyncProfile

        property Binding configuredLimit: Binding {
            target: codexCliMonitor
            property: "usageLimit"
            value: hub.settings.codexCustomLimit > 0
                ? hub.settings.codexCustomLimit
                : codexCliMonitor.defaultLimitForPlan(codexCliMonitor.planTier)
            when: isNaN(codexCliMonitor.lastSyncTime.getTime())
            restoreMode: Binding.RestoreNone
        }

        Component.onCompleted: {
            if (hub.primary) checkToolInstalled();
            hub.applyPlanByIndex(codexCliMonitor, hub.settings.codexPlan, true);
        }

        onLimitWarning: function(tool, percent) { hub.handleToolLimitWarning(tool, percent); }
        onLimitReached: function(tool) { hub.handleToolLimitReached(tool); }
        onSyncDiagnostic: function(toolName, code, message) { hub.handleToolSyncDiagnostic(toolName, code, message); }
        onSyncCompleted: function(success, message) { hub.handleToolSyncCompleted(codexCliMonitor, success); }
        onUsageUpdated: { hub.recordToolUsageSnapshot(codexCliMonitor); }
    }

    CopilotMonitor {
        id: copilotMonitor
        enabled: hub.primary && Boolean(hub.settings.copilotEnabled)
        usageLimit: hub.settings.copilotCustomLimit
        orgName: hub.settings.copilotOrgName

        Component.onCompleted: {
            if (hub.primary) checkToolInstalled();
            hub.applyPlanByIndex(copilotMonitor, hub.settings.copilotPlan, false);
            if (hub.primary) {
                if (secrets.walletOpen && secrets.hasKey("copilot_github")) {
                    githubToken = secrets.getKey("copilot_github");
                }
                fetchOrgMetrics();
            }
        }

        onLimitWarning: function(tool, percent) { hub.handleToolLimitWarning(tool, percent); }
        onLimitReached: function(tool) { hub.handleToolLimitReached(tool); }
        onSyncDiagnostic: function(toolName, code, message) { hub.handleToolSyncDiagnostic(toolName, code, message); }
        onSyncCompleted: function(success, message) { hub.handleToolSyncCompleted(copilotMonitor, success); }
        onUsageUpdated: { hub.recordToolUsageSnapshot(copilotMonitor); }
    }

    CursorMonitor {
        id: cursorMonitor
        enabled: hub.primary && Boolean(hub.settings.cursorEnabled)
        usageLimit: hub.settings.cursorCustomLimit

        Component.onCompleted: {
            if (hub.primary) checkToolInstalled();
            hub.applyPlanByIndex(cursorMonitor, hub.settings.cursorPlan, false);
        }

        onLimitWarning: function(tool, percent) { hub.handleToolLimitWarning(tool, percent); }
        onLimitReached: function(tool) { hub.handleToolLimitReached(tool); }
        onUsageUpdated: { hub.recordToolUsageSnapshot(cursorMonitor); }
    }

    WindsurfMonitor {
        id: windsurfMonitor
        enabled: hub.primary && Boolean(hub.settings.windsurfEnabled)
        usageLimit: hub.settings.windsurfCustomLimit

        Component.onCompleted: {
            if (hub.primary) checkToolInstalled();
            hub.applyPlanByIndex(windsurfMonitor, hub.settings.windsurfPlan, false);
        }

        onLimitWarning: function(tool, percent) { hub.handleToolLimitWarning(tool, percent); }
        onLimitReached: function(tool) { hub.handleToolLimitReached(tool); }
        onUsageUpdated: { hub.recordToolUsageSnapshot(windsurfMonitor); }
    }

    AntigravityMonitor {
        id: antigravityMonitor
        enabled: hub.primary && Boolean(hub.settings.antigravityEnabled)

        Component.onCompleted: {
            if (hub.primary) checkToolInstalled();
            hub.applyPlanByIndex(antigravityMonitor, hub.settings.antigravityPlan, false);
        }

        onLimitWarning: function(tool, percent) { hub.handleToolLimitWarning(tool, percent); }
        onLimitReached: function(tool) { hub.handleToolLimitReached(tool); }
        onSyncDiagnostic: function(toolName, code, message) { hub.handleToolSyncDiagnostic(toolName, code, message); }
        onSyncCompleted: function(success, message) { hub.handleToolSyncCompleted(antigravityMonitor, success); }
        onUsageUpdated: { hub.recordToolUsageSnapshot(antigravityMonitor); }
    }

    // ── KDE Notifications ──

    Notification {
        id: subscriptionNotification
        componentName: "plasma_applet_com.github.loofi.aiusagemonitor"
        eventId: "quotaWarning"
        title: hub.i18n("AI Usage Monitor - Subscription")
        iconName: hub.warningNotificationIcon
    }

    Notification {
        id: warningNotification
        componentName: "plasma_applet_com.github.loofi.aiusagemonitor"
        eventId: "quotaWarning"
        title: hub.i18n("AI Usage Monitor")
        iconName: hub.warningNotificationIcon
    }

    Notification {
        id: errorNotification
        componentName: "plasma_applet_com.github.loofi.aiusagemonitor"
        eventId: "apiError"
        title: hub.i18n("AI Usage Monitor")
        iconName: hub.errorNotificationIcon
    }

    Notification {
        id: budgetNotification
        componentName: "plasma_applet_com.github.loofi.aiusagemonitor"
        eventId: "budgetWarning"
        title: hub.i18n("AI Usage Monitor - Budget")
        iconName: hub.brandedNotificationIcon
    }

    Notification {
        id: connectionNotification
        componentName: "plasma_applet_com.github.loofi.aiusagemonitor"
        eventId: "providerDisconnected"
        title: hub.i18n("AI Usage Monitor")
        iconName: hub.brandedNotificationIcon
    }

    // ── Refresh Timers (gated on hub.primary) ──

    function effectiveInterval(providerInterval) {
        return (providerInterval > 0 ? providerInterval : hub.settings.refreshInterval) * 1000;
    }

    function canRefreshBackend(backend, requiresApiKey) {
        return backend && (!requiresApiKey || backend.hasApiKey());
    }

    Timer {
        id: openaiRefreshTimer
        interval: hub.effectiveInterval(hub.settings.openaiRefreshInterval)
        running: hub.primary && Boolean(hub.settings.openaiEnabled)
        repeat: true
        onTriggered: { if (hub.canRefreshBackend(openaiBackend, true)) openaiBackend.refresh(); }
    }
    Timer {
        id: anthropicRefreshTimer
        interval: hub.effectiveInterval(hub.settings.anthropicRefreshInterval)
        running: hub.primary && Boolean(hub.settings.anthropicEnabled)
        repeat: true
        onTriggered: { if (hub.canRefreshBackend(anthropicBackend, true)) anthropicBackend.refresh(); }
    }
    Timer {
        id: googleRefreshTimer
        interval: hub.effectiveInterval(hub.settings.googleRefreshInterval)
        running: hub.primary && Boolean(hub.settings.googleEnabled)
        repeat: true
        onTriggered: { if (hub.canRefreshBackend(googleBackend, true)) googleBackend.refresh(); }
    }
    Timer {
        id: mistralRefreshTimer
        interval: hub.effectiveInterval(hub.settings.mistralRefreshInterval)
        running: hub.primary && Boolean(hub.settings.mistralEnabled)
        repeat: true
        onTriggered: { if (hub.canRefreshBackend(mistralBackend, true)) mistralBackend.refresh(); }
    }
    Timer {
        id: deepseekRefreshTimer
        interval: hub.effectiveInterval(hub.settings.deepseekRefreshInterval)
        running: hub.primary && Boolean(hub.settings.deepseekEnabled)
        repeat: true
        onTriggered: { if (hub.canRefreshBackend(deepseekBackend, true)) deepseekBackend.refresh(); }
    }
    Timer {
        id: groqRefreshTimer
        interval: hub.effectiveInterval(hub.settings.groqRefreshInterval)
        running: hub.primary && Boolean(hub.settings.groqEnabled)
        repeat: true
        onTriggered: { if (hub.canRefreshBackend(groqBackend, true)) groqBackend.refresh(); }
    }
    Timer {
        id: xaiRefreshTimer
        interval: hub.effectiveInterval(hub.settings.xaiRefreshInterval)
        running: hub.primary && Boolean(hub.settings.xaiEnabled)
        repeat: true
        onTriggered: { if (hub.canRefreshBackend(xaiBackend, true)) xaiBackend.refresh(); }
    }
    Timer {
        id: openrouterRefreshTimer
        interval: hub.effectiveInterval(hub.settings.openrouterRefreshInterval)
        running: hub.primary && Boolean(hub.settings.openrouterEnabled)
        repeat: true
        onTriggered: { if (hub.canRefreshBackend(openrouterBackend, true)) openrouterBackend.refresh(); }
    }
    Timer {
        id: togetherRefreshTimer
        interval: hub.effectiveInterval(hub.settings.togetherRefreshInterval)
        running: hub.primary && Boolean(hub.settings.togetherEnabled)
        repeat: true
        onTriggered: { if (hub.canRefreshBackend(togetherBackend, true)) togetherBackend.refresh(); }
    }
    Timer {
        id: cohereRefreshTimer
        interval: hub.effectiveInterval(hub.settings.cohereRefreshInterval)
        running: hub.primary && Boolean(hub.settings.cohereEnabled)
        repeat: true
        onTriggered: { if (hub.canRefreshBackend(cohereBackend, true)) cohereBackend.refresh(); }
    }
    Timer {
        id: googleveoRefreshTimer
        interval: hub.effectiveInterval(hub.settings.googleveoRefreshInterval)
        running: hub.primary && Boolean(hub.settings.googleveoEnabled)
        repeat: true
        onTriggered: { if (hub.canRefreshBackend(googleveoBackend, true)) googleveoBackend.refresh(); }
    }
    Timer {
        id: azureRefreshTimer
        interval: hub.effectiveInterval(hub.settings.azureRefreshInterval)
        running: hub.primary && Boolean(hub.settings.azureEnabled)
        repeat: true
        onTriggered: { if (hub.canRefreshBackend(azureBackend, true)) azureBackend.refresh(); }
    }
    Timer {
        id: loofiRefreshTimer
        interval: hub.effectiveInterval(hub.settings.loofiRefreshInterval)
        running: hub.primary && Boolean(hub.settings.loofiEnabled)
        repeat: true
        onTriggered: { if (hub.canRefreshBackend(loofiBackend, false)) loofiBackend.refresh(); }
    }
    Timer {
        id: ollamaRefreshTimer
        interval: (hub.settings.ollamaRefreshInterval || 30) * 1000
        running: hub.primary && Boolean(hub.settings.ollamaEnabled)
        repeat: true
        onTriggered: { if (hub.canRefreshBackend(ollamaBackend, false)) ollamaBackend.refresh(); }
    }

    Timer {
        id: pruneTimer
        interval: 24 * 60 * 60 * 1000
        running: hub.primary
        repeat: true
        onTriggered: usageDatabase.pruneOldData()
    }

    Timer {
        id: antigravityRefreshTimer
        interval: Math.max(60, hub.settings.refreshInterval) * 1000
        running: hub.primary && Boolean(hub.settings.antigravityEnabled)
        repeat: true
        onTriggered: antigravityMonitor.refreshQuota()
    }

    Timer {
        id: copilotOrgTimer
        interval: 60 * 60 * 1000
        running: hub.primary && Boolean(hub.settings.copilotEnabled)
                 && copilotMonitor.githubToken !== "" && copilotMonitor.orgName !== ""
        repeat: true
        onTriggered: copilotMonitor.fetchOrgMetrics()
    }

    // ── Collections & Derived Metrics ──

    readonly property var allProviders: [
        { name: "Ollama", dbName: "Ollama", configKey: "ollama", backend: ollamaBackend, enabled: Boolean(hub.settings.ollamaEnabled), color: "#9B9B9B", requiresApiKey: false },
        { name: "Loofi Server", dbName: "LoofiServer", configKey: "loofi", backend: loofiBackend, enabled: Boolean(hub.settings.loofiEnabled), color: "#FF6B35", requiresApiKey: false },
        { name: "OpenAI", dbName: "OpenAI", configKey: "openai", backend: openaiBackend, enabled: Boolean(hub.settings.openaiEnabled), color: "#10A37F" },
        { name: "Anthropic", dbName: "Anthropic", configKey: "anthropic", backend: anthropicBackend, enabled: Boolean(hub.settings.anthropicEnabled), color: "#D4A574" },
        { name: "Google Gemini", dbName: "Google", configKey: "google", backend: googleBackend, enabled: Boolean(hub.settings.googleEnabled), color: "#4285F4" },
        { name: "Mistral AI", dbName: "Mistral", configKey: "mistral", backend: mistralBackend, enabled: Boolean(hub.settings.mistralEnabled), color: "#FF7000" },
        { name: "DeepSeek", dbName: "DeepSeek", configKey: "deepseek", backend: deepseekBackend, enabled: Boolean(hub.settings.deepseekEnabled), color: "#5B6EE1" },
        { name: "Groq", dbName: "Groq", configKey: "groq", backend: groqBackend, enabled: Boolean(hub.settings.groqEnabled), color: "#F55036" },
        { name: "xAI / Grok", dbName: "xAI", configKey: "xai", backend: xaiBackend, enabled: Boolean(hub.settings.xaiEnabled), color: "#1DA1F2" },
        { name: "OpenRouter", dbName: "OpenRouter", configKey: "openrouter", backend: openrouterBackend, enabled: Boolean(hub.settings.openrouterEnabled), color: "#6366F1" },
        { name: "Together AI", dbName: "Together", configKey: "together", backend: togetherBackend, enabled: Boolean(hub.settings.togetherEnabled), color: "#0EA5E9" },
        { name: "Cohere", dbName: "Cohere", configKey: "cohere", backend: cohereBackend, enabled: Boolean(hub.settings.cohereEnabled), color: "#39D353" },
        { name: "Google Veo", dbName: "GoogleVeo", configKey: "googleveo", backend: googleveoBackend, enabled: Boolean(hub.settings.googleveoEnabled), color: "#EA4335" },
        { name: "Azure OpenAI", dbName: "AzureOpenAI", configKey: "azure", backend: azureBackend, enabled: Boolean(hub.settings.azureEnabled), color: "#0078D4" }
    ]

    readonly property var allSubscriptionTools: [
        { name: "Claude Code", monitor: claudeCodeMonitor, enabled: Boolean(hub.settings.claudeCodeEnabled), notify: Boolean(hub.settings.claudeCodeNotifications) },
        { name: "OpenCode", monitor: openCodeMonitor, enabled: Boolean(hub.settings.openCodeEnabled), notify: Boolean(hub.settings.openCodeNotifications) },
        { name: "Codex CLI", monitor: codexCliMonitor, enabled: Boolean(hub.settings.codexEnabled), notify: Boolean(hub.settings.codexNotifications) },
        { name: "GitHub Copilot", monitor: copilotMonitor, enabled: Boolean(hub.settings.copilotEnabled), notify: Boolean(hub.settings.copilotNotifications) },
        { name: "Antigravity", monitor: antigravityMonitor, enabled: Boolean(hub.settings.antigravityEnabled), notify: Boolean(hub.settings.antigravityNotifications) },
        { name: "Cursor AI", monitor: cursorMonitor, enabled: Boolean(hub.settings.cursorEnabled), notify: Boolean(hub.settings.cursorNotifications) },
        { name: "Windsurf", monitor: windsurfMonitor, enabled: Boolean(hub.settings.windsurfEnabled), notify: Boolean(hub.settings.windsurfNotifications) }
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

    function applyPlanByIndex(monitor, idx, withSecondary) {
        if (!monitor) return;
        var plans = monitor.availablePlans();
        if (idx >= 0 && idx < plans.length) {
            monitor.planTier = plans[idx];
            if (monitor.usageLimit === 0) {
                monitor.usageLimit = monitor.defaultLimitForPlan(plans[idx]);
            }
            if (withSecondary && monitor.hasSecondaryLimit) {
                monitor.secondaryUsageLimit = monitor.defaultSecondaryLimitForPlan(plans[idx]);
            }
        }
    }

    function formatCompactMetric(value) {
        if (value >= 1000000)
            return (value / 1000000).toFixed(1) + "M";
        if (value >= 1000)
            return (value / 1000).toFixed(1) + "K";
        return value.toString();
    }

    function refreshAll() {
        if (!hub.primary) return;
        for (var i = 0; i < allProviders.length; i++) {
            var provider = allProviders[i];
            if (provider.enabled && canRefreshBackend(provider.backend, provider.requiresApiKey !== false)) {
                provider.backend.refresh();
            }
        }
        if (hub.settings.antigravityEnabled) {
            antigravityMonitor.refreshQuota();
        }
    }

    function loadApiKeys() {
        if (!hub.primary) return;
        for (var i = 0; i < allProviders.length; i++) {
            if (allProviders[i].enabled && allProviders[i].requiresApiKey !== false) {
                var key = secrets.getKey(allProviders[i].configKey);
                if (key) allProviders[i].backend.setApiKey(key);
            }
        }
        refreshAll();
    }

    function recordProviderSnapshot(providerName, backend) {
        if (!hub.primary || !usageDatabase.enabled) return;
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
        if (!hub.primary || !usageDatabase.enabled) return;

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

        var lastDay = new Date(now.getFullYear(), now.getMonth() + 1, 0).getDate();
        var daysRemaining = Math.max(0, lastDay - now.getDate());

        totalMonthlyProjection = totalMonthlyCost + (avgDailySum * daysRemaining);
    }

    function connectProviderSignals() {
        for (var i = 0; i < allProviders.length; i++) {
            var p = allProviders[i];
            var b = p.backend;
            b.quotaWarning.connect(handleQuotaWarning);
            b.budgetWarning.connect(handleBudgetWarning);
            b.budgetExceeded.connect(handleBudgetExceeded);
            b.providerDisconnected.connect(handleProviderDisconnected);
            b.providerReconnected.connect(handleProviderReconnected);
            b.errorChanged.connect(makeErrorHandler(p.name, p.configKey, b));
            b.dataUpdated.connect(makeSnapshotHandler(p.dbName, b));
        }
    }

    function makeErrorHandler(displayName, configKey, backend) {
        var title = hub.i18n("%1 Error", displayName);
        return function() {
            if (!hub.primary) return;
            if (!backend.error) {
                clearNotification("error_" + title);
                return;
            }
            if (hub.settings.notifyOnError
                && hub.settings[configKey + "NotificationsEnabled"]) {
                sendNotification(title, backend.error);
            }
        };
    }

    function makeSnapshotHandler(dbName, backend) {
        return function() {
            if (!hub.primary) return;
            recordProviderSnapshot(dbName, backend);
            resetProviderNotificationState(backend);
            calculateMonthlyProjection();
        };
    }

    function resetProviderNotificationState(backend) {
        var provider = backend.name;

        if (backend.rateLimitRequests > 0) {
            var usedPercent = 100 - (backend.rateLimitRequestsRemaining * 100 / backend.rateLimitRequests);
            if (usedPercent < hub.settings.warningThreshold) {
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
        return Boolean(hub.settings[key + "NotificationsEnabled"]);
    }

    function canNotify(eventKey, signature) { return gate.canNotify(eventKey, signature); }
    function clearNotification(eventKey) { gate.clear(eventKey); }
    function clearNotifications(prefix) { gate.clearPrefix(prefix); }
    function withinCooldown(key) { return gate.withinCooldown(key); }

    function handleQuotaWarning(provider, percentUsed) {
        if (!hub.primary) return;
        if (!hub.settings.alertsEnabled) return;
        if (!isProviderNotificationEnabled(provider)) return;

        var isCritical = percentUsed >= hub.settings.criticalThreshold;
        var isWarning = percentUsed >= hub.settings.warningThreshold;

        if (isCritical || isWarning) {
            if (!withinCooldown("quotarecord_" + provider)) {
                usageDatabase.recordRateLimitEvent(provider,
                    isCritical ? "critical" : "warning", percentUsed);
            }
        }

        if (!isCritical && !isWarning) return;
        if (!canNotify("quota_" + provider, isCritical ? "critical" : "warning")) return;

        if (isCritical) {
            warningNotification.text = hub.i18n("%1: CRITICAL - %2% of rate limit used!", provider, percentUsed);
            warningNotification.urgency = Notification.CriticalUrgency;
            warningNotification.sendEvent();
        } else {
            warningNotification.text = hub.i18n("%1: Warning - %2% of rate limit used", provider, percentUsed);
            warningNotification.urgency = Notification.NormalUrgency;
            warningNotification.sendEvent();
        }
    }

    function handleBudgetWarning(provider, period, spent, budget) {
        if (!hub.primary) return;
        if (!hub.settings.alertsEnabled) return;
        if (!hub.settings.notifyOnBudgetWarning) return;
        if (!isProviderNotificationEnabled(provider)) return;
        if (!canNotify("budgetwarn_" + provider + "_" + period)) return;

        budgetNotification.text = hub.i18n("%1: %2 budget at %3% — $%4 / $%5",
            provider, period, Math.round(spent / budget * 100),
            spent.toFixed(2), budget.toFixed(2));
        budgetNotification.urgency = Notification.NormalUrgency;
        budgetNotification.sendEvent();
    }

    function handleBudgetExceeded(provider, period, spent, budget) {
        if (!hub.primary) return;
        if (!hub.settings.alertsEnabled) return;
        if (!hub.settings.notifyOnBudgetWarning) return;
        if (!isProviderNotificationEnabled(provider)) return;
        if (!canNotify("budget_" + provider + "_" + period)) return;

        budgetNotification.text = hub.i18n("%1: %2 budget exceeded! $%3 / $%4",
            provider, period, spent.toFixed(2), budget.toFixed(2));
        budgetNotification.urgency = Notification.CriticalUrgency;
        budgetNotification.sendEvent();
    }

    function handleProviderDisconnected(provider) {
        if (!hub.primary) return;
        clearNotification("reconnect_" + provider);
        if (!hub.settings.notifyOnDisconnect) return;
        if (!isProviderNotificationEnabled(provider)) return;
        if (!canNotify("disconnect_" + provider)) return;

        connectionNotification.eventId = "providerDisconnected";
        connectionNotification.iconName = hub.brandedNotificationIcon;
        connectionNotification.text = hub.i18n("%1 has disconnected", provider);
        connectionNotification.urgency = Notification.NormalUrgency;
        connectionNotification.sendEvent();
    }

    function handleProviderReconnected(provider) {
        if (!hub.primary) return;
        clearNotification("disconnect_" + provider);
        if (!hub.settings.notifyOnReconnect) return;
        if (!isProviderNotificationEnabled(provider)) return;
        if (!canNotify("reconnect_" + provider)) return;

        connectionNotification.eventId = "providerReconnected";
        connectionNotification.iconName = hub.brandedNotificationIcon;
        connectionNotification.text = hub.i18n("%1 has reconnected", provider);
        connectionNotification.urgency = Notification.LowUrgency;
        connectionNotification.sendEvent();
    }

    function sendNotification(title, message) {
        if (!hub.primary) return;
        if (!canNotify("error_" + title, message)) return;
        errorNotification.title = title;
        errorNotification.text = message;
        errorNotification.sendEvent();
    }

    function handleToolLimitWarning(toolName, percentUsed) {
        if (!hub.primary) return;
        if (!hub.settings.alertsEnabled) return;
        var tools = allSubscriptionTools;
        for (var i = 0; i < tools.length; i++) {
            if (tools[i].name === toolName && !tools[i].notify) return;
        }
        if (!canNotify("tool_warning_" + toolName)) return;

        subscriptionNotification.text = hub.i18n("%1: %2% of usage limit reached", toolName, Math.round(percentUsed));
        subscriptionNotification.urgency = percentUsed >= 95 ? Notification.CriticalUrgency : Notification.NormalUrgency;
        subscriptionNotification.sendEvent();
    }

    function handleToolLimitReached(toolName) {
        if (!hub.primary) return;
        if (!hub.settings.alertsEnabled) return;
        var tools = allSubscriptionTools;
        for (var i = 0; i < tools.length; i++) {
            if (tools[i].name === toolName && !tools[i].notify) return;
        }
        if (!canNotify("tool_limit_" + toolName)) return;

        subscriptionNotification.text = hub.i18n("%1: Usage limit reached!", toolName);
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
        if (!hub.primary) return;
        if (!hub.settings.alertsEnabled) return;
        if (!isToolNotificationEnabled(toolName)) return;
        if (code === "not_logged_in" || code === "cookies_not_found" || code === "not_installed") return;
        if (!canNotify("tool_sync_" + toolName + "_" + code, message)) return;

        var severity = Notification.LowUrgency;
        if (code === "session_expired" || code === "format_changed" || code === "organization_missing") {
            severity = Notification.CriticalUrgency;
        } else if (code === "network_error" || code === "invalid_response" || code === "unsupported_browser") {
            severity = Notification.NormalUrgency;
        }

        subscriptionNotification.text = hub.i18n("%1 sync: %2", toolName, message);
        subscriptionNotification.urgency = severity;
        subscriptionNotification.sendEvent();
    }

    function handleToolSyncCompleted(monitor, success) {
        if (success) clearNotifications("tool_sync_" + monitor.toolName + "_");
    }

    function resetToolNotificationState(monitor) {
        var toolName = monitor.toolName;
        if (!monitor.limitReached) clearNotification("tool_limit_" + toolName);
        if (monitor.percentUsed < hub.settings.warningThreshold) {
            clearNotification("tool_warning_" + toolName);
        }
    }

    function recordToolUsageSnapshot(monitor) {
        if (!hub.primary) return;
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

    function performBrowserSync() {
        if (!hub.primary || !hub.settings.browserSyncEnabled) return;

        if (hub.settings.claudeCodeEnabled && claudeCodeMonitor.installed) {
            var claudeHeader = browserCookies.getCookieHeader("claude.ai");
            claudeCodeMonitor.syncFromBrowser(claudeHeader, hub.settings.browserSyncBrowser);
        }

        if (hub.settings.openCodeEnabled && openCodeMonitor.installed) {
            var openCodeHeader = browserCookies.getCookieHeader("claude.ai");
            openCodeMonitor.syncFromBrowser(openCodeHeader, hub.settings.browserSyncBrowser);
        }

        if (hub.settings.codexEnabled && codexCliMonitor.installed) {
            var codexHeader = browserCookies.getCookieHeader("chatgpt.com");
            codexCliMonitor.syncFromBrowser(codexHeader, hub.settings.browserSyncBrowser);
        }
    }

    // ── Lifecycle ──

    property bool signalsConnected: false

    function activatePrimaryBackend() {
        if (!hub.primary) return;
        if (!hub.signalsConnected) {
            hub.connectProviderSignals();
            hub.signalsConnected = true;
        }
        usageDatabase.init();
        startupTimer.start();
        initialPruneTimer.start();
        if (hub.settings.browserSyncEnabled) {
            initialSyncTimer.start();
        }
        projectionStartupTimer.start();
    }

    Component.onCompleted: {
        if (hub.primary) {
            hub.activatePrimaryBackend();
        }
    }

    Timer {
        id: startupTimer
        interval: 200
        repeat: false
        onTriggered: {
            if (!hub.primary) return;
            if (secrets.walletOpen) {
                hub.loadApiKeys();
            } else {
                hub.refreshAll();
            }
        }
    }

    Timer {
        id: initialPruneTimer
        interval: 2000
        repeat: false
        onTriggered: {
            if (hub.primary) usageDatabase.pruneOldData();
        }
    }

    Timer {
        id: initialSyncTimer
        interval: 5000
        repeat: false
        onTriggered: {
            if (hub.primary) hub.performBrowserSync();
        }
    }

    Timer {
        id: projectionStartupTimer
        interval: 1000
        repeat: false
        onTriggered: {
            if (hub.primary) hub.calculateMonthlyProjection();
        }
    }

    // React to shared setting updates
    Connections {
        target: SharedSettings

        function onSettingChanged(key, value) {
            if (!hub.primary) return;

            switch (key) {
            case "openaiEnabled":
            case "anthropicEnabled":
            case "googleEnabled":
            case "mistralEnabled":
            case "deepseekEnabled":
            case "groqEnabled":
            case "xaiEnabled":
            case "openrouterEnabled":
            case "togetherEnabled":
            case "cohereEnabled":
            case "googleveoEnabled":
            case "azureEnabled":
                if (value) hub.loadApiKeys();
                break;
            case "loofiEnabled":
            case "ollamaEnabled":
                if (value) hub.refreshAll();
                break;
            case "loofiServerUrl":
                if (hub.settings.loofiEnabled) loofiBackend.refresh();
                break;
            case "ollamaServerUrl":
                if (hub.settings.ollamaEnabled) ollamaBackend.refresh();
                break;
            case "claudeCodeEnabled":
                if (value) {
                    claudeCodeMonitor.checkToolInstalled();
                    if (hub.settings.browserSyncEnabled) hub.performBrowserSync();
                }
                break;
            case "claudeCodePlan":
                hub.applyPlanByIndex(claudeCodeMonitor, value, true);
                break;
            case "openCodeEnabled":
                if (value) {
                    openCodeMonitor.checkToolInstalled();
                    if (hub.settings.browserSyncEnabled) hub.performBrowserSync();
                }
                break;
            case "openCodePlan":
                hub.applyPlanByIndex(openCodeMonitor, value, true);
                break;
            case "codexEnabled":
                if (value) {
                    codexCliMonitor.checkToolInstalled();
                    if (hub.settings.browserSyncEnabled) hub.performBrowserSync();
                }
                break;
            case "codexPlan":
                hub.applyPlanByIndex(codexCliMonitor, value, true);
                break;
            case "copilotEnabled":
                if (value) copilotMonitor.checkToolInstalled();
                break;
            case "copilotPlan":
                hub.applyPlanByIndex(copilotMonitor, value, false);
                break;
            case "cursorEnabled":
                if (value) cursorMonitor.checkToolInstalled();
                break;
            case "cursorPlan":
                hub.applyPlanByIndex(cursorMonitor, value, false);
                break;
            case "windsurfEnabled":
                if (value) windsurfMonitor.checkToolInstalled();
                break;
            case "windsurfPlan":
                hub.applyPlanByIndex(windsurfMonitor, value, false);
                break;
            case "antigravityEnabled":
                if (value) {
                    antigravityMonitor.checkToolInstalled();
                    antigravityMonitor.refreshQuota();
                }
                break;
            case "antigravityPlan":
                hub.applyPlanByIndex(antigravityMonitor, value, false);
                break;
            case "browserSyncEnabled":
            case "browserSyncProfile":
                if (hub.settings.browserSyncEnabled) hub.performBrowserSync();
                break;
            default:
                break;
            }
        }
    }
}
