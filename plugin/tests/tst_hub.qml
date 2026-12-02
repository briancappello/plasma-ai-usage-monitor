import QtQuick
import QtTest
import "../../package/contents/ui" as UI

Item {
    id: root

    TestCase {
        name: "HubSingletonIntegration"

        function test_hubSingletonAndTranslations() {
            verify(UI.Hub.primary);
            verify(UI.Hub.settings !== null);
            compare(UI.Hub.l10n.i18n("AI Usage Monitor"), "AI Usage Monitor");
            compare(UI.Hub.i18n("Hello %1", "KDE"), "Hello KDE");
            verify(UI.Hub.allProviders.length >= 14);
            verify(UI.Hub.allSubscriptionTools.length >= 7);
            compare(UI.Hub.allSubscriptionTools[4].name, "Antigravity");
        }
    }
}
