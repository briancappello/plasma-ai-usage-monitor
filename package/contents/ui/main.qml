import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.kirigami as Kirigami
import com.github.loofi.aiusagemonitor 1.0

PlasmoidItem {
    id: root

    switchWidth: Kirigami.Units.gridUnit * 12
    switchHeight: Kirigami.Units.gridUnit * 12

    // Mirror this applet's KConfigPropertyMap with the process-wide SharedSettings store.
    SettingsMirror {
        id: settingsMirror
        configuration: Plasmoid.configuration
    }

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
                    info += i18n("%1 req/24h", root.formatCompactMetric(p.backend.requestCount || 0));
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

    // Forward shared backend state from Hub so views keep their `root.*` interface.
    readonly property var usageDb: Hub.usageDb
    readonly property var antigravity: Hub.antigravity
    readonly property var allProviders: Hub.allProviders
    readonly property var allSubscriptionTools: Hub.allSubscriptionTools
    readonly property int enabledToolCount: Hub.enabledToolCount
    readonly property int connectedCount: Hub.connectedCount
    readonly property double totalCost: Hub.totalCost
    readonly property double totalMonthlyProjection: Hub.totalMonthlyProjection

    function formatCompactMetric(value) { return Hub.formatCompactMetric(value); }
    function refreshAll() { Hub.refreshAll(); }
    function performBrowserSync() { Hub.performBrowserSync(); }

    compactRepresentation: CompactRepresentation {}
    fullRepresentation: FullRepresentation {}

    Plasmoid.contextualActions: [
        PlasmaCore.Action {
            text: i18n("Refresh All")
            icon.name: "view-refresh"
            onTriggered: root.refreshAll()
        }
    ]
}
