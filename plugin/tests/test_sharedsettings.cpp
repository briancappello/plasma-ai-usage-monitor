#include <QtTest>

#include <KConfig>
#include <KConfigGroup>
#include <KConfigLoader>
#include <KConfigPropertyMap>
#include <KCoreConfigSkeleton>
#include <KSharedConfig>

#include <QDir>
#include <QFile>
#include <QJSEngine>
#include <QJSValue>
#include <QQmlEngine>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>

#include "sharedsettings.h"

namespace {

QStringList g_capturedInfoLogs;

void captureLogHandler(QtMsgType type, const QMessageLogContext &, const QString &msg)
{
    if (type == QtInfoMsg && msg.contains(QLatin1String("SharedSettings migration:"))) {
        g_capturedInfoLogs.append(msg);
    }
}

void writeQmlProperty(KConfigPropertyMap *map, const QString &key, const QVariant &value)
{
    QJSEngine engine;
    QJSValue jsMap = engine.newQObject(map);
    QQmlEngine::setObjectOwnership(map, QQmlEngine::CppOwnership);
    jsMap.setProperty(key, engine.toScriptValue(value));
    map->writeConfig();
}

} // namespace

class SharedSettingsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void testEmbeddedSchemaCheckScript();
    void testDefaultsMatchPackagedXmlAndPersistAcrossReload();
    void testOneTimeMigrationFromAppletsRc();
    void testSettingsMirrorBroadcastNoEchoAndLastWriteWins();
    void testPerEngineQmlWrapper();

private:
    std::unique_ptr<QTemporaryDir> m_tempHome;
};

void SharedSettingsTest::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    m_tempHome = std::make_unique<QTemporaryDir>();
    QVERIFY(m_tempHome->isValid());
    qputenv("XDG_CONFIG_HOME", m_tempHome->filePath(QStringLiteral("config")).toUtf8());
    QDir().mkpath(m_tempHome->filePath(QStringLiteral("config")));
}

void SharedSettingsTest::testEmbeddedSchemaCheckScript()
{
    const QString scriptPath = QStringLiteral(SOURCE_ROOT_DIR "/scripts/check_embedded_schema.sh");
    const QString packagedXml = QStringLiteral(SOURCE_ROOT_DIR "/package/contents/config/main.xml");

    // Matching embedded & packaged schemas pass.
    {
        QProcess proc;
        proc.start(QStringLiteral("bash"), {scriptPath});
        QVERIFY(proc.waitForFinished(5000));
        QCOMPARE(proc.exitCode(), 0);
    }

    // Divergent schema copy fails the check.
    {
        const QString modifiedXml = m_tempHome->filePath(QStringLiteral("divergent_main.xml"));
        QFile src(packagedXml);
        QVERIFY(src.open(QIODevice::ReadOnly));
        QByteArray content = src.readAll();
        content.append("\n<!-- drift -->\n");

        QFile dst(modifiedXml);
        QVERIFY(dst.open(QIODevice::WriteOnly));
        dst.write(content);
        dst.close();

        QProcess proc;
        proc.start(QStringLiteral("bash"), {scriptPath, packagedXml, modifiedXml});
        QVERIFY(proc.waitForFinished(5000));
        QVERIFY(proc.exitCode() != 0);
    }
}

void SharedSettingsTest::testDefaultsMatchPackagedXmlAndPersistAcrossReload()
{
    const QString cfgName = m_tempHome->filePath(QStringLiteral("config/defaults_testrc"));
    const QString emptyApplets = m_tempHome->filePath(QStringLiteral("config/nonexistent_appletsrc"));

    SharedSettings &shared = SharedSettings::instance();
    shared.resetForTesting(cfgName, emptyApplets);

    // Load packaged main.xml directly to compare every declared default.
    const QString packagedXml = QStringLiteral(SOURCE_ROOT_DIR "/package/contents/config/main.xml");
    QFile xmlFile(packagedXml);
    QVERIFY(xmlFile.exists());
    auto refConfig = KSharedConfig::openConfig(
        m_tempHome->filePath(QStringLiteral("config/reference_defaultsrc")),
        KConfig::SimpleConfig);
    KConfigLoader refLoader(refConfig, &xmlFile);

    const auto refItems = refLoader.items();
    QVERIFY(refItems.size() > 100);
    for (KConfigSkeletonItem *item : refItems) {
        QCOMPARE(shared.value(item->name()), item->property());
    }

    // Write values and verify they survive a full reload from disk.
    shared.setValue(QStringLiteral("warningThreshold"), 72);
    shared.setValue(QStringLiteral("compactDisplayMode"), QStringLiteral("cost"));
    shared.setValue(QStringLiteral("antigravityEnabled"), true);

    shared.resetForTesting(cfgName, emptyApplets);
    QCOMPARE(shared.value(QStringLiteral("warningThreshold")).toInt(), 72);
    QCOMPARE(shared.value(QStringLiteral("compactDisplayMode")).toString(), QStringLiteral("cost"));
    QCOMPARE(shared.value(QStringLiteral("antigravityEnabled")).toBool(), true);
}

void SharedSettingsTest::testOneTimeMigrationFromAppletsRc()
{
    const QString appletsRcPath = m_tempHome->filePath(QStringLiteral("config/test_appletsrc"));
    const QString sharedCfgPath = m_tempHome->filePath(QStringLiteral("config/migrated_monitorrc"));

    {
        KConfig applets(appletsRcPath, KConfig::SimpleConfig);

        // Applet 88: most-configured copy (7 explicit keys)
        KConfigGroup a88 = applets.group(QStringLiteral("Containments"))
                               .group(QStringLiteral("1"))
                               .group(QStringLiteral("Applets"))
                               .group(QStringLiteral("88"));
        a88.writeEntry(QStringLiteral("plugin"), QStringLiteral("com.github.loofi.aiusagemonitor"));
        a88.group(QStringLiteral("Configuration")).group(QStringLiteral("Alerts"))
            .writeEntry(QStringLiteral("warningThreshold"), 75);
        a88.group(QStringLiteral("Configuration")).group(QStringLiteral("General"))
            .writeEntry(QStringLiteral("chartToolIndex"), 4);
        a88.group(QStringLiteral("Configuration")).group(QStringLiteral("Subscriptions"))
            .writeEntry(QStringLiteral("claudeCodeEnabled"), true);
        a88.group(QStringLiteral("Configuration")).group(QStringLiteral("Subscriptions"))
            .writeEntry(QStringLiteral("codexPlan"), 2);
        a88.group(QStringLiteral("Configuration")).group(QStringLiteral("Subscriptions"))
            .writeEntry(QStringLiteral("codexCustomLimit"), 250);
        a88.group(QStringLiteral("Configuration")).group(QStringLiteral("Providers"))
            .writeEntry(QStringLiteral("googleModel"), QStringLiteral("gemini-1.5-pro"));
        a88.group(QStringLiteral("Configuration")).group(QStringLiteral("Subscriptions"))
            .writeEntry(QStringLiteral("browserSyncEnabled"), false);

        // Applet 87: fewer explicit keys (4 explicit keys)
        KConfigGroup a87 = applets.group(QStringLiteral("Containments"))
                               .group(QStringLiteral("2"))
                               .group(QStringLiteral("Applets"))
                               .group(QStringLiteral("87"));
        a87.writeEntry(QStringLiteral("plugin"), QStringLiteral("com.github.loofi.aiusagemonitor"));
        a87.group(QStringLiteral("Configuration")).group(QStringLiteral("Alerts"))
            .writeEntry(QStringLiteral("warningThreshold"), 75);
        a87.group(QStringLiteral("Configuration")).group(QStringLiteral("General"))
            .writeEntry(QStringLiteral("chartToolIndex"), 0);
        a87.group(QStringLiteral("Configuration")).group(QStringLiteral("Subscriptions"))
            .writeEntry(QStringLiteral("codexPlan"), 1);
        a87.group(QStringLiteral("Configuration")).group(QStringLiteral("Providers"))
            .writeEntry(QStringLiteral("googleModel"), QStringLiteral("gemini-1.5-pro"));

        // Applet 92: fewest explicit keys (3 explicit keys, wrong Firefox profile "default")
        KConfigGroup a92 = applets.group(QStringLiteral("Containments"))
                               .group(QStringLiteral("3"))
                               .group(QStringLiteral("Applets"))
                               .group(QStringLiteral("92"));
        a92.writeEntry(QStringLiteral("plugin"), QStringLiteral("com.github.loofi.aiusagemonitor"));
        a92.group(QStringLiteral("Configuration")).group(QStringLiteral("Alerts"))
            .writeEntry(QStringLiteral("warningThreshold"), 75);
        a92.group(QStringLiteral("Configuration")).group(QStringLiteral("General"))
            .writeEntry(QStringLiteral("chartToolIndex"), 2);
        a92.group(QStringLiteral("Configuration")).group(QStringLiteral("Subscriptions"))
            .writeEntry(QStringLiteral("browserSyncProfile"), QStringLiteral("default"));

        // Unrelated widget must be ignored.
        KConfigGroup other = applets.group(QStringLiteral("Containments"))
                                 .group(QStringLiteral("1"))
                                 .group(QStringLiteral("Applets"))
                                 .group(QStringLiteral("99"));
        other.writeEntry(QStringLiteral("plugin"), QStringLiteral("org.kde.plasma.digitalclock"));
        other.group(QStringLiteral("Configuration")).group(QStringLiteral("Alerts"))
            .writeEntry(QStringLiteral("warningThreshold"), 10);

        applets.sync();
    }

    g_capturedInfoLogs.clear();
    const QtMessageHandler prevHandler = qInstallMessageHandler(captureLogHandler);
    SharedSettings &shared = SharedSettings::instance();
    shared.resetForTesting(sharedCfgPath, appletsRcPath);
    qInstallMessageHandler(prevHandler);

    // 1. Agreed value across all 3 copies is preserved without conflict.
    QCOMPARE(shared.value(QStringLiteral("warningThreshold")).toInt(), 75);
    QVERIFY(!shared.lastMigrationConflicts().contains(QStringLiteral("warningThreshold")));

    // 2. Codex keys and googleModel are reset to declared defaults.
    QCOMPARE(shared.value(QStringLiteral("codexPlan")).toInt(), 0);
    QCOMPARE(shared.value(QStringLiteral("codexCustomLimit")).toInt(), 0);
    QCOMPARE(shared.value(QStringLiteral("codexEnabled")).toBool(), false);
    QCOMPARE(shared.value(QStringLiteral("googleModel")).toString(), QStringLiteral("gemini-2.0-flash"));

    // 3. Browser sync is forced to enabled + Firefox (0) + default-release.
    QCOMPARE(shared.value(QStringLiteral("browserSyncEnabled")).toBool(), true);
    QCOMPARE(shared.value(QStringLiteral("browserSyncBrowser")).toInt(), 0);
    QCOMPARE(shared.value(QStringLiteral("browserSyncProfile")).toString(), QStringLiteral("default-release"));

    // 4. Other conflicts take applet 88's values (most explicit keys) and are logged.
    QCOMPARE(shared.value(QStringLiteral("chartToolIndex")).toInt(), 4);
    QCOMPARE(shared.value(QStringLiteral("claudeCodeEnabled")).toBool(), true);
    QCOMPARE(shared.lastMigrationConflicts().value(QStringLiteral("chartToolIndex")).toInt(), 4);
    QCOMPARE(shared.lastMigrationConflicts().value(QStringLiteral("claudeCodeEnabled")).toBool(), true);
    QVERIFY(g_capturedInfoLogs.size() >= 2);

    // 5. Second start does NOT migrate again even if appletsrc changes.
    {
        KConfig applets(appletsRcPath, KConfig::SimpleConfig);
        applets.group(QStringLiteral("Containments"))
            .group(QStringLiteral("1"))
            .group(QStringLiteral("Applets"))
            .group(QStringLiteral("88"))
            .group(QStringLiteral("Configuration"))
            .group(QStringLiteral("Alerts"))
            .writeEntry(QStringLiteral("warningThreshold"), 99);
        applets.sync();
    }
    shared.resetForTesting(sharedCfgPath, appletsRcPath);
    QCOMPARE(shared.value(QStringLiteral("warningThreshold")).toInt(), 75);
    QVERIFY(shared.lastMigrationConflicts().isEmpty());
}

void SharedSettingsTest::testSettingsMirrorBroadcastNoEchoAndLastWriteWins()
{
    const QString sharedCfgPath = m_tempHome->filePath(QStringLiteral("config/mirror_sharedrc"));
    const QString noApplets = m_tempHome->filePath(QStringLiteral("config/no_appletsrc"));
    SharedSettings &shared = SharedSettings::instance();
    shared.resetForTesting(sharedCfgPath, noApplets);

    const QString packagedXml = QStringLiteral(SOURCE_ROOT_DIR "/package/contents/config/main.xml");
    auto makeWidgetConfig = [&](const QString &name, std::unique_ptr<KConfigLoader> &loaderOut) {
        QFile xml(packagedXml);
        Q_ASSERT(xml.exists());
        auto cfg = KSharedConfig::openConfig(
            m_tempHome->filePath(QStringLiteral("config/") + name),
            KConfig::SimpleConfig);
        loaderOut = std::make_unique<KConfigLoader>(cfg, &xml);
        return std::make_unique<KConfigPropertyMap>(loaderOut.get());
    };

    std::unique_ptr<KConfigLoader> loaderA, loaderB, loaderC;
    auto mapA = makeWidgetConfig(QStringLiteral("panelA_rc"), loaderA);
    auto mapB = makeWidgetConfig(QStringLiteral("panelB_rc"), loaderB);
    auto mapC = makeWidgetConfig(QStringLiteral("panelC_rc"), loaderC);

    // Seed panel B with a stale local value prior to mirror attach; attach must overwrite it.
    mapB->insert(QStringLiteral("warningThreshold"), 55);

    SettingsMirror mirrorA, mirrorB, mirrorC;
    mirrorA.setConfiguration(mapA.get());
    mirrorB.setConfiguration(mapB.get());
    mirrorC.setConfiguration(mapC.get());

    QCOMPARE(mapB->value(QStringLiteral("warningThreshold")).toInt(), 80);
    QCOMPARE(mirrorA.outboundWriteCount(), 0);
    QCOMPARE(mirrorB.outboundWriteCount(), 0);
    QCOMPARE(mirrorC.outboundWriteCount(), 0);

    // 1. Write to panel A reaches panels B and C (and persists to their backing skeletons) with zero echo.
    writeQmlProperty(mapA.get(), QStringLiteral("warningThreshold"), 65);

    QCOMPARE(shared.value(QStringLiteral("warningThreshold")).toInt(), 65);
    QCOMPARE(mapB->value(QStringLiteral("warningThreshold")).toInt(), 65);
    QCOMPARE(mapC->value(QStringLiteral("warningThreshold")).toInt(), 65);
    QCOMPARE(loaderB->findItemByName(QStringLiteral("warningThreshold"))->property().toInt(), 65);
    QCOMPARE(loaderC->findItemByName(QStringLiteral("warningThreshold"))->property().toInt(), 65);

    // Pushes must NOT echo back!
    QCOMPARE(mirrorA.outboundWriteCount(), 1);
    QCOMPARE(mirrorB.outboundWriteCount(), 0);
    QCOMPARE(mirrorC.outboundWriteCount(), 0);

    // 2. Two open dialogs write to the same key: last write wins across every mirror.
    writeQmlProperty(mapA.get(), QStringLiteral("browserSyncInterval"), 120);
    writeQmlProperty(mapB.get(), QStringLiteral("browserSyncInterval"), 300);

    QCOMPARE(shared.value(QStringLiteral("browserSyncInterval")).toInt(), 300);
    QCOMPARE(mapA->value(QStringLiteral("browserSyncInterval")).toInt(), 300);
    QCOMPARE(mapB->value(QStringLiteral("browserSyncInterval")).toInt(), 300);
    QCOMPARE(mapC->value(QStringLiteral("browserSyncInterval")).toInt(), 300);
    QCOMPARE(mirrorA.outboundWriteCount(), 2);
    QCOMPARE(mirrorB.outboundWriteCount(), 1);
    QCOMPARE(mirrorC.outboundWriteCount(), 0);

    // 3. New widget added to a 4th panel immediately starts with the shared settings.
    std::unique_ptr<KConfigLoader> loaderD;
    auto mapD = makeWidgetConfig(QStringLiteral("panelD_rc"), loaderD);
    SettingsMirror mirrorD;
    mirrorD.setConfiguration(mapD.get());
    QCOMPARE(mapD->value(QStringLiteral("warningThreshold")).toInt(), 65);
    QCOMPARE(mapD->value(QStringLiteral("browserSyncInterval")).toInt(), 300);
    QCOMPARE(mirrorD.outboundWriteCount(), 0);
}

void SharedSettingsTest::testPerEngineQmlWrapper()
{
    const QString sharedCfgPath = m_tempHome->filePath(QStringLiteral("config/qml_wrapper_rc"));
    const QString noApplets = m_tempHome->filePath(QStringLiteral("config/no_appletsrc"));
    SharedSettings::instance().resetForTesting(sharedCfgPath, noApplets);

    SharedSettingsQml wrapper1;
    SharedSettingsQml wrapper2;

    QCOMPARE(wrapper1.settings()->value(QStringLiteral("compactDisplayMode")).toString(), QStringLiteral("chart"));
    QCOMPARE(wrapper2.settings()->value(QStringLiteral("compactDisplayMode")).toString(), QStringLiteral("chart"));

    SharedSettings::instance().setValue(QStringLiteral("compactDisplayMode"), QStringLiteral("cost"));
    QCOMPARE(wrapper1.settings()->value(QStringLiteral("compactDisplayMode")).toString(), QStringLiteral("cost"));
    QCOMPARE(wrapper2.settings()->value(QStringLiteral("compactDisplayMode")).toString(), QStringLiteral("cost"));
}

QTEST_GUILESS_MAIN(SharedSettingsTest)
#include "test_sharedsettings.moc"
