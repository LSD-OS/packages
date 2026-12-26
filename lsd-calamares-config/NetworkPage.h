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
#include <QStringList>
#include <QUrl>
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
class QTimer;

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
    void onRetryInternetCheck();
    void onDetectProcessError( QProcess::ProcessError error );
    void onDetectProcessFinished( int exitCode, QProcess::ExitStatus exitStatus );
    void onDetectTimeout();
    void onActionProcessError( QProcess::ProcessError error );
    void onActionProcessFinished( int exitCode, QProcess::ExitStatus exitStatus );
    void onActionTimeout();
    void onScanProcessError( QProcess::ProcessError error );
    void onScanProcessFinished( int exitCode, QProcess::ExitStatus exitStatus );
    void onScanTimeout();

private:
    enum class ActionStage
    {
        None,
        ConnectWired,
        WifiAddProfile,
        WifiUp,
        WifiConnectOpen,
        WifiEnableAutoconnect,
        WifiPruneStaleList,
        WifiPruneStaleDelete,
        WifiCleanupUuid
    };

    enum class ConnectionError
    {
        None,
        NmcliStartFailed,
        PasswdFileFailed,
        ProfileCreateFailed,
        InvalidPassword,
        NetworkNotFound,
        ConnectionTimeout,
        DeviceUnavailable,
        EnterpriseNotSupported,
        GenericExitCode
    };

    void clearWifiPasswdFile();
    void detachDeleteConnectionByUuid( const QString& uuid );
    void setupUi();
    void updateUiState();
    void updateStatusBanner();
    void detectNetworkDevices( bool checkInternet );
    void parseNetworkDevicesOutput( const QString& output );
    void finishDetectNetworkDevices();
    void startInternetCheck();
    void tryNextInternetCheckUrl();
    void cancelInternetCheck();
    void populateWifiList( const QString& nmcliOutput );
    void rebuildWifiListWidget();
    void setNmcliError( const QString& stderrText, int exitCode );
    QString formatConnectionError() const;
    static bool isEnterpriseSecurity( const QString& security );
    static bool isPasswordProtected( const QString& security );
    static QStringList splitNmcliEscaped( const QString& line );

    QLabel* m_titleLabel = nullptr;
    QLabel* m_subtitleLabel = nullptr;
    QLabel* m_statusBanner = nullptr;
    QPushButton* m_retryInternetBtn = nullptr;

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

    QProcess* m_detectProcess = nullptr;
    QTimer* m_detectTimeout = nullptr;
    QProcess* m_actionProcess = nullptr;
    QTimer* m_actionTimeout = nullptr;
    QProcess* m_scanProcess = nullptr;
    QTimer* m_scanTimeout = nullptr;
    Calamares::Network::Manager m_netManager;
    QPointer< QNetworkReply > m_internetCheckReply;
    QList< QUrl > m_internetCheckUrls;
    int m_internetCheckUrlIndex = 0;
    InternetStatus m_internetStatus = InternetStatus::Unknown;

    bool m_hasWiredDevice = false;
    bool m_wiredConnected = false;
    QString m_wiredDevice;

    bool m_hasWifiDevice = false;
    bool m_wifiConnected = false;
    QString m_wifiDevice;
    QString m_activeWifiSsid;

    bool m_busy = false;
    bool m_actionTimedOut = false;
    bool m_scanTimedOut = false;
    bool m_initialSelectionDone = false;
    bool m_checkInternetAfterDetect = false;
    bool m_detectPending = false;
    bool m_detectPendingCheckInternet = false;

    ActionStage m_actionStage = ActionStage::None;
    ConnectionError m_lastError = ConnectionError::None;
    int m_lastErrorCode = 0;

    std::unique_ptr< QTemporaryFile > m_wifiPasswdFile;
    QString m_pendingWifiConnUuid;
    QString m_pendingWifiSsid;
    bool m_pendingWifiConnSucceeded = false;
    QStringList m_pendingWifiAddArgs;
    QStringList m_pendingWifiUpArgs;
    QList< WifiNetworkInfo > m_wifiNetworks;
};

#endif  // LSD_NETWORK_PAGE_H
