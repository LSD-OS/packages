/* === LSD_OS Calamares Network Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef LSD_NETWORK_PAGE_H
#define LSD_NETWORK_PAGE_H

#include "network/Manager.h"

#include <QList>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QString>
#include <QWidget>

#include <memory>

class QButtonGroup;
class QCheckBox;
class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QNetworkReply;
class QPushButton;
class QRadioButton;
class QTemporaryFile;

struct WifiNetworkInfo
{
    QString ssid;
    int signal = 0;
    QString security;
    bool active = false;
};

class NetworkPage : public QWidget
{
    Q_OBJECT

public:
    enum class Mode
    {
        Wired,
        Wifi,
        Offline
    };

    enum class InternetStatus
    {
        Unknown,
        Checking,
        Reachable,
        Unreachable
    };

    explicit NetworkPage( QWidget* parent = nullptr );
    ~NetworkPage() override;

    void refreshDevices();
    void retranslate();

    Mode selectedMode() const;
    bool isConnected() const;
    InternetStatus internetStatus() const;
    bool canProceed() const;
    QString summaryText() const;

    static QProcessEnvironment nmcliEnvironment();

signals:
    void statusChanged();

private slots:
    void onModeChanged();
    void onConnectWired();
    void onScanWifi();
    void onWifiSelectionChanged();
    void onConnectWifi();
    void onShowPasswordToggled( bool checked );
    void onActionProcessError( QProcess::ProcessError error );
    void onActionProcessFinished( int exitCode, QProcess::ExitStatus exitStatus );
    void onScanProcessError( QProcess::ProcessError error );
    void onScanProcessFinished( int exitCode, QProcess::ExitStatus exitStatus );

private:
    void clearWifiPasswdFile();
    void deleteConnectionByUuid( const QString& uuid );
    void setupUi();
    void updateUiState();
    void updateStatusBanner();
    void detectNetworkDevices();
    void startInternetCheck();
    void cancelInternetCheck();
    void populateWifiList( const QString& nmcliOutput );
    static QStringList splitNmcliEscaped( const QString& line );

    QLabel* m_titleLabel = nullptr;
    QLabel* m_subtitleLabel = nullptr;
    QLabel* m_statusBanner = nullptr;

    QButtonGroup* m_modeGroup = nullptr;
    QRadioButton* m_wiredRadio = nullptr;
    QLabel* m_wiredInfoLabel = nullptr;
    QPushButton* m_wiredConnectBtn = nullptr;

    QRadioButton* m_wifiRadio = nullptr;
    QLabel* m_wifiInfoLabel = nullptr;
    QFrame* m_wifiPanel = nullptr;
    QPushButton* m_scanBtn = nullptr;
    QListWidget* m_wifiList = nullptr;
    QLabel* m_passwordLabel = nullptr;
    QLineEdit* m_passwordEdit = nullptr;
    QCheckBox* m_showPasswordCheck = nullptr;
    QPushButton* m_wifiConnectBtn = nullptr;

    QRadioButton* m_offlineRadio = nullptr;
    QLabel* m_offlineInfoLabel = nullptr;

    QProcess* m_actionProcess = nullptr;
    QProcess* m_scanProcess = nullptr;
    Calamares::Network::Manager m_netManager;
    QPointer< QNetworkReply > m_internetCheckReply;
    InternetStatus m_internetStatus = InternetStatus::Unknown;

    bool m_hasWiredDevice = false;
    bool m_wiredConnected = false;
    QString m_wiredDevice;

    bool m_hasWifiDevice = false;
    bool m_wifiConnected = false;
    QString m_wifiDevice;
    QString m_activeWifiSsid;

    bool m_busy = false;
    bool m_initialSelectionDone = false;
    QString m_lastError;
    std::unique_ptr< QTemporaryFile > m_wifiPasswdFile;
    QString m_pendingWifiConnUuid;
    QList< WifiNetworkInfo > m_wifiNetworks;
};

#endif  // LSD_NETWORK_PAGE_H
