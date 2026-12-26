/* === LSD_OS Calamares Network Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "NetworkViewStep.h"

#include "GlobalStorage.h"
#include "Job.h"
#include "JobQueue.h"
#include "NetworkPage.h"
#include "network/Manager.h"
#include "utils/Logger.h"
#include "utils/Retranslator.h"
#include "utils/System.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

#include <chrono>
#include <csignal>
#include <unistd.h>

#ifndef LSDNETWORK_LANG_DIR
#define LSDNETWORK_LANG_DIR "/usr/share/calamares/lsdnetwork/lang"
#endif

CALAMARES_PLUGIN_FACTORY_DEFINITION( NetworkViewStepFactory, registerPlugin< NetworkViewStep >(); )

NetworkViewStep::NetworkViewStep( QObject* parent )
    : Calamares::ViewStep( parent )
    , m_liveEnvProcess( new QProcess( this ) )
    , m_liveEnvTimeout( new QTimer( this ) )
{
    m_liveEnvProcess->setChildProcessModifier( []() { ::setpgid( 0, 0 ); } );
    m_liveEnvTimeout->setSingleShot( true );
    m_liveEnvTimeout->setInterval( 10000 );
    connect( m_liveEnvTimeout, &QTimer::timeout, this, &NetworkViewStep::onLiveEnvTimeout );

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
            // Use Qt::QueuedConnection: Calamares::GlobalStorage::insert() emits
            // changed() while still holding its non-recursive QMutex, so a direct
            // connection calling gs->value()/gs->insert() self-deadlocks the GUI thread.
            connect( gs,
                     &Calamares::GlobalStorage::changed,
                     this,
                     &NetworkViewStep::onGlobalStorageChanged,
                     Qt::QueuedConnection );
        }
    }
}

NetworkViewStep::~NetworkViewStep()
{
    m_liveEnvQueue.clear();
    if ( m_liveEnvTimeout )
    {
        m_liveEnvTimeout->stop();
    }
    if ( m_liveEnvProcess )
    {
        m_liveEnvProcess->disconnect();
        if ( m_liveEnvProcess->state() != QProcess::NotRunning )
        {
            const qint64 pid = m_liveEnvProcess->processId();
            if ( pid > 0 )
            {
                ::kill( -static_cast< pid_t >( pid ), SIGTERM );
            }
            m_liveEnvProcess->terminate();
            if ( !m_liveEnvProcess->waitForFinished( 500 ) )
            {
                if ( pid > 0 )
                {
                    ::kill( -static_cast< pid_t >( pid ), SIGKILL );
                }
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
    if ( m_widget )
    {
        m_widget->refreshDevices();
    }
    emit nextStatusChanged( isNextEnabled() );
}

void NetworkViewStep::onLeave()
{
    applyNetworkStateToGlobalStorage();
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
    m_liveEnvTimeout->setInterval( ( !args.isEmpty() && args.first() == QStringLiteral( "locale" ) ) ? 30000 : 10000 );
    m_liveEnvTimeout->start();
    m_liveEnvProcess->start( QStringLiteral( "/usr/bin/lsd-live-env" ), args );
}

void NetworkViewStep::onLiveEnvTimeout()
{
    if ( m_liveEnvProcess && m_liveEnvProcess->state() != QProcess::NotRunning )
    {
        cWarning() << "lsdnetwork: /usr/bin/lsd-live-env timed out; terminating process group";
        const qint64 pid = m_liveEnvProcess->processId();
        if ( pid > 0 )
        {
            ::kill( -static_cast< pid_t >( pid ), SIGKILL );
        }
        m_liveEnvProcess->kill();
    }
}

void NetworkViewStep::onLiveEnvProcessError( QProcess::ProcessError error )
{
    if ( error == QProcess::FailedToStart )
    {
        m_liveEnvTimeout->stop();
        cWarning() << "lsdnetwork: failed to start /usr/bin/lsd-live-env:" << m_liveEnvProcess->errorString();
        startNextLiveEnvCommand();
    }
}

void NetworkViewStep::onLiveEnvProcessFinished( int exitCode, QProcess::ExitStatus exitStatus )
{
    m_liveEnvTimeout->stop();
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
        return NetworkViewStep::tr( "Updating system packages..." );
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

        // Refresh keyrings first on older rolling ISOs (immediately followed by full -Syu),
        // then run a full system update skipping installer-only packages that finalize removes.
        const QStringList keyringCmd = {
            QStringLiteral( "pacman" ),
            QStringLiteral( "-Sy" ),
            QStringLiteral( "--noconfirm" ),
            QStringLiteral( "--noprogressbar" ),
            QStringLiteral( "--disable-download-timeout" ),
            QStringLiteral( "--needed" ),
            QStringLiteral( "archlinux-keyring" ),
            QStringLiteral( "artix-keyring" ),
            QStringLiteral( "chaotic-keyring" ),
            QStringLiteral( "lsd-keyring" ),
        };
        cDebug() << "lsdnetwork: refreshing keyrings:" << keyringCmd.join( QLatin1Char( ' ' ) );
        const auto keyringRes = sys->targetEnvCommand( keyringCmd );
        if ( keyringRes.getExitCode() != 0 )
        {
            cWarning() << "lsdnetwork: keyring refresh exited with code" << keyringRes.getExitCode()
                       << "(continuing with full upgrade)";
        }

        const QStringList cmd = {
            QStringLiteral( "pacman" ),
            keyringRes.getExitCode() == 0 ? QStringLiteral( "-Su" ) : QStringLiteral( "-Syu" ),
            QStringLiteral( "--noconfirm" ),
            QStringLiteral( "--noprogressbar" ),
            QStringLiteral( "--disable-download-timeout" ),
            QStringLiteral( "--ignore" ),
            QStringLiteral( "lsd-calamares-config" ),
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
}
