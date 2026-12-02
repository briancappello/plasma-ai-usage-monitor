#include "subscriptiontoolbackend.h"
#include <QDate>
#include <QDebug>
#include <QJsonArray>
#include <QTimeZone>
#include "resilientnetworkaccessmanager.h"

#include <algorithm>
#include <cmath>

namespace {
// Pace model: nearly all usage happens 06:00–22:00 Mountain time, every day.
constexpr int kActiveStartHour = 6;
constexpr int kActiveEndHour = 22;
// Floor on elapsed active time (one active day = 1/7 of a week), so early-week
// coding bursts don't extrapolate to an alarming rate unless >1 day's share is used.
constexpr qint64 kMinActiveElapsedSecs = 16 * 3600;
constexpr double kPaceWarningPercent = 85.0;
constexpr double kPaceCriticalPercent = 100.0;
// Hysteresis deadbands and confirmation counts to prevent threshold flicker.
constexpr double kPaceWarningExitPercent = 80.0;
constexpr double kPaceCriticalExitPercent = 95.0;
constexpr double kPaceWarningImmediatePercent = 92.0;
constexpr double kPaceCriticalImmediatePercent = 115.0;
constexpr int kPaceConfirmCount = 3;
// Recent burn rate is measured over one trailing active day (16 active hours),
// matching a realistic daily duty cycle rather than a short coding sprint.
constexpr qint64 kRecentRateWindowSecs = 16 * 3600;
// Ignore partial-window slopes shorter than this so integer rounding doesn't spike.
constexpr qint64 kMinRecentSpanSecs = 30 * 60;
// Cap on the trailing-day weight when blending with the weekly average.
constexpr double kRecentBlendWeight = 0.35;
constexpr qsizetype kMaxPaceTicks = 500;

const QTimeZone &paceTimeZone()
{
    static const QTimeZone tz = [] {
        const QTimeZone mountain(QByteArrayLiteral("America/Denver"));
        return mountain.isValid() ? mountain : QTimeZone::systemTimeZone();
    }();
    return tz;
}

QString formatDuration(qint64 secs)
{
    if (secs <= 0) return QStringLiteral("now");

    const qint64 hours = secs / 3600;
    const qint64 mins = (secs % 3600) / 60;

    if (hours > 24) {
        return QStringLiteral("%1d %2h").arg(hours / 24).arg(hours % 24);
    }
    if (hours > 0) {
        return QStringLiteral("%1h %2m").arg(hours).arg(mins);
    }
    return QStringLiteral("%1m").arg(mins);
}

// The wall-clock instant reached after `activeSecs` of active time from `from`.
QDateTime addActiveSeconds(const QDateTime &from, qint64 activeSecs)
{
    const QTimeZone &tz = paceTimeZone();
    qint64 remaining = activeSecs;
    QDate day = from.toTimeZone(tz).date();
    // A week window never needs more than a few days; the bound guards the loop.
    for (int i = 0; i < 366; ++i, day = day.addDays(1)) {
        const QDateTime activeStart = std::max(from, QDateTime(day, QTime(kActiveStartHour, 0), tz));
        const QDateTime activeEnd = QDateTime(day, QTime(kActiveEndHour, 0), tz);
        if (activeStart >= activeEnd) continue;
        const qint64 available = activeStart.secsTo(activeEnd);
        if (remaining <= available) return activeStart.addSecs(remaining);
        remaining -= available;
    }
    return QDateTime();
}
// The wall-clock instant `activeSecs` of active time before `from`.
QDateTime subtractActiveSeconds(const QDateTime &from, qint64 activeSecs)
{
    if (!from.isValid() || activeSecs <= 0) return from;
    const QTimeZone &tz = paceTimeZone();
    qint64 remaining = activeSecs;
    QDate day = from.toTimeZone(tz).date();
    for (int i = 0; i < 366; ++i, day = day.addDays(-1)) {
        const QDateTime activeStart(day, QTime(kActiveStartHour, 0), tz);
        const QDateTime activeEnd = std::min(from, QDateTime(day, QTime(kActiveEndHour, 0), tz));
        if (activeStart >= activeEnd) continue;
        const qint64 available = activeStart.secsTo(activeEnd);
        if (remaining <= available) return activeEnd.addSecs(-remaining);
        remaining -= available;
    }
    return QDateTime();
}
} // namespace

SubscriptionToolBackend::SubscriptionToolBackend(QObject *parent)
    : QObject(parent)
    , m_resetCheckTimer(new QTimer(this))
{
    // Check for period resets every 60 seconds
    m_resetCheckTimer->setInterval(60 * 1000);
    connect(m_resetCheckTimer, &QTimer::timeout, this, &SubscriptionToolBackend::checkAndResetPeriod);
    connect(m_resetCheckTimer, &QTimer::timeout, this, &SubscriptionToolBackend::updatePaceStates);
    connect(m_resetCheckTimer, &QTimer::timeout, this, &SubscriptionToolBackend::paceUpdated);
    // Record before paceUpdated, so pace readers see the new sample.
    connect(this, &SubscriptionToolBackend::usageUpdated, this, &SubscriptionToolBackend::recordPaceSamples);
    connect(this, &SubscriptionToolBackend::usageUpdated, this, &SubscriptionToolBackend::paceUpdated);
}

SubscriptionToolBackend::~SubscriptionToolBackend() = default;

// --- State ---

bool SubscriptionToolBackend::isEnabled() const { return m_enabled; }
void SubscriptionToolBackend::setEnabled(bool enabled)
{
    if (m_enabled != enabled) {
        m_enabled = enabled;
        if (enabled) {
            checkToolInstalled();
            if (m_periodStart.isNull()) {
                m_periodStart = QDateTime::currentDateTimeUtc();
                m_secondaryPeriodStart = QDateTime::currentDateTimeUtc();
            }
            m_resetCheckTimer->start();
        } else {
            m_resetCheckTimer->stop();
        }
        Q_EMIT enabledChanged();
    }
}

bool SubscriptionToolBackend::isInstalled() const { return m_installed; }
void SubscriptionToolBackend::setInstalled(bool installed)
{
    if (m_installed != installed) {
        m_installed = installed;
        Q_EMIT installedChanged();
    }
}

QString SubscriptionToolBackend::planTier() const { return m_planTier; }
void SubscriptionToolBackend::setPlanTier(const QString &tier)
{
    if (m_planTier != tier) {
        m_planTier = tier;
        Q_EMIT planTierChanged();
    }
}

// --- Usage ---

int SubscriptionToolBackend::usageCount() const { return m_usageCount; }
void SubscriptionToolBackend::setUsageCount(int count)
{
    m_usageCount = count;
}

int SubscriptionToolBackend::usageLimit() const { return m_usageLimit; }
void SubscriptionToolBackend::setUsageLimit(int limit)
{
    if (m_usageLimit != limit) {
        m_usageLimit = limit;
        Q_EMIT usageLimitChanged();
    }
}

double SubscriptionToolBackend::percentUsed() const
{
    if (m_usageLimit <= 0) return 0.0;
    return (static_cast<double>(m_usageCount) / m_usageLimit) * 100.0;
}

bool SubscriptionToolBackend::isLimitReached() const
{
    return m_usageLimit > 0 && m_usageCount >= m_usageLimit;
}

// --- Secondary Window ---

int SubscriptionToolBackend::secondaryUsageCount() const { return m_secondaryUsageCount; }
void SubscriptionToolBackend::setSecondaryUsageCount(int count)
{
    m_secondaryUsageCount = count;
}

int SubscriptionToolBackend::secondaryUsageLimit() const { return m_secondaryUsageLimit; }
void SubscriptionToolBackend::setSecondaryUsageLimit(int limit)
{
    if (m_secondaryUsageLimit != limit) {
        m_secondaryUsageLimit = limit;
        Q_EMIT usageLimitChanged();
    }
}

double SubscriptionToolBackend::secondaryPercentUsed() const
{
    if (m_secondaryUsageLimit <= 0) return 0.0;
    return (static_cast<double>(m_secondaryUsageCount) / m_secondaryUsageLimit) * 100.0;
}

bool SubscriptionToolBackend::isSecondaryLimitReached() const
{
    return m_secondaryUsageLimit > 0 && m_secondaryUsageCount >= m_secondaryUsageLimit;
}

QString SubscriptionToolBackend::secondaryPeriodLabel() const { return QString(); }
bool SubscriptionToolBackend::hasSecondaryLimit() const { return false; }
SubscriptionToolBackend::UsagePeriod SubscriptionToolBackend::secondaryPeriodType() const { return Weekly; }
int SubscriptionToolBackend::defaultSecondaryLimitForPlan(const QString &) const { return 0; }

// --- Time ---

QDateTime SubscriptionToolBackend::periodStart() const { return m_periodStart; }
void SubscriptionToolBackend::setPeriodStart(const QDateTime &start) { m_periodStart = start; }
void SubscriptionToolBackend::setSecondaryPeriodStart(const QDateTime &start) { m_secondaryPeriodStart = start; }

QDateTime SubscriptionToolBackend::periodEnd() const
{
    return calculatePeriodEnd(primaryPeriodType(), m_periodStart);
}

int SubscriptionToolBackend::secondsUntilReset() const
{
    QDateTime end = periodEnd();
    if (!end.isValid()) return 0;
    qint64 secs = QDateTime::currentDateTimeUtc().secsTo(end);
    return secs > 0 ? static_cast<int>(secs) : 0;
}

QString SubscriptionToolBackend::timeUntilReset() const
{
    return formatDuration(secondsUntilReset());
}

QDateTime SubscriptionToolBackend::lastActivity() const { return m_lastActivity; }
void SubscriptionToolBackend::setLastActivity(const QDateTime &time) { m_lastActivity = time; }

// --- Actions ---

void SubscriptionToolBackend::incrementUsage()
{
    checkAndResetPeriod();

    m_usageCount++;
    m_secondaryUsageCount++;
    m_lastActivity = QDateTime::currentDateTimeUtc();

    checkLimitWarnings();
    Q_EMIT usageUpdated();
    Q_EMIT activityDetected(toolName());
}

void SubscriptionToolBackend::recordActivity()
{
    m_lastActivity = QDateTime::currentDateTimeUtc();
    Q_EMIT usageUpdated();
    Q_EMIT activityDetected(toolName());
}

void SubscriptionToolBackend::resetUsage()
{
    m_usageCount = 0;
    m_periodStart = QDateTime::currentDateTimeUtc();
    Q_EMIT usageUpdated();
}

// --- Period Management ---

QDateTime SubscriptionToolBackend::calculatePeriodEnd(UsagePeriod period, const QDateTime &start) const
{
    if (!start.isValid()) return QDateTime();

    switch (period) {
    case FiveHour:
        return start.addSecs(5 * 3600);
    case Daily:
        return start.addDays(1);
    case Weekly:
        return start.addDays(7);
    case Monthly: {
        // Reset on 1st of next month at 00:00 UTC
        QDate d = start.date();
        QDate firstOfNext = d.addMonths(1);
        firstOfNext = QDate(firstOfNext.year(), firstOfNext.month(), 1);
        return QDateTime(firstOfNext, QTime(0, 0), QTimeZone::utc());
    }
    }
    return QDateTime();
}

void SubscriptionToolBackend::checkAndResetPeriod()
{
    QDateTime now = QDateTime::currentDateTimeUtc();

    // Check primary period
    QDateTime end = calculatePeriodEnd(primaryPeriodType(), m_periodStart);
    if (end.isValid() && now >= end) {
        m_usageCount = 0;
        m_periodStart = now;
        Q_EMIT usageUpdated();
    }

    // Check secondary period
    if (hasSecondaryLimit()) {
        QDateTime secEnd = calculatePeriodEnd(secondaryPeriodType(), m_secondaryPeriodStart);
        if (secEnd.isValid() && now >= secEnd) {
            m_secondaryUsageCount = 0;
            m_secondaryPeriodStart = now;
            Q_EMIT usageUpdated();
        }
    }
}

// --- Warning Checks ---

void SubscriptionToolBackend::checkLimitWarnings()
{
    if (m_usageLimit <= 0) return;

    double pct = percentUsed();

    if (m_usageCount >= m_usageLimit) {
        Q_EMIT limitReached(toolName());
    } else if (pct >= 80.0) {
        Q_EMIT limitWarning(toolName(), static_cast<int>(pct));
    }

    // Check secondary limit too
    if (hasSecondaryLimit() && m_secondaryUsageLimit > 0) {
        if (m_secondaryUsageCount >= m_secondaryUsageLimit) {
            Q_EMIT limitReached(toolName());
        }
    }
}

// --- Secondary Time ---

QDateTime SubscriptionToolBackend::secondaryPeriodEnd() const
{
    if (!hasSecondaryLimit()) return QDateTime();
    return calculatePeriodEnd(secondaryPeriodType(), m_secondaryPeriodStart);
}

int SubscriptionToolBackend::secondarySecondsUntilReset() const
{
    QDateTime end = secondaryPeriodEnd();
    if (!end.isValid()) return 0;
    qint64 secs = QDateTime::currentDateTimeUtc().secsTo(end);
    return secs > 0 ? static_cast<int>(secs) : 0;
}

QString SubscriptionToolBackend::secondaryTimeUntilReset() const
{
    return formatDuration(secondarySecondsUntilReset());
}

// --- Pace ---

qint64 SubscriptionToolBackend::activeSecondsBetween(const QDateTime &from, const QDateTime &to)
{
    if (!from.isValid() || !to.isValid() || to <= from) return 0;

    const QTimeZone &tz = paceTimeZone();
    const QDate lastDay = to.toTimeZone(tz).date();
    qint64 total = 0;
    for (QDate day = from.toTimeZone(tz).date(); day <= lastDay; day = day.addDays(1)) {
        const QDateTime activeStart = std::max(from, QDateTime(day, QTime(kActiveStartHour, 0), tz));
        const QDateTime activeEnd = std::min(to, QDateTime(day, QTime(kActiveEndHour, 0), tz));
        if (activeStart < activeEnd) total += activeStart.secsTo(activeEnd);
    }
    return total;
}

SubscriptionToolBackend::PaceEstimate SubscriptionToolBackend::weeklyAverageEstimate(
    double usedPercent, const QDateTime &windowStart, const QDateTime &windowEnd, const QDateTime &now)
{
    PaceEstimate estimate{now, usedPercent, 0.0};
    const qint64 total = activeSecondsBetween(windowStart, windowEnd);
    if (usedPercent <= 0.0 || total <= 0) return estimate;
    const qint64 elapsed = std::max(activeSecondsBetween(windowStart, std::min(now, windowEnd)),
                                    std::min(kMinActiveElapsedSecs, total));
    estimate.ratePerActiveSec = usedPercent / static_cast<double>(elapsed);
    return estimate;
}

std::optional<SubscriptionToolBackend::PaceEstimate> SubscriptionToolBackend::recentEstimate(
    const QList<PaceSample> &ticks, const QDateTime &now)
{
    if (ticks.isEmpty() || !now.isValid()) return std::nullopt;

    qsizetype lastIdx = ticks.size() - 1;
    while (lastIdx > 0 && ticks[lastIdx].time > now) --lastIdx;
    if (ticks[lastIdx].time > now) return std::nullopt;

    const double currentPercent = ticks[lastIdx].percent;
    const QDateTime cutoff = subtractActiveSeconds(now, kRecentRateWindowSecs);
    if (!cutoff.isValid()) return std::nullopt;

    // Full trailing active day observed: step-function baseline at `cutoff`
    // (usage held at the last sample at or before `cutoff`).
    if (ticks.first().time <= cutoff) {
        qsizetype baseIdx = 0;
        for (qsizetype i = 1; i <= lastIdx && ticks[i].time <= cutoff; ++i) {
            baseIdx = i;
        }
        const double used = std::max(0.0, currentPercent - ticks[baseIdx].percent);
        const double rate = used / static_cast<double>(kRecentRateWindowSecs);
        return PaceEstimate{now, currentPercent, rate};
    }

    // Partial history (< 16 active hours): dividing observed delta by the full
    // 16-hour window yields a true lower bound on the trailing-day burn rate,
    // preventing short coding sprints from extrapolating to 16 h/day.
    if (lastIdx < 1) return std::nullopt;
    const qint64 observedActive = activeSecondsBetween(ticks.first().time, now);
    const double used = currentPercent - ticks.first().percent;
    if (observedActive < kMinRecentSpanSecs || used <= 0.0) return std::nullopt;
    const double rate = used / static_cast<double>(kRecentRateWindowSecs);
    return PaceEstimate{now, currentPercent, rate};
}

SubscriptionToolBackend::PaceEstimate SubscriptionToolBackend::blendedEstimate(
    double usedPercent, const QDateTime &windowStart, const QDateTime &windowEnd,
    const QList<PaceSample> &ticks, const QDateTime &now)
{
    const PaceEstimate weekly = weeklyAverageEstimate(usedPercent, windowStart, windowEnd, now);
    const auto recent = recentEstimate(ticks, now);
    if (!recent.has_value()) return weekly;

    const QDateTime cutoff = subtractActiveSeconds(now, kRecentRateWindowSecs);
    const bool hasFullWindow = cutoff.isValid() && !ticks.isEmpty() && ticks.first().time <= cutoff;
    // With only partial history, `recent` is a lower bound: only let it pull
    // the estimate upward (e.g. a genuine heavy surge), never artificially down.
    if (!hasFullWindow && recent->ratePerActiveSec <= weekly.ratePerActiveSec) {
        return weekly;
    }

    const double rate = kRecentBlendWeight * recent->ratePerActiveSec
                        + (1.0 - kRecentBlendWeight) * weekly.ratePerActiveSec;
    return PaceEstimate{now, usedPercent, rate};
}

double SubscriptionToolBackend::projectedPercentAt(const PaceEstimate &estimate, const QDateTime &windowEnd)
{
    return estimate.percent + estimate.ratePerActiveSec * static_cast<double>(activeSecondsBetween(estimate.anchor, windowEnd));
}

qint64 SubscriptionToolBackend::secondsUntilExhausted(const PaceEstimate &estimate, const QDateTime &windowEnd,
                                                      const QDateTime &now)
{
    if (estimate.percent >= 100.0) return 0;
    if (estimate.ratePerActiveSec <= 0.0 || !windowEnd.isValid() || now >= windowEnd) return -1;
    // Active seconds from the anchor at this burn rate before usage reaches 100%.
    // The run-out moment is fixed to the anchor, so the countdown follows the clock.
    const double needed = (100.0 - estimate.percent) / estimate.ratePerActiveSec;
    if (needed >= static_cast<double>(activeSecondsBetween(estimate.anchor, windowEnd))) return -1;
    const QDateTime runsOut = addActiveSeconds(estimate.anchor, static_cast<qint64>(std::ceil(needed)));
    if (!runsOut.isValid() || runsOut >= windowEnd) return -1;
    return std::max<qint64>(1, now.secsTo(runsOut));
}

double SubscriptionToolBackend::projectedPercentAtReset(double usedPercent, const QDateTime &windowStart,
                                                        const QDateTime &windowEnd, const QDateTime &now)
{
    return projectedPercentAt(weeklyAverageEstimate(usedPercent, windowStart, windowEnd, now), windowEnd);
}

qint64 SubscriptionToolBackend::secondsUntilExhausted(double usedPercent, const QDateTime &windowStart,
                                                      const QDateTime &windowEnd, const QDateTime &now)
{
    return secondsUntilExhausted(weeklyAverageEstimate(usedPercent, windowStart, windowEnd, now), windowEnd, now);
}

QString SubscriptionToolBackend::timeUntilExhaustedText(qint64 secs)
{
    return secs < 0 ? QString() : formatDuration(secs);
}

SubscriptionToolBackend::PaceLevel SubscriptionToolBackend::paceLevelFor(double projectedPercent)
{
    if (projectedPercent >= kPaceCriticalPercent) return PaceCritical;
    if (projectedPercent >= kPaceWarningPercent) return PaceWarning;
    return PaceOk;
}

void SubscriptionToolBackend::recordPaceSamples()
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const auto record = [this, &now](const QString &key, double percent) {
        PaceHistory &history = m_paceHistory[key];
        if (history.seen && qFuzzyCompare(1.0 + percent, 1.0 + history.lastPercent)) return;
        if (history.seen && percent < history.lastPercent) {
            history.ticks.clear(); // a new window started
            history.hasStabilizedLevel = false;
            history.pendingCount = 0;
        }
        history.ticks.append({now, percent});
        const QDateTime cutoff = subtractActiveSeconds(now, kRecentRateWindowSecs);
        if (cutoff.isValid()) {
            while (history.ticks.size() > 2 && history.ticks[1].time <= cutoff) {
                history.ticks.removeFirst();
            }
        }
        while (history.ticks.size() > kMaxPaceTicks) history.ticks.removeFirst();
        history.seen = true;
        history.lastPercent = percent;
    };
    if (m_usageLimit > 0) record(QStringLiteral("primary"), percentUsed());
    if (hasSecondaryLimit() && m_secondaryUsageLimit > 0) record(QStringLiteral("secondary"), secondaryPercentUsed());
    for (const QVariant &entry : std::as_const(m_scopedLimits)) {
        const QVariantMap limit = entry.toMap();
        if (!limit.value(QStringLiteral("paced"), true).toBool()) continue;
        record(QStringLiteral("scoped:") + limit.value(QStringLiteral("name")).toString(),
               limit.value(QStringLiteral("percent")).toDouble());
    }
    updatePaceStates();
}

void SubscriptionToolBackend::updatePaceStates()
{
    const auto evaluate = [this](const QString &key, double usedPercent, const QDateTime &windowStart,
                                 const QDateTime &windowEnd) {
        PaceHistory &history = m_paceHistory[key];
        const double projected = projectedPercentAt(paceEstimate(key, usedPercent, windowStart, windowEnd), windowEnd);

        if (usedPercent >= kPaceCriticalPercent) {
            history.hasStabilizedLevel = true;
            history.stabilizedLevel = PaceCritical;
            history.pendingLevel = PaceCritical;
            history.pendingCount = 0;
            return;
        }

        if (!history.hasStabilizedLevel) {
            history.hasStabilizedLevel = true;
            history.stabilizedLevel = paceLevelFor(projected);
            history.pendingLevel = history.stabilizedLevel;
            history.pendingCount = 0;
            return;
        }

        const PaceLevel cur = history.stabilizedLevel;
        PaceLevel desired = cur;
        if (cur == PaceOk) {
            desired = (projected >= kPaceCriticalPercent)      ? PaceCritical
                      : (projected >= kPaceWarningPercent)     ? PaceWarning
                                                               : PaceOk;
        } else if (cur == PaceWarning) {
            desired = (projected >= kPaceCriticalPercent)      ? PaceCritical
                      : (projected < kPaceWarningExitPercent)  ? PaceOk
                                                               : PaceWarning;
        } else { // PaceCritical
            desired = (projected < kPaceWarningExitPercent)       ? PaceOk
                      : (projected < kPaceCriticalExitPercent) ? PaceWarning
                                                               : PaceCritical;
        }

        if (desired == cur) {
            history.pendingLevel = cur;
            history.pendingCount = 0;
            return;
        }

        const bool immediate = (desired == PaceCritical && projected >= kPaceCriticalImmediatePercent)
                               || (desired == PaceWarning && cur == PaceOk && projected >= kPaceWarningImmediatePercent)
                               || (desired == PaceOk && projected < kPaceWarningExitPercent - 5.0)
                               || (desired == PaceWarning && cur == PaceCritical
                                   && projected < kPaceCriticalExitPercent - 5.0);
        if (immediate) {
            history.stabilizedLevel = desired;
            history.pendingLevel = desired;
            history.pendingCount = 0;
            return;
        }

        if (history.pendingLevel == desired) {
            ++history.pendingCount;
        } else {
            history.pendingLevel = desired;
            history.pendingCount = 1;
        }
        if (history.pendingCount >= kPaceConfirmCount) {
            history.stabilizedLevel = desired;
            history.pendingCount = 0;
        }
    };

    if (primaryPeriodType() == Weekly && m_usageLimit > 0) {
        evaluate(QStringLiteral("primary"), percentUsed(), m_periodStart, periodEnd());
    }
    if (hasSecondaryLimit() && secondaryPeriodType() == Weekly && m_secondaryUsageLimit > 0) {
        evaluate(QStringLiteral("secondary"), secondaryPercentUsed(), m_secondaryPeriodStart, secondaryPeriodEnd());
    }
    for (const QVariant &entry : std::as_const(m_scopedLimits)) {
        const QVariantMap limit = entry.toMap();
        if (!limit.value(QStringLiteral("paced"), true).toBool()) continue;
        const QDateTime resetsAt = QDateTime::fromString(limit.value(QStringLiteral("resetsAt")).toString(), Qt::ISODate);
        if (!resetsAt.isValid()) continue;
        evaluate(QStringLiteral("scoped:") + limit.value(QStringLiteral("name")).toString(),
                 limit.value(QStringLiteral("percent")).toDouble(), resetsAt.addDays(-7), resetsAt);
    }
}

SubscriptionToolBackend::PaceLevel SubscriptionToolBackend::stabilizedPaceLevel(const QString &key,
                                                                                double usedPercent,
                                                                                double projected) const
{
    if (usedPercent >= kPaceCriticalPercent) return PaceCritical;
    const auto it = m_paceHistory.constFind(key);
    if (it != m_paceHistory.constEnd() && it->hasStabilizedLevel) {
        return it->stabilizedLevel;
    }
    return paceLevelFor(projected);
}

SubscriptionToolBackend::PaceEstimate SubscriptionToolBackend::paceEstimate(
    const QString &key, double usedPercent, const QDateTime &windowStart, const QDateTime &windowEnd) const
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const auto it = m_paceHistory.constFind(key);
    if (it != m_paceHistory.constEnd() && qFuzzyCompare(1.0 + it->lastPercent, 1.0 + usedPercent)) {
        return blendedEstimate(usedPercent, windowStart, windowEnd, it->ticks, now);
    }
    return weeklyAverageEstimate(usedPercent, windowStart, windowEnd, now);
}

double SubscriptionToolBackend::projectedPercent() const
{
    if (primaryPeriodType() != Weekly || m_usageLimit <= 0) return percentUsed();
    return projectedPercentAt(paceEstimate(QStringLiteral("primary"), percentUsed(), m_periodStart, periodEnd()),
                              periodEnd());
}

int SubscriptionToolBackend::paceLevel() const
{
    if (primaryPeriodType() != Weekly) return PaceNone;
    return stabilizedPaceLevel(QStringLiteral("primary"), percentUsed(), projectedPercent());
}

double SubscriptionToolBackend::secondaryProjectedPercent() const
{
    if (!hasSecondaryLimit() || m_secondaryUsageLimit <= 0) return 0.0;
    if (secondaryPeriodType() != Weekly) return secondaryPercentUsed();
    return projectedPercentAt(paceEstimate(QStringLiteral("secondary"), secondaryPercentUsed(),
                                           m_secondaryPeriodStart, secondaryPeriodEnd()),
                              secondaryPeriodEnd());
}

int SubscriptionToolBackend::secondaryPaceLevel() const
{
    if (!hasSecondaryLimit() || secondaryPeriodType() != Weekly) return PaceNone;
    return stabilizedPaceLevel(QStringLiteral("secondary"), secondaryPercentUsed(), secondaryProjectedPercent());
}

int SubscriptionToolBackend::secondsUntilExhausted() const
{
    if (primaryPeriodType() != Weekly || m_usageLimit <= 0) return -1;
    if (paceLevel() != PaceCritical) return -1;
    return static_cast<int>(secondsUntilExhausted(
        paceEstimate(QStringLiteral("primary"), percentUsed(), m_periodStart, periodEnd()), periodEnd(),
        QDateTime::currentDateTimeUtc()));
}

int SubscriptionToolBackend::secondarySecondsUntilExhausted() const
{
    if (!hasSecondaryLimit() || m_secondaryUsageLimit <= 0 || secondaryPeriodType() != Weekly) return -1;
    if (secondaryPaceLevel() != PaceCritical) return -1;
    return static_cast<int>(secondsUntilExhausted(
        paceEstimate(QStringLiteral("secondary"), secondaryPercentUsed(), m_secondaryPeriodStart,
                     secondaryPeriodEnd()),
        secondaryPeriodEnd(), QDateTime::currentDateTimeUtc()));
}

QString SubscriptionToolBackend::timeUntilExhausted() const
{
    return timeUntilExhaustedText(secondsUntilExhausted());
}

QString SubscriptionToolBackend::secondaryTimeUntilExhausted() const
{
    return timeUntilExhaustedText(secondarySecondsUntilExhausted());
}

// --- Claude.ai usage ---

bool SubscriptionToolBackend::applyClaudeUsage(const QJsonObject &root)
{
    // Claude's usage API is percentage-based: the weekly quota is reported as
    // 0–100 utilization, with no message counts. The count-based UI is
    // normalised to that percent scale (limit == 100, count == %).
    //
    // The `limits` array drives claude.ai's own UI (kinds: weekly_all /
    // weekly_scoped). Prefer it, and fall back to the flat seven_day object.
    // Subscriptions no longer have a 5-hour session window, so any `session`
    // or `five_hour` data is ignored.
    double weeklyPct = -1.0;
    QString weeklyResetsAt;
    QVariantList scoped;
    const QJsonArray limits = root.value(QStringLiteral("limits")).toArray();
    for (const QJsonValue &v : limits) {
        const QJsonObject l = v.toObject();
        const QString kind = l.value(QStringLiteral("kind")).toString();
        const double pct = l.value(QStringLiteral("percent")).toDouble(0.0);
        if (kind == QStringLiteral("weekly_all")) {
            weeklyPct = pct;
            weeklyResetsAt = l.value(QStringLiteral("resets_at")).toString();
        } else if (kind == QStringLiteral("weekly_scoped")) {
            const QString modelName = l.value(QStringLiteral("scope")).toObject()
                                       .value(QStringLiteral("model")).toObject()
                                       .value(QStringLiteral("display_name")).toString();
            if (!modelName.isEmpty()) {
                scoped.append(QVariantMap{
                    {QStringLiteral("name"), modelName},
                    {QStringLiteral("percent"), static_cast<int>(qRound(pct))},
                    {QStringLiteral("resetsAt"), l.value(QStringLiteral("resets_at")).toString()},
                });
            }
        }
    }

    const QJsonObject sevenDay = root.value(QStringLiteral("seven_day")).toObject();
    if (weeklyPct < 0.0 && !sevenDay.isEmpty()) {
        weeklyPct = sevenDay.value(QStringLiteral("utilization")).toDouble(0.0);
    }
    if (weeklyPct < 0.0 && scoped.isEmpty()) {
        return false;
    }

    setScopedLimits(scoped);

    if (weeklyPct >= 0.0) {
        setUsageCount(static_cast<int>(qRound(weeklyPct)));

        // Anchor the weekly reset to the API value. periodEnd is computed as
        // periodStart + 7 days, so back it out from the real reset time.
        const QString sevenDayResetsAt = sevenDay.value(QStringLiteral("resets_at")).toString();
        if (!sevenDayResetsAt.isEmpty()) {
            weeklyResetsAt = sevenDayResetsAt;
        }
        const QDateTime weeklyReset = QDateTime::fromString(weeklyResetsAt, Qt::ISODate);
        if (weeklyReset.isValid()) {
            setPeriodStart(weeklyReset.addDays(-7));
        }
    }

    // extra_usage (metered credit spending). Real fields:
    //   is_enabled, monthly_limit, used_credits (currency units, not cents).
    const QJsonValue extraVal = root.value(QStringLiteral("extra_usage"));
    if (extraVal.isObject()) {
        const QJsonObject extra = extraVal.toObject();
        const bool enabled = extra.value(QStringLiteral("is_enabled")).toBool(false);
        setHasExtraUsage(enabled);
        if (enabled) {
            setExtraUsageSpent(extra.value(QStringLiteral("used_credits")).toDouble(0.0));
            setExtraUsageLimit(extra.value(QStringLiteral("monthly_limit")).toDouble(0.0));
            const QString resetsAt = extra.value(QStringLiteral("resets_at")).toString();
            if (!resetsAt.isEmpty()) {
                setExtraUsageResetDate(QDateTime::fromString(resetsAt, Qt::ISODate));
            }
        }
    }
    return true;
}

// --- Extra / Metered Usage ---

bool SubscriptionToolBackend::hasExtraUsage() const { return m_hasExtraUsage; }
double SubscriptionToolBackend::extraUsageSpent() const { return m_extraUsageSpent; }
double SubscriptionToolBackend::extraUsageLimit() const { return m_extraUsageLimit; }
double SubscriptionToolBackend::extraUsagePercent() const
{
    if (m_extraUsageLimit <= 0.0) return 0.0;
    return (m_extraUsageSpent / m_extraUsageLimit) * 100.0;
}
QDateTime SubscriptionToolBackend::extraUsageResetDate() const { return m_extraUsageResetDate; }
QString SubscriptionToolBackend::currencySymbol() const { return m_currencySymbol; }

void SubscriptionToolBackend::setExtraUsageSpent(double spent) { m_extraUsageSpent = spent; }
void SubscriptionToolBackend::setExtraUsageLimit(double limit) { m_extraUsageLimit = limit; }
void SubscriptionToolBackend::setExtraUsageResetDate(const QDateTime &date) { m_extraUsageResetDate = date; }
void SubscriptionToolBackend::setCurrencySymbol(const QString &symbol) { m_currencySymbol = symbol; }
void SubscriptionToolBackend::setHasExtraUsage(bool has) { m_hasExtraUsage = has; }

// --- Subscription Cost ---

double SubscriptionToolBackend::subscriptionCost() const { return m_subscriptionCost; }
bool SubscriptionToolBackend::hasSubscriptionCost() const { return false; }
void SubscriptionToolBackend::setSubscriptionCostValue(double cost) { m_subscriptionCost = cost; }
double SubscriptionToolBackend::defaultCostForPlan(const QString &) const { return 0.0; }

// --- Tertiary Usage ---

bool SubscriptionToolBackend::hasTertiaryLimit() const { return false; }
QString SubscriptionToolBackend::tertiaryPeriodLabel() const { return QString(); }
double SubscriptionToolBackend::tertiaryPercentRemaining() const { return m_tertiaryPercentRemaining; }
QDateTime SubscriptionToolBackend::tertiaryResetDate() const { return m_tertiaryResetDate; }
void SubscriptionToolBackend::setTertiaryPercentRemaining(double pct) { m_tertiaryPercentRemaining = pct; }
void SubscriptionToolBackend::setTertiaryResetDate(const QDateTime &date) { m_tertiaryResetDate = date; }

// --- Credits ---

bool SubscriptionToolBackend::hasCredits() const { return false; }
int SubscriptionToolBackend::remainingCredits() const { return m_remainingCredits; }
void SubscriptionToolBackend::setRemainingCredits(int credits) { m_remainingCredits = credits; }

QVariantList SubscriptionToolBackend::scopedLimits() const
{
    // Scoped limits are weekly windows ending at resetsAt unless marked paced=false
    // (e.g. Antigravity's stacked 5-hour rolling window).
    const QDateTime now = QDateTime::currentDateTimeUtc();
    QVariantList withPace;
    withPace.reserve(m_scopedLimits.size());
    for (const QVariant &entry : m_scopedLimits) {
        QVariantMap limit = entry.toMap();
        const double percent = limit.value(QStringLiteral("percent")).toDouble();
        const QDateTime resetsAt = QDateTime::fromString(limit.value(QStringLiteral("resetsAt")).toString(), Qt::ISODate);
        const bool paced = limit.value(QStringLiteral("paced"), true).toBool();
        if (resetsAt.isValid() && resetsAt > now) {
            limit.insert(QStringLiteral("timeUntilReset"), formatDuration(now.secsTo(resetsAt)));
        }
        if (!paced) {
            limit.insert(QStringLiteral("projectedPercent"), percent);
            limit.insert(QStringLiteral("timeUntilExhausted"), QString());
            limit.insert(QStringLiteral("paceLevel"), static_cast<int>(PaceNone));
            withPace.append(limit);
            continue;
        }
        double projected = percent;
        qint64 exhausted = -1;
        const QString scopeKey = QStringLiteral("scoped:") + limit.value(QStringLiteral("name")).toString();
        if (resetsAt.isValid()) {
            const PaceEstimate estimate = paceEstimate(scopeKey, percent, resetsAt.addDays(-7), resetsAt);
            projected = projectedPercentAt(estimate, resetsAt);
            if (stabilizedPaceLevel(scopeKey, percent, projected) == PaceCritical) {
                exhausted = secondsUntilExhausted(estimate, resetsAt, now);
            }
        }
        limit.insert(QStringLiteral("projectedPercent"), projected);
        limit.insert(QStringLiteral("timeUntilExhausted"), timeUntilExhaustedText(exhausted));
        limit.insert(QStringLiteral("paceLevel"), static_cast<int>(stabilizedPaceLevel(scopeKey, percent, projected)));
        withPace.append(limit);
    }
    return withPace;
}
void SubscriptionToolBackend::setScopedLimits(const QVariantList &limits) { m_scopedLimits = limits; }

// --- Browser Sync ---

bool SubscriptionToolBackend::isSyncEnabled() const { return m_syncEnabled; }
void SubscriptionToolBackend::setSyncEnabled(bool enabled)
{
    if (m_syncEnabled != enabled) {
        m_syncEnabled = enabled;
        Q_EMIT syncEnabledChanged();
    }
}

QString SubscriptionToolBackend::syncProfile() const { return m_syncProfile; }
void SubscriptionToolBackend::setSyncProfile(const QString &profile)
{
    if (m_syncProfile != profile) {
        m_syncProfile = profile;
        Q_EMIT syncProfileChanged();
    }
}

QString SubscriptionToolBackend::syncStatus() const { return m_syncStatus; }
QDateTime SubscriptionToolBackend::lastSyncTime() const { return m_lastSyncTime; }
bool SubscriptionToolBackend::isSyncing() const { return m_syncing; }

void SubscriptionToolBackend::setSyncing(bool syncing)
{
    if (m_syncing != syncing) {
        m_syncing = syncing;
        Q_EMIT syncStatusChanged();
    }
}

void SubscriptionToolBackend::setSyncStatus(const QString &status)
{
    if (m_syncStatus != status) {
        m_syncStatus = status;
        Q_EMIT syncStatusChanged();
    }
}

void SubscriptionToolBackend::setLastSyncTime(const QDateTime &time)
{
    m_lastSyncTime = time;
    Q_EMIT syncStatusChanged();
}

void SubscriptionToolBackend::syncFromBrowser(const QString &cookieHeader, int browserType)
{
    Q_UNUSED(cookieHeader);
    Q_UNUSED(browserType);
    // Default implementation — subclasses override for actual sync
    setSyncStatus(QStringLiteral("Not supported"));
    const QString message = QStringLiteral("Sync not implemented for this tool");
    Q_EMIT syncDiagnostic(toolName(), QStringLiteral("not_supported"), message);
    Q_EMIT syncCompleted(false, message);
}

QNetworkAccessManager *SubscriptionToolBackend::networkManager()
{
    if (m_networkManager == nullptr) {
        m_networkManager = new ResilientNetworkAccessManager(this);
    }
    return m_networkManager;
}
