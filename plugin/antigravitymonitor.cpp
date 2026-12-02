#include "antigravitymonitor.h"

#include <KLocalizedString>

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QStandardPaths>
#include <QTimeZone>

#include <algorithm>
#include <cmath>

namespace {

constexpr int kDebounceIntervalMs = 5000;
constexpr int kProcessTimeoutMs = 20000;

QDateTime parseResetTimestamp(const QJsonValue &value)
{
    QDateTime parsed;
    if (value.isString()) {
        const QString text = value.toString().trimmed();
        if (text.isEmpty()) return {};
        parsed = QDateTime::fromString(text, Qt::ISODate);
        if (!parsed.isValid()) {
            bool ok = false;
            const qint64 secs = text.toLongLong(&ok);
            if (ok && secs > 0) {
                parsed = QDateTime::fromSecsSinceEpoch(secs, QTimeZone::UTC);
            }
        }
    } else if (value.isDouble()) {
        const qint64 secs = static_cast<qint64>(value.toDouble());
        if (secs > 0) {
            parsed = QDateTime::fromSecsSinceEpoch(secs, QTimeZone::UTC);
        }
    } else if (value.isObject()) {
        const QJsonValue secsVal = value.toObject().value(QStringLiteral("seconds"));
        bool ok = false;
        const qint64 secs = secsVal.isString() ? secsVal.toString().toLongLong(&ok)
                                               : static_cast<qint64>(secsVal.toDouble());
        if ((ok || secsVal.isDouble()) && secs > 0) {
            parsed = QDateTime::fromSecsSinceEpoch(secs, QTimeZone::UTC);
        }
    }

    // `agy` emits "1970-01-01T00:00:00Z" for untouched buckets at 100% remaining.
    if (!parsed.isValid() || parsed.toSecsSinceEpoch() <= 0) {
        return {};
    }
    return parsed.toUTC();
}

bool isWeeklyBucket(const QString &window, const QString &id, const QString &name)
{
    const QString w = window.trimmed().toLower();
    if (w == QLatin1String("weekly") || w == QLatin1String("7d")) return true;
    if (w == QLatin1String("5h") || w == QLatin1String("five_hour")) return false;
    return id.contains(QLatin1String("weekly"), Qt::CaseInsensitive)
        || name.contains(QLatin1String("weekly"), Qt::CaseInsensitive);
}

bool isFiveHourBucket(const QString &window, const QString &id, const QString &name)
{
    const QString w = window.trimmed().toLower();
    if (w == QLatin1String("5h") || w == QLatin1String("five_hour")) return true;
    if (w == QLatin1String("weekly") || w == QLatin1String("7d")) return false;
    return id.contains(QLatin1String("5h"), Qt::CaseInsensitive)
        || name.contains(QLatin1String("five hour"), Qt::CaseInsensitive)
        || name.contains(QLatin1String("5-hour"), Qt::CaseInsensitive);
}

QString shortGroupTitle(const QString &rawName)
{
    if (rawName.contains(QLatin1String("claude"), Qt::CaseInsensitive)
        && rawName.contains(QLatin1String("gpt"), Qt::CaseInsensitive)) {
        return QStringLiteral("Claude & GPT");
    }
    return rawName.trimmed();
}

bool looksLikeAuthFailure(const QString &text)
{
    const QString lower = text.toLower();
    return lower.contains(QLatin1String("sign in"))
        || lower.contains(QLatin1String("log in"))
        || lower.contains(QLatin1String("not logged in"))
        || lower.contains(QLatin1String("unauthenticated"))
        || lower.contains(QLatin1String("not authenticated"))
        || lower.contains(QLatin1String("authentication required"));
}

} // namespace

AntigravityMonitor::AntigravityMonitor(QObject *parent)
    : SubscriptionToolBackend(parent)
    , m_watcher(new QFileSystemWatcher(this))
    , m_debounceTimer(new QTimer(this))
    , m_processTimeoutTimer(new QTimer(this))
{
    setUsageLimit(100);
    setSyncEnabled(true);
    setSyncStatus(QStringLiteral("idle"));

    m_debounceTimer->setSingleShot(true);
    m_debounceTimer->setInterval(kDebounceIntervalMs);
    connect(m_debounceTimer, &QTimer::timeout, this, [this]() {
        if (!m_pendingRefresh) return;
        m_pendingRefresh = false;
        recordActivity();
        if (isEnabled()) {
            refreshQuota();
        }
    });

    m_processTimeoutTimer->setSingleShot(true);
    m_processTimeoutTimer->setInterval(kProcessTimeoutMs);
    connect(m_processTimeoutTimer, &QTimer::timeout, this, [this]() {
        if (m_process == nullptr) return;
        stopRunningProcess();
        finishFailure(QStringLiteral("timeout"),
                      i18n("Sync timed out"),
                      i18n("Antigravity CLI timed out while reading quota"));
    });

    connect(m_watcher, &QFileSystemWatcher::directoryChanged,
            this, &AntigravityMonitor::onDirectoryChanged);
    connect(m_watcher, &QFileSystemWatcher::fileChanged,
            this, &AntigravityMonitor::onFileChanged);

    connect(this, &SubscriptionToolBackend::enabledChanged, this, [this]() {
        if (!isEnabled()) {
            stopRunningProcess();
            setSyncing(false);
        } else if (isInstalled()) {
            setupWatcher();
        }
    });
}

AntigravityMonitor::~AntigravityMonitor()
{
    stopRunningProcess();
}

double AntigravityMonitor::percentUsed() const
{
    if (m_hasSyncedData && usageLimit() == 100 && usageCount() == qRound(m_weeklyPercentUsed)) {
        return m_weeklyPercentUsed;
    }
    return SubscriptionToolBackend::percentUsed();
}

bool AntigravityMonitor::isLimitReached() const
{
    if (m_hasSyncedData && usageLimit() == 100 && usageCount() == qRound(m_weeklyPercentUsed)) {
        return m_maximumPercentUsed >= 100.0;
    }
    return SubscriptionToolBackend::isLimitReached();
}

double AntigravityMonitor::subscriptionCost() const
{
    return defaultCostForPlan(planTier());
}

QStringList AntigravityMonitor::availablePlans() const
{
    return {
        QStringLiteral("Standard"),
        QStringLiteral("Pro"),
        QStringLiteral("Ultra")
    };
}

int AntigravityMonitor::defaultLimitForPlan(const QString &plan) const
{
    Q_UNUSED(plan);
    return 100;
}

double AntigravityMonitor::defaultCostForPlan(const QString &plan) const
{
    if (plan == QStringLiteral("Standard")) return 0.0;
    if (plan == QStringLiteral("Pro")) return 20.0;
    if (plan == QStringLiteral("Ultra")) return 250.0;
    return 20.0;
}

QString AntigravityMonitor::antigravityCliDir() const
{
    const QString envDir = QString::fromLocal8Bit(qgetenv("ANTIGRAVITY_APP_DATA_DIR")).trimmed();
    if (!envDir.isEmpty()) return envDir;
    return QDir::homePath() + QStringLiteral("/.gemini/antigravity-cli");
}

QStringList AntigravityMonitor::executableCandidates(const QString &homePath)
{
    const QDir home(homePath);
    return {
        home.filePath(QStringLiteral(".local/bin/agy")),
        home.filePath(QStringLiteral(".gemini/antigravity-cli/bin/agy")),
        QStringLiteral("/usr/local/bin/agy"),
        QStringLiteral("/usr/bin/agy")
    };
}

QString AntigravityMonitor::findAgyExecutable(const QString &homePath)
{
    const QString overrideBin = QString::fromLocal8Bit(qgetenv("PLASMA_AI_MONITOR_AGY_BIN")).trimmed();
    if (!overrideBin.isEmpty()) {
        const QFileInfo overrideInfo(overrideBin);
        if (overrideInfo.exists() && overrideInfo.isFile() && overrideInfo.isExecutable()) {
            return overrideInfo.absoluteFilePath();
        }
        return {};
    }

    const QString inPath = QStandardPaths::findExecutable(QStringLiteral("agy"));
    if (!inPath.isEmpty()) {
        return inPath;
    }

    for (const QString &candidate : executableCandidates(homePath)) {
        const QFileInfo info(candidate);
        if (info.exists() && info.isFile() && info.isExecutable()) {
            return info.absoluteFilePath();
        }
    }
    return {};
}

void AntigravityMonitor::checkToolInstalled()
{
    const bool found = !findAgyExecutable().isEmpty();
    setInstalled(found);

    if (found && isEnabled()) {
        setupWatcher();
    }
}

void AntigravityMonitor::setupWatcher()
{
    const QString cliDir = antigravityCliDir();
    const QDir dir(cliDir);
    if (!dir.exists()) return;

    if (!m_watcher->directories().contains(cliDir)) {
        m_watcher->addPath(cliDir);
    }

    const QString conversationsDir = dir.filePath(QStringLiteral("conversations"));
    if (QDir(conversationsDir).exists() && !m_watcher->directories().contains(conversationsDir)) {
        m_watcher->addPath(conversationsDir);
    }

    const QString historyFile = dir.filePath(QStringLiteral("history.jsonl"));
    if (QFileInfo::exists(historyFile) && !m_watcher->files().contains(historyFile)) {
        m_watcher->addPath(historyFile);
    }
}

void AntigravityMonitor::detectActivity()
{
    const QDir dir(antigravityCliDir());
    if (!dir.exists()) return;

    QDateTime latestMod;
    const QFileInfo historyInfo(dir.filePath(QStringLiteral("history.jsonl")));
    if (historyInfo.exists()) {
        latestMod = historyInfo.lastModified();
    }

    const QDir convDir(dir.filePath(QStringLiteral("conversations")));
    if (convDir.exists()) {
        const auto entries = convDir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Time);
        if (!entries.isEmpty() && (!latestMod.isValid() || entries.first().lastModified() > latestMod)) {
            latestMod = entries.first().lastModified();
        }
    }

    if (latestMod.isValid() && latestMod > m_lastKnownModification) {
        m_lastKnownModification = latestMod;
        m_pendingRefresh = true;
        if (!m_debounceTimer->isActive()) {
            m_debounceTimer->start();
        }
    }
}

void AntigravityMonitor::onDirectoryChanged(const QString &path)
{
    Q_UNUSED(path);
    if (!isEnabled()) return;
    setupWatcher();
    detectActivity();
}

void AntigravityMonitor::onFileChanged(const QString &path)
{
    if (!isEnabled()) return;
    if (!m_watcher->files().contains(path) && QFileInfo::exists(path)) {
        m_watcher->addPath(path);
    }
    detectActivity();
}

void AntigravityMonitor::syncFromBrowser(const QString &cookieHeader, int browserType)
{
    Q_UNUSED(cookieHeader);
    Q_UNUSED(browserType);
    refreshQuota();
}

QVariantMap AntigravityMonitor::parseCliUsagePayload(const QByteArray &payload)
{
    QVariantMap result;

    const qsizetype firstBrace = payload.indexOf('{');
    const qsizetype lastBrace = payload.lastIndexOf('}');
    if (firstBrace < 0 || lastBrace < firstBrace) {
        const QString text = QString::fromUtf8(payload).trimmed();
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"),
                      looksLikeAuthFailure(text) ? QStringLiteral("not_logged_in")
                                                 : QStringLiteral("invalid_response"));
        return result;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(
        payload.mid(firstBrace, lastBrace - firstBrace + 1), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("invalid_response"));
        return result;
    }

    const QJsonObject root = doc.object();
    const QString status = root.value(QStringLiteral("status")).toString();
    if (status.compare(QLatin1String("ERROR"), Qt::CaseInsensitive) == 0 || root.contains(QStringLiteral("error"))) {
        const QString errText = root.value(QStringLiteral("error")).toString()
                              + QLatin1Char(' ')
                              + root.value(QStringLiteral("response")).toString();
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"),
                      looksLikeAuthFailure(errText) ? QStringLiteral("not_logged_in")
                                                    : QStringLiteral("cli_error"));
        return result;
    }

    QJsonArray groups = root.value(QStringLiteral("command")).toObject()
                            .value(QStringLiteral("data")).toObject()
                            .value(QStringLiteral("groups")).toArray();
    if (groups.isEmpty()) {
        groups = root.value(QStringLiteral("response")).toObject()
                     .value(QStringLiteral("groups")).toArray();
    }
    if (groups.isEmpty()) {
        groups = root.value(QStringLiteral("quotaSummary")).toObject()
                     .value(QStringLiteral("groups")).toArray();
    }
    if (groups.isEmpty()) {
        groups = root.value(QStringLiteral("groups")).toArray();
    }

    if (groups.isEmpty()) {
        const QString respText = root.value(QStringLiteral("response")).toString();
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"),
                      looksLikeAuthFailure(respText) ? QStringLiteral("not_logged_in")
                                                     : QStringLiteral("invalid_response"));
        return result;
    }

    bool hasPrimaryWeekly = false;
    double primaryWeeklyUsed = 0.0;
    QString primaryWeeklyResetIso;

    bool hasPrimaryFiveHour = false;
    double primaryFiveHourUsed = 0.0;
    QString primaryFiveHourResetIso;

    QVariantList extraScopedLimits;
    double maxUsed = 0.0;

    for (qsizetype gi = 0; gi < groups.size(); ++gi) {
        const QJsonObject group = groups.at(gi).toObject();
        const QString groupName = group.contains(QStringLiteral("name"))
                                ? group.value(QStringLiteral("name")).toString().trimmed()
                                : group.value(QStringLiteral("displayName")).toString().trimmed();
        const QJsonArray buckets = group.value(QStringLiteral("buckets")).toArray();

        bool isPrimaryGroup = groupName.contains(QLatin1String("gemini"), Qt::CaseInsensitive);
        if (!isPrimaryGroup && gi == 0 && !hasPrimaryWeekly) {
            // Fall back to first group if none explicitly says "Gemini"
            bool anyGeminiGroup = false;
            for (const QJsonValue &gv : groups) {
                const QJsonObject go = gv.toObject();
                const QString gn = go.value(QStringLiteral("name")).toString()
                                 + go.value(QStringLiteral("displayName")).toString();
                if (gn.contains(QLatin1String("gemini"), Qt::CaseInsensitive)) {
                    anyGeminiGroup = true;
                    break;
                }
            }
            if (!anyGeminiGroup) isPrimaryGroup = true;
        }

        for (const QJsonValue &bv : buckets) {
            const QJsonObject bucket = bv.toObject();
            if (bucket.value(QStringLiteral("disabled")).toBool(false)) continue;

            const QString id = bucket.contains(QStringLiteral("id"))
                             ? bucket.value(QStringLiteral("id")).toString().trimmed()
                             : bucket.value(QStringLiteral("bucketId")).toString().trimmed();
            const QString bName = bucket.contains(QStringLiteral("name"))
                                ? bucket.value(QStringLiteral("name")).toString().trimmed()
                                : bucket.value(QStringLiteral("displayName")).toString().trimmed();
            const QString window = bucket.value(QStringLiteral("window")).toString();

            const QJsonValue fracVal = bucket.contains(QStringLiteral("remaining_fraction"))
                                     ? bucket.value(QStringLiteral("remaining_fraction"))
                                     : bucket.value(QStringLiteral("remainingFraction"));
            if (!fracVal.isDouble()) continue;

            const double remaining = std::clamp(fracVal.toDouble(), 0.0, 1.0);
            if (!std::isfinite(remaining)) continue;
            const double usedPct = std::clamp((1.0 - remaining) * 100.0, 0.0, 100.0);
            maxUsed = std::max(maxUsed, usedPct);

            const QJsonValue resetVal = bucket.contains(QStringLiteral("reset_time"))
                                      ? bucket.value(QStringLiteral("reset_time"))
                                      : bucket.value(QStringLiteral("resetTime"));
            const QDateTime resetDt = parseResetTimestamp(resetVal);
            const QString resetIso = resetDt.isValid() ? resetDt.toString(Qt::ISODate) : QString();

            const bool weekly = isWeeklyBucket(window, id, bName);
            const bool fiveHour = isFiveHourBucket(window, id, bName);

            if (isPrimaryGroup || id.startsWith(QLatin1String("gemini-"), Qt::CaseInsensitive)) {
                if (weekly && !hasPrimaryWeekly) {
                    hasPrimaryWeekly = true;
                    primaryWeeklyUsed = usedPct;
                    primaryWeeklyResetIso = resetIso;
                    continue;
                }
                if (fiveHour && !hasPrimaryFiveHour) {
                    hasPrimaryFiveHour = true;
                    primaryFiveHourUsed = usedPct;
                    primaryFiveHourResetIso = resetIso;
                    continue;
                }
            }

            const QString groupLabel = shortGroupTitle(groupName.isEmpty() ? QStringLiteral("Models") : groupName);
            const QString suffix = weekly ? QStringLiteral("Weekly")
                                 : fiveHour ? QStringLiteral("5h")
                                            : bName;
            extraScopedLimits.append(QVariantMap{
                {QStringLiteral("name"), QStringLiteral("%1 (%2)").arg(groupLabel, suffix)},
                {QStringLiteral("percent"), usedPct},
                {QStringLiteral("resetsAt"), resetIso},
                {QStringLiteral("paced"), weekly},
            });
        }
    }

    if (!hasPrimaryWeekly && !hasPrimaryFiveHour) {
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("invalid_response"));
        return result;
    }

    QVariantList scoped;
    if (hasPrimaryFiveHour) {
        // First scoped entry drives the second stacked bar ('5') in CompactRepresentation.qml.
        scoped.append(QVariantMap{
            {QStringLiteral("name"), QStringLiteral("5-hour window")},
            {QStringLiteral("percent"), primaryFiveHourUsed},
            {QStringLiteral("resetsAt"), primaryFiveHourResetIso},
            {QStringLiteral("paced"), false},
        });
    }
    for (const QVariant &extra : std::as_const(extraScopedLimits)) {
        scoped.append(extra);
    }

    result.insert(QStringLiteral("ok"), true);
    result.insert(QStringLiteral("weeklyPercentUsed"), primaryWeeklyUsed);
    result.insert(QStringLiteral("weeklyResetAt"), primaryWeeklyResetIso);
    result.insert(QStringLiteral("hasFiveHour"), hasPrimaryFiveHour);
    result.insert(QStringLiteral("fiveHourPercentUsed"), primaryFiveHourUsed);
    result.insert(QStringLiteral("fiveHourResetAt"), primaryFiveHourResetIso);
    result.insert(QStringLiteral("scopedLimits"), scoped);
    result.insert(QStringLiteral("maximumPercentUsed"), maxUsed);
    return result;
}

bool AntigravityMonitor::applyParsedUsage(const QVariantMap &parsed)
{
    if (!parsed.value(QStringLiteral("ok")).toBool()) {
        return false;
    }

    const double weeklyUsed = std::clamp(parsed.value(QStringLiteral("weeklyPercentUsed")).toDouble(), 0.0, 100.0);
    const double maxUsed = std::clamp(parsed.value(QStringLiteral("maximumPercentUsed")).toDouble(), weeklyUsed, 100.0);
    const QString weeklyResetIso = parsed.value(QStringLiteral("weeklyResetAt")).toString();

    m_hasSyncedData = true;
    m_weeklyPercentUsed = weeklyUsed;
    m_maximumPercentUsed = maxUsed;

    setUsageLimit(100);
    setUsageCount(static_cast<int>(qRound(weeklyUsed)));

    const QDateTime weeklyReset = QDateTime::fromString(weeklyResetIso, Qt::ISODate);
    if (weeklyReset.isValid() && weeklyReset.toSecsSinceEpoch() > 0) {
        setPeriodStart(weeklyReset.addDays(-7));
    } else {
        setPeriodStart(QDateTime::currentDateTimeUtc());
    }

    setScopedLimits(parsed.value(QStringLiteral("scopedLimits")).toList());

    const QDateTime now = QDateTime::currentDateTimeUtc();
    setLastSyncTime(now);
    setLastActivity(now);
    setSyncing(false);
    setSyncStatus(i18n("Synced"));

    updateWarningState(maxUsed);
    Q_EMIT usageUpdated();
    Q_EMIT syncCompleted(true, i18n("Antigravity quota synced"));
    return true;
}

void AntigravityMonitor::refreshQuota()
{
    if (!isEnabled() || isSyncing() || m_process != nullptr) {
        return;
    }

    const QString agyBin = findAgyExecutable();
    setInstalled(!agyBin.isEmpty());
    if (agyBin.isEmpty()) {
        finishFailure(QStringLiteral("not_installed"),
                      i18n("CLI not found"),
                      i18n("agy CLI was not found in PATH or ~/.local/bin/agy"));
        return;
    }

    setSyncing(true);
    setSyncStatus(i18n("Syncing..."));

    auto *proc = new QProcess(this);
    m_process = proc;
    proc->setWorkingDirectory(QDir::tempPath());
    proc->setProgram(agyBin);
    proc->setArguments({
        QStringLiteral("--output-format"),
        QStringLiteral("json"),
        QStringLiteral("--print-timeout"),
        QStringLiteral("15s"),
        QStringLiteral("-p"),
        QStringLiteral("/usage")
    });

    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError error) {
        if (m_process != proc) return;
        m_processTimeoutTimer->stop();
        m_process = nullptr;
        proc->deleteLater();

        if (error == QProcess::FailedToStart) {
            finishFailure(QStringLiteral("not_installed"),
                          i18n("CLI error"),
                          i18n("Failed to start agy CLI"));
        } else {
            finishFailure(QStringLiteral("cli_error"),
                          i18n("Sync failed"),
                          i18n("agy CLI exited unexpectedly"));
        }
    });

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc](int exitCode, QProcess::ExitStatus exitStatus) {
        if (m_process != proc) {
            proc->deleteLater();
            return;
        }
        m_processTimeoutTimer->stop();
        const QByteArray stdoutBytes = proc->readAllStandardOutput();
        const QByteArray stderrBytes = proc->readAllStandardError();
        m_process = nullptr;
        proc->deleteLater();

        const QVariantMap parsed = parseCliUsagePayload(stdoutBytes);
        if (parsed.value(QStringLiteral("ok")).toBool()) {
            applyParsedUsage(parsed);
            return;
        }

        const QString combinedErr = QString::fromUtf8(stdoutBytes) + QLatin1Char('\n') + QString::fromUtf8(stderrBytes);
        if (exitStatus != QProcess::NormalExit || exitCode != 0) {
            if (looksLikeAuthFailure(combinedErr)) {
                finishFailure(QStringLiteral("not_logged_in"),
                              i18n("Not logged in"),
                              i18n("Not logged in — run `agy` in a terminal to sign in"));
                return;
            }
            finishFailure(QStringLiteral("cli_error"),
                          i18n("Sync failed"),
                          i18n("agy CLI exited with code %1", exitCode));
            return;
        }

        const QString errCode = parsed.value(QStringLiteral("error"), QStringLiteral("invalid_response")).toString();
        if (errCode == QLatin1String("not_logged_in") || looksLikeAuthFailure(combinedErr)) {
            finishFailure(QStringLiteral("not_logged_in"),
                          i18n("Not logged in"),
                          i18n("Not logged in — run `agy` in a terminal to sign in"));
            return;
        }

        finishFailure(errCode,
                      i18n("Invalid response"),
                      i18n("Unexpected /usage output from agy CLI"));
    });

    m_processTimeoutTimer->start();
    proc->start(QIODevice::ReadOnly);
}

void AntigravityMonitor::stopRunningProcess()
{
    m_processTimeoutTimer->stop();
    if (m_process == nullptr) return;

    QProcess *proc = m_process;
    m_process = nullptr;
    proc->disconnect(this);
    if (proc->state() != QProcess::NotRunning) {
        proc->kill();
        proc->waitForFinished(500);
    }
    proc->deleteLater();
}

void AntigravityMonitor::finishFailure(const QString &code, const QString &statusLabel, const QString &message)
{
    setSyncing(false);
    setSyncStatus(statusLabel);
    Q_EMIT syncDiagnostic(toolName(), code, message);
    Q_EMIT syncCompleted(false, message);
}

void AntigravityMonitor::updateWarningState(double maxPercentUsed)
{
    const int nextBand = maxPercentUsed >= 100.0 ? 2
                       : maxPercentUsed >= 80.0  ? 1
                                                 : 0;
    if (nextBand > m_warningBand) {
        if (nextBand >= 2) {
            Q_EMIT limitReached(toolName());
        } else {
            Q_EMIT limitWarning(toolName(), static_cast<int>(qRound(maxPercentUsed)));
        }
    }
    m_warningBand = nextBand;
}
