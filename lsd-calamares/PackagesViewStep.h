/* === LSD_OS Calamares Packages Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef LSD_PACKAGES_VIEWSTEP_H
#define LSD_PACKAGES_VIEWSTEP_H

#include "DllMacro.h"
#include "utils/PluginFactory.h"
#include "viewpages/ViewStep.h"

#include <QPointer>
#include <QString>
#include <QTranslator>
#include <QVariantMap>

class PackagesPage;

class PLUGINDLLEXPORT PackagesViewStep : public Calamares::ViewStep
{
    Q_OBJECT

public:
    explicit PackagesViewStep( QObject* parent = nullptr );
    ~PackagesViewStep() override;

    QString prettyName() const override;
    QString prettyStatus() const override;
    QWidget* widget() override;

    bool isNextEnabled() const override;
    bool isBackEnabled() const override;
    bool isAtBeginning() const override;
    bool isAtEnd() const override;

    void onActivate() override;
    void onLeave() override;

    Calamares::JobList jobs() const override;

    void setConfigurationMap( const QVariantMap& configurationMap ) override;

private slots:
    void onLanguageChanged();

private:
    void loadModuleTranslator();
    bool isOnlineMode() const;
    void clearGlobalStorageSelections();
    void writeSelectionsToGlobalStorage();

    QPointer< PackagesPage > m_widget;
    QTranslator m_translator;
    QString m_loadedLocale;
    bool m_translatorInstalled = false;
};

CALAMARES_PLUGIN_FACTORY_DECLARATION( PackagesViewStepFactory )

#endif  // LSD_PACKAGES_VIEWSTEP_H
