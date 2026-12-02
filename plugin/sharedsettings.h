#ifndef SHAREDSETTINGS_H
#define SHAREDSETTINGS_H

#include <KConfigLoader>
#include <KConfigPropertyMap>
#include <KSharedConfig>

#include <QObject>
#include <QPointer>
#include <QQmlPropertyMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>

#include <memory>

class SettingsMirror;

/**
 * Process-wide shared configuration store (`~/.config/plasma_ai_usage_monitorrc`)
 * backed by the KConfigXT schema embedded at `:/com/github/loofi/aiusagemonitor/config/main.xml`.
 *
 * Performs a one-time migration from `plasma-org.kde.plasma.desktop-appletsrc` on first
 * start and keeps all attached widget `SettingsMirror` instances synchronized in real time.
 */
class SharedSettings : public QObject
{
    Q_OBJECT

public:
    static SharedSettings &instance();

    KConfigPropertyMap *propertyMap() const { return m_propertyMap.get(); }
    KConfigLoader *loader() const { return m_loader.get(); }

    QStringList keys() const;
    QVariant value(const QString &key) const;
    bool setValue(const QString &key, const QVariant &value, SettingsMirror *origin = nullptr);

    void registerMirror(SettingsMirror *mirror);
    void unregisterMirror(SettingsMirror *mirror);

    // Test hooks for isolated config files and migration fixtures
    void resetForTesting(const QString &configName, const QString &appletsRcPath = QString());
    QVariantMap lastMigrationConflicts() const { return m_lastMigrationConflicts; }

Q_SIGNALS:
    void settingChanged(const QString &key, const QVariant &value);

private:
    explicit SharedSettings(QObject *parent = nullptr);
    void initialize();
    void migrateFromAppletsRc(const QString &appletsRcPath);
    QVariant coerceToItemType(const QString &key, const QVariant &raw) const;

    QString m_configName;
    QString m_appletsRcPath;
    KSharedConfigPtr m_config;
    std::unique_ptr<KConfigLoader> m_loader;
    std::unique_ptr<KConfigPropertyMap> m_propertyMap;
    QSet<SettingsMirror *> m_mirrors;
    QVariantMap m_lastMigrationConflicts;
    bool m_updatingMap = false;
};

/**
 * Per-QQmlEngine wrapper exposing a reactive QQmlPropertyMap (`SharedSettings.settings`)
 * without sharing a single QObject instance across QML engines.
 */
class SharedSettingsQml : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQmlPropertyMap *settings READ settings CONSTANT)

public:
    explicit SharedSettingsQml(QObject *parent = nullptr);

    QQmlPropertyMap *settings() { return m_settings; }

Q_SIGNALS:
    void settingChanged(const QString &key, const QVariant &value);

private:
    QQmlPropertyMap *m_settings = nullptr;
    bool m_syncing = false;
};

/**
 * Bridges a widget instance's `Plasmoid.configuration` (`KConfigPropertyMap`)
 * with `SharedSettings`: seeds shared values on attach, forwards dialog Apply
 * changes (`valueChanged`) to `SharedSettings`, and receives broadcasts from
 * other panels via `insert()` + `writeConfig()` without echo loops.
 */
class SettingsMirror : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *configuration READ configuration WRITE setConfiguration NOTIFY configurationChanged)

public:
    explicit SettingsMirror(QObject *parent = nullptr);
    ~SettingsMirror() override;

    QObject *configuration() const;
    void setConfiguration(QObject *configObject);

    void pushValue(const QString &key, const QVariant &value);
    void syncAllFromShared();

    int outboundWriteCount() const { return m_outboundWriteCount; }

Q_SIGNALS:
    void configurationChanged();

private Q_SLOTS:
    void onMapValueChanged(const QString &key, const QVariant &value);

private:
    QPointer<QQmlPropertyMap> m_map;
    bool m_applyingPush = false;
    int m_outboundWriteCount = 0;
};

#endif // SHAREDSETTINGS_H
