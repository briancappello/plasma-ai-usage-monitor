#include <QtTest>

#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QStringList>
#include <QTemporaryDir>

#include <memory>

#include "hubguard.h"

namespace {

QStringList g_guardLogs;

void guardLogHandler(QtMsgType type, const QMessageLogContext &, const QString &msg)
{
    if (type == QtInfoMsg && msg.contains(QLatin1String("HubGuard:"))) {
        g_guardLogs.append(msg);
    }
}

} // namespace

class HubGuardTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testFirstWinsPassiveSecondAndHandover();
    void testNoHubInConfigScript();
};

void HubGuardTest::testFirstWinsPassiveSecondAndHandover()
{
    HubGuard::resetTotalSeenForTesting();
    g_guardLogs.clear();
    const QtMessageHandler prevHandler = qInstallMessageHandler(guardLogHandler);

    auto first = std::make_unique<HubGuard>();
    QVERIFY(first->isPrimary());
    QCOMPARE(first->liveCount(), 1);
    QCOMPARE(first->totalSeen(), 1);

    auto second = std::make_unique<HubGuard>();
    QVERIFY(first->isPrimary());
    QVERIFY(!second->isPrimary());
    QCOMPARE(first->liveCount(), 2);
    QCOMPARE(second->liveCount(), 2);
    QCOMPARE(second->totalSeen(), 2);

    auto third = std::make_unique<HubGuard>();
    QVERIFY(!third->isPrimary());
    QCOMPARE(third->liveCount(), 3);
    QCOMPARE(third->totalSeen(), 3);

    // Destroying a passive guard does not disturb primary.
    QSignalSpy secondPrimarySpy(second.get(), &HubGuard::primaryChanged);
    QSignalSpy thirdPrimarySpy(third.get(), &HubGuard::primaryChanged);
    third.reset();
    QVERIFY(first->isPrimary());
    QVERIFY(!second->isPrimary());
    QCOMPARE(secondPrimarySpy.count(), 0);
    QCOMPARE(second->liveCount(), 2);

    // Destroying the primary guard hands primary over to the next live guard.
    first.reset();
    QVERIFY(second->isPrimary());
    QCOMPARE(secondPrimarySpy.count(), 1);
    QCOMPARE(second->liveCount(), 1);

    second.reset();
    qInstallMessageHandler(prevHandler);

    // Startup and handover log lines recorded total guards seen.
    QVERIFY(g_guardLogs.size() >= 4);
}

void HubGuardTest::testNoHubInConfigScript()
{
    const QString scriptPath = QStringLiteral(SOURCE_ROOT_DIR "/scripts/check_no_hub_in_config.sh");

    // Real config*.qml pages pass.
    {
        QProcess proc;
        proc.start(QStringLiteral("bash"), {scriptPath});
        QVERIFY(proc.waitForFinished(5000));
        QCOMPARE(proc.exitCode(), 0);
    }

    // Adding a temporary Hub reference to a config page copy fails the check.
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString badConfig = tempDir.filePath(QStringLiteral("configBad.qml"));
        QFile file(badConfig);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write("import QtQuick\nItem { property int x: Hub.settings.warningThreshold }\n");
        file.close();

        QProcess proc;
        proc.start(QStringLiteral("bash"), {scriptPath, badConfig});
        QVERIFY(proc.waitForFinished(5000));
        QVERIFY(proc.exitCode() != 0);
    }
}

QTEST_GUILESS_MAIN(HubGuardTest)
#include "test_hubguard.moc"
