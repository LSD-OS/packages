/* === LSD_OS Calamares Packages Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef LSD_PACKAGE_REPOSITORY_H
#define LSD_PACKAGE_REPOSITORY_H

#include <QList>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QString>
#include <QStringList>

#include <memory>

class QTemporaryDir;
class QThread;
class QTimer;

struct RepoPackageInfo
{
    QString name;
    QString version;
    QString repo;
    QString description;
    bool installed = false;
    bool hasOpenrcCompanion = false;
    QString openrcCompanionName;
    bool isOpenrcPackage = false;
};

struct SystemPackageInfo
{
    QString name;
    QString version;
    QString description;
    bool removable = false;
};

class PackageRepository : public QObject
{
    Q_OBJECT

public:
    explicit PackageRepository( QObject* parent = nullptr );
    ~PackageRepository() override;

    void setHiddenLivePackages( const QSet< QString >& hiddenPackages );
    void setRemovableAllowlist( const QSet< QString >& allowlist );

    void startSync();
    void loadLocalOnly();

    bool isSyncing() const;
    bool hasSynced() const;
    QString tempDbPath() const;

    static QStringList parsePacmanConfRepos( const QString& confPath = QStringLiteral( "/etc/pacman.conf" ) );
    static bool isValidPackageName( const QString& name );

signals:
    void syncStarted();
    void syncFinished( bool ok, const QString& errorMessage );
    void indexLoaded( const QList< RepoPackageInfo >& repoPackages,
                      const QList< SystemPackageInfo >& systemPackages,
                      const QStringList& repositories );

private slots:
    void onSyncProcessFinished( int exitCode, QProcess::ExitStatus exitStatus );
    void onSyncProcessError( QProcess::ProcessError error );
    void onSyncTimeout();

private:
    void stopSyncProcess();
    void waitForLoadThread();
    void cleanupTempDb();
    void loadIndexesAsync( bool includeSyncDbs, bool emitSyncOk = false, const QString& syncError = QString() );

    QProcess* m_syncProcess = nullptr;
    QTimer* m_syncTimeout = nullptr;
    QPointer< QThread > m_loadThread;
    std::unique_ptr< QTemporaryDir > m_tempDbDir;
    QSet< QString > m_hiddenLivePackages;
    QSet< QString > m_removableAllowlist;
    quint64 m_loadGeneration = 0;
    bool m_syncing = false;
    bool m_hasSynced = false;
    bool m_timedOut = false;
};

#endif  // LSD_PACKAGE_REPOSITORY_H
