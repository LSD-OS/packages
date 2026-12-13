/* === LSD_OS Calamares Network Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef LSD_NETWORK_VIEWSTEP_H
#define LSD_NETWORK_VIEWSTEP_H

#include "DllMacro.h"
#include "utils/PluginFactory.h"
#include "viewpages/ViewStep.h"

#include <QList>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTranslator>
#include <QVariantMap>

class NetworkPage;

class PLUGINDLLEXPORT NetworkViewStep : public Calamares::ViewStep
{
    Q_OBJECT

public:
    explicit NetworkViewStep( QObject* parent = nullptr );
    ~NetworkViewStep() override;

    QString prettyName() const override;
    QString prettyStatus() const override;
    QWidget* widget() override;

    bool isNextEnabled() const override;
    bool isBackEnabled() const override;
    bool isAtBeginning() const override;
    bool isAtEnd() const override;

    void onActivate() override;
    void onLeave() override;

    Calamares::JobList jobs() const override;

    void setConfigurationMap( const QVariantMap& configurationMap ) override;

private slots:
    void onPageStatusChanged();
    void onLanguageChanged();
    void onViewStepChanged();
    void onGlobalStorageChanged();
    void onLiveEnvProcessFinished( int exitCode, QProcess::ExitStatus exitStatus );
    void onLiveEnvProcessError( QProcess::ProcessError error );

private:
    void loadModuleTranslator();
    void ensureViewManagerConnected();
    void syncAutoLoginUserToGlobalStorage();
    void syncLiveLocale( const QString& rawLocale );
    void syncLiveEnvironmentFromGlobalStorage();
    void enqueueLiveEnvCommand( const QStringList& args );
    void startNextLiveEnvCommand();
    void syncNetInstallAvailability( bool online );
    void applyNetworkStateToGlobalStorage();

    QPointer< NetworkPage > m_widget;
    QProcess* m_liveEnvProcess = nullptr;
    QList< QStringList > m_liveEnvQueue;
    QString m_lastLiveLocale;
    QString m_lastLiveKeyboard;
    QString m_lastLiveTimezone;
    QTranslator m_translator;
    QString m_loadedLocale;
    bool m_translatorInstalled = false;
    bool m_viewManagerConnected = false;
    bool m_syncingAutoLogin = false;
    int m_lastStepIndex = -1;
};

CALAMARES_PLUGIN_FACTORY_DECLARATION( NetworkViewStepFactory )

#endif  // LSD_NETWORK_VIEWSTEP_H
