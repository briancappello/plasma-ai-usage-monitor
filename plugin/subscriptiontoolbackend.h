#ifndef SUBSCRIPTIONTOOLBACKEND_H
#define SUBSCRIPTIONTOOLBACKEND_H

#include <QObject>
#include <QString>
#include <QDateTime>
#include <QTimer>
#include <QJsonObject>
#include <QVariantList>
#include <QHash>
#include <QList>

#include <optional>

class QNetworkAccessManager;
class QNetworkReply;

/**
 * Abstract base class for subscription-based AI coding tool monitors.
 *
 * Unlike ProviderBackend (which tracks API billing/tokens), this class
 * tracks usage counts against fixed subscription limits with rolling
 * time windows (5-hour, daily, weekly, monthly).
 *
 * Subclasses implement tool-specific detection and monitoring logic
 * for tools like Claude Code, OpenAI Codex CLI, and GitHub Copilot.
 *
 * v2.3: Added browser-sync support. When enabled, the widget extracts
 * session cookies from the user's browser to call internal service APIs
 * for accurate usage data (experimental/optional feature).
 */
class SubscriptionToolBackend : public QObject
{
    Q_OBJECT

    // Identity
    Q_PROPERTY(QString toolName READ toolName CONSTANT)
    Q_PROPERTY(QString iconName READ iconName CONSTANT)
    Q_PROPERTY(QString toolColor READ toolColor CONSTANT)

    // State
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool installed READ isInstalled NOTIFY installedChanged)
    Q_PROPERTY(QString planTier READ planTier WRITE setPlanTier NOTIFY planTierChanged)

    // Usage tracking — primary window
    Q_PROPERTY(int usageCount READ usageCount NOTIFY usageUpdated)
    Q_PROPERTY(int usageLimit READ usageLimit WRITE setUsageLimit NOTIFY usageLimitChanged)
    Q_PROPERTY(double percentUsed READ percentUsed NOTIFY usageUpdated)
    Q_PROPERTY(bool limitReached READ isLimitReached NOTIFY usageUpdated)
    Q_PROPERTY(QString periodLabel READ periodLabel CONSTANT)

    // Secondary usage window (e.g., Codex's weekly limit alongside its 5-hour window)
    Q_PROPERTY(int secondaryUsageCount READ secondaryUsageCount NOTIFY usageUpdated)
    Q_PROPERTY(int secondaryUsageLimit READ secondaryUsageLimit WRITE setSecondaryUsageLimit NOTIFY usageLimitChanged)
    Q_PROPERTY(double secondaryPercentUsed READ secondaryPercentUsed NOTIFY usageUpdated)
    Q_PROPERTY(bool secondaryLimitReached READ isSecondaryLimitReached NOTIFY usageUpdated)
    Q_PROPERTY(QString secondaryPeriodLabel READ secondaryPeriodLabel CONSTANT)
    Q_PROPERTY(bool hasSecondaryLimit READ hasSecondaryLimit CONSTANT)

    // Time tracking
    Q_PROPERTY(QDateTime periodStart READ periodStart NOTIFY usageUpdated)
    Q_PROPERTY(QDateTime periodEnd READ periodEnd NOTIFY usageUpdated)
    Q_PROPERTY(int secondsUntilReset READ secondsUntilReset NOTIFY usageUpdated)
    Q_PROPERTY(QString timeUntilReset READ timeUntilReset NOTIFY usageUpdated)
    Q_PROPERTY(QDateTime lastActivity READ lastActivity NOTIFY usageUpdated)
    Q_PROPERTY(QDateTime secondaryPeriodEnd READ secondaryPeriodEnd NOTIFY usageUpdated)
    Q_PROPERTY(int secondarySecondsUntilReset READ secondarySecondsUntilReset NOTIFY usageUpdated)
    Q_PROPERTY(QString secondaryTimeUntilReset READ secondaryTimeUntilReset NOTIFY usageUpdated)

    // Weekly-window pace: usage projected to the reset by extrapolating the
    // burn rate over active hours only (see activeSecondsBetween). The rate is
    // anchored to the weekly average (with a one-active-day floor early in the
    // window) and blended with the trailing one-active-day rate so short coding
    // bursts don't extrapolate across the entire week. Only weekly windows are
    // paced; paceLevel is PaceNone for any other window.
    Q_PROPERTY(double projectedPercent READ projectedPercent NOTIFY paceUpdated)
    Q_PROPERTY(int paceLevel READ paceLevel NOTIFY paceUpdated)
    Q_PROPERTY(double secondaryProjectedPercent READ secondaryProjectedPercent NOTIFY paceUpdated)
    Q_PROPERTY(int secondaryPaceLevel READ secondaryPaceLevel NOTIFY paceUpdated)
    // Time from now until the weekly window hits 100% at that same burn rate,
    // counting down with the clock between usage ticks;
    // -1 / empty when it won't run out before the reset, 0 / "now" once it has.
    Q_PROPERTY(int secondsUntilExhausted READ secondsUntilExhausted NOTIFY paceUpdated)
    Q_PROPERTY(int secondarySecondsUntilExhausted READ secondarySecondsUntilExhausted NOTIFY paceUpdated)
    Q_PROPERTY(QString timeUntilExhausted READ timeUntilExhausted NOTIFY paceUpdated)
    Q_PROPERTY(QString secondaryTimeUntilExhausted READ secondaryTimeUntilExhausted NOTIFY paceUpdated)

    // Extra / metered usage (e.g., Claude extra spending, Copilot metered)
    Q_PROPERTY(bool hasExtraUsage READ hasExtraUsage NOTIFY usageUpdated)
    Q_PROPERTY(double extraUsageSpent READ extraUsageSpent NOTIFY usageUpdated)
    Q_PROPERTY(double extraUsageLimit READ extraUsageLimit NOTIFY usageUpdated)
    Q_PROPERTY(double extraUsagePercent READ extraUsagePercent NOTIFY usageUpdated)
    Q_PROPERTY(QDateTime extraUsageResetDate READ extraUsageResetDate NOTIFY usageUpdated)
    Q_PROPERTY(QString currencySymbol READ currencySymbol NOTIFY usageUpdated)

    // Subscription cost
    Q_PROPERTY(double subscriptionCost READ subscriptionCost NOTIFY usageUpdated)
    Q_PROPERTY(bool hasSubscriptionCost READ hasSubscriptionCost CONSTANT)

    // Browser sync
    Q_PROPERTY(bool syncEnabled READ isSyncEnabled WRITE setSyncEnabled NOTIFY syncEnabledChanged)
    Q_PROPERTY(QString syncProfile READ syncProfile WRITE setSyncProfile NOTIFY syncProfileChanged)
    Q_PROPERTY(QString syncStatus READ syncStatus NOTIFY syncStatusChanged)
    Q_PROPERTY(QDateTime lastSyncTime READ lastSyncTime NOTIFY syncStatusChanged)
    Q_PROPERTY(bool syncing READ isSyncing NOTIFY syncStatusChanged)

    // Tertiary usage (e.g., Codex code‐review cap)
    Q_PROPERTY(bool hasTertiaryLimit READ hasTertiaryLimit NOTIFY usageUpdated)
    Q_PROPERTY(QString tertiaryPeriodLabel READ tertiaryPeriodLabel CONSTANT)
    Q_PROPERTY(double tertiaryPercentRemaining READ tertiaryPercentRemaining NOTIFY usageUpdated)
    Q_PROPERTY(QDateTime tertiaryResetDate READ tertiaryResetDate NOTIFY usageUpdated)

    // Credits (e.g., Codex remaining credits)
    Q_PROPERTY(int remainingCredits READ remainingCredits NOTIFY usageUpdated)
    Q_PROPERTY(bool hasCredits READ hasCredits NOTIFY usageUpdated)

    // Per-model scoped weekly limits (e.g., Claude's "Fable"). Variable length;
    // each entry is a map { name, percent, resetsAt, projectedPercent, timeUntilExhausted, paceLevel }.
    // Empty for tools that don't report them.
    Q_PROPERTY(QVariantList scopedLimits READ scopedLimits NOTIFY paceUpdated)

public:
    enum UsagePeriod {
        FiveHour,   // 5-hour rolling window (Codex)
        Daily,      // 24-hour from midnight
        Weekly,     // 7-day rolling window
        Monthly     // Calendar month (resets 1st)
    };
    Q_ENUM(UsagePeriod)

    enum PaceLevel {
        PaceNone = -1,    // window isn't weekly, so it isn't paced
        PaceOk = 0,       // projected well under the limit
        PaceWarning = 1,  // projected near the limit
        PaceCritical = 2  // projected to hit the limit before reset
    };
    Q_ENUM(PaceLevel)

    explicit SubscriptionToolBackend(QObject *parent = nullptr);
    ~SubscriptionToolBackend() override;

    // Identity (pure virtual — subclasses must implement)
    virtual QString toolName() const = 0;
    virtual QString iconName() const = 0;
    virtual QString toolColor() const = 0;

    // State
    bool isEnabled() const;
    void setEnabled(bool enabled);
    bool isInstalled() const;
    QString planTier() const;
    void setPlanTier(const QString &tier);

    // Usage — primary
    int usageCount() const;
    int usageLimit() const;
    void setUsageLimit(int limit);
    virtual double percentUsed() const;
    virtual bool isLimitReached() const;
    virtual QString periodLabel() const = 0;

    // Secondary window
    int secondaryUsageCount() const;
    int secondaryUsageLimit() const;
    void setSecondaryUsageLimit(int limit);
    double secondaryPercentUsed() const;
    bool isSecondaryLimitReached() const;
    virtual QString secondaryPeriodLabel() const;
    virtual bool hasSecondaryLimit() const;

    // Time — primary
    QDateTime periodStart() const;
    QDateTime periodEnd() const;
    int secondsUntilReset() const;
    QString timeUntilReset() const;
    QDateTime lastActivity() const;

    // Time — secondary
    QDateTime secondaryPeriodEnd() const;
    int secondarySecondsUntilReset() const;
    QString secondaryTimeUntilReset() const;

    // Pace — weekly windows only
    double projectedPercent() const;
    int paceLevel() const;
    double secondaryProjectedPercent() const;
    int secondaryPaceLevel() const;
    int secondsUntilExhausted() const;
    int secondarySecondsUntilExhausted() const;
    QString timeUntilExhausted() const;
    QString secondaryTimeUntilExhausted() const;

    // Seconds of "active" time (06:00–22:00 America/Denver, every day) in [from, to).
    static qint64 activeSecondsBetween(const QDateTime &from, const QDateTime &to);

    // A usage tick: the moment a window's percentage was seen to change.
    struct PaceSample {
        QDateTime time;
        double percent = 0.0;
    };
    // Usage was `percent` at `anchor`, rising `ratePerActiveSec` per active second.
    struct PaceEstimate {
        QDateTime anchor;
        double percent = 0.0;
        double ratePerActiveSec = 0.0;
    };
    // Burn rate averaged over the whole window so far, anchored at now.
    static PaceEstimate weeklyAverageEstimate(double usedPercent, const QDateTime &windowStart,
                                              const QDateTime &windowEnd, const QDateTime &now);
    // Burn rate over the trailing active day (16 active hours) up to now,
    // anchored at now. Returns nullopt until either a full active day of
    // history exists or a positive change has been observed over the minimum
    // span (in which case the rate is a lower bound: delta / 16 active hours).
    static std::optional<PaceEstimate> recentEstimate(const QList<PaceSample> &ticks, const QDateTime &now);
    // Blends the weekly average with the trailing active-day rate (capped weight
    // so short coding sessions don't override the week's overall pace).
    static PaceEstimate blendedEstimate(double usedPercent, const QDateTime &windowStart,
                                        const QDateTime &windowEnd, const QList<PaceSample> &ticks,
                                        const QDateTime &now);
    static double projectedPercentAt(const PaceEstimate &estimate, const QDateTime &windowEnd);
    // Wall-clock seconds from now until the estimate reaches 100%: 0 if already
    // there, -1 if not before windowEnd.
    static qint64 secondsUntilExhausted(const PaceEstimate &estimate, const QDateTime &windowEnd,
                                        const QDateTime &now);

    // Weekly-average shorthands for the two functions above.
    static double projectedPercentAtReset(double usedPercent, const QDateTime &windowStart,
                                          const QDateTime &windowEnd, const QDateTime &now);
    static qint64 secondsUntilExhausted(double usedPercent, const QDateTime &windowStart,
                                        const QDateTime &windowEnd, const QDateTime &now);
    static QString timeUntilExhaustedText(qint64 secs);
    static PaceLevel paceLevelFor(double projectedPercent);

    // Extra / metered usage
    bool hasExtraUsage() const;
    double extraUsageSpent() const;
    double extraUsageLimit() const;
    double extraUsagePercent() const;
    QDateTime extraUsageResetDate() const;
    QString currencySymbol() const;

    // Subscription cost
    virtual double subscriptionCost() const;
    virtual bool hasSubscriptionCost() const;

    // Browser sync
    bool isSyncEnabled() const;
    void setSyncEnabled(bool enabled);
    QString syncProfile() const;
    void setSyncProfile(const QString &profile);
    QString syncStatus() const;
    QDateTime lastSyncTime() const;
    bool isSyncing() const;

    // Tertiary (code review, etc.)
    virtual bool hasTertiaryLimit() const;
    virtual QString tertiaryPeriodLabel() const;
    double tertiaryPercentRemaining() const;
    QDateTime tertiaryResetDate() const;

    // Credits
    virtual bool hasCredits() const;
    int remainingCredits() const;

    // Per-model scoped weekly limits
    QVariantList scopedLimits() const;

    // Actions
    Q_INVOKABLE void incrementUsage();
    Q_INVOKABLE void resetUsage();
    Q_INVOKABLE virtual void checkToolInstalled() = 0;
    Q_INVOKABLE virtual void detectActivity() = 0;
    Q_INVOKABLE virtual void syncFromBrowser(const QString &cookieHeader, int browserType);

    // Plan presets (subclasses populate these)
    Q_INVOKABLE virtual QStringList availablePlans() const = 0;
    Q_INVOKABLE virtual int defaultLimitForPlan(const QString &plan) const = 0;
    Q_INVOKABLE virtual int defaultSecondaryLimitForPlan(const QString &plan) const;
    Q_INVOKABLE virtual double defaultCostForPlan(const QString &plan) const;

Q_SIGNALS:
    void enabledChanged();
    void installedChanged();
    void planTierChanged();
    void usageUpdated();
    void paceUpdated(); // on usageUpdated and every minute, since pace drifts with time
    void usageLimitChanged();
    void syncEnabledChanged();
    void syncProfileChanged();
    void syncStatusChanged();
    void syncCompleted(bool success, const QString &message);
    void syncDiagnostic(const QString &toolName, const QString &code, const QString &message);
    void limitWarning(const QString &tool, int percentUsed);
    void limitReached(const QString &tool);
    void activityDetected(const QString &tool);

protected:
    void setInstalled(bool installed);
    void setUsageCount(int count);
    void setSecondaryUsageCount(int count);
    void setPeriodStart(const QDateTime &start);
    void setSecondaryPeriodStart(const QDateTime &start);
    void setLastActivity(const QDateTime &time);
    // Marks local tool activity without counting it against the quota, for
    // tools whose quota is a server-reported percentage, not a message count.
    void recordActivity();

    // Sync helpers for subclasses
    void setSyncing(bool syncing);
    void setSyncStatus(const QString &status);
    void setLastSyncTime(const QDateTime &time);
    void setExtraUsageSpent(double spent);
    void setExtraUsageLimit(double limit);
    void setExtraUsageResetDate(const QDateTime &date);
    void setCurrencySymbol(const QString &symbol);
    void setHasExtraUsage(bool has);
    void setTertiaryPercentRemaining(double pct);
    void setTertiaryResetDate(const QDateTime &date);
    void setRemainingCredits(int credits);
    void setSubscriptionCostValue(double cost);
    void setScopedLimits(const QVariantList &limits);

    // Applies a claude.ai /usage payload (shared by every monitor that uses a
    // Claude subscription) to the weekly primary window. Returns false when
    // the payload has no usage data.
    bool applyClaudeUsage(const QJsonObject &root);

    // Period management
    virtual UsagePeriod primaryPeriodType() const = 0;
    virtual UsagePeriod secondaryPeriodType() const;
    void checkAndResetPeriod();
    QDateTime calculatePeriodEnd(UsagePeriod period, const QDateTime &start) const;

    QNetworkAccessManager *networkManager();

private:
    void checkLimitWarnings();
    void recordPaceSamples();
    void updatePaceStates();
    PaceEstimate paceEstimate(const QString &key, double usedPercent, const QDateTime &windowStart,
                              const QDateTime &windowEnd) const;
    PaceLevel stabilizedPaceLevel(const QString &key, double usedPercent, double projected) const;

    // Usage ticks and stabilized pace state per paced window ("primary", "secondary", "scoped:<name>").
    struct PaceHistory {
        bool seen = false;
        double lastPercent = 0.0;
        QList<PaceSample> ticks;
        bool hasStabilizedLevel = false;
        PaceLevel stabilizedLevel = PaceOk;
        PaceLevel pendingLevel = PaceOk;
        int pendingCount = 0;
    };
    QHash<QString, PaceHistory> m_paceHistory;

    bool m_enabled = false;
    bool m_installed = false;
    QString m_planTier;

    int m_usageCount = 0;
    int m_usageLimit = 0;
    int m_secondaryUsageCount = 0;
    int m_secondaryUsageLimit = 0;

    QDateTime m_periodStart;
    QDateTime m_secondaryPeriodStart;
    QDateTime m_lastActivity;

    // Extra usage (from sync)
    bool m_hasExtraUsage = false;
    double m_extraUsageSpent = 0.0;
    double m_extraUsageLimit = 0.0;
    QDateTime m_extraUsageResetDate;
    QString m_currencySymbol = QStringLiteral("$");
    double m_subscriptionCost = 0.0;

    // Tertiary window
    double m_tertiaryPercentRemaining = 0.0;
    QDateTime m_tertiaryResetDate;

    // Credits
    int m_remainingCredits = 0;

    // Per-model scoped weekly limits
    QVariantList m_scopedLimits;

    // Sync state
    bool m_syncEnabled = false;
    QString m_syncProfile;
    bool m_syncing = false;
    QString m_syncStatus;
    QDateTime m_lastSyncTime;

    QTimer *m_resetCheckTimer;
    QNetworkAccessManager *m_networkManager = nullptr;
};

#endif // SUBSCRIPTIONTOOLBACKEND_H
