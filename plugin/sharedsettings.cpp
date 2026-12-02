#include "sharedsettings.h"

#include <KConfig>
#include <KConfigGroup>
#include <KCoreConfigSkeleton>

#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QQmlEngine>
#include <QStandardPaths>

#include <algorithm>

namespace {

constexpr auto kDefaultConfigName = "plasma_ai_usage_monitorrc";
constexpr auto kEmbeddedSchemaPath = ":/com/github/loofi/aiusagemonitor/config/main.xml";
constexpr auto kPluginId = "com.github.loofi.aiusagemonitor";

struct AppletConfigSnapshot {
    QString appletId;
    int numericId = 0;
    QHash<QString, QVariant> explicitValues;
};

void collectPluginAppletGroups(const KConfigGroup &parent, QList<KConfigGroup> &out)
{
    const QStringList subGroups = parent.groupList();
    for (const QString &subName : subGroups) {
        KConfigGroup sub = parent.group(subName);
        if (sub.readEntry(QStringLiteral("plugin"), QString()) == QLatin1String(kPluginId)) {
            out.append(sub);
        }
        collectPluginAppletGroups(sub, out);
    }
}

bool isResetOnMigrationKey(const QString &key)
{
    return key.startsWith(QLatin1String("codex")) || key == QLatin1String("googleModel");
}

} // namespace

// ── SharedSettings ────────────────────────────────────────────────────────────

SharedSettings &SharedSettings::instance()
{
    static SharedSettings s_instance;
    return s_instance;
}

SharedSettings::SharedSettings(QObject *parent)
    : QObject(parent)
    , m_configName(QString::fromLatin1(kDefaultConfigName))
{
    initialize();
}

void SharedSettings::resetForTesting(const QString &configName, const QString &appletsRcPath)
{
    m_configName = configName.isEmpty() ? QString::fromLatin1(kDefaultConfigName) : configName;
    m_appletsRcPath = appletsRcPath;
    initialize();

    for (SettingsMirror *mirror : std::as_const(m_mirrors)) {
        if (mirror != nullptr) {
            mirror->syncAllFromShared();
        }
    }
}

void SharedSettings::initialize()
{
    m_lastMigrationConflicts.clear();
    m_propertyMap.reset();
    m_loader.reset();

    m_config = KSharedConfig::openConfig(m_configName, KConfig::SimpleConfig);
    m_config->reparseConfiguration();

    QFile schemaFile(QString::fromLatin1(kEmbeddedSchemaPath));
    if (!schemaFile.exists()) {
        qCritical() << "SharedSettings: embedded schema not found" << kEmbeddedSchemaPath;
        return;
    }

    const bool needsMigration = m_config->group(QStringLiteral("Migration"))
                                    .readEntry(QStringLiteral("version"), 0) < 1;

    m_loader = std::make_unique<KConfigLoader>(m_config, &schemaFile);
    m_loader->load();

    if (needsMigration) {
        QString appletsPath = m_appletsRcPath;
        if (appletsPath.isEmpty()) {
            const QString cfgDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
            if (!cfgDir.isEmpty()) {
                appletsPath = cfgDir + QStringLiteral("/plasma-org.kde.plasma.desktop-appletsrc");
            }
        }
        migrateFromAppletsRc(appletsPath);
    }

    m_propertyMap = std::make_unique<KConfigPropertyMap>(m_loader.get(), this);
    QQmlEngine::setObjectOwnership(m_propertyMap.get(), QQmlEngine::CppOwnership);

    connect(m_propertyMap.get(), &QQmlPropertyMap::valueChanged,
            this, [this](const QString &key, const QVariant &value) {
        if (m_updatingMap) return;
        const QVariant coerced = coerceToItemType(key, value);
        m_propertyMap->writeConfig();
        m_config->sync();
        Q_EMIT settingChanged(key, coerced);
        for (SettingsMirror *mirror : std::as_const(m_mirrors)) {
            if (mirror != nullptr) {
                mirror->pushValue(key, coerced);
            }
        }
    });
}

void SharedSettings::migrateFromAppletsRc(const QString &appletsRcPath)
{
    QList<AppletConfigSnapshot> snapshots;

    if (!appletsRcPath.isEmpty() && QFileInfo::exists(appletsRcPath)) {
        KConfig appletsRc(appletsRcPath, KConfig::SimpleConfig);
        QList<KConfigGroup> appletGroups;
        const QStringList topGroups = appletsRc.groupList();
        for (const QString &topName : topGroups) {
            KConfigGroup topGroup = appletsRc.group(topName);
            if (topGroup.readEntry(QStringLiteral("plugin"), QString()) == QLatin1String(kPluginId)) {
                appletGroups.append(topGroup);
            }
            collectPluginAppletGroups(topGroup, appletGroups);
        }

        const auto items = m_loader->items();
        for (const KConfigGroup &appletGroup : std::as_const(appletGroups)) {
            AppletConfigSnapshot snap;
            snap.appletId = appletGroup.name();
            bool ok = false;
            snap.numericId = snap.appletId.toInt(&ok);
            if (!ok) snap.numericId = 0;

            const KConfigGroup configRoot = appletGroup.group(QStringLiteral("Configuration"));
            if (configRoot.exists()) {
                for (KConfigSkeletonItem *item : items) {
                    const KConfigGroup section = configRoot.group(item->group());
                    if (section.exists() && section.hasKey(item->key())) {
                        snap.explicitValues.insert(item->name(),
                                                   section.readEntry(item->key(), item->property()));
                    }
                }
            }
            snapshots.append(snap);
        }
    }

    std::sort(snapshots.begin(), snapshots.end(),
              [](const AppletConfigSnapshot &a, const AppletConfigSnapshot &b) {
        if (a.explicitValues.size() != b.explicitValues.size()) {
            return a.explicitValues.size() > b.explicitValues.size();
        }
        if (a.numericId != b.numericId) {
            return a.numericId < b.numericId;
        }
        return a.appletId < b.appletId;
    });

    if (! snapshots.isEmpty()) {
        const auto items = m_loader->items();
        for (KConfigSkeletonItem *item : items) {
            const QString key = item->name();

            // Rule 1: Reset Codex settings and googleModel to declared schema defaults.
            if (isResetOnMigrationKey(key)) {
                item->setDefault();
                continue;
            }

            // Rule 2: Standardize browser sync onto Firefox + default-release.
            if (key == QLatin1String("browserSyncEnabled")) {
                item->setProperty(true);
                continue;
            }
            if (key == QLatin1String("browserSyncBrowser")) {
                item->setProperty(0);
                continue;
            }
            if (key == QLatin1String("browserSyncProfile")) {
                item->setProperty(QStringLiteral("default-release"));
                continue;
            }

            // Rule 3: Keep values all copies agree on; otherwise take most-configured copy's value and log.
            item->setDefault();
            const QVariant schemaDefault = item->property();
            const auto effectiveFor = [&schemaDefault, &key](const AppletConfigSnapshot &snap) -> QVariant {
                return snap.explicitValues.contains(key) ? snap.explicitValues.value(key) : schemaDefault;
            };

            const QVariant firstVal = effectiveFor(snapshots.first());
            bool allAgree = true;
            for (qsizetype i = 1; i < snapshots.size(); ++i) {
                if (effectiveFor(snapshots.at(i)) != firstVal) {
                    allAgree = false;
                    break;
                }
            }

            if (allAgree) {
                item->setProperty(firstVal);
            } else {
                const AppletConfigSnapshot &winner = snapshots.first();
                const QVariant chosen = effectiveFor(winner);
                item->setProperty(chosen);
                m_lastMigrationConflicts.insert(key, chosen);
                qInfo().noquote() << QStringLiteral("SharedSettings migration: conflict on %1 -> %2 (from applet %3)")
                                         .arg(key, chosen.toString(), winner.appletId);
            }
        }
        m_loader->save();
    }

    m_config->group(QStringLiteral("Migration")).writeEntry(QStringLiteral("version"), 1);
    m_config->sync();
}

QVariant SharedSettings::coerceToItemType(const QString &key, const QVariant &raw) const
{
    if (!m_loader) return raw;
    KConfigSkeletonItem *item = m_loader->findItemByName(key);
    if (!item) return raw;
    const QMetaType targetType = item->property().metaType();
    if (!targetType.isValid() || raw.metaType() == targetType) {
        return raw;
    }
    QVariant converted = raw;
    if (converted.convert(targetType)) {
        return converted;
    }
    return raw;
}

QStringList SharedSettings::keys() const
{
    QStringList result;
    if (!m_loader) return result;
    const auto items = m_loader->items();
    result.reserve(items.size());
    for (KConfigSkeletonItem *item : items) {
        result.append(item->name());
    }
    return result;
}

QVariant SharedSettings::value(const QString &key) const
{
    if (!m_propertyMap) return {};
    return m_propertyMap->value(key);
}

bool SharedSettings::setValue(const QString &key, const QVariant &rawValue, SettingsMirror *origin)
{
    if (!m_propertyMap || !m_loader) return false;
    if (m_loader->findItemByName(key) == nullptr) return false;

    const QVariant coerced = coerceToItemType(key, rawValue);
    if (m_propertyMap->value(key) == coerced) {
        return false;
    }

    m_updatingMap = true;
    m_propertyMap->insert(key, coerced);
    m_propertyMap->writeConfig();
    m_config->sync();
    m_updatingMap = false;

    Q_EMIT settingChanged(key, coerced);

    for (SettingsMirror *mirror : std::as_const(m_mirrors)) {
        if (mirror != nullptr && mirror != origin) {
            mirror->pushValue(key, coerced);
        }
    }
    return true;
}

void SharedSettings::registerMirror(SettingsMirror *mirror)
{
    if (mirror != nullptr) {
        m_mirrors.insert(mirror);
    }
}

void SharedSettings::unregisterMirror(SettingsMirror *mirror)
{
    m_mirrors.remove(mirror);
}

// ── SharedSettingsQml ─────────────────────────────────────────────────────────

SharedSettingsQml::SharedSettingsQml(QObject *parent)
    : QObject(parent)
    , m_settings(QQmlPropertyMap::create(this))
{
    SharedSettings &core = SharedSettings::instance();
    m_syncing = true;
    for (const QString &key : core.keys()) {
        m_settings->insert(key, core.value(key));
    }
    m_syncing = false;

    connect(&core, &SharedSettings::settingChanged,
            this, [this](const QString &key, const QVariant &value) {
        if (m_settings->value(key) != value) {
            m_syncing = true;
            m_settings->insert(key, value);
            m_syncing = false;
        }
        Q_EMIT settingChanged(key, value);
    });

    connect(m_settings, &QQmlPropertyMap::valueChanged,
            this, [this](const QString &key, const QVariant &value) {
        if (m_syncing) return;
        SharedSettings::instance().setValue(key, value);
    });
}

// ── SettingsMirror ────────────────────────────────────────────────────────────

SettingsMirror::SettingsMirror(QObject *parent)
    : QObject(parent)
{
    SharedSettings::instance().registerMirror(this);
}

SettingsMirror::~SettingsMirror()
{
    SharedSettings::instance().unregisterMirror(this);
}

QObject *SettingsMirror::configuration() const
{
    return m_map.data();
}

void SettingsMirror::setConfiguration(QObject *configObject)
{
    auto *nextMap = qobject_cast<QQmlPropertyMap *>(configObject);
    if (m_map.data() == nextMap) {
        return;
    }

    if (m_map != nullptr) {
        disconnect(m_map.data(), &QQmlPropertyMap::valueChanged,
                   this, &SettingsMirror::onMapValueChanged);
    }

    m_map = nextMap;

    if (m_map != nullptr) {
        syncAllFromShared();
        connect(m_map.data(), &QQmlPropertyMap::valueChanged,
                this, &SettingsMirror::onMapValueChanged);
    }

    Q_EMIT configurationChanged();
}

void SettingsMirror::syncAllFromShared()
{
    if (m_map == nullptr) return;

    SharedSettings &shared = SharedSettings::instance();
    m_applyingPush = true;
    bool anyDiff = false;
    for (const QString &key : shared.keys()) {
        const QVariant val = shared.value(key);
        if (m_map->value(key) != val) {
            m_map->insert(key, val);
            anyDiff = true;
        }
    }
    if (anyDiff) {
        if (auto *kmap = qobject_cast<KConfigPropertyMap *>(m_map.data())) {
            kmap->writeConfig();
        }
    }
    m_applyingPush = false;
}

void SettingsMirror::pushValue(const QString &key, const QVariant &value)
{
    if (m_map == nullptr || m_map->value(key) == value) {
        return;
    }

    m_applyingPush = true;
    m_map->insert(key, value);
    if (auto *kmap = qobject_cast<KConfigPropertyMap *>(m_map.data())) {
        kmap->writeConfig();
    }
    m_applyingPush = false;
}

void SettingsMirror::onMapValueChanged(const QString &key, const QVariant &value)
{
    if (m_applyingPush) {
        return;
    }
    if (SharedSettings::instance().setValue(key, value, this)) {
        ++m_outboundWriteCount;
    }
}
