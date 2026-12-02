#ifndef ANTIGRAVITYMONITOR_H
#define ANTIGRAVITYMONITOR_H

#include "subscriptiontoolbackend.h"

#include <QByteArray>
#include <QDir>
#include <QFileSystemWatcher>
#include <QProcess>
#include <QVariantMap>

/**
 * Monitor for Google Antigravity CLI (`agy`) subscription quotas.
 *
 * Queries `agy --output-format json -p /usage` asynchronously (zero LLM turns,
 * zero token cost, no desktop app or protobuf dependency required) to read
 * live rolling quotas:
 * - Primary bar (`Weekly` -> "W"): Gemini Models weekly window (paced)
 * - Stacked scoped bar (`5-hour window` -> "5"): Gemini Models 5-hour window
 * - Additional popup bars: Claude & GPT weekly and 5-hour windows
 */
class AntigravityMonitor : public SubscriptionToolBackend
{
    Q_OBJECT

public:
    explicit AntigravityMonitor(QObject *parent = nullptr);
    ~AntigravityMonitor() override;

    // Identity
    QString toolName() const override { return QStringLiteral("Antigravity"); }
    QString iconName() const override { return QStringLiteral("utilities-terminal"); }
    QString toolColor() const override { return QStringLiteral("#4285F4"); }

    // Period label ("Weekly" -> 'W' in CompactRepresentation chart bar)
    QString periodLabel() const override { return QStringLiteral("Weekly"); }

    // Usage & limit state (exact floating-point percentage from `agy`)
    double percentUsed() const override;
    bool isLimitReached() const override;

    // Subscription cost
    bool hasSubscriptionCost() const override { return true; }
    double subscriptionCost() const override;

    // Plan presets
    Q_INVOKABLE QStringList availablePlans() const override;
    Q_INVOKABLE int defaultLimitForPlan(const QString &plan) const override;
    Q_INVOKABLE double defaultCostForPlan(const QString &plan) const override;

    // Detection & sync actions
    Q_INVOKABLE void checkToolInstalled() override;
    Q_INVOKABLE void detectActivity() override;
    Q_INVOKABLE void refreshQuota();
    Q_INVOKABLE void syncFromBrowser(const QString &cookieHeader, int browserType) override;

    // Pure helpers exposed for deterministic unit tests
    static QString findAgyExecutable(const QString &homePath = QDir::homePath());
    static QStringList executableCandidates(const QString &homePath);
    static QVariantMap parseCliUsagePayload(const QByteArray &payload);
    bool applyParsedUsage(const QVariantMap &parsed);

protected:
    UsagePeriod primaryPeriodType() const override { return Weekly; }

private Q_SLOTS:
    void onDirectoryChanged(const QString &path);
    void onFileChanged(const QString &path);

private:
    QString antigravityCliDir() const;
    void setupWatcher();
    void stopRunningProcess();
    void finishFailure(const QString &code, const QString &statusLabel, const QString &message);
    void updateWarningState(double maxPercentUsed);

    QFileSystemWatcher *m_watcher = nullptr;
    QTimer *m_debounceTimer = nullptr;
    QTimer *m_processTimeoutTimer = nullptr;
    QProcess *m_process = nullptr;
    QDateTime m_lastKnownModification;
    bool m_pendingRefresh = false;

    bool m_hasSyncedData = false;
    double m_weeklyPercentUsed = 0.0;
    double m_maximumPercentUsed = 0.0;
    int m_warningBand = 0;
};

#endif // ANTIGRAVITYMONITOR_H
