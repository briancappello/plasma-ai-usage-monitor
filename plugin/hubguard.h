#ifndef HUBGUARD_H
#define HUBGUARD_H

#include <QObject>

/**
 * Ensures at most one `Hub.qml` singleton actively polls, syncs, writes SQLite
 * snapshots, or fires desktop notifications per `plasmashell` process.
 *
 * The first live `HubGuard` instance is `primary`. If it is destroyed while
 * other instances exist, `primary` hands over deterministically to the oldest
 * remaining live instance.
 */
class HubGuard : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool primary READ isPrimary NOTIFY primaryChanged)
    Q_PROPERTY(int liveCount READ liveCount NOTIFY liveCountChanged)
    Q_PROPERTY(int totalSeen READ totalSeen CONSTANT)

public:
    explicit HubGuard(QObject *parent = nullptr);
    ~HubGuard() override;

    bool isPrimary() const { return m_primary; }
    int liveCount() const;
    int totalSeen() const;

    static void resetTotalSeenForTesting();

Q_SIGNALS:
    void primaryChanged();
    void liveCountChanged();

private:
    void setPrimary(bool primary);

    bool m_primary = false;
};

#endif // HUBGUARD_H
