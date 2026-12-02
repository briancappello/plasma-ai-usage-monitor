#include <QtTest>
#include <QSignalSpy>

#include "subscriptiontoolbackend.h"
#include "resilientnetworkaccessmanager.h"

/**
 * Minimal concrete subclass for testing SubscriptionToolBackend's non-virtual logic.
 */
class TestToolBackend : public SubscriptionToolBackend
{
    Q_OBJECT
public:
    explicit TestToolBackend(QObject *parent = nullptr)
        : SubscriptionToolBackend(parent)
        , m_hasSecondary(false)
    {}

    QString toolName() const override { return QStringLiteral("TestTool"); }
    QString iconName() const override { return QStringLiteral("test-tool-icon"); }
    QString toolColor() const override { return QStringLiteral("#FF0000"); }
    QString periodLabel() const override { return QStringLiteral("5-hour"); }
    void checkToolInstalled() override { setInstalled(true); }
    void detectActivity() override { /* no-op */ }
    QStringList availablePlans() const override { return {QStringLiteral("Free"), QStringLiteral("Pro")}; }
    int defaultLimitForPlan(const QString &plan) const override {
        return plan == QStringLiteral("Pro") ? 300 : 50;
    }

    // Allow tests to enable secondary limit
    void setHasSecondary(bool has) { m_hasSecondary = has; }
    bool hasSecondaryLimit() const override { return m_hasSecondary; }
    QString secondaryPeriodLabel() const override { return QStringLiteral("weekly"); }

    // Expose protected methods
    using SubscriptionToolBackend::setInstalled;
    using SubscriptionToolBackend::setUsageCount;
    using SubscriptionToolBackend::setSecondaryUsageCount;
    using SubscriptionToolBackend::setPeriodStart;
    using SubscriptionToolBackend::setSecondaryPeriodStart;
    using SubscriptionToolBackend::calculatePeriodEnd;
    using SubscriptionToolBackend::checkAndResetPeriod;
    using SubscriptionToolBackend::networkManager;

protected:
    UsagePeriod primaryPeriodType() const override { return FiveHour; }
    UsagePeriod secondaryPeriodType() const override { return Weekly; }

private:
    bool m_hasSecondary;
};

class SubscriptionToolBackendTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testIncrementUsage();
    void testResetUsage();
    void testPercentUsed();
    void testLimitReached();
    void testLimitReachedSignal();
    void testLimitWarningSignal();
    void testCalculatePeriodEndFiveHour();
    void testCalculatePeriodEndDaily();
    void testCalculatePeriodEndWeekly();
    void testCalculatePeriodEndMonthly();
    void testCalculatePeriodEndInvalidStart();
    void testSecondaryUsageTracking();
    void testCheckAndResetPeriod();
    void testDefaultLimitForPlan();
    void testTimeUntilResetFormat();
    void testUsesResilientNetworkManager();
    void testActiveSecondsBetween();
    void testProjectedPercentAtReset();
    void testSecondsUntilExhausted();
    void testRecentEstimate();
    void testBlendedEstimate();
    void testPaceLevelFor();
    void testSecondaryPaceProperties();
    void testPaceHysteresis();
};

namespace {
QDateTime mountain(int y, int m, int d, int h, int min = 0)
{
    return QDateTime(QDate(y, m, d), QTime(h, min), QTimeZone(QByteArrayLiteral("America/Denver")));
}
constexpr qint64 kHour = 3600;
}

void SubscriptionToolBackendTest::testActiveSecondsBetween()
{
    // A full week counts 16 active hours (06:00–22:00) per day.
    QCOMPARE(SubscriptionToolBackend::activeSecondsBetween(mountain(2026, 1, 12, 0), mountain(2026, 1, 19, 0)),
             7 * 16 * kHour);
    // Still 16 h/day across the DST switch (2026-03-08), since 06:00 and 22:00 are local.
    QCOMPARE(SubscriptionToolBackend::activeSecondsBetween(mountain(2026, 3, 5, 0), mountain(2026, 3, 12, 0)),
             7 * 16 * kHour);
    // Overnight is inactive.
    QCOMPARE(SubscriptionToolBackend::activeSecondsBetween(mountain(2026, 1, 12, 22), mountain(2026, 1, 13, 6)), 0);
    // Partial overlap at both ends: 20:00–22:00 plus 06:00–09:30.
    QCOMPARE(SubscriptionToolBackend::activeSecondsBetween(mountain(2026, 1, 12, 20), mountain(2026, 1, 13, 9, 30)),
             2 * kHour + 3 * kHour + 30 * 60);
    // The zone conversion works for UTC inputs too (13:00Z = 06:00 MST).
    QCOMPARE(SubscriptionToolBackend::activeSecondsBetween(
                 QDateTime(QDate(2026, 1, 12), QTime(13, 0), QTimeZone::utc()),
                 QDateTime(QDate(2026, 1, 12), QTime(14, 0), QTimeZone::utc())),
             kHour);
    QCOMPARE(SubscriptionToolBackend::activeSecondsBetween(mountain(2026, 1, 13, 0), mountain(2026, 1, 12, 0)), 0);
    QCOMPARE(SubscriptionToolBackend::activeSecondsBetween(QDateTime(), mountain(2026, 1, 12, 0)), 0);
}

void SubscriptionToolBackendTest::testProjectedPercentAtReset()
{
    // Window Mon 06:00 → next Mon 06:00: 112 active hours.
    const QDateTime start = mountain(2026, 1, 12, 6);
    const QDateTime end = start.addDays(7);
    // Wed 22:00: three active days (48 h) elapsed.
    const QDateTime wedNight = mountain(2026, 1, 14, 22);
    QCOMPARE(SubscriptionToolBackend::projectedPercentAtReset(30, start, end, wedNight), 30.0 * 112 / 48);

    // Overnight the projection holds steady instead of drifting greener.
    QCOMPARE(SubscriptionToolBackend::projectedPercentAtReset(30, start, end, mountain(2026, 1, 15, 3)),
             30.0 * 112 / 48);

    // Early in the window, elapsed time is floored at 16 active hours (1 active day):
    // 2% per 16 h over the remaining 111.5 h stays well below warning.
    QCOMPARE(SubscriptionToolBackend::projectedPercentAtReset(2, start, end, start.addSecs(30 * 60)),
             2.0 + 2.0 / 16 * 111.5);

    // After the window ends, the projection is just what was used.
    QCOMPARE(SubscriptionToolBackend::projectedPercentAtReset(60, start, end, end.addDays(1)), 60.0);

    QCOMPARE(SubscriptionToolBackend::projectedPercentAtReset(0, start, end, wedNight), 0.0);
    // Unknown window: fall back to the raw percentage.
    QCOMPARE(SubscriptionToolBackend::projectedPercentAtReset(42, QDateTime(), QDateTime(), wedNight), 42.0);
}

void SubscriptionToolBackendTest::testSecondsUntilExhausted()
{
    // Window Mon 06:00 → next Mon 06:00: 112 active hours.
    const QDateTime start = mountain(2026, 1, 12, 6);
    const QDateTime end = start.addDays(7);
    const QDateTime wedNight = mountain(2026, 1, 14, 22);

    // 60% in 48 active hours: the last 40% takes 32 active hours (Thu + Fri),
    // so it runs out Fri 22:00, two wall-clock days away.
    QCOMPARE(SubscriptionToolBackend::secondsUntilExhausted(60, start, end, wedNight), 48 * kHour);
    // Overnight hours don't count toward the burn, so the run-out time holds still.
    QCOMPARE(SubscriptionToolBackend::secondsUntilExhausted(60, start, end, mountain(2026, 1, 15, 3)),
             43 * kHour);
    // Mid-day: 50% in 40 active hours runs out after 40 more (Wed 8h + Thu + Fri).
    QCOMPARE(SubscriptionToolBackend::secondsUntilExhausted(50, start, end, mountain(2026, 1, 14, 14)),
             56 * kHour);

    // 30% by Wed night projects to 70%: it lasts until the reset.
    QCOMPARE(SubscriptionToolBackend::secondsUntilExhausted(30, start, end, wedNight), -1);
    QCOMPARE(SubscriptionToolBackend::secondsUntilExhausted(100, start, end, wedNight), 0);
    QCOMPARE(SubscriptionToolBackend::secondsUntilExhausted(0, start, end, wedNight), -1);
    QCOMPARE(SubscriptionToolBackend::secondsUntilExhausted(60, start, end, end.addDays(1)), -1);
    QCOMPARE(SubscriptionToolBackend::secondsUntilExhausted(60, QDateTime(), QDateTime(), wedNight), -1);

    QCOMPARE(SubscriptionToolBackend::timeUntilExhaustedText(-1), QString());
    QCOMPARE(SubscriptionToolBackend::timeUntilExhaustedText(0), QStringLiteral("now"));
    QCOMPARE(SubscriptionToolBackend::timeUntilExhaustedText(56 * kHour), QStringLiteral("2d 8h"));
}

void SubscriptionToolBackendTest::testRecentEstimate()
{
    using Sample = SubscriptionToolBackend::PaceSample;
    // Window Mon 06:00 → next Mon 06:00; Wed 12:00 leaves 74 active hours.
    const QDateTime end = mountain(2026, 1, 19, 6);
    const QDateTime noon = mountain(2026, 1, 14, 12);

    // Full trailing active day (Tue 12:00 → Wed 12:00 = 16 active hours):
    // usage rose from 36% to 52% (+16%), so the trailing-day rate is 1%/active-hour.
    const QList<Sample> ticks{{mountain(2026, 1, 12, 10), 10}, {mountain(2026, 1, 13, 12), 36},
                              {mountain(2026, 1, 14, 10), 50}, {noon, 52}};

    const auto estimate = SubscriptionToolBackend::recentEstimate(ticks, noon);
    QVERIFY(estimate.has_value());
    QCOMPARE(estimate->anchor, noon);
    QCOMPARE(estimate->percent, 52.0);
    QCOMPARE(estimate->ratePerActiveSec, 1.0 / kHour);
    QCOMPARE(SubscriptionToolBackend::projectedPercentAt(*estimate, end), 52.0 + 74);
    // 48% at 1%/h is 48 active hours: Wed 10 h + Thu + Fri + Sat 6 h, so Sat 12:00.
    QCOMPARE(SubscriptionToolBackend::secondsUntilExhausted(*estimate, end, noon), 72 * kHour);

    // Overnight (22:00 → 06:00) adds zero active hours, so the trailing-day rate holds steady.
    const QDateTime wedNight = mountain(2026, 1, 14, 22);
    const QDateTime thuEarly = mountain(2026, 1, 15, 3);
    QCOMPARE(SubscriptionToolBackend::recentEstimate(ticks, wedNight)->ratePerActiveSec,
             SubscriptionToolBackend::recentEstimate(ticks, thuEarly)->ratePerActiveSec);

    // After a full active day of silence (Thu 12:00, 16 active hours after the last tick),
    // the trailing-day rate drops cleanly to 0 instead of staying pinned.
    const QDateTime thuNoon = mountain(2026, 1, 15, 12);
    const auto idle = SubscriptionToolBackend::recentEstimate(ticks, thuNoon);
    QVERIFY(idle.has_value());
    QCOMPARE(idle->ratePerActiveSec, 0.0);
    QCOMPARE(SubscriptionToolBackend::secondsUntilExhausted(*idle, end, thuNoon), -1);

    // A short 2-hour coding sprint (+4% in 2h) with partial history (< 16 active hours)
    // is divided by the full 16-active-hour day (0.25%/h), NOT extrapolated as 2%/h.
    const QList<Sample> shortSprint{{mountain(2026, 1, 14, 10), 26}, {noon, 30}};
    const auto sprintEst = SubscriptionToolBackend::recentEstimate(shortSprint, noon);
    QVERIFY(sprintEst.has_value());
    QCOMPARE(sprintEst->ratePerActiveSec, 4.0 / (16 * kHour));

    // Not enough history/ticks, partial span too short (< 30m), or no rise in partial window: nullopt.
    QVERIFY(!SubscriptionToolBackend::recentEstimate({}, noon).has_value());
    QVERIFY(!SubscriptionToolBackend::recentEstimate({{noon, 52}}, noon).has_value());
    QVERIFY(!SubscriptionToolBackend::recentEstimate({{noon.addSecs(-60), 52}, {noon, 52}}, noon).has_value());
    QVERIFY(!SubscriptionToolBackend::recentEstimate({{noon.addSecs(-10 * 60), 50}, {noon, 51}}, noon).has_value());
}

void SubscriptionToolBackendTest::testBlendedEstimate()
{
    using Sample = SubscriptionToolBackend::PaceSample;
    const QDateTime start = mountain(2026, 1, 12, 6);
    const QDateTime end = start.addDays(7);
    // Thu 12:00: 54 active hours elapsed (Mon 16 + Tue 16 + Wed 16 + Thu 6), 58 remaining.
    const QDateTime thuNoon = mountain(2026, 1, 15, 12);

    // Healthy week (30% used by Thu noon = 0.56%/h) + normal 2-hour coding burst (+4% in 2h):
    // must NOT falsely spike to PaceCritical or claim we'll run out before reset.
    const QList<Sample> codingBurst{{mountain(2026, 1, 15, 10), 26}, {thuNoon, 30}};
    const auto weekly = SubscriptionToolBackend::weeklyAverageEstimate(30, start, end, thuNoon);
    const auto burstBlended = SubscriptionToolBackend::blendedEstimate(30, start, end, codingBurst, thuNoon);
    // Partial history lower bound (4%/16h = 0.25%/h) is below weekly (0.56%/h), so weekly holds.
    QCOMPARE(burstBlended.ratePerActiveSec, weekly.ratePerActiveSec);
    QVERIFY(SubscriptionToolBackend::projectedPercentAt(burstBlended, end) < 85.0);
    QCOMPARE(SubscriptionToolBackend::secondsUntilExhausted(burstBlended, end, thuNoon), -1);

    // Full trailing active day: 35% trailing-day + 65% weekly average.
    // Heavy sustained day (+32% over the last 16 active hours = 2%/h) pulls the blend upward.
    const QList<Sample> heavyDay{{mountain(2026, 1, 14, 12), 18}, {thuNoon, 50}};
    const auto weeklyHeavy = SubscriptionToolBackend::weeklyAverageEstimate(50, start, end, thuNoon);
    const auto recentHeavy = SubscriptionToolBackend::recentEstimate(heavyDay, thuNoon);
    QVERIFY(recentHeavy.has_value());
    const auto blendedHeavy = SubscriptionToolBackend::blendedEstimate(50, start, end, heavyDay, thuNoon);
    QVERIFY(qFuzzyCompare(blendedHeavy.ratePerActiveSec,
                          0.35 * recentHeavy->ratePerActiveSec + 0.65 * weeklyHeavy.ratePerActiveSec));
    QVERIFY(blendedHeavy.ratePerActiveSec > weeklyHeavy.ratePerActiveSec);

    // Quiet trailing day (+0% over the last 16 active hours) after a heavy start pulls the blend downward.
    const QList<Sample> quietDay{{mountain(2026, 1, 14, 10), 50}, {thuNoon, 50}};
    const auto blendedQuiet = SubscriptionToolBackend::blendedEstimate(50, start, end, quietDay, thuNoon);
    QVERIFY(qFuzzyCompare(blendedQuiet.ratePerActiveSec, 0.65 * weeklyHeavy.ratePerActiveSec));
    QVERIFY(blendedQuiet.ratePerActiveSec < weeklyHeavy.ratePerActiveSec);

    // Partial history with a massive surge (+24% in 2h → lower bound 1.5%/h > weekly) DOES pull upward.
    const QList<Sample> massiveSurge{{mountain(2026, 1, 15, 10), 26}, {thuNoon, 50}};
    const auto blendedSurge = SubscriptionToolBackend::blendedEstimate(50, start, end, massiveSurge, thuNoon);
    QVERIFY(blendedSurge.ratePerActiveSec > weeklyHeavy.ratePerActiveSec);
}

void SubscriptionToolBackendTest::testPaceLevelFor()
{
    QCOMPARE(SubscriptionToolBackend::paceLevelFor(0), SubscriptionToolBackend::PaceOk);
    QCOMPARE(SubscriptionToolBackend::paceLevelFor(84.9), SubscriptionToolBackend::PaceOk);
    QCOMPARE(SubscriptionToolBackend::paceLevelFor(85), SubscriptionToolBackend::PaceWarning);
    QCOMPARE(SubscriptionToolBackend::paceLevelFor(99.9), SubscriptionToolBackend::PaceWarning);
    QCOMPARE(SubscriptionToolBackend::paceLevelFor(100), SubscriptionToolBackend::PaceCritical);
    QCOMPARE(SubscriptionToolBackend::paceLevelFor(250), SubscriptionToolBackend::PaceCritical);
}

void SubscriptionToolBackendTest::testSecondaryPaceProperties()
{
    TestToolBackend t;
    t.setHasSecondary(true);
    t.setSecondaryUsageLimit(100);

    // A window that just ended: the projection equals usage.
    t.setSecondaryPeriodStart(QDateTime::currentDateTimeUtc().addDays(-7).addSecs(-60));
    t.setSecondaryUsageCount(90);
    QCOMPARE(t.secondaryProjectedPercent(), 90.0);
    QCOMPARE(t.secondaryPaceLevel(), static_cast<int>(SubscriptionToolBackend::PaceWarning));
    t.setSecondaryUsageCount(100);
    QCOMPARE(t.secondaryPaceLevel(), static_cast<int>(SubscriptionToolBackend::PaceCritical));

    // A burn rate that outruns the window goes red even at low absolute usage.
    t.setSecondaryPeriodStart(QDateTime::currentDateTimeUtc());
    t.setSecondaryUsageCount(30);
    QVERIFY(t.secondaryProjectedPercent() >= 100.0);
    QCOMPARE(t.secondaryPaceLevel(), static_cast<int>(SubscriptionToolBackend::PaceCritical));
    QVERIFY(!t.secondaryTimeUntilExhausted().isEmpty());
    QVERIFY(t.secondarySecondsUntilExhausted() > 0);
    QVERIFY(t.secondarySecondsUntilExhausted() < t.secondarySecondsUntilReset());

    // The 5-hour primary window has no run-out estimate.
    QVERIFY(t.timeUntilExhausted().isEmpty());
    QCOMPARE(t.secondsUntilExhausted(), -1);

    // The 5-hour primary window isn't paced.
    t.setUsageLimit(100);
    QCOMPARE(t.paceLevel(), static_cast<int>(SubscriptionToolBackend::PaceNone));
    QCOMPARE(t.projectedPercent(), t.percentUsed());

    QSignalSpy paceSpy(&t, &SubscriptionToolBackend::paceUpdated);
    Q_EMIT t.usageUpdated();
    QCOMPARE(paceSpy.count(), 1);
}

void SubscriptionToolBackendTest::testPaceHysteresis()
{
    TestToolBackend t;
    t.setHasSecondary(true);
    t.setSecondaryUsageLimit(10000);

    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QDateTime start = now.addDays(-5);
    const QDateTime end = start.addDays(7);
    t.setSecondaryPeriodStart(start);

    const qint64 elapsed = SubscriptionToolBackend::activeSecondsBetween(start, now);
    const qint64 total = SubscriptionToolBackend::activeSecondsBetween(start, end);
    const auto countForProjected = [elapsed, total](double targetProjected) {
        return static_cast<int>(std::round((targetProjected * static_cast<double>(elapsed) / static_cast<double>(total)) * 100.0));
    };

    // Start in PaceWarning (~98% projected).
    t.setSecondaryUsageCount(countForProjected(98.0));
    Q_EMIT t.usageUpdated();
    QCOMPARE(t.secondaryPaceLevel(), static_cast<int>(SubscriptionToolBackend::PaceWarning));
    QCOMPARE(t.secondarySecondsUntilExhausted(), -1);

    // A borderline excursion to ~102% does not immediately flip to PaceCritical.
    t.setSecondaryUsageCount(countForProjected(102.0));
    Q_EMIT t.usageUpdated();
    QCOMPARE(t.secondaryPaceLevel(), static_cast<int>(SubscriptionToolBackend::PaceWarning));
    QCOMPARE(t.secondarySecondsUntilExhausted(), -1);

    // Sustained ~102% over 3 evaluations promotes to PaceCritical and shows exhaustion.
    t.setSecondaryUsageCount(countForProjected(102.1));
    Q_EMIT t.usageUpdated();
    QCOMPARE(t.secondaryPaceLevel(), static_cast<int>(SubscriptionToolBackend::PaceWarning));
    t.setSecondaryUsageCount(countForProjected(102.2));
    Q_EMIT t.usageUpdated();
    QCOMPARE(t.secondaryPaceLevel(), static_cast<int>(SubscriptionToolBackend::PaceCritical));
    QVERIFY(t.secondarySecondsUntilExhausted() > 0);

    // A slight dip to ~97% as time passes (same window, non-decreasing usage) stays PaceCritical
    // because it is inside the 95%–100% deadband.
    QDateTime shifted = start;
    while (t.secondaryProjectedPercent() >= 98.5) {
        shifted = shifted.addSecs(-kHour);
        t.setSecondaryPeriodStart(shifted);
    }
    Q_EMIT t.usageUpdated();
    QVERIFY(t.secondaryProjectedPercent() >= 95.0 && t.secondaryProjectedPercent() < 100.0);
    QCOMPARE(t.secondaryPaceLevel(), static_cast<int>(SubscriptionToolBackend::PaceCritical));

    // Dropping clearly below the exit threshold (< 90%) demotes back to PaceWarning.
    t.setSecondaryPeriodStart(start.addDays(-1));
    Q_EMIT t.usageUpdated();
    QVERIFY(t.secondaryProjectedPercent() >= 80.0 && t.secondaryProjectedPercent() < 90.0);
    QCOMPARE(t.secondaryPaceLevel(), static_cast<int>(SubscriptionToolBackend::PaceWarning));
    QCOMPARE(t.secondarySecondsUntilExhausted(), -1);
}

void SubscriptionToolBackendTest::testUsesResilientNetworkManager()
{
    TestToolBackend t;
    QVERIFY(dynamic_cast<ResilientNetworkAccessManager *>(t.networkManager()) != nullptr);
}

void SubscriptionToolBackendTest::testIncrementUsage()
{
    TestToolBackend t;
    t.setUsageLimit(100);
    t.setPeriodStart(QDateTime::currentDateTimeUtc());

    QSignalSpy usageSpy(&t, &SubscriptionToolBackend::usageUpdated);
    QSignalSpy activitySpy(&t, &SubscriptionToolBackend::activityDetected);

    t.incrementUsage();

    QCOMPARE(t.usageCount(), 1);
    QVERIFY(usageSpy.count() >= 1);
    QCOMPARE(activitySpy.count(), 1);
    QCOMPARE(activitySpy.first().at(0).toString(), QStringLiteral("TestTool"));
    QVERIFY(t.lastActivity().isValid());
}

void SubscriptionToolBackendTest::testResetUsage()
{
    TestToolBackend t;
    t.setPeriodStart(QDateTime::currentDateTimeUtc());
    t.setUsageLimit(100);
    t.incrementUsage();
    t.incrementUsage();
    QCOMPARE(t.usageCount(), 2);

    QSignalSpy usageSpy(&t, &SubscriptionToolBackend::usageUpdated);
    t.resetUsage();

    QCOMPARE(t.usageCount(), 0);
    QVERIFY(t.periodStart().isValid());
    QVERIFY(usageSpy.count() >= 1);
}

void SubscriptionToolBackendTest::testPercentUsed()
{
    TestToolBackend t;

    // Zero limit — should return 0
    QVERIFY(qAbs(t.percentUsed()) < 0.01);

    t.setUsageLimit(100);
    t.setUsageCount(50);
    QVERIFY(qAbs(t.percentUsed() - 50.0) < 0.01);

    t.setUsageCount(100);
    QVERIFY(qAbs(t.percentUsed() - 100.0) < 0.01);
}

void SubscriptionToolBackendTest::testLimitReached()
{
    TestToolBackend t;
    t.setUsageLimit(5);

    QVERIFY(!t.isLimitReached());
    t.setUsageCount(4);
    QVERIFY(!t.isLimitReached());
    t.setUsageCount(5);
    QVERIFY(t.isLimitReached());
    t.setUsageCount(6);
    QVERIFY(t.isLimitReached());
}

void SubscriptionToolBackendTest::testLimitReachedSignal()
{
    TestToolBackend t;
    t.setUsageLimit(3);
    t.setPeriodStart(QDateTime::currentDateTimeUtc());

    QSignalSpy limitSpy(&t, &SubscriptionToolBackend::limitReached);

    t.incrementUsage(); // 1
    t.incrementUsage(); // 2
    QCOMPARE(limitSpy.count(), 0);

    t.incrementUsage(); // 3 — limit reached
    QCOMPARE(limitSpy.count(), 1);
    QCOMPARE(limitSpy.first().at(0).toString(), QStringLiteral("TestTool"));
}

void SubscriptionToolBackendTest::testLimitWarningSignal()
{
    TestToolBackend t;
    t.setUsageLimit(10);
    t.setPeriodStart(QDateTime::currentDateTimeUtc());

    QSignalSpy warningSpy(&t, &SubscriptionToolBackend::limitWarning);

    // Increment to 7 — no warning yet (70%)
    for (int i = 0; i < 7; ++i) t.incrementUsage();
    QCOMPARE(warningSpy.count(), 0);

    // Increment to 8 — 80% triggers warning
    t.incrementUsage();
    QCOMPARE(warningSpy.count(), 1);
    QCOMPARE(warningSpy.first().at(0).toString(), QStringLiteral("TestTool"));
    QCOMPARE(warningSpy.first().at(1).toInt(), 80);
}

void SubscriptionToolBackendTest::testCalculatePeriodEndFiveHour()
{
    TestToolBackend t;
    QDateTime start(QDate(2026, 1, 15), QTime(10, 0, 0), QTimeZone::utc());
    QDateTime end = t.calculatePeriodEnd(SubscriptionToolBackend::FiveHour, start);

    QCOMPARE(end, start.addSecs(5 * 3600));
}

void SubscriptionToolBackendTest::testCalculatePeriodEndDaily()
{
    TestToolBackend t;
    QDateTime start(QDate(2026, 1, 15), QTime(10, 0, 0), QTimeZone::utc());
    QDateTime end = t.calculatePeriodEnd(SubscriptionToolBackend::Daily, start);

    QCOMPARE(end, start.addDays(1));
}

void SubscriptionToolBackendTest::testCalculatePeriodEndWeekly()
{
    TestToolBackend t;
    QDateTime start(QDate(2026, 1, 15), QTime(10, 0, 0), QTimeZone::utc());
    QDateTime end = t.calculatePeriodEnd(SubscriptionToolBackend::Weekly, start);

    QCOMPARE(end, start.addDays(7));
}

void SubscriptionToolBackendTest::testCalculatePeriodEndMonthly()
{
    TestToolBackend t;
    QDateTime start(QDate(2026, 1, 15), QTime(10, 0, 0), QTimeZone::utc());
    QDateTime end = t.calculatePeriodEnd(SubscriptionToolBackend::Monthly, start);

    // Should be 1st of next month at 00:00 UTC
    QDateTime expected(QDate(2026, 2, 1), QTime(0, 0, 0), QTimeZone::utc());
    QCOMPARE(end, expected);
}

void SubscriptionToolBackendTest::testCalculatePeriodEndInvalidStart()
{
    TestToolBackend t;
    QDateTime end = t.calculatePeriodEnd(SubscriptionToolBackend::FiveHour, QDateTime());
    QVERIFY(!end.isValid());
}

void SubscriptionToolBackendTest::testSecondaryUsageTracking()
{
    TestToolBackend t;
    t.setHasSecondary(true);
    t.setSecondaryUsageLimit(100);
    t.setPeriodStart(QDateTime::currentDateTimeUtc());
    t.setSecondaryPeriodStart(QDateTime::currentDateTimeUtc());
    t.setUsageLimit(50);

    // Increment should bump both primary and secondary
    t.incrementUsage();
    QCOMPARE(t.usageCount(), 1);
    QCOMPARE(t.secondaryUsageCount(), 1);

    t.setSecondaryUsageCount(99);
    QVERIFY(!t.isSecondaryLimitReached());
    t.setSecondaryUsageCount(100);
    QVERIFY(t.isSecondaryLimitReached());

    QVERIFY(qAbs(t.secondaryPercentUsed() - 100.0) < 0.01);
}

void SubscriptionToolBackendTest::testCheckAndResetPeriod()
{
    TestToolBackend t;
    // Set period start to 6 hours ago (past the 5-hour window)
    QDateTime oldStart = QDateTime::currentDateTimeUtc().addSecs(-6 * 3600);
    t.setPeriodStart(oldStart);
    t.setUsageLimit(100);
    t.setUsageCount(42);

    QSignalSpy usageSpy(&t, &SubscriptionToolBackend::usageUpdated);
    t.checkAndResetPeriod();

    // Usage should be reset because the period expired
    QCOMPARE(t.usageCount(), 0);
    QVERIFY(usageSpy.count() >= 1);
    // Period start should be updated to now (approximately)
    QVERIFY(t.periodStart().secsTo(QDateTime::currentDateTimeUtc()) < 2);
}

void SubscriptionToolBackendTest::testDefaultLimitForPlan()
{
    TestToolBackend t;
    QCOMPARE(t.defaultLimitForPlan(QStringLiteral("Pro")), 300);
    QCOMPARE(t.defaultLimitForPlan(QStringLiteral("Free")), 50);
}

void SubscriptionToolBackendTest::testTimeUntilResetFormat()
{
    TestToolBackend t;
    // Set period start to now — 5 hours from now
    t.setPeriodStart(QDateTime::currentDateTimeUtc());

    int secs = t.secondsUntilReset();
    // Should be approximately 5 hours (18000 secs) ± a few seconds
    QVERIFY(secs > 17990 && secs <= 18000);

    QString timeStr = t.timeUntilReset();
    // Should contain hours and minutes
    QVERIFY(timeStr.contains(QLatin1Char('h')));
}

QTEST_MAIN(SubscriptionToolBackendTest)
#include "test_subscriptiontoolbackend.moc"
