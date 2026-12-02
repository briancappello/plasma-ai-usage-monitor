#include <QtTest>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimeZone>

#include "antigravitymonitor.h"

class AntigravityMonitorTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void cleanup();
    void testIdentityAndPlans();
    void testParseCliUsagePayload();
    void testParseQuotaSummaryCamelCaseFallback();
    void testParseErrorStates();
    void testApplyParsedUsageAndScopedBars();
    void testWarningHysteresis();
    void testRefreshQuotaWithMockCli();
    void testRefreshQuotaAuthFailure();
};

void AntigravityMonitorTest::cleanup()
{
    qunsetenv("PLASMA_AI_MONITOR_AGY_BIN");
}

void AntigravityMonitorTest::testIdentityAndPlans()
{
    AntigravityMonitor monitor;
    QCOMPARE(monitor.toolName(), QStringLiteral("Antigravity"));
    QCOMPARE(monitor.periodLabel(), QStringLiteral("Weekly"));
    QCOMPARE(monitor.toolColor(), QStringLiteral("#4285F4"));
    QVERIFY(monitor.hasSubscriptionCost());
    QVERIFY(!monitor.hasSecondaryLimit());
    QVERIFY(monitor.isSyncEnabled());

    const QStringList plans = monitor.availablePlans();
    QVERIFY(plans.contains(QStringLiteral("Standard")));
    QVERIFY(plans.contains(QStringLiteral("Pro")));
    QVERIFY(plans.contains(QStringLiteral("Ultra")));
    QCOMPARE(monitor.defaultLimitForPlan(QStringLiteral("Ultra")), 100);
    QCOMPARE(monitor.defaultCostForPlan(QStringLiteral("Standard")), 0.0);
    QCOMPARE(monitor.defaultCostForPlan(QStringLiteral("Pro")), 20.0);
    QCOMPARE(monitor.defaultCostForPlan(QStringLiteral("Ultra")), 250.0);
}

void AntigravityMonitorTest::testParseCliUsagePayload()
{
    // Includes leading spinner text and epoch-zero untouched 3P buckets, matching real `agy` output.
    const QByteArray raw = R"(⠋ Fetching...
{
  "conversation_id": "",
  "status": "SUCCESS",
  "num_turns": 0,
  "command": {
    "name": "usage",
    "data": {
      "groups": [
        {
          "name": "Gemini Models",
          "buckets": [
            {
              "id": "gemini-weekly",
              "name": "Weekly Limit Remaining",
              "window": "weekly",
              "remaining_fraction": 0.9875,
              "reset_time": "2026-12-09T00:55:48Z"
            },
            {
              "id": "gemini-5h",
              "name": "Five Hour Limit Remaining",
              "window": "5h",
              "remaining_fraction": 0.82,
              "reset_time": "2026-12-02T05:55:48Z"
            }
          ]
        },
        {
          "name": "Claude and GPT models",
          "buckets": [
            {
              "id": "3p-weekly",
              "name": "Weekly Limit Remaining",
              "window": "weekly",
              "remaining_fraction": 1,
              "reset_time": "1970-01-01T00:00:00Z"
            },
            {
              "id": "3p-5h",
              "name": "Five Hour Limit Remaining",
              "window": "5h",
              "remaining_fraction": 1,
              "reset_time": "1970-01-01T00:00:00Z"
            }
          ]
        }
      ]
    }
  }
})";

    const QVariantMap parsed = AntigravityMonitor::parseCliUsagePayload(raw);
    QVERIFY(parsed.value(QStringLiteral("ok")).toBool());
    QVERIFY(qAbs(parsed.value(QStringLiteral("weeklyPercentUsed")).toDouble() - 1.25) < 1e-6);
    QCOMPARE(parsed.value(QStringLiteral("weeklyResetAt")).toString(), QStringLiteral("2026-12-09T00:55:48Z"));
    QVERIFY(parsed.value(QStringLiteral("hasFiveHour")).toBool());
    QVERIFY(qAbs(parsed.value(QStringLiteral("fiveHourPercentUsed")).toDouble() - 18.0) < 1e-6);
    QCOMPARE(parsed.value(QStringLiteral("fiveHourResetAt")).toString(), QStringLiteral("2026-12-02T05:55:48Z"));
    QVERIFY(qAbs(parsed.value(QStringLiteral("maximumPercentUsed")).toDouble() - 18.0) < 1e-6);

    const QVariantList scoped = parsed.value(QStringLiteral("scopedLimits")).toList();
    QCOMPARE(scoped.size(), 3);

    const QVariantMap first = scoped.at(0).toMap();
    QCOMPARE(first.value(QStringLiteral("name")).toString(), QStringLiteral("5-hour window"));
    QVERIFY(!first.value(QStringLiteral("paced")).toBool());
    QVERIFY(qAbs(first.value(QStringLiteral("percent")).toDouble() - 18.0) < 1e-6);

    // Epoch-zero timestamps on untouched 3P buckets must be normalized to empty reset strings.
    const QVariantMap claudeWeekly = scoped.at(1).toMap();
    QCOMPARE(claudeWeekly.value(QStringLiteral("name")).toString(), QStringLiteral("Claude & GPT (Weekly)"));
    QVERIFY(claudeWeekly.value(QStringLiteral("paced")).toBool());
    QCOMPARE(claudeWeekly.value(QStringLiteral("percent")).toDouble(), 0.0);
    QVERIFY(claudeWeekly.value(QStringLiteral("resetsAt")).toString().isEmpty());
}

void AntigravityMonitorTest::testParseQuotaSummaryCamelCaseFallback()
{
    const QByteArray raw = R"({
      "response": {
        "groups": [
          {
            "displayName": "Gemini Models",
            "buckets": [
              {
                "bucketId": "gemini-weekly",
                "displayName": "Weekly Limit Remaining",
                "window": "weekly",
                "remainingFraction": 0.65,
                "resetTime": "2026-12-09T00:00:00Z"
              },
              {
                "bucketId": "gemini-5h",
                "displayName": "Five Hour Limit Remaining",
                "window": "5h",
                "remainingFraction": 0.40,
                "resetTime": "2026-12-02T04:00:00Z"
              }
            ]
          }
        ]
      }
    })";

    const QVariantMap parsed = AntigravityMonitor::parseCliUsagePayload(raw);
    QVERIFY(parsed.value(QStringLiteral("ok")).toBool());
    QVERIFY(qAbs(parsed.value(QStringLiteral("weeklyPercentUsed")).toDouble() - 35.0) < 1e-6);
    QVERIFY(qAbs(parsed.value(QStringLiteral("fiveHourPercentUsed")).toDouble() - 60.0) < 1e-6);
}

void AntigravityMonitorTest::testParseErrorStates()
{
    const QVariantMap empty = AntigravityMonitor::parseCliUsagePayload("not json at all");
    QVERIFY(!empty.value(QStringLiteral("ok")).toBool());
    QCOMPARE(empty.value(QStringLiteral("error")).toString(), QStringLiteral("invalid_response"));

    const QVariantMap authPlain = AntigravityMonitor::parseCliUsagePayload("Please sign in to Google Antigravity first.");
    QVERIFY(!authPlain.value(QStringLiteral("ok")).toBool());
    QCOMPARE(authPlain.value(QStringLiteral("error")).toString(), QStringLiteral("not_logged_in"));

    const QByteArray authJson = R"({"status":"ERROR","error":"Not logged in to Antigravity"})";
    const QVariantMap parsedAuthJson = AntigravityMonitor::parseCliUsagePayload(authJson);
    QVERIFY(!parsedAuthJson.value(QStringLiteral("ok")).toBool());
    QCOMPARE(parsedAuthJson.value(QStringLiteral("error")).toString(), QStringLiteral("not_logged_in"));
}

void AntigravityMonitorTest::testApplyParsedUsageAndScopedBars()
{
    AntigravityMonitor monitor;
    monitor.setEnabled(true);

    const QDateTime futureWeeklyReset = QDateTime::currentDateTimeUtc().addDays(5).addSecs(3600);
    const QDateTime futureFiveHourReset = QDateTime::currentDateTimeUtc().addSecs(3 * 3600);

    const QByteArray payload = QStringLiteral(R"({
      "status": "SUCCESS",
      "command": {
        "name": "usage",
        "data": {
          "groups": [
            {
              "name": "Gemini Models",
              "buckets": [
                {
                  "id": "gemini-weekly",
                  "name": "Weekly Limit Remaining",
                  "window": "weekly",
                  "remaining_fraction": 0.966,
                  "reset_time": "%1"
                },
                {
                  "id": "gemini-5h",
                  "name": "Five Hour Limit Remaining",
                  "window": "5h",
                  "remaining_fraction": 0.75,
                  "reset_time": "%2"
                }
              ]
            }
          ]
        }
      }
    })").arg(futureWeeklyReset.toString(Qt::ISODate), futureFiveHourReset.toString(Qt::ISODate)).toUtf8();

    QSignalSpy usageSpy(&monitor, &SubscriptionToolBackend::usageUpdated);
    QVERIFY(monitor.applyParsedUsage(AntigravityMonitor::parseCliUsagePayload(payload)));
    QCOMPARE(usageSpy.count(), 1);

    // Exact floating-point percentage preserved for bar fill & pace estimation,
    // while integer usageCount/usageLimit normalize to 3 / 100.
    QVERIFY(qAbs(monitor.percentUsed() - 3.4) < 1e-6);
    QCOMPARE(monitor.usageCount(), 3);
    QCOMPARE(monitor.usageLimit(), 100);
    QCOMPARE(monitor.syncStatus(), QStringLiteral("Synced"));
    QVERIFY(!monitor.isLimitReached());
    QVERIFY(monitor.secondsUntilReset() > 5 * 86400);

    // Primary weekly window is paced; stacked 5-hour scoped bar is unpaced (PaceNone = -1).
    QCOMPARE(monitor.paceLevel(), static_cast<int>(SubscriptionToolBackend::PaceOk));
    const QVariantList scoped = monitor.scopedLimits();
    QCOMPARE(scoped.size(), 1);
    const QVariantMap fiveHour = scoped.first().toMap();
    QCOMPARE(fiveHour.value(QStringLiteral("name")).toString(), QStringLiteral("5-hour window"));
    QCOMPARE(fiveHour.value(QStringLiteral("paceLevel")).toInt(), static_cast<int>(SubscriptionToolBackend::PaceNone));
    QVERIFY(fiveHour.value(QStringLiteral("timeUntilExhausted")).toString().isEmpty());
    QVERIFY(!fiveHour.value(QStringLiteral("timeUntilReset")).toString().isEmpty());
}

void AntigravityMonitorTest::testWarningHysteresis()
{
    AntigravityMonitor monitor;
    monitor.setEnabled(true);

    QSignalSpy warningSpy(&monitor, &SubscriptionToolBackend::limitWarning);
    QSignalSpy reachedSpy(&monitor, &SubscriptionToolBackend::limitReached);

    const auto makePayload = [](double weeklyRemaining, double fiveHourRemaining) {
        return QStringLiteral(R"({
          "status": "SUCCESS",
          "command": {"name": "usage", "data": {"groups": [{
            "name": "Gemini Models",
            "buckets": [
              {"id": "gemini-weekly", "window": "weekly", "remaining_fraction": %1},
              {"id": "gemini-5h", "window": "5h", "remaining_fraction": %2}
            ]
          }]}}
        })").arg(weeklyRemaining, 0, 'f', 4).arg(fiveHourRemaining, 0, 'f', 4).toUtf8();
    };

    // 5h hits 85% -> fires limitWarning once.
    QVERIFY(monitor.applyParsedUsage(AntigravityMonitor::parseCliUsagePayload(makePayload(0.90, 0.15))));
    QCOMPARE(warningSpy.count(), 1);
    QCOMPARE(reachedSpy.count(), 0);

    // Staying in warning band (88%) does not re-fire limitWarning.
    QVERIFY(monitor.applyParsedUsage(AntigravityMonitor::parseCliUsagePayload(makePayload(0.90, 0.12))));
    QCOMPARE(warningSpy.count(), 1);

    // 5h hits 100% -> fires limitReached and marks monitor.isLimitReached() true!
    QVERIFY(monitor.applyParsedUsage(AntigravityMonitor::parseCliUsagePayload(makePayload(0.90, 0.0))));
    QCOMPARE(reachedSpy.count(), 1);
    QVERIFY(monitor.isLimitReached());

    // After 5h resets back to 0% used -> clears limitReached and re-arms band.
    QVERIFY(monitor.applyParsedUsage(AntigravityMonitor::parseCliUsagePayload(makePayload(0.90, 1.0))));
    QVERIFY(!monitor.isLimitReached());
    QVERIFY(monitor.applyParsedUsage(AntigravityMonitor::parseCliUsagePayload(makePayload(0.90, 0.10))));
    QCOMPARE(warningSpy.count(), 2);
}

void AntigravityMonitorTest::testRefreshQuotaWithMockCli()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString scriptPath = tempDir.filePath(QStringLiteral("mock-agy.sh"));
    QFile script(scriptPath);
    QVERIFY(script.open(QIODevice::WriteOnly | QIODevice::Text));
    script.write(
        "#!/usr/bin/env sh\n"
        "cat <<'EOF'\n"
        "{\"status\":\"SUCCESS\",\"command\":{\"name\":\"usage\",\"data\":{\"groups\":[{\"name\":\"Gemini Models\",\"buckets\":["
        "{\"id\":\"gemini-weekly\",\"window\":\"weekly\",\"remaining_fraction\":0.88,\"reset_time\":\"2026-12-09T00:00:00Z\"},"
        "{\"id\":\"gemini-5h\",\"window\":\"5h\",\"remaining_fraction\":0.55,\"reset_time\":\"2026-12-02T05:00:00Z\"}"
        "]}]}}}\n"
        "EOF\n");
    script.close();
    QVERIFY(QFile::setPermissions(scriptPath,
        QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));

    qputenv("PLASMA_AI_MONITOR_AGY_BIN", scriptPath.toUtf8());

    AntigravityMonitor monitor;
    monitor.setEnabled(true);
    monitor.checkToolInstalled();
    QVERIFY(monitor.isInstalled());

    QSignalSpy syncSpy(&monitor, &SubscriptionToolBackend::syncCompleted);
    monitor.refreshQuota();
    QTRY_COMPARE_WITH_TIMEOUT(syncSpy.count(), 1, 5000);
    QVERIFY(syncSpy.first().at(0).toBool());
    QVERIFY(qAbs(monitor.percentUsed() - 12.0) < 1e-6);
    QCOMPARE(monitor.scopedLimits().first().toMap().value(QStringLiteral("percent")).toDouble(), 45.0);
}

void AntigravityMonitorTest::testRefreshQuotaAuthFailure()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString scriptPath = tempDir.filePath(QStringLiteral("mock-agy-unauth.sh"));
    QFile script(scriptPath);
    QVERIFY(script.open(QIODevice::WriteOnly | QIODevice::Text));
    script.write(
        "#!/usr/bin/env sh\n"
        "echo 'Not logged in. Run agy to sign in.' >&2\n"
        "exit 1\n");
    script.close();
    QVERIFY(QFile::setPermissions(scriptPath,
        QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));

    qputenv("PLASMA_AI_MONITOR_AGY_BIN", scriptPath.toUtf8());

    AntigravityMonitor monitor;
    monitor.setEnabled(true);

    QSignalSpy diagSpy(&monitor, &SubscriptionToolBackend::syncDiagnostic);
    QSignalSpy syncSpy(&monitor, &SubscriptionToolBackend::syncCompleted);
    monitor.refreshQuota();

    QTRY_COMPARE_WITH_TIMEOUT(syncSpy.count(), 1, 5000);
    QVERIFY(!syncSpy.first().at(0).toBool());
    QCOMPARE(diagSpy.count(), 1);
    QCOMPARE(diagSpy.first().at(1).toString(), QStringLiteral("not_logged_in"));
    QCOMPARE(monitor.syncStatus(), QStringLiteral("Not logged in"));
}

QTEST_MAIN(AntigravityMonitorTest)
#include "test_antigravitymonitor.moc"
