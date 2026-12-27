/* === LSD_OS Calamares Packages Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "PackagesPage.h"

#include "PackageTableModel.h"
#include "utils/Retranslator.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyle>
#include <QTableView>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace
{

constexpr int SystemPkgNameRole = Qt::UserRole + 1;
constexpr int SystemPkgRemovableRole = Qt::UserRole + 2;
constexpr int SystemPkgDescRole = Qt::UserRole + 3;

}  // namespace

PackagesPage::PackagesPage( QWidget* parent )
    : QWidget( parent )
    , m_repository( new PackageRepository( this ) )
    , m_tableModel( new PackageTableModel( this ) )
    , m_proxyModel( new PackageFilterProxyModel( this ) )
    , m_searchDebounce( new QTimer( this ) )
{
    m_proxyModel->setSourceModel( m_tableModel );

    m_searchDebounce->setSingleShot( true );
    m_searchDebounce->setInterval( 150 );
    connect( m_searchDebounce, &QTimer::timeout, this, &PackagesPage::onApplySearchFilter );

    setupUi();

    connect( m_repository, &PackageRepository::syncStarted, this, &PackagesPage::onSyncStarted );
    connect( m_repository, &PackageRepository::syncFinished, this, &PackagesPage::onSyncFinished );
    connect( m_repository, &PackageRepository::indexLoaded, this, &PackagesPage::onIndexLoaded );
    connect( m_tableModel,
             &PackageTableModel::packageSelectionToggled,
             this,
             &PackagesPage::onPackageSelectionToggled );

    CALAMARES_RETRANSLATE_SLOT( &PackagesPage::retranslate );
}

PackagesPage::~PackagesPage() = default;

void PackagesPage::setupUi()
{
    auto* mainLayout = new QVBoxLayout( this );
    mainLayout->setContentsMargins( 20, 14, 20, 14 );
    mainLayout->setSpacing( 10 );

    m_titleLabel = new QLabel( this );
    QFont titleFont = m_titleLabel->font();
    titleFont.setPointSize( titleFont.pointSize() + 4 );
    titleFont.setBold( true );
    m_titleLabel->setFont( titleFont );
    mainLayout->addWidget( m_titleLabel );

    m_subtitleLabel = new QLabel( this );
    m_subtitleLabel->setWordWrap( true );
    mainLayout->addWidget( m_subtitleLabel );

    auto* statusRow = new QHBoxLayout();
    statusRow->setSpacing( 8 );
    m_statusBanner = new QLabel( this );
    m_statusBanner->setObjectName( QStringLiteral( "lsdPackagesStatusBanner" ) );
    m_statusBanner->setWordWrap( true );
    m_statusBanner->setFrameShape( QFrame::StyledPanel );
    m_statusBanner->setContentsMargins( 10, 6, 10, 6 );
    statusRow->addWidget( m_statusBanner, 1 );

    m_refreshBtn = new QPushButton( this );
    connect( m_refreshBtn, &QPushButton::clicked, this, &PackagesPage::onRefreshClicked );
    statusRow->addWidget( m_refreshBtn );
    mainLayout->addLayout( statusRow );

    m_splitter = new QSplitter( Qt::Horizontal, this );
    m_splitter->setChildrenCollapsible( false );
    mainLayout->addWidget( m_splitter, 1 );

    // === Left Panel: Repository Catalog ===
    auto* leftWidget = new QWidget( m_splitter );
    auto* leftLayout = new QVBoxLayout( leftWidget );
    leftLayout->setContentsMargins( 0, 0, 6, 0 );
    leftLayout->setSpacing( 8 );

    m_catalogHeaderLabel = new QLabel( leftWidget );
    QFont sectionFont = m_catalogHeaderLabel->font();
    sectionFont.setBold( true );
    m_catalogHeaderLabel->setFont( sectionFont );
    leftLayout->addWidget( m_catalogHeaderLabel );

    auto* filterRow = new QHBoxLayout();
    filterRow->setSpacing( 8 );
    m_searchEdit = new QLineEdit( leftWidget );
    m_searchEdit->setClearButtonEnabled( true );
    connect( m_searchEdit, &QLineEdit::textChanged, this, &PackagesPage::onSearchTextChanged );
    filterRow->addWidget( m_searchEdit, 1 );

    m_repoCombo = new QComboBox( leftWidget );
    m_repoCombo->setMinimumWidth( 150 );
    connect( m_repoCombo, QOverload< int >::of( &QComboBox::currentIndexChanged ), this, &PackagesPage::onRepoFilterChanged );
    filterRow->addWidget( m_repoCombo );
    leftLayout->addLayout( filterRow );

    m_tableView = new QTableView( leftWidget );
    m_tableView->setModel( m_proxyModel );
    m_tableView->setSelectionBehavior( QAbstractItemView::SelectRows );
    m_tableView->setSelectionMode( QAbstractItemView::SingleSelection );
    m_tableView->setAlternatingRowColors( true );
    m_tableView->setWordWrap( false );
    m_tableView->setShowGrid( false );
    m_tableView->setEditTriggers( QAbstractItemView::NoEditTriggers );
    m_tableView->verticalHeader()->setVisible( false );
    m_tableView->verticalHeader()->setDefaultSectionSize( 30 );
    m_tableView->horizontalHeader()->setStretchLastSection( true );
    m_tableView->horizontalHeader()->setSectionResizeMode( PackageTableModel::ColCheck, QHeaderView::Fixed );
    m_tableView->horizontalHeader()->setSectionResizeMode( PackageTableModel::ColName, QHeaderView::Interactive );
    m_tableView->horizontalHeader()->setSectionResizeMode( PackageTableModel::ColVersion, QHeaderView::Interactive );
    m_tableView->horizontalHeader()->setSectionResizeMode( PackageTableModel::ColRepo, QHeaderView::Interactive );
    m_tableView->horizontalHeader()->setSectionResizeMode( PackageTableModel::ColDescription, QHeaderView::Stretch );
    m_tableView->setColumnWidth( PackageTableModel::ColCheck, 34 );
    m_tableView->setColumnWidth( PackageTableModel::ColName, 175 );
    m_tableView->setColumnWidth( PackageTableModel::ColVersion, 110 );
    m_tableView->setColumnWidth( PackageTableModel::ColRepo, 95 );
    connect( m_tableView, &QTableView::doubleClicked, this, &PackagesPage::onTableDoubleClicked );
    leftLayout->addWidget( m_tableView, 1 );

    // === Right Panel: Selected & System Packages ===
    auto* rightWidget = new QWidget( m_splitter );
    auto* rightLayout = new QVBoxLayout( rightWidget );
    rightLayout->setContentsMargins( 6, 0, 0, 0 );
    rightLayout->setSpacing( 8 );

    m_selectedHeaderLabel = new QLabel( rightWidget );
    m_selectedHeaderLabel->setFont( sectionFont );
    rightLayout->addWidget( m_selectedHeaderLabel );

    m_countersLabel = new QLabel( rightWidget );
    m_countersLabel->setObjectName( QStringLiteral( "lsdPackagesCountersLabel" ) );
    m_countersLabel->setWordWrap( true );
    rightLayout->addWidget( m_countersLabel );

    m_addedSectionLabel = new QLabel( rightWidget );
    m_addedSectionLabel->setFont( sectionFont );
    rightLayout->addWidget( m_addedSectionLabel );

    m_addedScrollArea = new QScrollArea( rightWidget );
    m_addedScrollArea->setObjectName( QStringLiteral( "lsdPackagesAddedScroll" ) );
    m_addedScrollArea->setWidgetResizable( true );
    m_addedScrollArea->setFrameShape( QFrame::StyledPanel );

    m_addedContainer = new QWidget( m_addedScrollArea );
    m_addedContainer->setObjectName( QStringLiteral( "lsdPackagesAddedContainer" ) );
    m_addedLayout = new QVBoxLayout( m_addedContainer );
    m_addedLayout->setContentsMargins( 8, 8, 8, 8 );
    m_addedLayout->setSpacing( 6 );
    m_addedLayout->addStretch();
    m_addedScrollArea->setWidget( m_addedContainer );
    rightLayout->addWidget( m_addedScrollArea, 1 );

    m_systemSectionLabel = new QLabel( rightWidget );
    m_systemSectionLabel->setFont( sectionFont );
    rightLayout->addWidget( m_systemSectionLabel );

    m_systemFilterEdit = new QLineEdit( rightWidget );
    m_systemFilterEdit->setClearButtonEnabled( true );
    connect( m_systemFilterEdit, &QLineEdit::textChanged, this, &PackagesPage::onSystemFilterChanged );
    rightLayout->addWidget( m_systemFilterEdit );

    m_systemList = new QListWidget( rightWidget );
    m_systemList->setAlternatingRowColors( true );
    m_systemList->setSelectionMode( QAbstractItemView::NoSelection );
    connect( m_systemList, &QListWidget::itemChanged, this, &PackagesPage::onSystemItemChanged );
    rightLayout->addWidget( m_systemList, 1 );

    m_splitter->addWidget( leftWidget );
    m_splitter->addWidget( rightWidget );
    m_splitter->setStretchFactor( 0, 3 );
    m_splitter->setStretchFactor( 1, 2 );
    m_splitter->setSizes( { 620, 380 } );
}

void PackagesPage::setHiddenLivePackages( const QSet< QString >& hiddenPackages )
{
    m_repository->setHiddenLivePackages( hiddenPackages );
}

void PackagesPage::setRemovableAllowlist( const QSet< QString >& allowlist )
{
    m_repository->setRemovableAllowlist( allowlist );
}

void PackagesPage::setOnlineMode( bool online )
{
    m_onlineMode = online;

    m_searchEdit->setEnabled( online );
    m_repoCombo->setEnabled( online );
    m_tableView->setEnabled( online );
    m_refreshBtn->setVisible( online );
    m_refreshBtn->setEnabled( online && !m_repository->isSyncing() );

    if ( !online )
    {
        m_openrcCompanionEnabled.clear();
        m_openrcDirectEnabled.clear();
        m_tableModel->clearSelections();
        if ( m_systemPackages.isEmpty() )
        {
            m_repository->loadLocalOnly();
        }
        rebuildAddedPanel();
        updateStatusBanner();
        updateSummaryCounters();
        return;
    }

    ensureSynced();
    updateStatusBanner();
    updateSummaryCounters();
}

void PackagesPage::ensureSynced()
{
    if ( m_repository->isSyncing() )
    {
        return;
    }
    if ( !m_repository->hasSynced() )
    {
        if ( m_systemPackages.isEmpty() )
        {
            m_repository->loadLocalOnly();
        }
        m_repository->startSync();
    }
}

void PackagesPage::clearSelections()
{
    m_openrcCompanionEnabled.clear();
    m_openrcDirectEnabled.clear();
    m_removedSystemPackages.clear();
    m_tableModel->clearSelections();
    rebuildAddedPanel();
    rebuildSystemList();
    updateSummaryCounters();
}

void PackagesPage::retranslate()
{
    m_titleLabel->setText( tr( "Packages" ) );
    m_subtitleLabel->setText(
        tr( "Select additional packages to install from the official repositories (without AUR), optionally enable "
            "OpenRC services, or uncheck optional pre-installed packages to remove them." ) );

    m_catalogHeaderLabel->setText( tr( "Repository Catalog" ) );
    m_searchEdit->setPlaceholderText( tr( "Search packages by name or description..." ) );
    m_selectedHeaderLabel->setText( tr( "Selected Packages" ) );
    m_addedSectionLabel->setText( tr( "Added" ) );
    m_systemSectionLabel->setText( tr( "System" ) );
    m_systemFilterEdit->setPlaceholderText( tr( "Filter system packages..." ) );

    m_tableModel->refreshHeaders();
    rebuildRepoFilterCombo();
    updateStatusBanner();
    updateSummaryCounters();
    rebuildAddedPanel();
    rebuildSystemList();
}

QStringList PackagesPage::extraPackages() const
{
    if ( !m_onlineMode )
    {
        return {};
    }
    const QSet< QString > selected = m_tableModel->selectedPackages();
    QSet< QString > result;
    for ( const QString& pkg : selected )
    {
        if ( PackageRepository::isValidPackageName( pkg ) )
        {
            result.insert( pkg );
        }
    }
    for ( const QString& basePkg : m_openrcCompanionEnabled )
    {
        if ( !selected.contains( basePkg ) )
        {
            continue;
        }
        const RepoPackageInfo* info = m_tableModel->findPackage( basePkg );
        if ( info && info->hasOpenrcCompanion && PackageRepository::isValidPackageName( info->openrcCompanionName ) )
        {
            const RepoPackageInfo* compInfo = m_tableModel->findPackage( info->openrcCompanionName );
            if ( !compInfo || !compInfo->installed )
            {
                result.insert( info->openrcCompanionName );
            }
        }
    }

    QStringList sorted = result.values();
    std::sort( sorted.begin(), sorted.end() );
    return sorted;
}

QStringList PackagesPage::removePackages() const
{
    QStringList sorted;
    sorted.reserve( m_removedSystemPackages.size() );
    for ( const QString& pkg : m_removedSystemPackages )
    {
        if ( PackageRepository::isValidPackageName( pkg ) )
        {
            sorted.append( pkg );
        }
    }
    std::sort( sorted.begin(), sorted.end() );
    return sorted;
}

QStringList PackagesPage::enableOpenrcPackages() const
{
    if ( !m_onlineMode )
    {
        return {};
    }
    const QSet< QString > selected = m_tableModel->selectedPackages();
    QSet< QString > result;
    for ( const QString& basePkg : m_openrcCompanionEnabled )
    {
        if ( !selected.contains( basePkg ) )
        {
            continue;
        }
        const RepoPackageInfo* info = m_tableModel->findPackage( basePkg );
        if ( info && info->hasOpenrcCompanion && PackageRepository::isValidPackageName( info->openrcCompanionName ) )
        {
            result.insert( info->openrcCompanionName );
        }
    }
    for ( const QString& pkg : m_openrcDirectEnabled )
    {
        if ( selected.contains( pkg ) && PackageRepository::isValidPackageName( pkg ) )
        {
            result.insert( pkg );
        }
    }

    QStringList sorted = result.values();
    std::sort( sorted.begin(), sorted.end() );
    return sorted;
}

QString PackagesPage::summaryText() const
{
    const QStringList extra = extraPackages();
    const QStringList removed = removePackages();
    const QStringList openrc = enableOpenrcPackages();

    if ( extra.isEmpty() && removed.isEmpty() )
    {
        return tr( "No package changes selected." );
    }

    QStringList lines;
    if ( !extra.isEmpty() )
    {
        lines.append( tr( "Packages to install (%1): %2" ).arg( extra.size() ).arg( extra.join( QStringLiteral( ", " ) ) ) );
    }
    if ( !removed.isEmpty() )
    {
        lines.append(
            tr( "Packages to remove (%1): %2" ).arg( removed.size() ).arg( removed.join( QStringLiteral( ", " ) ) ) );
    }
    if ( !openrc.isEmpty() )
    {
        lines.append( tr( "OpenRC services to enable (%1): %2" )
                          .arg( openrc.size() )
                          .arg( openrc.join( QStringLiteral( ", " ) ) ) );
    }
    return lines.join( QLatin1Char( '\n' ) );
}

void PackagesPage::onRefreshClicked()
{
    m_repository->startSync();
}

void PackagesPage::onSyncStarted()
{
    m_syncState = SyncState::Syncing;
    m_lastSyncError.clear();
    m_refreshBtn->setEnabled( false );
    updateStatusBanner();
}

void PackagesPage::onSyncFinished( bool ok, const QString& errorMessage )
{
    m_refreshBtn->setEnabled( true );
    if ( ok )
    {
        m_syncState = SyncState::Ready;
        m_lastSyncError.clear();
    }
    else
    {
        m_syncState = SyncState::Error;
        m_lastSyncError = errorMessage;
    }
    updateStatusBanner();
}

void PackagesPage::onIndexLoaded( const QList< RepoPackageInfo >& repoPackages,
                                  const QList< SystemPackageInfo >& systemPackages,
                                  const QStringList& repositories )
{
    m_systemPackages = systemPackages;

    // Keep only removals that are still present and removable.
    QSet< QString > removableNow;
    for ( const SystemPackageInfo& sysPkg : m_systemPackages )
    {
        if ( sysPkg.removable )
        {
            removableNow.insert( sysPkg.name );
        }
    }
    m_removedSystemPackages.intersect( removableNow );

    if ( !repoPackages.isEmpty() || m_repository->hasSynced() )
    {
        m_repoPackageCount = repoPackages.size();
        m_repositories = repositories;
        m_tableModel->setPackages( repoPackages );

        // Keep OpenRC toggles in sync with the validated model selections.
        const QSet< QString > validSelected = m_tableModel->selectedPackages();
        m_openrcCompanionEnabled.intersect( validSelected );
        m_openrcDirectEnabled.intersect( validSelected );

        rebuildRepoFilterCombo();
    }

    rebuildAddedPanel();
    rebuildSystemList();
    updateStatusBanner();
    updateSummaryCounters();
}

void PackagesPage::onSearchTextChanged( const QString& text )
{
    Q_UNUSED( text );
    m_searchDebounce->start();
}

void PackagesPage::onApplySearchFilter()
{
    m_proxyModel->setSearchText( m_searchEdit->text() );
}

void PackagesPage::onRepoFilterChanged( int index )
{
    const QString repo = m_repoCombo->itemData( index ).toString();
    m_proxyModel->setRepositoryFilter( repo );
}

void PackagesPage::onTableDoubleClicked( const QModelIndex& proxyIndex )
{
    if ( !proxyIndex.isValid() )
    {
        return;
    }
    const QModelIndex sourceIndex = m_proxyModel->mapToSource( proxyIndex );
    const RepoPackageInfo* pkg = m_tableModel->packageAt( sourceIndex.row() );
    if ( !pkg || pkg->installed )
    {
        return;
    }
    const QModelIndex checkIdx = m_tableModel->index( sourceIndex.row(), PackageTableModel::ColCheck );
    const bool nextChecked = !m_tableModel->isPackageSelected( pkg->name );
    m_tableModel->setData( checkIdx, nextChecked ? Qt::Checked : Qt::Unchecked, Qt::CheckStateRole );
}

void PackagesPage::onPackageSelectionToggled( const QString& packageName, bool selected )
{
    if ( !selected )
    {
        m_openrcCompanionEnabled.remove( packageName );
        m_openrcDirectEnabled.remove( packageName );
    }
    rebuildAddedPanel();
    updateSummaryCounters();
}

void PackagesPage::onSystemFilterChanged( const QString& text )
{
    Q_UNUSED( text );
    applySystemListFilter();
}

void PackagesPage::onSystemItemChanged( QListWidgetItem* item )
{
    if ( m_rebuildingSystemList || !item )
    {
        return;
    }
    if ( !item->data( SystemPkgRemovableRole ).toBool() )
    {
        return;
    }

    const QString pkgName = item->data( SystemPkgNameRole ).toString();
    if ( item->checkState() == Qt::Unchecked )
    {
        m_removedSystemPackages.insert( pkgName );
    }
    else
    {
        m_removedSystemPackages.remove( pkgName );
    }
    updateSummaryCounters();
}

void PackagesPage::updateStatusBanner()
{
    QString stateProp;
    if ( !m_onlineMode )
    {
        m_statusBanner->setText(
            tr( "Offline mode: repository catalog unavailable. You can still uncheck optional pre-installed packages to remove them." ) );
        stateProp = QStringLiteral( "idle" );
        m_refreshBtn->setVisible( false );
    }
    else
    {
        m_refreshBtn->setVisible( true );
        switch ( m_syncState )
        {
        case SyncState::Idle:
            m_statusBanner->setText( tr( "Repository index not loaded yet." ) );
            stateProp = QStringLiteral( "idle" );
            m_refreshBtn->setText( tr( "Refresh index" ) );
            break;
        case SyncState::Syncing:
            m_statusBanner->setText( tr( "Synchronizing official repository index..." ) );
            stateProp = QStringLiteral( "syncing" );
            m_refreshBtn->setText( tr( "Refresh index" ) );
            break;
        case SyncState::Ready:
            m_statusBanner->setText(
                tr( "Index ready: %1 packages across %2 repositories." ).arg( m_repoPackageCount ).arg( m_repositories.size() ) );
            stateProp = QStringLiteral( "ready" );
            m_refreshBtn->setText( tr( "Refresh index" ) );
            break;
        case SyncState::Error:
            m_statusBanner->setText(
                tr( "Could not synchronize repositories: %1. You can retry or continue without extra packages." )
                    .arg( m_lastSyncError ) );
            stateProp = QStringLiteral( "error" );
            m_refreshBtn->setText( tr( "Retry" ) );
            break;
        }
    }

    if ( m_statusBanner->property( "statusState" ).toString() != stateProp )
    {
        m_statusBanner->setProperty( "statusState", stateProp );
        m_statusBanner->style()->unpolish( m_statusBanner );
        m_statusBanner->style()->polish( m_statusBanner );
    }
}

void PackagesPage::updateSummaryCounters()
{
    const int addedCount = extraPackages().size();
    const int removedCount = m_removedSystemPackages.size();
    const int openrcCount = enableOpenrcPackages().size();

    m_countersLabel->setText(
        tr( "%1 added · %2 removed · %3 OpenRC services" ).arg( addedCount ).arg( removedCount ).arg( openrcCount ) );
}

void PackagesPage::rebuildRepoFilterCombo()
{
    const QSignalBlocker blocker( m_repoCombo );
    const QString currentRepo = m_repoCombo->currentData().toString();

    m_repoCombo->clear();
    m_repoCombo->addItem( tr( "All repositories" ), QString() );
    for ( const QString& repo : std::as_const( m_repositories ) )
    {
        m_repoCombo->addItem( repo, repo );
    }

    const int idx = m_repoCombo->findData( currentRepo );
    m_repoCombo->setCurrentIndex( idx >= 0 ? idx : 0 );
}

void PackagesPage::rebuildAddedPanel()
{
    const int savedScrollPos
        = ( m_addedScrollArea && m_addedScrollArea->verticalScrollBar() ) ? m_addedScrollArea->verticalScrollBar()->value() : 0;

    while ( QLayoutItem* item = m_addedLayout->takeAt( 0 ) )
    {
        if ( QWidget* w = item->widget() )
        {
            w->deleteLater();
        }
        delete item;
    }

    const QSet< QString > selected = m_tableModel->selectedPackages();
    if ( selected.isEmpty() )
    {
        auto* emptyLabel = new QLabel( tr( "No extra packages selected." ), m_addedContainer );
        emptyLabel->setObjectName( QStringLiteral( "lsdPackagesEmptyLabel" ) );
        emptyLabel->setWordWrap( true );
        m_addedLayout->addWidget( emptyLabel );
        m_addedLayout->addStretch();
        return;
    }

    QStringList sortedNames = selected.values();
    std::sort( sortedNames.begin(), sortedNames.end(), []( const QString& a, const QString& b ) {
        return a.compare( b, Qt::CaseInsensitive ) < 0;
    } );

    for ( const QString& name : sortedNames )
    {
        const RepoPackageInfo* info = m_tableModel->findPackage( name );

        auto* card = new QFrame( m_addedContainer );
        card->setObjectName( QStringLiteral( "lsdPackagesCard" ) );
        card->setFrameShape( QFrame::StyledPanel );

        auto* cardLayout = new QVBoxLayout( card );
        cardLayout->setContentsMargins( 8, 6, 8, 6 );
        cardLayout->setSpacing( 4 );

        auto* topRow = new QHBoxLayout();
        topRow->setSpacing( 6 );

        QString titleText = name;
        if ( info && !info->repo.isEmpty() )
        {
            titleText += QStringLiteral( "  [%1]" ).arg( info->repo );
        }
        auto* nameLabel = new QLabel( titleText, card );
        nameLabel->setObjectName( QStringLiteral( "lsdPackagesCardTitle" ) );
        topRow->addWidget( nameLabel, 1 );

        auto* removeBtn = new QPushButton( QStringLiteral( "×" ), card );
        removeBtn->setFixedSize( 26, 26 );
        removeBtn->setToolTip( tr( "Remove from selection" ) );
        connect( removeBtn, &QPushButton::clicked, this, [ this, name ]() {
            m_tableModel->setPackageSelected( name, false );
            m_openrcCompanionEnabled.remove( name );
            m_openrcDirectEnabled.remove( name );
            rebuildAddedPanel();
            updateSummaryCounters();
        } );
        topRow->addWidget( removeBtn );
        cardLayout->addLayout( topRow );

        if ( info && info->hasOpenrcCompanion )
        {
            auto* openrcCheck = new QCheckBox(
                tr( "Include and enable OpenRC service (%1)" ).arg( info->openrcCompanionName ), card );
            openrcCheck->setObjectName( QStringLiteral( "lsdPackagesOpenrcCheck" ) );
            openrcCheck->setChecked( m_openrcCompanionEnabled.contains( name ) );
            connect( openrcCheck, &QCheckBox::toggled, this, [ this, name ]( bool checked ) {
                if ( checked )
                {
                    m_openrcCompanionEnabled.insert( name );
                }
                else
                {
                    m_openrcCompanionEnabled.remove( name );
                }
                updateSummaryCounters();
            } );
            cardLayout->addWidget( openrcCheck );
        }
        else if ( info && info->isOpenrcPackage )
        {
            auto* openrcCheck = new QCheckBox( tr( "Enable OpenRC service at boot" ), card );
            openrcCheck->setObjectName( QStringLiteral( "lsdPackagesOpenrcCheck" ) );
            openrcCheck->setChecked( m_openrcDirectEnabled.contains( name ) );
            connect( openrcCheck, &QCheckBox::toggled, this, [ this, name ]( bool checked ) {
                if ( checked )
                {
                    m_openrcDirectEnabled.insert( name );
                }
                else
                {
                    m_openrcDirectEnabled.remove( name );
                }
                updateSummaryCounters();
            } );
            cardLayout->addWidget( openrcCheck );
        }

        m_addedLayout->addWidget( card );
    }

    m_addedLayout->addStretch();

    if ( savedScrollPos > 0 && m_addedScrollArea && m_addedScrollArea->verticalScrollBar() )
    {
        QTimer::singleShot( 0, this, [ this, savedScrollPos ]() {
            if ( m_addedScrollArea && m_addedScrollArea->verticalScrollBar() )
            {
                m_addedScrollArea->verticalScrollBar()->setValue( savedScrollPos );
            }
        } );
    }
}

void PackagesPage::rebuildSystemList()
{
    m_rebuildingSystemList = true;
    const QSignalBlocker blocker( m_systemList );
    m_systemList->clear();

    const QString essentialSuffix = tr( "Essential" );
    const QString essentialTooltip = tr( "Essential system package (locked)" );
    const QString removableTooltip = tr( "Optional pre-installed package (uncheck to remove)" );

    for ( const SystemPackageInfo& pkg : std::as_const( m_systemPackages ) )
    {
        auto* item = new QListWidgetItem();
        item->setData( SystemPkgNameRole, pkg.name );
        item->setData( SystemPkgRemovableRole, pkg.removable );
        item->setData( SystemPkgDescRole, pkg.description );

        if ( pkg.removable )
        {
            item->setText( QStringLiteral( "%1  (%2)" ).arg( pkg.name, pkg.version ) );
            item->setFlags( Qt::ItemIsEnabled | Qt::ItemIsUserCheckable );
            item->setCheckState( m_removedSystemPackages.contains( pkg.name ) ? Qt::Unchecked : Qt::Checked );
            item->setToolTip( pkg.description.isEmpty()
                                  ? removableTooltip
                                  : QStringLiteral( "%1\n%2" ).arg( pkg.description, removableTooltip ) );
        }
        else
        {
            item->setText( QStringLiteral( "🔒 %1  (%2) — %3" ).arg( pkg.name, pkg.version, essentialSuffix ) );
            item->setFlags( Qt::ItemIsUserCheckable );  // Disabled: locked and non-modifiable
            item->setCheckState( Qt::Checked );
            item->setToolTip( pkg.description.isEmpty()
                                  ? essentialTooltip
                                  : QStringLiteral( "%1\n%2" ).arg( pkg.description, essentialTooltip ) );
        }

        m_systemList->addItem( item );
    }

    m_rebuildingSystemList = false;
    applySystemListFilter();
}

void PackagesPage::applySystemListFilter()
{
    const QString query = m_systemFilterEdit->text().trimmed();
    const int count = m_systemList->count();
    for ( int i = 0; i < count; ++i )
    {
        QListWidgetItem* item = m_systemList->item( i );
        if ( !item )
        {
            continue;
        }
        if ( query.isEmpty() )
        {
            item->setHidden( false );
            continue;
        }
        const QString name = item->data( SystemPkgNameRole ).toString();
        const QString desc = item->data( SystemPkgDescRole ).toString();
        const bool match = name.contains( query, Qt::CaseInsensitive ) || desc.contains( query, Qt::CaseInsensitive );
        item->setHidden( !match );
    }
}
