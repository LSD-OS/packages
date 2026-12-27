/* === LSD_OS Calamares Packages Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "PackageRepository.h"

#include "utils/Logger.h"

#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QMetaObject>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include <QTimer>

#include <alpm.h>
#include <alpm_list.h>

#include <algorithm>
#include <cstdlib>

namespace
{

QProcessEnvironment cLocaleEnvironment()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert( QStringLiteral( "LC_ALL" ), QStringLiteral( "C" ) );
    env.insert( QStringLiteral( "LANG" ), QStringLiteral( "C" ) );
    env.remove( QStringLiteral( "LANGUAGE" ) );
    return env;
}

struct LoadedIndexes
{
    QList< RepoPackageInfo > repoPackages;
    QList< SystemPackageInfo > systemPackages;
    QStringList activeRepos;
};

bool isNonOpenrcInitPackage( alpm_pkg_t* pkg, const QString& name )
{
    for ( alpm_list_t* it = alpm_pkg_get_groups( pkg ); it != nullptr; it = alpm_list_next( it ) )
    {
        const auto* rawGroup = static_cast< const char* >( it->data );
        if ( !rawGroup )
        {
            continue;
        }
        const QLatin1String group( rawGroup );
        if ( group.startsWith( QLatin1String( "dinit-" ) )
             || group.startsWith( QLatin1String( "runit-" ) )
             || group.startsWith( QLatin1String( "s6-" ) )
             || group.startsWith( QLatin1String( "66-" ) ) )
        {
            return true;
        }
    }

    struct InitPattern
    {
        QLatin1String exact;
        QLatin1String prefix;
        QLatin1String suffix;
        QLatin1String infix;
    };

    static constexpr InitPattern kPatterns[] = {
        { QLatin1String( "dinit" ), QLatin1String( "dinit-" ), QLatin1String( "-dinit" ), QLatin1String( "-dinit-" ) },
        { QLatin1String( "runit" ), QLatin1String( "runit-" ), QLatin1String( "-runit" ), QLatin1String( "-runit-" ) },
        { QLatin1String( "s6" ), QLatin1String( "s6-" ), QLatin1String( "-s6" ), QLatin1String( "-s6-" ) },
        { QLatin1String( "66" ), QLatin1String( "66-" ), QLatin1String( "-66" ), QLatin1String( "-66-" ) },
        { QLatin1String( "suite66" ), QLatin1String( "suite66-" ), QLatin1String( "-suite66" ), QLatin1String( "-suite66-" ) },
        { QLatin1String( "systemd" ), QLatin1String( "systemd-" ), QLatin1String( "-systemd" ), QLatin1String( "-systemd-" ) },
    };

    for ( const InitPattern& pat : kPatterns )
    {
        if ( name == pat.exact || name.startsWith( pat.prefix ) || name.endsWith( pat.suffix )
             || name.contains( pat.infix ) )
        {
            return true;
        }
    }

    return false;
}

LoadedIndexes computeIndexes( const QString& dbPath,
                              const QSet< QString >& hiddenLivePackages,
                              const QSet< QString >& removableAllowlist,
                              bool includeSyncDbs )
{
    LoadedIndexes out;
    QSet< QString > installedNames;

    alpm_errno_t localErr = ALPM_ERR_OK;
    alpm_handle_t* localHandle = alpm_initialize( "/", "/var/lib/pacman", &localErr );
    if ( localHandle )
    {
        alpm_db_t* localDb = alpm_get_localdb( localHandle );
        if ( localDb )
        {
            for ( alpm_list_t* it = alpm_db_get_pkgcache( localDb ); it != nullptr; it = alpm_list_next( it ) )
            {
                auto* pkg = static_cast< alpm_pkg_t* >( it->data );
                if ( !pkg )
                {
                    continue;
                }
                const char* rawName = alpm_pkg_get_name( pkg );
                if ( !rawName )
                {
                    continue;
                }
                const QString name = QString::fromUtf8( rawName );
                installedNames.insert( name );

                if ( alpm_pkg_get_reason( pkg ) != ALPM_PKG_REASON_EXPLICIT )
                {
                    continue;
                }
                if ( hiddenLivePackages.contains( name ) )
                {
                    continue;
                }

                bool removable = false;
                if ( removableAllowlist.contains( name ) )
                {
                    alpm_list_t* reqBy = alpm_pkg_compute_requiredby( pkg );
                    removable = ( reqBy == nullptr );
                    if ( reqBy )
                    {
                        alpm_list_free_inner( reqBy, std::free );
                        alpm_list_free( reqBy );
                    }
                }

                SystemPackageInfo info;
                info.name = name;
                const char* rawVer = alpm_pkg_get_version( pkg );
                info.version = rawVer ? QString::fromUtf8( rawVer ) : QString();
                const char* rawDesc = alpm_pkg_get_desc( pkg );
                info.description = rawDesc ? QString::fromUtf8( rawDesc ) : QString();
                info.removable = removable;
                out.systemPackages.append( info );
            }
        }
        alpm_release( localHandle );
    }
    else
    {
        cWarning() << "lsdpackages: alpm_initialize(local) failed:" << alpm_strerror( localErr );
    }

    std::sort( out.systemPackages.begin(),
               out.systemPackages.end(),
               []( const SystemPackageInfo& a, const SystemPackageInfo& b ) {
                   if ( a.removable != b.removable )
                   {
                       return a.removable > b.removable;
                   }
                   return a.name.compare( b.name, Qt::CaseInsensitive ) < 0;
               } );

    if ( includeSyncDbs && !dbPath.isEmpty() )
    {
        const QStringList configuredRepos = PackageRepository::parsePacmanConfRepos();
        alpm_errno_t syncErr = ALPM_ERR_OK;
        const QByteArray dbPathBytes = dbPath.toUtf8();
        alpm_handle_t* syncHandle = alpm_initialize( "/", dbPathBytes.constData(), &syncErr );
        if ( syncHandle )
        {
            QSet< QString > seenPkgNames;
            for ( const QString& repoName : configuredRepos )
            {
                const QByteArray repoBytes = repoName.toUtf8();
                alpm_db_t* syncDb = alpm_register_syncdb( syncHandle, repoBytes.constData(), ALPM_SIG_USE_DEFAULT );
                if ( !syncDb )
                {
                    continue;
                }

                bool repoHasPackages = false;
                for ( alpm_list_t* it = alpm_db_get_pkgcache( syncDb ); it != nullptr; it = alpm_list_next( it ) )
                {
                    auto* pkg = static_cast< alpm_pkg_t* >( it->data );
                    if ( !pkg )
                    {
                        continue;
                    }
                    const char* rawName = alpm_pkg_get_name( pkg );
                    if ( !rawName )
                    {
                        continue;
                    }
                    const QString name = QString::fromUtf8( rawName );
                    if ( seenPkgNames.contains( name ) )
                    {
                        continue;
                    }
                    seenPkgNames.insert( name );
                    if ( isNonOpenrcInitPackage( pkg, name ) )
                    {
                        continue;
                    }
                    repoHasPackages = true;

                    RepoPackageInfo info;
                    info.name = name;
                    const char* rawVer = alpm_pkg_get_version( pkg );
                    info.version = rawVer ? QString::fromUtf8( rawVer ) : QString();
                    info.repo = repoName;
                    const char* rawDesc = alpm_pkg_get_desc( pkg );
                    info.description = rawDesc ? QString::fromUtf8( rawDesc ) : QString();
                    info.installed = installedNames.contains( name );
                    info.isOpenrcPackage = name.endsWith( QStringLiteral( "-openrc" ) );
                    out.repoPackages.append( info );
                }
                if ( repoHasPackages )
                {
                    out.activeRepos.append( repoName );
                }
            }

            // Detect <pkg>-openrc companions in O(1) using the complete repo package set.
            for ( RepoPackageInfo& pkg : out.repoPackages )
            {
                if ( !pkg.isOpenrcPackage )
                {
                    const QString companion = pkg.name + QStringLiteral( "-openrc" );
                    if ( seenPkgNames.contains( companion ) )
                    {
                        pkg.hasOpenrcCompanion = true;
                        pkg.openrcCompanionName = companion;
                    }
                }
            }

            alpm_release( syncHandle );
        }
        else
        {
            cWarning() << "lsdpackages: alpm_initialize(sync) failed:" << alpm_strerror( syncErr );
        }

        std::sort( out.repoPackages.begin(),
                   out.repoPackages.end(),
                   []( const RepoPackageInfo& a, const RepoPackageInfo& b ) {
                       const int cmp = a.name.compare( b.name, Qt::CaseInsensitive );
                       if ( cmp != 0 )
                       {
                           return cmp < 0;
                       }
                       return a.repo.compare( b.repo, Qt::CaseInsensitive ) < 0;
                   } );
    }

    return out;
}

}  // namespace

PackageRepository::PackageRepository( QObject* parent )
    : QObject( parent )
    , m_syncProcess( new QProcess( this ) )
    , m_syncTimeout( new QTimer( this ) )
{
    m_syncProcess->setProcessEnvironment( cLocaleEnvironment() );

    m_syncTimeout->setSingleShot( true );
    m_syncTimeout->setInterval( 120000 );
    connect( m_syncTimeout, &QTimer::timeout, this, &PackageRepository::onSyncTimeout );

    connect( m_syncProcess, &QProcess::errorOccurred, this, &PackageRepository::onSyncProcessError );
    connect( m_syncProcess,
             QOverload< int, QProcess::ExitStatus >::of( &QProcess::finished ),
             this,
             &PackageRepository::onSyncProcessFinished );
}

PackageRepository::~PackageRepository()
{
    ++m_loadGeneration;
    stopSyncProcess();
    waitForLoadThread();
    cleanupTempDb();
}

void PackageRepository::setHiddenLivePackages( const QSet< QString >& hiddenPackages )
{
    m_hiddenLivePackages = hiddenPackages;
}

void PackageRepository::setRemovableAllowlist( const QSet< QString >& allowlist )
{
    m_removableAllowlist = allowlist;
}

bool PackageRepository::isSyncing() const
{
    return m_syncing;
}

bool PackageRepository::hasSynced() const
{
    return m_hasSynced;
}

QString PackageRepository::tempDbPath() const
{
    return ( m_tempDbDir && m_tempDbDir->isValid() ) ? m_tempDbDir->path() : QString();
}

bool PackageRepository::isValidPackageName( const QString& name )
{
    static const QRegularExpression validPkgRe( QStringLiteral( "^[a-z0-9@._+-]+$" ) );
    return !name.isEmpty() && validPkgRe.match( name ).hasMatch();
}

QStringList PackageRepository::parsePacmanConfRepos( const QString& confPath )
{
    QStringList repos;
    QSet< QString > seen;

    QFile file( confPath );
    if ( !file.open( QIODevice::ReadOnly | QIODevice::Text ) )
    {
        cWarning() << "lsdpackages: could not open" << confPath;
        return repos;
    }

    QTextStream in( &file );
    while ( !in.atEnd() )
    {
        QString line = in.readLine();
        const int hashIdx = line.indexOf( QLatin1Char( '#' ) );
        if ( hashIdx >= 0 )
        {
            line.truncate( hashIdx );
        }
        line = line.trimmed();
        if ( line.size() >= 3 && line.startsWith( QLatin1Char( '[' ) ) && line.endsWith( QLatin1Char( ']' ) ) )
        {
            const QString section = line.mid( 1, line.size() - 2 ).trimmed();
            if ( section.isEmpty() || section.compare( QStringLiteral( "options" ), Qt::CaseInsensitive ) == 0 )
            {
                continue;
            }
            if ( !seen.contains( section ) )
            {
                seen.insert( section );
                repos.append( section );
            }
        }
    }

    return repos;
}

void PackageRepository::startSync()
{
    if ( m_syncing )
    {
        return;
    }

    waitForLoadThread();

    if ( !m_tempDbDir || !m_tempDbDir->isValid() )
    {
        auto tmpDir = std::make_unique< QTemporaryDir >(
            QDir::tempPath() + QStringLiteral( "/lsd-calamares-db-XXXXXX" ) );
        tmpDir->setAutoRemove( true );
        if ( !tmpDir->isValid() )
        {
            cWarning() << "lsdpackages: failed to create temporary dbpath:" << tmpDir->errorString();
            loadIndexesAsync( false, false, tr( "Could not create temporary package database directory." ) );
            return;
        }
        QFile::setPermissions(
            tmpDir->path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner );
        m_tempDbDir = std::move( tmpDir );
    }

    const QString dbPath = m_tempDbDir->path();

    m_syncing = true;
    m_timedOut = false;
    emit syncStarted();

    const QStringList args = {
        QStringLiteral( "-Sy" ),
        QStringLiteral( "--dbpath" ),
        dbPath,
        QStringLiteral( "--config" ),
        QStringLiteral( "/etc/pacman.conf" ),
    };
    cDebug() << "lsdpackages: syncing repository databases:" << args.join( QLatin1Char( ' ' ) );
    m_syncTimeout->start();
    m_syncProcess->start( QStringLiteral( "pacman" ), args );
}

void PackageRepository::loadLocalOnly()
{
    loadIndexesAsync( false );
}

void PackageRepository::onSyncTimeout()
{
    if ( m_syncProcess && m_syncProcess->state() != QProcess::NotRunning )
    {
        m_timedOut = true;
        cWarning() << "lsdpackages: pacman -Sy timed out; killing process";
        m_syncProcess->kill();
    }
}

void PackageRepository::onSyncProcessError( QProcess::ProcessError error )
{
    if ( error == QProcess::FailedToStart )
    {
        m_syncTimeout->stop();
        m_syncing = false;
        const QString errMsg = m_syncProcess->errorString();
        cWarning() << "lsdpackages: failed to start pacman:" << errMsg;
        loadIndexesAsync( false, false, tr( "Failed to start pacman: %1" ).arg( errMsg ) );
    }
}

void PackageRepository::onSyncProcessFinished( int exitCode, QProcess::ExitStatus exitStatus )
{
    m_syncTimeout->stop();

    if ( m_timedOut )
    {
        m_syncing = false;
        loadIndexesAsync( false, false, tr( "Repository synchronization timed out." ) );
        return;
    }

    if ( exitStatus != QProcess::NormalExit || exitCode != 0 )
    {
        m_syncing = false;
        const QString stderrText = QString::fromUtf8( m_syncProcess->readAllStandardError() ).trimmed();
        const QString stdoutText = QString::fromUtf8( m_syncProcess->readAllStandardOutput() ).trimmed();
        QString detail = !stderrText.isEmpty() ? stderrText : stdoutText;
        if ( detail.length() > 300 )
        {
            detail = detail.left( 300 ) + QStringLiteral( "..." );
        }
        cWarning() << "lsdpackages: pacman -Sy failed with exit code" << exitCode << detail;
        loadIndexesAsync(
            false,
            false,
            detail.isEmpty() ? tr( "Repository synchronization failed (exit code %1)." ).arg( exitCode ) : detail );
        return;
    }

    m_hasSynced = true;
    loadIndexesAsync( true, true );
}

void PackageRepository::stopSyncProcess()
{
    if ( m_syncTimeout )
    {
        m_syncTimeout->stop();
    }
    if ( m_syncProcess )
    {
        m_syncProcess->disconnect();
        if ( m_syncProcess->state() != QProcess::NotRunning )
        {
            m_syncProcess->terminate();
            if ( !m_syncProcess->waitForFinished( 1000 ) )
            {
                m_syncProcess->kill();
                m_syncProcess->waitForFinished( 1000 );
            }
        }
    }
    m_syncing = false;
}

void PackageRepository::waitForLoadThread()
{
    if ( m_loadThread )
    {
        m_loadThread->wait();
    }
}

void PackageRepository::cleanupTempDb()
{
    m_tempDbDir.reset();
}

void PackageRepository::loadIndexesAsync( bool includeSyncDbs, bool emitSyncOk, const QString& syncError )
{
    const quint64 generation = ++m_loadGeneration;
    const QString dbPath = ( includeSyncDbs && m_tempDbDir && m_tempDbDir->isValid() ) ? m_tempDbDir->path() : QString();
    const QSet< QString > hidden = m_hiddenLivePackages;
    const QSet< QString > allowlist = m_removableAllowlist;
    const bool notifySync = emitSyncOk || !syncError.isEmpty();

    QPointer< PackageRepository > self( this );
    QThread* worker = QThread::create( [ self, generation, dbPath, hidden, allowlist, includeSyncDbs, notifySync, emitSyncOk, syncError ]() {
        LoadedIndexes result = computeIndexes( dbPath, hidden, allowlist, includeSyncDbs );
        if ( !self )
        {
            return;
        }
        QMetaObject::invokeMethod(
            self,
            [ self, generation, result = std::move( result ), notifySync, emitSyncOk, syncError ]() {
                if ( !self || self->m_loadGeneration != generation )
                {
                    return;
                }
                cDebug() << "lsdpackages: loaded" << result.repoPackages.size() << "repo packages from"
                         << result.activeRepos.size() << "repositories and" << result.systemPackages.size()
                         << "explicit system packages";
                emit self->indexLoaded( result.repoPackages, result.systemPackages, result.activeRepos );
                if ( notifySync )
                {
                    self->m_syncing = false;
                    emit self->syncFinished( emitSyncOk, syncError );
                }
            },
            Qt::QueuedConnection );
    } );

    m_loadThread = worker;
    connect( worker, &QThread::finished, worker, &QObject::deleteLater );
    worker->start();
}
