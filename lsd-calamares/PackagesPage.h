/* === LSD_OS Calamares Packages Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef LSD_PACKAGES_PAGE_H
#define LSD_PACKAGES_PAGE_H

#include "PackageRepository.h"

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QWidget>

class PackageFilterProxyModel;
class PackageTableModel;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QScrollArea;
class QSplitter;
class QTableView;
class QTimer;
class QVBoxLayout;

class PackagesPage : public QWidget
{
    Q_OBJECT

public:
    explicit PackagesPage( QWidget* parent = nullptr );
    ~PackagesPage() override;

    void setHiddenLivePackages( const QSet< QString >& hiddenPackages );
    void setRemovableAllowlist( const QSet< QString >& allowlist );

    void setOnlineMode( bool online );
    void ensureSynced();
    void clearSelections();
    void retranslate();

    QStringList extraPackages() const;
    QStringList removePackages() const;
    QStringList enableOpenrcPackages() const;
    QString summaryText() const;

private slots:
    void onRefreshClicked();
    void onSyncStarted();
    void onSyncFinished( bool ok, const QString& errorMessage );
    void onIndexLoaded( const QList< RepoPackageInfo >& repoPackages,
                        const QList< SystemPackageInfo >& systemPackages,
                        const QStringList& repositories );
    void onSearchTextChanged( const QString& text );
    void onApplySearchFilter();
    void onRepoFilterChanged( int index );
    void onTableDoubleClicked( const QModelIndex& proxyIndex );
    void onPackageSelectionToggled( const QString& packageName, bool selected );
    void onSystemFilterChanged( const QString& text );
    void onSystemItemChanged( QListWidgetItem* item );

private:
    enum class SyncState
    {
        Idle,
        Syncing,
        Ready,
        Error
    };

    void setupUi();
    void updateStatusBanner();
    void updateSummaryCounters();
    void rebuildRepoFilterCombo();
    void rebuildAddedPanel();
    void rebuildSystemList();
    void applySystemListFilter();

    PackageRepository* m_repository = nullptr;
    PackageTableModel* m_tableModel = nullptr;
    PackageFilterProxyModel* m_proxyModel = nullptr;
    QTimer* m_searchDebounce = nullptr;

    QLabel* m_titleLabel = nullptr;
    QLabel* m_subtitleLabel = nullptr;
    QLabel* m_statusBanner = nullptr;
    QPushButton* m_refreshBtn = nullptr;

    QSplitter* m_splitter = nullptr;

    // Left panel: repository catalog
    QLabel* m_catalogHeaderLabel = nullptr;
    QLineEdit* m_searchEdit = nullptr;
    QComboBox* m_repoCombo = nullptr;
    QTableView* m_tableView = nullptr;

    // Right panel: selected & system packages
    QLabel* m_selectedHeaderLabel = nullptr;
    QLabel* m_countersLabel = nullptr;
    QLabel* m_addedSectionLabel = nullptr;
    QScrollArea* m_addedScrollArea = nullptr;
    QWidget* m_addedContainer = nullptr;
    QVBoxLayout* m_addedLayout = nullptr;

    QLabel* m_systemSectionLabel = nullptr;
    QLineEdit* m_systemFilterEdit = nullptr;
    QListWidget* m_systemList = nullptr;

    SyncState m_syncState = SyncState::Idle;
    bool m_onlineMode = false;
    QString m_lastSyncError;
    int m_repoPackageCount = 0;
    QStringList m_repositories;
    QList< SystemPackageInfo > m_systemPackages;

    QSet< QString > m_openrcCompanionEnabled;  // base pkg names whose <pkg>-openrc companion is enabled
    QSet< QString > m_openrcDirectEnabled;  // *-openrc pkg names selected directly and marked for rc-update
    QSet< QString > m_removedSystemPackages;
    bool m_rebuildingSystemList = false;
};

#endif  // LSD_PACKAGES_PAGE_H
