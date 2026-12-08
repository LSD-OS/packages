/* === LSD_OS Calamares Network Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "NetworkViewStep.h"

#include "GlobalStorage.h"
#include "JobQueue.h"
#include "NetworkPage.h"
#include "network/Manager.h"
#include "utils/Logger.h"
#include "utils/Retranslator.h"

#include <QCoreApplication>
#include <QLocale>
#include <QUrl>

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
        if ( auto* gs = jq->globalStorage(); gs && !gs->contains( QStringLiteral( "lsdInstallMode" ) ) )
        {
            gs->insert( QStringLiteral( "lsdInstallMode" ), QStringLiteral( "offline" ) );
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

Calamares::JobList NetworkViewStep::jobs() const
{
    return Calamares::JobList();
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

    bool online = false;
    if ( m_widget->selectedMode() != NetworkPage::Mode::Offline && m_widget->isConnected() )
    {
        switch ( m_widget->internetStatus() )
        {
        case NetworkPage::InternetStatus::Reachable:
            online = true;
            break;
        case NetworkPage::InternetStatus::Unreachable:
            online = false;
            break;
        case NetworkPage::InternetStatus::Unknown:
        case NetworkPage::InternetStatus::Checking:
        {
            Calamares::Network::Manager netMgr;
            online = netMgr.checkHasInternet();
            break;
        }
        }
    }

    cDebug() << "lsdnetwork: setting hasInternet =" << online;
    gs->insert( QStringLiteral( "hasInternet" ), online );
    gs->insert( QStringLiteral( "lsdInstallMode" ),
                online ? QStringLiteral( "online" ) : QStringLiteral( "offline" ) );

    if ( !online )
    {
        // Clear any previously selected netinstall package operations when offline
        gs->remove( QStringLiteral( "packageOperations" ) );
    }
}
