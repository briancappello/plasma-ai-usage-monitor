#include "hubguard.h"

#include <QDebug>
#include <QList>

namespace {

QList<HubGuard *> &liveGuards()
{
    static QList<HubGuard *> s_guards;
    return s_guards;
}

int &seenCounter()
{
    static int s_totalSeen = 0;
    return s_totalSeen;
}

} // namespace

HubGuard::HubGuard(QObject *parent)
    : QObject(parent)
{
    auto &guards = liveGuards();
    const bool becomesPrimary = guards.isEmpty();
    guards.append(this);
    ++seenCounter();
    m_primary = becomesPrimary;

    qInfo().noquote() << QStringLiteral("HubGuard: created guard #%1 (live=%2, primary=%3)")
                             .arg(seenCounter())
                             .arg(guards.size())
                             .arg(m_primary ? QStringLiteral("true") : QStringLiteral("false"));

    for (HubGuard *g : std::as_const(guards)) {
        if (g != this) {
            Q_EMIT g->liveCountChanged();
        }
    }
}

HubGuard::~HubGuard()
{
    auto &guards = liveGuards();
    const bool wasPrimary = m_primary;
    guards.removeOne(this);

    if (wasPrimary && !guards.isEmpty()) {
        HubGuard *successor = guards.first();
        successor->setPrimary(true);
        qInfo().noquote() << QStringLiteral("HubGuard: primary handed over (remaining live=%1)")
                                 .arg(guards.size());
    }

    for (HubGuard *g : std::as_const(guards)) {
        Q_EMIT g->liveCountChanged();
    }
}

int HubGuard::liveCount() const
{
    return static_cast<int>(liveGuards().size());
}

int HubGuard::totalSeen() const
{
    return seenCounter();
}

void HubGuard::resetTotalSeenForTesting()
{
    seenCounter() = static_cast<int>(liveGuards().size());
}

void HubGuard::setPrimary(bool primary)
{
    if (m_primary == primary) {
        return;
    }
    m_primary = primary;
    Q_EMIT primaryChanged();
}
