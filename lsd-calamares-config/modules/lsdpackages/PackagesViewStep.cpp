/* === LSD_OS Calamares Packages Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "PackagesViewStep.h"

#include "GlobalStorage.h"
#include "Job.h"
#include "JobQueue.h"
#include "PackageRepository.h"
#include "PackagesPage.h"
#include "utils/Logger.h"
#include "utils/Retranslator.h"
#include "utils/System.h"

#include <QCoreApplication>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QVariantList>

#include <algorithm>
#include <chrono>

#ifndef LSDPACKAGES_LANG_DIR
#define LSDPACKAGES_LANG_DIR "/usr/share/calamares/lsdpackages/lang"
#endif

CALAMARES_PLUGIN_FACTORY_DEFINITION( PackagesViewStepFactory, registerPlugin< PackagesViewStep >(); )

namespace
{

QStringList sanitizePackageList( const QStringList& raw )
{
    QSet< QString > seen;
    QStringList out;
    for ( const QString& item : raw )
    {
        const QString trimmed = item.trimmed();
        if ( PackageRepository::isValidPackageName( trimmed ) && !seen.contains( trimmed ) )
        {
            seen.insert( trimmed );
            out.append( trimmed );
        }
    }
    return out;
}

bool isValidServiceName( const QString& name )
{
    static const QRegularExpression validSvcRe( QStringLiteral( "^[A-Za-z0-9._+-]+$" ) );
    return !name.isEmpty() && validSvcRe.match( name ).hasMatch();
}

QSet< QString > extractStringSet( const QVariantMap& map, const QString& key )
{
    QSet< QString > result;
    const QVariant val = map.value( key );
    const QVariantList list = val.toList();
    for ( const QVariant& item : list )
    {
        const QString s = item.toString().trimmed();
        if ( !s.isEmpty() )
        {
            result.insert( s );
        }
    }
    return result;
}

class ApplyPackageSelectionsJob : public Calamares::Job
{
public:
    explicit ApplyPackageSelectionsJob( QObject* parent = nullptr )
        : Calamares::Job( parent )
    {
    }

    QString prettyName() const override
    {
        return PackagesViewStep::tr( "Apply package selections" );
    }

    QString prettyStatusMessage() const override
    {
        return PackagesViewStep::tr( "Applying selected package changes..." );
    }

    Calamares::JobResult exec() override
    {
        auto* jq = Calamares::JobQueue::instance();
        auto* gs = jq ? jq->globalStorage() : nullptr;
        const bool isOnline = gs
            && gs->value( QStringLiteral( "lsdInstallMode" ) ).toString() == QStringLiteral( "online" )
            && gs->value( QStringLiteral( "hasInternet" ) ).toBool();

        const QStringList removePkgs = gs
            ? sanitizePackageList( gs->value( QStringLiteral( "lsdRemovePackages" ) ).toStringList() )
            : QStringList();
        const QStringList extraPkgs = ( isOnline && gs )
            ? sanitizePackageList( gs->value( QStringLiteral( "lsdExtraPackages" ) ).toStringList() )
            : QStringList();
        const QStringList openrcPkgs = ( isOnline && gs )
            ? sanitizePackageList( gs->value( QStringLiteral( "lsdEnableOpenrcPackages" ) ).toStringList() )
            : QStringList();

        if ( removePkgs.isEmpty() && extraPkgs.isEmpty() && openrcPkgs.isEmpty() )
        {
            cDebug() << "lsdpackages: no package selections to apply.";
            return Calamares::JobResult::ok();
        }

        auto* sys = Calamares::System::instance();
        if ( !sys )
        {
            return Calamares::JobResult::error(
                PackagesViewStep::tr( "Could not access target system environment." ) );
        }

        // 1. Remove unchecked optional pre-installed packages
        if ( !removePkgs.isEmpty() )
        {
            QStringList removeCmd = {
                QStringLiteral( "pacman" ),
                QStringLiteral( "-Rns" ),
                QStringLiteral( "--noconfirm" ),
                QStringLiteral( "--" ),
            };
            removeCmd.append( removePkgs );
            cDebug() << "lsdpackages: removing packages:" << removeCmd.join( QLatin1Char( ' ' ) );
            const auto res = sys->targetEnvCommand( removeCmd );
            if ( res.getExitCode() != 0 )
            {
                cWarning() << "lsdpackages: batch pacman -Rns failed with code" << res.getExitCode()
                           << "; falling back to per-package removal";
                for ( const QString& pkg : removePkgs )
                {
                    const QStringList singleRns = {
                        QStringLiteral( "pacman" ),
                        QStringLiteral( "-Rns" ),
                        QStringLiteral( "--noconfirm" ),
                        QStringLiteral( "--" ),
                        pkg,
                    };
                    if ( sys->targetEnvCommand( singleRns ).getExitCode() != 0 )
                    {
                        const QStringList singleR = {
                            QStringLiteral( "pacman" ),
                            QStringLiteral( "-R" ),
                            QStringLiteral( "--noconfirm" ),
                            QStringLiteral( "--" ),
                            pkg,
                        };
                        const auto fallbackRes = sys->targetEnvCommand( singleR );
                        if ( fallbackRes.getExitCode() != 0 )
                        {
                            cWarning() << "lsdpackages: could not remove package" << pkg << "(exit"
                                       << fallbackRes.getExitCode() << "):" << fallbackRes.getOutput().trimmed();
                        }
                    }
                }
            }
        }

        // 2. Install user-selected extra packages (including selected <pkg>-openrc companions)
        if ( !extraPkgs.isEmpty() )
        {
            QStringList installCmd = {
                QStringLiteral( "pacman" ),
                QStringLiteral( "-S" ),
                QStringLiteral( "--needed" ),
                QStringLiteral( "--noconfirm" ),
                QStringLiteral( "--noprogressbar" ),
                QStringLiteral( "--disable-download-timeout" ),
                QStringLiteral( "--" ),
            };
            installCmd.append( extraPkgs );
            cDebug() << "lsdpackages: installing extra packages:" << installCmd.join( QLatin1Char( ' ' ) );
            const auto res = sys->targetEnvCommand( installCmd );
            if ( res.getExitCode() != 0 )
            {
                return res.explainProcess( installCmd, std::chrono::seconds( 0 ) );
            }
        }

        // 3. Enable OpenRC services from selected OpenRC packages in the default runlevel
        if ( !openrcPkgs.isEmpty() )
        {
            QSet< QString > servicesToEnable;
            const QString initdPrefix = QStringLiteral( "/etc/init.d/" );

            for ( const QString& pkg : openrcPkgs )
            {
                QString qlOutput;
                const QStringList qlCmd = {
                    QStringLiteral( "pacman" ),
                    QStringLiteral( "-Qlq" ),
                    QStringLiteral( "--" ),
                    pkg,
                };
                const int rc = sys->targetEnvOutput( qlCmd, qlOutput );
                if ( rc != 0 )
                {
                    cWarning() << "lsdpackages: pacman -Qlq failed for" << pkg << "with code" << rc;
                    continue;
                }

                const QStringList lines = qlOutput.split( QLatin1Char( '\n' ), Qt::SkipEmptyParts );
                for ( const QString& rawLine : lines )
                {
                    const QString line = rawLine.trimmed();
                    if ( line.startsWith( initdPrefix ) )
                    {
                        const QString svc = line.mid( initdPrefix.size() );
                        if ( !svc.isEmpty() && !svc.contains( QLatin1Char( '/' ) ) && isValidServiceName( svc ) )
                        {
                            servicesToEnable.insert( svc );
                        }
                    }
                }
            }

            QStringList sortedServices = servicesToEnable.values();
            std::sort( sortedServices.begin(), sortedServices.end() );

            for ( const QString& svc : sortedServices )
            {
                const QStringList rcCmd = {
                    QStringLiteral( "rc-update" ),
                    QStringLiteral( "add" ),
                    svc,
                    QStringLiteral( "default" ),
                };
                cDebug() << "lsdpackages: enabling OpenRC service:" << rcCmd.join( QLatin1Char( ' ' ) );
                const auto rcRes = sys->targetEnvCommand( rcCmd );
                if ( rcRes.getExitCode() != 0 )
                {
                    cWarning() << "lsdpackages: rc-update add failed for" << svc << "with code"
                               << rcRes.getExitCode() << rcRes.getOutput().trimmed();
                }
            }
        }

        return Calamares::JobResult::ok();
    }
};

}  // namespace

PackagesViewStep::PackagesViewStep( QObject* parent )
    : Calamares::ViewStep( parent )
{
    loadModuleTranslator();
    connect( Calamares::Retranslator::instance(),
             &Calamares::Retranslator::languageChanged,
             this,
             &PackagesViewStep::onLanguageChanged );

    m_widget = new PackagesPage();
    clearGlobalStorageSelections();
}

PackagesViewStep::~PackagesViewStep()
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

void PackagesViewStep::loadModuleTranslator()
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

    const QString langDir = QStringLiteral( LSDPACKAGES_LANG_DIR );
    if ( m_translator.load( QStringLiteral( "lsdpackages_" ) + localeName, langDir )
         || m_translator.load( QLocale( localeName ), QStringLiteral( "lsdpackages" ), QStringLiteral( "_" ), langDir ) )
    {
        qApp->installTranslator( &m_translator );
        m_translatorInstalled = true;
    }
}

void PackagesViewStep::onLanguageChanged()
{
    loadModuleTranslator();
}

bool PackagesViewStep::isOnlineMode() const
{
    auto* jq = Calamares::JobQueue::instance();
    auto* gs = jq ? jq->globalStorage() : nullptr;
    return gs
        && gs->value( QStringLiteral( "lsdInstallMode" ) ).toString() == QStringLiteral( "online" )
        && gs->value( QStringLiteral( "hasInternet" ) ).toBool();
}

void PackagesViewStep::clearGlobalStorageSelections()
{
    auto* jq = Calamares::JobQueue::instance();
    auto* gs = jq ? jq->globalStorage() : nullptr;
    if ( !gs )
    {
        return;
    }
    gs->insert( QStringLiteral( "lsdRemovePackages" ), QStringList() );
    gs->insert( QStringLiteral( "lsdExtraPackages" ), QStringList() );
    gs->insert( QStringLiteral( "lsdEnableOpenrcPackages" ), QStringList() );
}

void PackagesViewStep::writeSelectionsToGlobalStorage()
{
    auto* jq = Calamares::JobQueue::instance();
    auto* gs = jq ? jq->globalStorage() : nullptr;
    if ( !gs || !m_widget )
    {
        return;
    }

    gs->insert( QStringLiteral( "lsdRemovePackages" ), m_widget->removePackages() );
    if ( isOnlineMode() )
    {
        gs->insert( QStringLiteral( "lsdExtraPackages" ), m_widget->extraPackages() );
        gs->insert( QStringLiteral( "lsdEnableOpenrcPackages" ), m_widget->enableOpenrcPackages() );
    }
    else
    {
        gs->insert( QStringLiteral( "lsdExtraPackages" ), QStringList() );
        gs->insert( QStringLiteral( "lsdEnableOpenrcPackages" ), QStringList() );
    }
}

QString PackagesViewStep::prettyName() const
{
    return tr( "Packages" );
}

QString PackagesViewStep::prettyStatus() const
{
    return m_widget ? m_widget->summaryText() : QString();
}

QWidget* PackagesViewStep::widget()
{
    return m_widget;
}

bool PackagesViewStep::isNextEnabled() const
{
    return true;
}

bool PackagesViewStep::isBackEnabled() const
{
    return true;
}

bool PackagesViewStep::isAtBeginning() const
{
    return true;
}

bool PackagesViewStep::isAtEnd() const
{
    return true;
}

void PackagesViewStep::onActivate()
{
    if ( m_widget )
    {
        m_widget->setOnlineMode( isOnlineMode() );
    }
    emit nextStatusChanged( true );
}

void PackagesViewStep::onLeave()
{
    writeSelectionsToGlobalStorage();
}

Calamares::JobList PackagesViewStep::jobs() const
{
    Calamares::JobList list;
    list.append( Calamares::job_ptr( new ApplyPackageSelectionsJob() ) );
    return list;
}

void PackagesViewStep::setConfigurationMap( const QVariantMap& configurationMap )
{
    if ( !m_widget )
    {
        return;
    }
    if ( configurationMap.contains( QStringLiteral( "hiddenLivePackages" ) ) )
    {
        m_widget->setHiddenLivePackages( extractStringSet( configurationMap, QStringLiteral( "hiddenLivePackages" ) ) );
    }
    if ( configurationMap.contains( QStringLiteral( "removableSystemPackages" ) ) )
    {
        m_widget->setRemovableAllowlist(
            extractStringSet( configurationMap, QStringLiteral( "removableSystemPackages" ) ) );
    }
}
