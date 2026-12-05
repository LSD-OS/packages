/* === LSD_OS Calamares Network Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "NetworkViewStep.h"

#include "GlobalStorage.h"
#include "JobQueue.h"
#include "NetworkPage.h"
#include "ViewManager.h"
#include "network/Manager.h"
#include "utils/Logger.h"
#include "utils/Retranslator.h"

#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QProcess>
#include <QTimer>
#include <QUrl>

namespace
{
void applyDarkPalette()
{
    if ( !qApp )
    {
        return;
    }
    QPalette pal = qApp->palette();
    pal.setColor( QPalette::Window, QColor( QStringLiteral( "#18181d" ) ) );
    pal.setColor( QPalette::WindowText, QColor( QStringLiteral( "#f2f2f2" ) ) );
    pal.setColor( QPalette::Base, QColor( QStringLiteral( "#26262e" ) ) );
    pal.setColor( QPalette::AlternateBase, QColor( QStringLiteral( "#202027" ) ) );
    pal.setColor( QPalette::ToolTipBase, QColor( QStringLiteral( "#26262e" ) ) );
    pal.setColor( QPalette::ToolTipText, QColor( QStringLiteral( "#ffffff" ) ) );
    pal.setColor( QPalette::Text, QColor( QStringLiteral( "#f2f2f2" ) ) );
    pal.setColor( QPalette::PlaceholderText, QColor( QStringLiteral( "#9a9aac" ) ) );
    pal.setColor( QPalette::Button, QColor( QStringLiteral( "#26262e" ) ) );
    pal.setColor( QPalette::ButtonText, QColor( QStringLiteral( "#f2f2f2" ) ) );
    pal.setColor( QPalette::BrightText, QColor( QStringLiteral( "#ffffff" ) ) );
    pal.setColor( QPalette::Link, QColor( QStringLiteral( "#7a86e8" ) ) );
    pal.setColor( QPalette::Highlight, QColor( QStringLiteral( "#5e6ad2" ) ) );
    pal.setColor( QPalette::HighlightedText, QColor( QStringLiteral( "#ffffff" ) ) );
    pal.setColor( QPalette::Disabled, QPalette::Text, QColor( QStringLiteral( "#8c8c9e" ) ) );
    pal.setColor( QPalette::Disabled, QPalette::WindowText, QColor( QStringLiteral( "#8c8c9e" ) ) );
    pal.setColor( QPalette::Disabled, QPalette::ButtonText, QColor( QStringLiteral( "#8c8c9e" ) ) );
    qApp->setPalette( pal );
}
}  // namespace

CALAMARES_PLUGIN_FACTORY_DEFINITION( NetworkViewStepFactory, registerPlugin< NetworkViewStep >(); )

NetworkViewStep::NetworkViewStep( QObject* parent )
    : Calamares::ViewStep( parent )
    , m_widget( new NetworkPage() )
{
    applyDarkPalette();
    connect( m_widget, &NetworkPage::statusChanged, this, &NetworkViewStep::onPageStatusChanged );
    connect( Calamares::Retranslator::instance(),
             &Calamares::Retranslator::languageChanged,
             this,
             &NetworkViewStep::onLanguageChanged );
    connectGlobalStorageHooks();
}

NetworkViewStep::~NetworkViewStep()
{
    if ( m_widget && m_widget->parent() == nullptr )
    {
        m_widget->deleteLater();
    }
}

QString NetworkViewStep::prettyName() const
{
    return NetworkPage::trKey( QStringLiteral( "sidebar" ) );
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

void NetworkViewStep::connectViewManagerHooks()
{
    if ( m_viewManagerConnected )
    {
        return;
    }
    auto* vm = Calamares::ViewManager::instance();
    if ( vm )
    {
        m_lastStepIndex = vm->currentStepIndex();
        connect( vm, &Calamares::ViewManager::currentStepChanged, this, &NetworkViewStep::onCurrentStepChanged );
        m_viewManagerConnected = true;
    }
}

void NetworkViewStep::connectGlobalStorageHooks()
{
    if ( m_globalStorageConnected )
    {
        return;
    }
    auto* jq = Calamares::JobQueue::instance();
    auto* gs = jq ? jq->globalStorage() : nullptr;
    if ( gs )
    {
        // Use Qt::QueuedConnection because GlobalStorage::insert() emits changed()
        // while holding its internal non-recursive QMutex; calling gs->value()
        // synchronously inside the slot would deadlock the main thread.
        connect( gs,
                 &Calamares::GlobalStorage::changed,
                 this,
                 &NetworkViewStep::onGlobalStorageChanged,
                 Qt::QueuedConnection );
        m_globalStorageConnected = true;
    }
}

void NetworkViewStep::onActivate()
{
    connectViewManagerHooks();
    connectGlobalStorageHooks();
    if ( m_widget )
    {
        m_widget->refreshDevices();
    }
    emit nextStatusChanged( isNextEnabled() );
}

void NetworkViewStep::onLeave()
{
    connectViewManagerHooks();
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
        Calamares::Network::Manager netMgr;
        online = netMgr.checkHasInternet() || m_widget->isConnected();
    }

    cDebug() << "lsdnetwork: setting hasInternet =" << online;
    gs->insert( QStringLiteral( "hasInternet" ), online );

    if ( !online )
    {
        // Clear any previously selected netinstall package operations when offline
        gs->remove( QStringLiteral( "packageOperations" ) );
    }
}

void NetworkViewStep::onCurrentStepChanged()
{
    auto* vm = Calamares::ViewManager::instance();
    if ( !vm )
    {
        return;
    }

    const int currentIndex = vm->currentStepIndex();
    const int previousIndex = m_lastStepIndex;
    m_lastStepIndex = currentIndex;

    auto* step = vm->currentStep();
    if ( !step )
    {
        return;
    }

    if ( step->moduleInstanceKey().module() == QStringLiteral( "netinstall" ) )
    {
        auto* gs = Calamares::JobQueue::instance()->globalStorage();
        const bool hasInternet = gs ? gs->value( QStringLiteral( "hasInternet" ) ).toBool() : false;
        if ( !hasInternet )
        {
            cDebug() << "lsdnetwork: skipping netinstall step because offline mode / no internet";
            if ( previousIndex > currentIndex )
            {
                QTimer::singleShot( 0, vm, &Calamares::ViewManager::back );
            }
            else
            {
                QTimer::singleShot( 0, vm, &Calamares::ViewManager::next );
            }
        }
    }
}

void NetworkViewStep::applyLiveLocale( const QString& localeName )
{
    const QString cleaned = localeName.trimmed();
    if ( cleaned.isEmpty() || cleaned == m_lastAppliedLocale )
    {
        return;
    }

    m_lastAppliedLocale = cleaned;
    cDebug() << "lsdnetwork: applying live locale change ->" << cleaned;
    QProcess::startDetached( QStringLiteral( "/usr/bin/lsd-set-live-locale" ), { cleaned } );
}

void NetworkViewStep::applyLiveKeyboardFromGS()
{
    auto* jq = Calamares::JobQueue::instance();
    auto* gs = jq ? jq->globalStorage() : nullptr;
    if ( !gs )
    {
        return;
    }

    const QString layout = gs->value( QStringLiteral( "keyboardLayout" ) ).toString().trimmed();
    if ( layout.isEmpty() )
    {
        return;
    }

    QString model = gs->value( QStringLiteral( "keyboardModel" ) ).toString().trimmed();
    if ( model.isEmpty() )
    {
        model = QStringLiteral( "pc105" );
    }
    const QString variant = gs->value( QStringLiteral( "keyboardVariant" ) ).toString().trimmed();

    const QString key = QStringLiteral( "%1|%2|%3" ).arg( model, layout, variant );
    if ( key == m_lastAppliedKeyboard )
    {
        return;
    }

    m_lastAppliedKeyboard = key;
    cDebug() << "lsdnetwork: applying live keyboard layout ->" << key;
    QProcess::startDetached( QStringLiteral( "/usr/bin/lsd-set-live-keyboard" ), { model, layout, variant } );
}

void NetworkViewStep::applyLiveTimezoneFromGS()
{
    auto* jq = Calamares::JobQueue::instance();
    auto* gs = jq ? jq->globalStorage() : nullptr;
    if ( !gs )
    {
        return;
    }

    QString region;
    QString zone;

    const QVariantMap locMap = gs->value( QStringLiteral( "location" ) ).toMap();
    if ( !locMap.isEmpty() )
    {
        region = locMap.value( QStringLiteral( "region" ) ).toString().trimmed();
        zone = locMap.value( QStringLiteral( "zone" ) ).toString().trimmed();
    }
    if ( region.isEmpty() || zone.isEmpty() )
    {
        region = gs->value( QStringLiteral( "locationRegion" ) ).toString().trimmed();
        zone = gs->value( QStringLiteral( "locationZone" ) ).toString().trimmed();
    }

    if ( region.isEmpty() || zone.isEmpty() )
    {
        return;
    }

    const QString tz = QStringLiteral( "%1/%2" ).arg( region, zone );
    if ( tz == m_lastAppliedTimezone )
    {
        return;
    }

    m_lastAppliedTimezone = tz;
    cDebug() << "lsdnetwork: applying live timezone ->" << tz;
    QProcess::startDetached( QStringLiteral( "/usr/bin/lsd-set-live-timezone" ), { region, zone } );
}

void NetworkViewStep::onLanguageChanged()
{
    applyLiveLocale( Calamares::translatorLocaleName().name );
}

void NetworkViewStep::onGlobalStorageChanged()
{
    auto* jq = Calamares::JobQueue::instance();
    auto* gs = jq ? jq->globalStorage() : nullptr;
    if ( !gs )
    {
        return;
    }

    const QVariantMap localeConf = gs->value( QStringLiteral( "localeConf" ) ).toMap();
    if ( localeConf.contains( QStringLiteral( "LANG" ) ) )
    {
        const QString langVal = localeConf.value( QStringLiteral( "LANG" ) ).toString().trimmed();
        if ( !langVal.isEmpty() )
        {
            applyLiveLocale( langVal );
        }
    }

    applyLiveKeyboardFromGS();
    applyLiveTimezoneFromGS();
}
