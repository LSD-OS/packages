/* === LSD_OS Calamares Packages Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "PackageTableModel.h"

#include <QBrush>
#include <QColor>

PackageTableModel::PackageTableModel( QObject* parent )
    : QAbstractTableModel( parent )
{
}

int PackageTableModel::rowCount( const QModelIndex& parent ) const
{
    if ( parent.isValid() )
    {
        return 0;
    }
    return m_packages.size();
}

int PackageTableModel::columnCount( const QModelIndex& parent ) const
{
    if ( parent.isValid() )
    {
        return 0;
    }
    return ColumnCount;
}

QVariant PackageTableModel::data( const QModelIndex& index, int role ) const
{
    if ( !index.isValid() || index.row() < 0 || index.row() >= m_packages.size() )
    {
        return QVariant();
    }

    const RepoPackageInfo& pkg = m_packages.at( index.row() );

    if ( role == PackageNameRole )
    {
        return pkg.name;
    }
    if ( role == RepoNameRole )
    {
        return pkg.repo;
    }
    if ( role == InstalledRole )
    {
        return pkg.installed;
    }
    if ( role == DescriptionRole )
    {
        return pkg.description;
    }

    if ( index.column() == ColCheck && role == Qt::CheckStateRole )
    {
        if ( pkg.installed || m_selectedPackages.contains( pkg.name ) )
        {
            return Qt::Checked;
        }
        return Qt::Unchecked;
    }

    if ( role == Qt::DisplayRole )
    {
        switch ( index.column() )
        {
        case ColCheck:
            return QVariant();
        case ColName:
            return pkg.name;
        case ColVersion:
            return pkg.version;
        case ColRepo:
            return pkg.repo;
        case ColDescription:
            return pkg.description;
        default:
            return QVariant();
        }
    }

    if ( role == Qt::ToolTipRole )
    {
        if ( pkg.installed )
        {
            return tr( "%1 (%2) — Already installed on the system" ).arg( pkg.name, pkg.version );
        }
        if ( !pkg.description.isEmpty() )
        {
            return QStringLiteral( "%1 (%2) [%3]\n%4" ).arg( pkg.name, pkg.version, pkg.repo, pkg.description );
        }
        return QStringLiteral( "%1 (%2) [%3]" ).arg( pkg.name, pkg.version, pkg.repo );
    }

    if ( role == Qt::ForegroundRole )
    {
        if ( pkg.installed )
        {
            return QBrush( QColor( QStringLiteral( "#8c8c9e" ) ) );
        }
        if ( index.column() == ColRepo )
        {
            return QBrush( QColor( QStringLiteral( "#9ca8ff" ) ) );
        }
    }

    return QVariant();
}

bool PackageTableModel::setData( const QModelIndex& index, const QVariant& value, int role )
{
    if ( !index.isValid() || index.row() < 0 || index.row() >= m_packages.size() )
    {
        return false;
    }
    if ( index.column() != ColCheck || role != Qt::CheckStateRole )
    {
        return false;
    }

    const RepoPackageInfo& pkg = m_packages.at( index.row() );
    if ( pkg.installed )
    {
        return false;
    }

    const bool checked = ( value.toInt() == Qt::Checked );
    const bool currentlySelected = m_selectedPackages.contains( pkg.name );
    if ( checked == currentlySelected )
    {
        return false;
    }

    if ( checked )
    {
        m_selectedPackages.insert( pkg.name );
    }
    else
    {
        m_selectedPackages.remove( pkg.name );
    }

    emit dataChanged( index, index, { Qt::CheckStateRole } );
    emit packageSelectionToggled( pkg.name, checked );
    return true;
}

Qt::ItemFlags PackageTableModel::flags( const QModelIndex& index ) const
{
    if ( !index.isValid() || index.row() < 0 || index.row() >= m_packages.size() )
    {
        return Qt::NoItemFlags;
    }

    const RepoPackageInfo& pkg = m_packages.at( index.row() );
    Qt::ItemFlags f = Qt::ItemIsSelectable | Qt::ItemIsEnabled;
    if ( index.column() == ColCheck )
    {
        if ( !pkg.installed )
        {
            f |= Qt::ItemIsUserCheckable;
        }
        else
        {
            f &= ~Qt::ItemIsEnabled;
        }
    }
    return f;
}

QVariant PackageTableModel::headerData( int section, Qt::Orientation orientation, int role ) const
{
    if ( orientation != Qt::Horizontal || role != Qt::DisplayRole )
    {
        return QVariant();
    }

    switch ( section )
    {
    case ColCheck:
        return QString();
    case ColName:
        return tr( "Package" );
    case ColVersion:
        return tr( "Version" );
    case ColRepo:
        return tr( "Repository" );
    case ColDescription:
        return tr( "Description" );
    default:
        return QVariant();
    }
}

void PackageTableModel::setPackages( const QList< RepoPackageInfo >& packages )
{
    beginResetModel();
    m_packages = packages;
    m_nameToRow.clear();
    m_nameToRow.reserve( packages.size() );
    for ( int i = 0; i < packages.size(); ++i )
    {
        m_nameToRow.insert( packages.at( i ).name, i );
    }
    // Drop any stale selections that no longer exist or are already installed.
    QSet< QString > validSelected;
    for ( const QString& name : std::as_const( m_selectedPackages ) )
    {
        const auto it = m_nameToRow.constFind( name );
        if ( it != m_nameToRow.constEnd() && !m_packages.at( it.value() ).installed )
        {
            validSelected.insert( name );
        }
    }
    m_selectedPackages = validSelected;
    endResetModel();
}

const RepoPackageInfo* PackageTableModel::packageAt( int row ) const
{
    if ( row < 0 || row >= m_packages.size() )
    {
        return nullptr;
    }
    return &m_packages.at( row );
}

const RepoPackageInfo* PackageTableModel::findPackage( const QString& name ) const
{
    const auto it = m_nameToRow.constFind( name );
    if ( it == m_nameToRow.constEnd() )
    {
        return nullptr;
    }
    return &m_packages.at( it.value() );
}

void PackageTableModel::setPackageSelected( const QString& name, bool selected )
{
    const auto it = m_nameToRow.constFind( name );
    if ( it == m_nameToRow.constEnd() )
    {
        return;
    }
    if ( m_packages.at( it.value() ).installed )
    {
        return;
    }

    const bool currentlySelected = m_selectedPackages.contains( name );
    if ( selected == currentlySelected )
    {
        return;
    }

    if ( selected )
    {
        m_selectedPackages.insert( name );
    }
    else
    {
        m_selectedPackages.remove( name );
    }

    const QModelIndex idx = index( it.value(), ColCheck );
    emit dataChanged( idx, idx, { Qt::CheckStateRole } );
}

bool PackageTableModel::isPackageSelected( const QString& name ) const
{
    return m_selectedPackages.contains( name );
}

QSet< QString > PackageTableModel::selectedPackages() const
{
    return m_selectedPackages;
}

void PackageTableModel::clearSelections()
{
    if ( m_selectedPackages.isEmpty() )
    {
        return;
    }
    beginResetModel();
    m_selectedPackages.clear();
    endResetModel();
}

void PackageTableModel::refreshHeaders()
{
    emit headerDataChanged( Qt::Horizontal, 0, ColumnCount - 1 );
}

PackageFilterProxyModel::PackageFilterProxyModel( QObject* parent )
    : QSortFilterProxyModel( parent )
{
}

void PackageFilterProxyModel::setSearchText( const QString& text )
{
    const QString trimmed = text.trimmed();
    if ( trimmed == m_searchText )
    {
        return;
    }
#if QT_VERSION >= QT_VERSION_CHECK( 6, 9, 0 )
    beginFilterChange();
    m_searchText = trimmed;
    endFilterChange( QSortFilterProxyModel::Direction::Rows );
#else
    m_searchText = trimmed;
    invalidateFilter();
#endif
}

void PackageFilterProxyModel::setRepositoryFilter( const QString& repo )
{
    if ( repo == m_repoFilter )
    {
        return;
    }
#if QT_VERSION >= QT_VERSION_CHECK( 6, 9, 0 )
    beginFilterChange();
    m_repoFilter = repo;
    endFilterChange( QSortFilterProxyModel::Direction::Rows );
#else
    m_repoFilter = repo;
    invalidateFilter();
#endif
}

bool PackageFilterProxyModel::filterAcceptsRow( int sourceRow, const QModelIndex& sourceParent ) const
{
    Q_UNUSED( sourceParent );
    const auto* model = qobject_cast< const PackageTableModel* >( sourceModel() );
    if ( !model )
    {
        return true;
    }
    const RepoPackageInfo* pkg = model->packageAt( sourceRow );
    if ( !pkg )
    {
        return false;
    }

    if ( !m_repoFilter.isEmpty() && pkg->repo != m_repoFilter )
    {
        return false;
    }

    if ( m_searchText.isEmpty() )
    {
        return true;
    }

    return pkg->name.contains( m_searchText, Qt::CaseInsensitive )
        || pkg->description.contains( m_searchText, Qt::CaseInsensitive );
}
