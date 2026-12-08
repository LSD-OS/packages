/* === LSD_OS Calamares Network Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef LSD_NETWORK_VIEWSTEP_H
#define LSD_NETWORK_VIEWSTEP_H

#include "DllMacro.h"
#include "utils/PluginFactory.h"
#include "viewpages/ViewStep.h"

#include <QPointer>
#include <QString>
#include <QTranslator>
#include <QVariantMap>

class NetworkPage;

class PLUGINDLLEXPORT NetworkViewStep : public Calamares::ViewStep
{
    Q_OBJECT

public:
    explicit NetworkViewStep( QObject* parent = nullptr );
    ~NetworkViewStep() override;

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
    void onPageStatusChanged();
    void onLanguageChanged();

private:
    void loadModuleTranslator();
    void applyNetworkStateToGlobalStorage();

    QPointer< NetworkPage > m_widget;
    QTranslator m_translator;
    QString m_loadedLocale;
    bool m_translatorInstalled = false;
};

CALAMARES_PLUGIN_FACTORY_DECLARATION( NetworkViewStepFactory )

#endif  // LSD_NETWORK_VIEWSTEP_H
