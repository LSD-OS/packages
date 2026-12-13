/* === LSD_OS Calamares Network Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "NetworkViewStep.h"

#include "GlobalStorage.h"
#include "Job.h"
#include "JobQueue.h"
#include "NetworkPage.h"
#include "ViewManager.h"
#include "network/Manager.h"
#include "utils/Logger.h"
#include "utils/Retranslator.h"
#include "utils/System.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLocale>
#include <QMetaType>
#include <QRegularExpression>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <chrono>

#ifndef LSDNETWORK_LANG_DIR
#define LSDNETWORK_LANG_DIR "/usr/share/calamares/lsdnetwork/lang"
#endif

CALAMARES_PLUGIN_FACTORY_DEFINITION( NetworkViewStepFactory, registerPlugin< NetworkViewStep >(); )

NetworkViewStep::NetworkViewStep( QObject* parent )
    : Calamares::ViewStep( parent )
    , m_liveEnvProcess( new QProcess( this ) )
{
    connect( m_liveEnvProcess,
             &QProcess::errorOccurred,
             this,
             &NetworkViewStep::onLiveEnvProcessError );
    connect( m_liveEnvProcess,
             QOverload< int, QProcess::ExitStatus >::of( &QProcess::finished ),
             this,
             &NetworkViewStep::onLiveEnvProcessFinished );

    // Load module translations before creating NetworkPage so initial
    // retranslate() and subsequent languageChanged() updates use the new locale.
    loadModuleTranslator();
    connect( Calamares::Retranslator::instance(),
             &Calamares::Retranslator::languageChanged,
             this,
             &NetworkViewStep::onLanguageChanged );

    m_widget = new NetworkPage();
    connect( m_widget, &NetworkPage::statusChanged, this, &NetworkViewStep::onPageStatusChanged );

    if ( auto* jq = Calamares::JobQueue::instance() )
    {
        if ( auto* gs = jq->globalStorage() )
        {
            if ( !gs->contains( QStringLiteral( "lsdInstallMode" ) ) )
            {
                gs->insert( QStringLiteral( "lsdInstallMode" ), QStringLiteral( "offline" ) );
            }
            if ( !gs->contains( QStringLiteral( "lsdAutoLoginUser" ) ) )
            {
                gs->insert( QStringLiteral( "lsdAutoLoginUser" ), QString() );
            }
            connect( gs,
                     &Calamares::GlobalStorage::changed,
                     this,
                     &NetworkViewStep::onGlobalStorageChanged );
        }
    }
}

NetworkViewStep::~NetworkViewStep()
{
    m_liveEnvQueue.clear();
    if ( m_liveEnvProcess )
    {
        m_liveEnvProcess->disconnect();
        if ( m_liveEnvProcess->state() != QProcess::NotRunning )
        {
            m_liveEnvProcess->terminate();
            if ( !m_liveEnvProcess->waitForFinished( 500 ) )
            {
                m_liveEnvProcess->kill();
                m_liveEnvProcess->waitForFinished( 500 );
            }
        }
    }
    if ( m_translatorInstalled && qApp )
    {
        qApp->removeTranslator( &m_translator );
        m_translatorInstalled = false;
    }
    if ( m_widget && m_widget->parent() == nullptr )
    {
        m_widget->deleteLater();
    }
}

void NetworkViewStep::loadModuleTranslator()
{
    if ( !qApp )
    {
        return;
    }

    const QString localeName = Calamares::translatorLocaleName().name.trimmed();
    if ( localeName == m_loadedLocale )
    {
        return;
    }
    m_loadedLocale = localeName;

    if ( m_translatorInstalled )
    {
        qApp->removeTranslator( &m_translator );
        m_translatorInstalled = false;
    }

    if ( localeName.isEmpty() )
    {
        return;
    }

    const QString langDir = QStringLiteral( LSDNETWORK_LANG_DIR );
    if ( m_translator.load( QStringLiteral( "lsdnetwork_" ) + localeName, langDir )
         || m_translator.load( QLocale( localeName ), QStringLiteral( "lsdnetwork" ), QStringLiteral( "_" ), langDir ) )
    {
        qApp->installTranslator( &m_translator );
        m_translatorInstalled = true;
    }
}

void NetworkViewStep::onLanguageChanged()
{
    loadModuleTranslator();
    syncLiveLocale( Calamares::translatorLocaleName().name );
}

QString NetworkViewStep::prettyName() const
{
    return tr( "Internet" );
}

QString NetworkViewStep::prettyStatus() const
{
    return m_widget ? m_widget->summaryText() : QString();
}

QWidget* NetworkViewStep::widget()
{
    return m_widget;
}

bool NetworkViewStep::isNextEnabled() const
{
    return m_widget ? m_widget->canProceed() : true;
}

bool NetworkViewStep::isBackEnabled() const
{
    return true;
}

bool NetworkViewStep::isAtBeginning() const
{
    return true;
}

bool NetworkViewStep::isAtEnd() const
{
    return true;
}

void NetworkViewStep::onActivate()
{
    ensureViewManagerConnected();
    if ( m_widget )
    {
        m_widget->refreshDevices();
    }
    emit nextStatusChanged( isNextEnabled() );
}

void NetworkViewStep::onLeave()
{
    ensureViewManagerConnected();
    applyNetworkStateToGlobalStorage();
}

void NetworkViewStep::ensureViewManagerConnected()
{
    if ( m_viewManagerConnected )
    {
        return;
    }
    if ( auto* vm = Calamares::ViewManager::instance() )
    {
        m_viewManagerConnected = true;
        m_lastStepIndex = vm->currentStepIndex();
        connect( vm,
                 &Calamares::ViewManager::currentStepChanged,
                 this,
                 &NetworkViewStep::onViewStepChanged );
    }
}

void NetworkViewStep::onGlobalStorageChanged()
{
    syncAutoLoginUserToGlobalStorage();
    syncLiveEnvironmentFromGlobalStorage();
}

void NetworkViewStep::syncLiveLocale( const QString& rawLocale )
{
    QString base = rawLocale.trimmed();
    const int dotIdx = base.indexOf( QLatin1Char( '.' ) );
    if ( dotIdx >= 0 )
    {
        base.truncate( dotIdx );
    }
    const int atIdx = base.indexOf( QLatin1Char( '@' ) );
    if ( atIdx >= 0 )
    {
        base.truncate( atIdx );
    }
    base.replace( QLatin1Char( '-' ), QLatin1Char( '_' ) );

    static const QRegularExpression validLocaleRe( QStringLiteral( "^[A-Za-z0-9_]+$" ) );
    if ( base.isEmpty() || !validLocaleRe.match( base ).hasMatch() || base == m_lastLiveLocale )
    {
        return;
    }
    m_lastLiveLocale = base;
    enqueueLiveEnvCommand( { QStringLiteral( "locale" ), base } );
}

void NetworkViewStep::syncLiveEnvironmentFromGlobalStorage()
{
    auto* jq = Calamares::JobQueue::instance();
    auto* gs = jq ? jq->globalStorage() : nullptr;
    if ( !gs )
    {
        return;
    }

    // 1. Live locale (deduplicated with Retranslator::languageChanged via normalized base locale)
    if ( gs->contains( QStringLiteral( "localeConf" ) ) )
    {
        const QVariantMap localeConf = gs->value( QStringLiteral( "localeConf" ) ).toMap();
        const QString lang = localeConf.value( QStringLiteral( "LANG" ) ).toString().trimmed();
        if ( !lang.isEmpty() )
        {
            syncLiveLocale( lang );
        }
    }

    // 2. Live keyboard layout
    const QString kbdLayout = gs->value( QStringLiteral( "keyboardLayout" ) ).toString().trimmed();
    if ( !kbdLayout.isEmpty() )
    {
        QString kbdModel = gs->value( QStringLiteral( "keyboardModel" ) ).toString().trimmed();
        if ( kbdModel.isEmpty() )
        {
            kbdModel = QStringLiteral( "pc105" );
        }
        const QString kbdVariant = gs->value( QStringLiteral( "keyboardVariant" ) ).toString().trimmed();
        const QString key = kbdModel + QLatin1Char( '|' ) + kbdLayout + QLatin1Char( '|' ) + kbdVariant;
        if ( key != m_lastLiveKeyboard )
        {
            m_lastLiveKeyboard = key;
            enqueueLiveEnvCommand( { QStringLiteral( "keyboard" ), kbdModel, kbdLayout, kbdVariant } );
        }
    }

    // 3. Live timezone
    const QString region = gs->value( QStringLiteral( "locationRegion" ) ).toString().trimmed();
    const QString zone = gs->value( QStringLiteral( "locationZone" ) ).toString().trimmed();
    if ( !region.isEmpty() && !zone.isEmpty() )
    {
        const QString tzKey = region + QLatin1Char( '/' ) + zone;
        if ( tzKey != m_lastLiveTimezone )
        {
            m_lastLiveTimezone = tzKey;
            enqueueLiveEnvCommand( { QStringLiteral( "timezone" ), region, zone } );
        }
    }
}

void NetworkViewStep::enqueueLiveEnvCommand( const QStringList& args )
{
    if ( args.isEmpty() || !m_liveEnvProcess )
    {
        return;
    }

    static const QString helperPath = QStringLiteral( "/usr/bin/lsd-live-env" );
    const QFileInfo fi( helperPath );
    if ( !fi.exists() || !fi.isExecutable() )
    {
        return;
    }

    // Coalesce queued commands of the same subcommand (locale/keyboard/timezone)
    // so rapid user clicks only apply the latest selection.
    const QString& subcmd = args.first();
    for ( QStringList& queued : m_liveEnvQueue )
    {
        if ( !queued.isEmpty() && queued.first() == subcmd )
        {
            queued = args;
            startNextLiveEnvCommand();
            return;
        }
    }

    m_liveEnvQueue.append( args );
    startNextLiveEnvCommand();
}

void NetworkViewStep::startNextLiveEnvCommand()
{
    if ( !m_liveEnvProcess || m_liveEnvProcess->state() != QProcess::NotRunning || m_liveEnvQueue.isEmpty() )
    {
        return;
    }

    const QStringList args = m_liveEnvQueue.takeFirst();
    m_liveEnvProcess->start( QStringLiteral( "/usr/bin/lsd-live-env" ), args );
}

void NetworkViewStep::onLiveEnvProcessError( QProcess::ProcessError error )
{
    if ( error == QProcess::FailedToStart )
    {
        cWarning() << "lsdnetwork: failed to start /usr/bin/lsd-live-env:" << m_liveEnvProcess->errorString();
        startNextLiveEnvCommand();
    }
}

void NetworkViewStep::onLiveEnvProcessFinished( int exitCode, QProcess::ExitStatus exitStatus )
{
    if ( exitStatus != QProcess::NormalExit || exitCode != 0 )
    {
        cWarning() << "lsdnetwork: /usr/bin/lsd-live-env exited with code" << exitCode
                   << QString::fromUtf8( m_liveEnvProcess->readAllStandardError() ).trimmed();
    }
    startNextLiveEnvCommand();
}

void NetworkViewStep::syncAutoLoginUserToGlobalStorage()
{
    if ( m_syncingAutoLogin )
    {
        return;
    }
    auto* jq = Calamares::JobQueue::instance();
    if ( !jq )
    {
        return;
    }
    auto* gs = jq->globalStorage();
    if ( !gs )
    {
        return;
    }

    const QString desired = gs->value( QStringLiteral( "autoLoginUser" ) ).toString().trimmed();
    if ( gs->contains( QStringLiteral( "lsdAutoLoginUser" ) )
         && gs->value( QStringLiteral( "lsdAutoLoginUser" ) ).toString() == desired )
    {
        return;
    }

    m_syncingAutoLogin = true;
    gs->insert( QStringLiteral( "lsdAutoLoginUser" ), desired );
    m_syncingAutoLogin = false;
}

void NetworkViewStep::syncNetInstallAvailability( bool online )
{
    auto* vm = Calamares::ViewManager::instance();
    if ( !vm )
    {
        return;
    }
    for ( auto* step : vm->viewSteps() )
    {
        if ( step && step->moduleInstanceKey().module() == QStringLiteral( "netinstall" ) )
        {
            if ( QWidget* w = step->widget() )
            {
                w->setEnabled( online );
            }
        }
    }
}

void NetworkViewStep::onViewStepChanged()
{
    syncAutoLoginUserToGlobalStorage();
    syncLiveEnvironmentFromGlobalStorage();

    auto* vm = Calamares::ViewManager::instance();
    if ( !vm )
    {
        return;
    }

    const int curIdx = vm->currentStepIndex();
    const int prevIdx = m_lastStepIndex;
    m_lastStepIndex = curIdx;

    auto* jq = Calamares::JobQueue::instance();
    auto* gs = jq ? jq->globalStorage() : nullptr;
    const bool isOnline = gs
        && gs->value( QStringLiteral( "lsdInstallMode" ) ).toString() == QStringLiteral( "online" )
        && gs->value( QStringLiteral( "hasInternet" ) ).toBool();

    if ( !isOnline && gs )
    {
        // Always ensure no netinstall packageOperations survive in Offline mode
        // (including if netinstall::onLeave() runs while auto-skipping the step).
        gs->remove( QStringLiteral( "packageOperations" ) );
    }

    auto* curStep = vm->currentStep();
    if ( curStep && curStep->moduleInstanceKey().module() == QStringLiteral( "netinstall" ) )
    {
        if ( !isOnline )
        {
            if ( QWidget* w = curStep->widget() )
            {
                w->setEnabled( false );
            }
            const bool goingBack = ( prevIdx > curIdx );
            cDebug() << "lsdnetwork: offline mode active — skipping netinstall step (goingBack =" << goingBack << ")";
            QTimer::singleShot( 0, vm, [vm, goingBack]() {
                auto* active = vm->currentStep();
                if ( !active || active->moduleInstanceKey().module() != QStringLiteral( "netinstall" ) )
                {
                    return;
                }
                if ( goingBack && vm->backEnabled() )
                {
                    vm->back();
                }
                else if ( vm->nextEnabled() )
                {
                    vm->next();
                }
            } );
        }
        else
        {
            if ( QWidget* w = curStep->widget() )
            {
                w->setEnabled( true );
            }
        }
    }
}

namespace
{

class ConditionalSystemUpdateJob : public Calamares::Job
{
public:
    explicit ConditionalSystemUpdateJob( QObject* parent = nullptr )
        : Calamares::Job( parent )
    {
    }

    QString prettyName() const override
    {
        return NetworkViewStep::tr( "Update system packages" );
    }

    QString prettyStatusMessage() const override
    {
        return NetworkViewStep::tr( "Updating system packages before installing selected applications..." );
    }

    Calamares::JobResult exec() override
    {
        auto* jq = Calamares::JobQueue::instance();
        auto* gs = jq ? jq->globalStorage() : nullptr;
        const bool isOnline = gs
            && gs->value( QStringLiteral( "lsdInstallMode" ) ).toString() == QStringLiteral( "online" )
            && gs->value( QStringLiteral( "hasInternet" ) ).toBool();

        if ( !isOnline )
        {
            cDebug() << "lsdnetwork: offline mode active; skipping pacman sync/update.";
            return Calamares::JobResult::ok();
        }

        auto* sys = Calamares::System::instance();
        if ( !sys )
        {
            return Calamares::JobResult::error(
                NetworkViewStep::tr( "Could not access target system environment." ) );
        }

        // Always run a full system update (-Syu) in online mode before packages/chwd:
        // running -Sy without -u before chwd --autoconfigure would cause a partial upgrade
        // (e.g., kernel-headers version mismatch breaking NVIDIA DKMS or library ABI skew).
        const QStringList cmd = {
            QStringLiteral( "pacman" ),
            QStringLiteral( "-Syu" ),
            QStringLiteral( "--noconfirm" ),
            QStringLiteral( "--noprogressbar" ),
        };
        cDebug() << "lsdnetwork: online mode active; running" << cmd.join( QLatin1Char( ' ' ) );
        const auto result = sys->targetEnvCommand( cmd );
        if ( result.getExitCode() != 0 )
        {
            return result.explainProcess( cmd, std::chrono::seconds( 0 ) );
        }
        return Calamares::JobResult::ok();
    }
};

}  // namespace

Calamares::JobList NetworkViewStep::jobs() const
{
    Calamares::JobList list;
    list.append( Calamares::job_ptr( new ConditionalSystemUpdateJob() ) );
    return list;
}

void NetworkViewStep::setConfigurationMap( const QVariantMap& configurationMap )
{
    if ( configurationMap.contains( QStringLiteral( "internetCheckUrl" ) ) )
    {
        const QString urlStr = configurationMap.value( QStringLiteral( "internetCheckUrl" ) ).toString();
        if ( !urlStr.isEmpty() )
        {
            Calamares::Network::Manager::setCheckHasInternetUrl( QUrl( urlStr ) );
        }
    }
    if ( m_widget )
    {
        m_widget->refreshDevices();
    }
}

void NetworkViewStep::onPageStatusChanged()
{
    emit nextStatusChanged( isNextEnabled() );
}

void NetworkViewStep::applyNetworkStateToGlobalStorage()
{
    auto* jq = Calamares::JobQueue::instance();
    auto* gs = jq ? jq->globalStorage() : nullptr;
    if ( !gs || !m_widget )
    {
        return;
    }

    const bool online = ( m_widget->selectedMode() != NetworkPage::Mode::Offline
                          && m_widget->isConnected()
                          && m_widget->internetStatus() == NetworkPage::InternetStatus::Reachable );

    cDebug() << "lsdnetwork: setting hasInternet =" << online;
    gs->insert( QStringLiteral( "hasInternet" ), online );
    gs->insert( QStringLiteral( "lsdInstallMode" ),
                online ? QStringLiteral( "online" ) : QStringLiteral( "offline" ) );

    syncNetInstallAvailability( online );

    if ( !online )
    {
        // Clear any previously selected netinstall package operations when offline
        gs->remove( QStringLiteral( "packageOperations" ) );
    }
}
