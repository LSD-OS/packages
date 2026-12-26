/* === LSD_OS Calamares Packages Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef LSD_PACKAGE_TABLE_MODEL_H
#define LSD_PACKAGE_TABLE_MODEL_H

#include "PackageRepository.h"

#include <QAbstractTableModel>
#include <QHash>
#include <QList>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QString>

class PackageTableModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column
    {
        ColCheck = 0,
        ColName = 1,
        ColVersion = 2,
        ColRepo = 3,
        ColDescription = 4,
        ColumnCount = 5
    };

    enum Role
    {
        PackageNameRole = Qt::UserRole + 1,
        RepoNameRole,
        InstalledRole,
        DescriptionRole
    };

    explicit PackageTableModel( QObject* parent = nullptr );

    int rowCount( const QModelIndex& parent = QModelIndex() ) const override;
    int columnCount( const QModelIndex& parent = QModelIndex() ) const override;
    QVariant data( const QModelIndex& index, int role = Qt::DisplayRole ) const override;
    bool setData( const QModelIndex& index, const QVariant& value, int role = Qt::EditRole ) override;
    Qt::ItemFlags flags( const QModelIndex& index ) const override;
    QVariant headerData( int section, Qt::Orientation orientation, int role = Qt::DisplayRole ) const override;

    void setPackages( const QList< RepoPackageInfo >& packages );
    const RepoPackageInfo* packageAt( int row ) const;
    const RepoPackageInfo* findPackage( const QString& name ) const;

    void setPackageSelected( const QString& name, bool selected );
    bool isPackageSelected( const QString& name ) const;
    QSet< QString > selectedPackages() const;
    void clearSelections();
    void refreshHeaders();

signals:
    void packageSelectionToggled( const QString& packageName, bool selected );

private:
    QList< RepoPackageInfo > m_packages;
    QHash< QString, int > m_nameToRow;
    QSet< QString > m_selectedPackages;
};

class PackageFilterProxyModel : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    explicit PackageFilterProxyModel( QObject* parent = nullptr );

    void setSearchText( const QString& text );
    void setRepositoryFilter( const QString& repo );

protected:
    bool filterAcceptsRow( int sourceRow, const QModelIndex& sourceParent ) const override;

private:
    QString m_searchText;
    QString m_repoFilter;
};

#endif  // LSD_PACKAGE_TABLE_MODEL_H
