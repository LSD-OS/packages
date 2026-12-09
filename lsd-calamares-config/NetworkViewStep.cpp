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
#include <QLocale>
#include <QMetaType>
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
{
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
                     &NetworkViewStep::syncAutoLoginUserToGlobalStorage );
        }
    }
}

NetworkViewStep::~NetworkViewStep()
{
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

bool hasPendingPackageInstalls( const Calamares::GlobalStorage* gs )
{
    if ( !gs || !gs->contains( QStringLiteral( "packageOperations" ) ) )
    {
        return false;
    }

    const QVariantList ops = gs->value( QStringLiteral( "packageOperations" ) ).toList();
    static const QStringList installKeys = {
        QStringLiteral( "install" ),
        QStringLiteral( "try_install" ),
        QStringLiteral( "localInstall" ),
    };

    for ( const QVariant& opVar : ops )
    {
        const QVariantMap opMap = opVar.toMap();
        for ( const QString& key : installKeys )
        {
            if ( !opMap.contains( key ) )
            {
                continue;
            }
            const QVariant val = opMap.value( key );
            if ( val.metaType().id() == QMetaType::QStringList )
            {
                if ( !val.toStringList().isEmpty() )
                {
                    return true;
                }
            }
            else if ( !val.toList().isEmpty() )
            {
                return true;
            }
        }
    }
    return false;
}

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

        if ( !isOnline || !hasPendingPackageInstalls( gs ) )
        {
            cDebug() << "lsdnetwork: skipping pacman -Syu (offline or 0 optional packages selected).";
            return Calamares::JobResult::ok();
        }

        auto* sys = Calamares::System::instance();
        if ( !sys )
        {
            return Calamares::JobResult::error(
                NetworkViewStep::tr( "Could not access target system environment." ) );
        }

        const QStringList cmd = {
            QStringLiteral( "pacman" ),
            QStringLiteral( "-Syu" ),
            QStringLiteral( "--noconfirm" ),
            QStringLiteral( "--noprogressbar" ),
        };
        cDebug() << "lsdnetwork: optional packages selected in online mode; running" << cmd.join( QLatin1Char( ' ' ) );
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
    auto* gs = Calamares::JobQueue::instance()->globalStorage();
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
