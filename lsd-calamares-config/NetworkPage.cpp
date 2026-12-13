/* === LSD_OS Calamares Network Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "NetworkPage.h"

#include "utils/Logger.h"
#include "utils/Retranslator.h"

#include <QButtonGroup>
#include <QByteArray>
#include <QCheckBox>
#include <QDir>
#include <QFileDevice>
#include <QFrame>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QNetworkReply>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QTemporaryFile>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <chrono>

QProcessEnvironment NetworkPage::nmcliEnvironment()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert( QStringLiteral( "LC_ALL" ), QStringLiteral( "C" ) );
    env.insert( QStringLiteral( "LANG" ), QStringLiteral( "C" ) );
    env.remove( QStringLiteral( "LANGUAGE" ) );
    return env;
}

NetworkPage::NetworkPage( QWidget* parent )
    : QWidget( parent )
    , m_detectProcess( new QProcess( this ) )
    , m_detectTimeout( new QTimer( this ) )
    , m_actionProcess( new QProcess( this ) )
    , m_scanProcess( new QProcess( this ) )
{
    setupUi();

    const QProcessEnvironment env = nmcliEnvironment();
    m_detectProcess->setProcessEnvironment( env );
    m_actionProcess->setProcessEnvironment( env );
    m_scanProcess->setProcessEnvironment( env );

    m_detectTimeout->setSingleShot( true );
    m_detectTimeout->setInterval( 4000 );
    connect( m_detectTimeout, &QTimer::timeout, this, &NetworkPage::onDetectTimeout );

    connect( m_detectProcess, &QProcess::errorOccurred, this, &NetworkPage::onDetectProcessError );
    connect( m_detectProcess,
             QOverload< int, QProcess::ExitStatus >::of( &QProcess::finished ),
             this,
             &NetworkPage::onDetectProcessFinished );
    connect( m_actionProcess, &QProcess::errorOccurred, this, &NetworkPage::onActionProcessError );
    connect( m_actionProcess,
             QOverload< int, QProcess::ExitStatus >::of( &QProcess::finished ),
             this,
             &NetworkPage::onActionProcessFinished );
    connect( m_scanProcess, &QProcess::errorOccurred, this, &NetworkPage::onScanProcessError );
    connect( m_scanProcess,
             QOverload< int, QProcess::ExitStatus >::of( &QProcess::finished ),
             this,
             &NetworkPage::onScanProcessFinished );

    CALAMARES_RETRANSLATE( retranslate(); );

    retranslate();
}

NetworkPage::~NetworkPage()
{
    if ( m_detectTimeout )
    {
        m_detectTimeout->stop();
    }
    auto stopProcess = []( QProcess* proc ) {
        if ( !proc )
        {
            return;
        }
        proc->disconnect();
        if ( proc->state() != QProcess::NotRunning )
        {
            proc->terminate();
            if ( !proc->waitForFinished( 500 ) )
            {
                proc->kill();
                proc->waitForFinished( 500 );
            }
        }
    };
    stopProcess( m_detectProcess );
    stopProcess( m_actionProcess );
    stopProcess( m_scanProcess );
    cancelInternetCheck();
    clearWifiPasswdFile();
    if ( !m_pendingWifiConnUuid.isEmpty() && !m_pendingWifiConnSucceeded )
    {
        detachDeleteConnectionByUuid( m_pendingWifiConnUuid );
    }
    m_pendingWifiConnUuid.clear();
}

void NetworkPage::setupUi()
{
    auto* mainLayout = new QVBoxLayout( this );
    mainLayout->setContentsMargins( 24, 16, 24, 16 );
    mainLayout->setSpacing( 12 );

    m_titleLabel = new QLabel( this );
    QFont titleFont = m_titleLabel->font();
    titleFont.setPointSize( titleFont.pointSize() + 4 );
    titleFont.setBold( true );
    m_titleLabel->setFont( titleFont );
    mainLayout->addWidget( m_titleLabel );

    m_subtitleLabel = new QLabel( this );
    m_subtitleLabel->setWordWrap( true );
    mainLayout->addWidget( m_subtitleLabel );

    m_statusBanner = new QLabel( this );
    m_statusBanner->setWordWrap( true );
    m_statusBanner->setFrameShape( QFrame::StyledPanel );
    m_statusBanner->setContentsMargins( 10, 8, 10, 8 );
    mainLayout->addWidget( m_statusBanner );

    m_modeGroup = new QButtonGroup( this );

    // 1. Wired connection
    m_wiredRadio = new QRadioButton( this );
    QFont radioFont = m_wiredRadio->font();
    radioFont.setBold( true );
    m_wiredRadio->setFont( radioFont );
    m_modeGroup->addButton( m_wiredRadio );
    mainLayout->addWidget( m_wiredRadio );

    auto* wiredRow = new QHBoxLayout();
    wiredRow->setContentsMargins( 24, 0, 0, 0 );
    m_wiredInfoLabel = new QLabel( this );
    m_wiredInfoLabel->setWordWrap( true );
    wiredRow->addWidget( m_wiredInfoLabel, 1 );

    m_wiredConnectBtn = new QPushButton( this );
    wiredRow->addWidget( m_wiredConnectBtn );
    mainLayout->addLayout( wiredRow );

    // 2. Wi-Fi connection
    m_wifiRadio = new QRadioButton( this );
    m_wifiRadio->setFont( radioFont );
    m_modeGroup->addButton( m_wifiRadio );
    mainLayout->addWidget( m_wifiRadio );

    auto* wifiInfoRow = new QHBoxLayout();
    wifiInfoRow->setContentsMargins( 24, 0, 0, 0 );
    m_wifiInfoLabel = new QLabel( this );
    m_wifiInfoLabel->setWordWrap( true );
    wifiInfoRow->addWidget( m_wifiInfoLabel, 1 );
    mainLayout->addLayout( wifiInfoRow );

    m_wifiPanel = new QFrame( this );
    m_wifiPanel->setFrameShape( QFrame::StyledPanel );
    auto* wifiPanelLayout = new QVBoxLayout( m_wifiPanel );
    wifiPanelLayout->setContentsMargins( 12, 10, 12, 10 );
    wifiPanelLayout->setSpacing( 8 );

    auto* scanRow = new QHBoxLayout();
    scanRow->addStretch();
    m_scanBtn = new QPushButton( m_wifiPanel );
    scanRow->addWidget( m_scanBtn );
    wifiPanelLayout->addLayout( scanRow );

    m_wifiList = new QListWidget( m_wifiPanel );
    m_wifiList->setMinimumHeight( 130 );
    m_wifiList->setSelectionMode( QAbstractItemView::SingleSelection );
    wifiPanelLayout->addWidget( m_wifiList );

    auto* passRow = new QHBoxLayout();
    m_passwordLabel = new QLabel( m_wifiPanel );
    passRow->addWidget( m_passwordLabel );

    m_passwordEdit = new QLineEdit( m_wifiPanel );
    m_passwordEdit->setEchoMode( QLineEdit::Password );
    passRow->addWidget( m_passwordEdit, 1 );

    m_showPasswordCheck = new QCheckBox( m_wifiPanel );
    passRow->addWidget( m_showPasswordCheck );

    m_wifiConnectBtn = new QPushButton( m_wifiPanel );
    passRow->addWidget( m_wifiConnectBtn );
    wifiPanelLayout->addLayout( passRow );

    auto* wifiPanelWrapper = new QHBoxLayout();
    wifiPanelWrapper->setContentsMargins( 24, 0, 0, 0 );
    wifiPanelWrapper->addWidget( m_wifiPanel );
    mainLayout->addLayout( wifiPanelWrapper );

    // 3. Offline mode
    m_offlineRadio = new QRadioButton( this );
    m_offlineRadio->setFont( radioFont );
    m_modeGroup->addButton( m_offlineRadio );
    mainLayout->addWidget( m_offlineRadio );

    auto* offlineDescRow = new QHBoxLayout();
    offlineDescRow->setContentsMargins( 24, 0, 0, 0 );
    m_offlineInfoLabel = new QLabel( this );
    m_offlineInfoLabel->setWordWrap( true );
    offlineDescRow->addWidget( m_offlineInfoLabel, 1 );
    mainLayout->addLayout( offlineDescRow );

    mainLayout->addStretch();

    connect( m_wiredRadio, &QRadioButton::toggled, this, &NetworkPage::onModeChanged );
    connect( m_wifiRadio, &QRadioButton::toggled, this, &NetworkPage::onModeChanged );
    connect( m_offlineRadio, &QRadioButton::toggled, this, &NetworkPage::onModeChanged );
    connect( m_wiredConnectBtn, &QPushButton::clicked, this, &NetworkPage::onConnectWired );
    connect( m_scanBtn, &QPushButton::clicked, this, &NetworkPage::onScanWifi );
    connect( m_wifiList, &QListWidget::itemSelectionChanged, this, &NetworkPage::onWifiSelectionChanged );
    connect( m_wifiConnectBtn, &QPushButton::clicked, this, &NetworkPage::onConnectWifi );
    connect( m_passwordEdit, &QLineEdit::returnPressed, this, &NetworkPage::onConnectWifi );
    connect( m_showPasswordCheck, &QCheckBox::toggled, this, &NetworkPage::onShowPasswordToggled );
}

bool NetworkPage::isEnterpriseSecurity( const QString& security )
{
    return security.contains( QStringLiteral( "802.1X" ), Qt::CaseInsensitive )
        || security.contains( QStringLiteral( "EAP" ), Qt::CaseInsensitive );
}

QStringList NetworkPage::splitNmcliEscaped( const QString& line )
{
    QStringList fields;
    QString current;
    bool escaped = false;
    for ( const QChar ch : line )
    {
        if ( escaped )
        {
            current.append( ch );
            escaped = false;
        }
        else if ( ch == QLatin1Char( '\\' ) )
        {
            escaped = true;
        }
        else if ( ch == QLatin1Char( ':' ) )
        {
            fields.append( current );
            current.clear();
        }
        else
        {
            current.append( ch );
        }
    }
    fields.append( current );
    return fields;
}

void NetworkPage::detectNetworkDevices( bool checkInternet )
{
    if ( m_detectProcess->state() != QProcess::NotRunning )
    {
        m_detectPending = true;
        m_detectPendingCheckInternet = m_detectPendingCheckInternet || checkInternet;
        return;
    }

    m_checkInternetAfterDetect = checkInternet;
    m_detectTimeout->start();
    m_detectProcess->start( QStringLiteral( "nmcli" ),
                            { QStringLiteral( "-t" ),
                              QStringLiteral( "-f" ),
                              QStringLiteral( "DEVICE,TYPE,STATE,CONNECTION" ),
                              QStringLiteral( "device" ),
                              QStringLiteral( "status" ) } );
}

void NetworkPage::parseNetworkDevicesOutput( const QString& output )
{
    m_hasWiredDevice = false;
    m_wiredConnected = false;
    m_wiredDevice.clear();

    m_hasWifiDevice = false;
    m_wifiConnected = false;
    m_wifiDevice.clear();
    m_activeWifiSsid.clear();

    const QStringList lines = output.split( QLatin1Char( '\n' ), Qt::SkipEmptyParts );
    for ( const QString& line : lines )
    {
        const QStringList cols = splitNmcliEscaped( line.trimmed() );
        if ( cols.size() < 4 )
        {
            continue;
        }
        const QString dev = cols.at( 0 );
        const QString type = cols.at( 1 );
        const QString state = cols.at( 2 );
        const QString conn = cols.at( 3 );

        if ( type == QStringLiteral( "ethernet" ) )
        {
            if ( !m_hasWiredDevice || state == QStringLiteral( "connected" ) )
            {
                m_hasWiredDevice = true;
                m_wiredDevice = dev;
                if ( state == QStringLiteral( "connected" ) )
                {
                    m_wiredConnected = true;
                }
            }
        }
        else if ( type == QStringLiteral( "wifi" ) )
        {
            if ( !m_hasWifiDevice || state == QStringLiteral( "connected" ) )
            {
                m_hasWifiDevice = true;
                m_wifiDevice = dev;
                if ( state == QStringLiteral( "connected" ) )
                {
                    m_wifiConnected = true;
                    m_activeWifiSsid = conn;
                }
            }
        }
    }
}

void NetworkPage::onDetectTimeout()
{
    if ( m_detectProcess->state() != QProcess::NotRunning )
    {
        cWarning() << "lsdnetwork: nmcli device status timed out";
        m_detectProcess->kill();
    }
}

void NetworkPage::onDetectProcessError( QProcess::ProcessError error )
{
    if ( error == QProcess::FailedToStart )
    {
        m_detectTimeout->stop();
        cWarning() << "lsdnetwork: failed to start nmcli device status:" << m_detectProcess->errorString();
        parseNetworkDevicesOutput( QString() );
        finishDetectNetworkDevices();
    }
}

void NetworkPage::onDetectProcessFinished( int exitCode, QProcess::ExitStatus exitStatus )
{
    m_detectTimeout->stop();
    if ( exitStatus == QProcess::NormalExit && exitCode == 0 )
    {
        parseNetworkDevicesOutput( QString::fromUtf8( m_detectProcess->readAllStandardOutput() ) );
    }
    else
    {
        cWarning() << "lsdnetwork: nmcli device status failed:"
                   << QString::fromUtf8( m_detectProcess->readAllStandardError() ).trimmed();
        parseNetworkDevicesOutput( QString() );
    }
    finishDetectNetworkDevices();
}

void NetworkPage::finishDetectNetworkDevices()
{
    {
        const QSignalBlocker blockWired( m_wiredRadio );
        const QSignalBlocker blockWifi( m_wifiRadio );
        const QSignalBlocker blockOffline( m_offlineRadio );

        if ( !m_initialSelectionDone )
        {
            m_initialSelectionDone = true;
            if ( m_hasWiredDevice && m_wiredConnected )
            {
                m_wiredRadio->setChecked( true );
            }
            else if ( m_hasWifiDevice && m_wifiConnected )
            {
                m_wifiRadio->setChecked( true );
            }
            else
            {
                m_offlineRadio->setChecked( true );
            }
        }
        else
        {
            if ( m_wiredRadio->isChecked() && !m_hasWiredDevice )
            {
                m_offlineRadio->setChecked( true );
            }
            else if ( m_wifiRadio->isChecked() && !m_hasWifiDevice )
            {
                m_offlineRadio->setChecked( true );
            }
        }
    }

    if ( m_wiredConnected || m_wifiConnected )
    {
        if ( m_checkInternetAfterDetect || m_internetStatus == InternetStatus::Unknown )
        {
            startInternetCheck();
        }
    }
    else
    {
        cancelInternetCheck();
        m_internetStatus = InternetStatus::Unknown;
    }

    updateUiState();

    if ( m_hasWifiDevice && m_wifiRadio->isChecked() && m_wifiNetworks.isEmpty() && !m_busy )
    {
        onScanWifi();
    }

    emit statusChanged();

    if ( m_detectPending )
    {
        const bool nextCheckInternet = m_detectPendingCheckInternet;
        m_detectPending = false;
        m_detectPendingCheckInternet = false;
        detectNetworkDevices( nextCheckInternet );
    }
}

void NetworkPage::cancelInternetCheck()
{
    if ( m_internetCheckReply )
    {
        QNetworkReply* reply = m_internetCheckReply;
        m_internetCheckReply.clear();
        reply->abort();
        reply->deleteLater();
    }
}

void NetworkPage::startInternetCheck()
{
    cancelInternetCheck();

    const QVector< QUrl > urls = Calamares::Network::Manager::getCheckInternetUrls();
    const QUrl checkUrl = urls.isEmpty() ? QUrl( QStringLiteral( "https://archlinux.org" ) ) : urls.constFirst();

    m_internetStatus = InternetStatus::Checking;
    const Calamares::Network::RequestOptions options( Calamares::Network::RequestOptions::FollowRedirect,
                                                      std::chrono::milliseconds( 3000 ) );
    QNetworkReply* reply = m_netManager.asynchronousGet( checkUrl, options );
    if ( !reply )
    {
        m_internetStatus = InternetStatus::Unreachable;
        updateStatusBanner();
        emit statusChanged();
        return;
    }

    m_internetCheckReply = reply;
    connect( reply, &QNetworkReply::finished, this, [this, reply]() {
        if ( m_internetCheckReply != reply )
        {
            reply->deleteLater();
            return;
        }
        const bool ok = ( reply->error() == QNetworkReply::NoError );
        m_internetCheckReply.clear();
        reply->deleteLater();
        m_internetStatus = ok ? InternetStatus::Reachable : InternetStatus::Unreachable;
        updateStatusBanner();
        emit statusChanged();
    } );
}

NetworkPage::InternetStatus NetworkPage::internetStatus() const
{
    return m_internetStatus;
}

void NetworkPage::refreshDevices()
{
    detectNetworkDevices( true );
}

void NetworkPage::retranslate()
{
    m_titleLabel->setText( tr( "Internet Connection" ) );
    m_subtitleLabel->setText(
        tr( "Connect to the internet to select optional Development and Gaming applications, or continue offline with the base system." ) );
    m_wiredRadio->setText( tr( "Use wired connection" ) );
    m_wiredConnectBtn->setText( tr( "Connect" ) );
    m_offlineRadio->setText( tr( "Do not connect to the internet" ) );
    m_offlineInfoLabel->setText(
        tr( "Install offline using only the base packages included in the ISO. Optional online packages will not be installed." ) );
    m_scanBtn->setText( tr( "Refresh networks" ) );
    m_passwordLabel->setText( tr( "Password:" ) );
    m_passwordEdit->setPlaceholderText( tr( "Enter Wi-Fi password" ) );
    m_showPasswordCheck->setText( tr( "Show password" ) );
    m_wifiConnectBtn->setText( tr( "Connect" ) );

    rebuildWifiListWidget();
    updateUiState();
}

void NetworkPage::updateUiState()
{
    m_wiredRadio->setEnabled( m_hasWiredDevice && !m_busy );
    if ( !m_hasWiredDevice )
    {
        m_wiredInfoLabel->setText( tr( "No wired network interface detected." ) );
        m_wiredConnectBtn->setVisible( false );
    }
    else if ( m_wiredConnected )
    {
        m_wiredInfoLabel->setText( tr( "Connected via %1" ).arg( m_wiredDevice ) );
        m_wiredConnectBtn->setVisible( false );
    }
    else
    {
        m_wiredInfoLabel->setText( tr( "Interface %1 detected (disconnected)" ).arg( m_wiredDevice ) );
        m_wiredConnectBtn->setVisible( m_wiredRadio->isChecked() );
        m_wiredConnectBtn->setEnabled( !m_busy );
    }

    if ( !m_hasWifiDevice )
    {
        m_wifiRadio->setText( tr( "No Wi-Fi devices detected" ) );
        m_wifiRadio->setEnabled( false );
        m_wifiInfoLabel->setVisible( false );
        m_wifiPanel->setVisible( false );
    }
    else
    {
        m_wifiRadio->setText( tr( "Wi-Fi connection" ) );
        m_wifiRadio->setEnabled( !m_busy );
        m_wifiInfoLabel->setVisible( true );
        if ( m_wifiConnected && !m_activeWifiSsid.isEmpty() )
        {
            m_wifiInfoLabel->setText( tr( "Connected to Wi-Fi network: %1" ).arg( m_activeWifiSsid ) );
        }
        else
        {
            m_wifiInfoLabel->setText( tr( "Select a Wi-Fi network below and click Connect." ) );
        }
        m_wifiPanel->setVisible( m_wifiRadio->isChecked() );
        m_wifiPanel->setEnabled( !m_busy );
    }

    m_offlineRadio->setEnabled( !m_busy );
    onWifiSelectionChanged();
    updateStatusBanner();
}

QString NetworkPage::formatConnectionError() const
{
    switch ( m_lastError )
    {
    case ConnectionError::None:
        return QString();
    case ConnectionError::NmcliStartFailed:
        return tr( "Failed to start NetworkManager CLI (nmcli)." );
    case ConnectionError::PasswdFileFailed:
        return tr( "Failed to prepare temporary credentials file." );
    case ConnectionError::ProfileCreateFailed:
        return tr( "Failed to create Wi-Fi connection profile." );
    case ConnectionError::InvalidPassword:
        return tr( "Authentication failed. Please check the Wi-Fi password." );
    case ConnectionError::NetworkNotFound:
        return tr( "The selected Wi-Fi network could not be found." );
    case ConnectionError::ConnectionTimeout:
        return tr( "The connection attempt timed out." );
    case ConnectionError::DeviceUnavailable:
        return tr( "The network device is unavailable." );
    case ConnectionError::EnterpriseNotSupported:
        return tr( "Enterprise Wi-Fi (802.1X) is not supported here. Please connect using the desktop network manager." );
    case ConnectionError::GenericExitCode:
        return tr( "Network manager exited with code %1." ).arg( m_lastErrorCode );
    }
    return tr( "Network manager exited with code %1." ).arg( m_lastErrorCode );
}

void NetworkPage::setNmcliError( const QString& stderrText, int exitCode )
{
    m_lastErrorCode = exitCode;
    const QString lower = stderrText.toLower();
    if ( lower.contains( QStringLiteral( "secrets were required" ) )
         || lower.contains( QStringLiteral( "802-11-wireless-security" ) )
         || lower.contains( QStringLiteral( "authentication" ) )
         || ( lower.contains( QStringLiteral( "invalid" ) )
              && ( lower.contains( QStringLiteral( "psk" ) ) || lower.contains( QStringLiteral( "key" ) )
                   || lower.contains( QStringLiteral( "password" ) ) ) ) )
    {
        m_lastError = ConnectionError::InvalidPassword;
    }
    else if ( lower.contains( QStringLiteral( "no network with ssid" ) )
              || lower.contains( QStringLiteral( "not found" ) ) )
    {
        m_lastError = ConnectionError::NetworkNotFound;
    }
    else if ( lower.contains( QStringLiteral( "timeout" ) ) || lower.contains( QStringLiteral( "timed out" ) ) )
    {
        m_lastError = ConnectionError::ConnectionTimeout;
    }
    else if ( lower.contains( QStringLiteral( "no suitable device" ) )
              || lower.contains( QStringLiteral( "unavailable" ) )
              || lower.contains( QStringLiteral( "not managed" ) ) )
    {
        m_lastError = ConnectionError::DeviceUnavailable;
    }
    else
    {
        m_lastError = ConnectionError::GenericExitCode;
    }
}

void NetworkPage::updateStatusBanner()
{
    if ( m_busy )
    {
        if ( m_scanProcess->state() != QProcess::NotRunning )
        {
            m_statusBanner->setText( tr( "Scanning for Wi-Fi networks..." ) );
        }
        else
        {
            m_statusBanner->setText( tr( "Connecting to network..." ) );
        }
        return;
    }

    if ( m_lastError != ConnectionError::None )
    {
        m_statusBanner->setText( tr( "Connection failed: %1" ).arg( formatConnectionError() ) );
        return;
    }

    if ( selectedMode() == Mode::Offline )
    {
        m_statusBanner->setText( tr( "Status: Offline installation selected." ) );
        return;
    }

    if ( isConnected() && m_internetStatus == InternetStatus::Reachable )
    {
        m_statusBanner->setText( tr( "Status: Connected to the internet." ) );
    }
    else if ( isConnected() && ( m_internetStatus == InternetStatus::Checking || m_internetStatus == InternetStatus::Unknown ) )
    {
        m_statusBanner->setText( tr( "Status: Checking internet connection..." ) );
    }
    else if ( isConnected() && m_internetStatus == InternetStatus::Unreachable )
    {
        m_statusBanner->setText( tr( "Status: Connected to local network, but no internet access." ) );
    }
    else
    {
        m_statusBanner->setText( tr( "Status: Not connected. Connect to a network or choose offline installation." ) );
    }
}

NetworkPage::Mode NetworkPage::selectedMode() const
{
    if ( m_wiredRadio->isChecked() )
    {
        return Mode::Wired;
    }
    if ( m_wifiRadio->isChecked() )
    {
        return Mode::Wifi;
    }
    return Mode::Offline;
}

bool NetworkPage::isConnected() const
{
    switch ( selectedMode() )
    {
    case Mode::Wired:
        return m_wiredConnected;
    case Mode::Wifi:
        return m_wifiConnected;
    case Mode::Offline:
        return false;
    }
    return false;
}

bool NetworkPage::canProceed() const
{
    if ( m_busy )
    {
        return false;
    }
    if ( selectedMode() == Mode::Offline )
    {
        return true;
    }
    return isConnected() && m_internetStatus == InternetStatus::Reachable;
}

QString NetworkPage::summaryText() const
{
    if ( selectedMode() == Mode::Offline || !isConnected() || m_internetStatus != InternetStatus::Reachable )
    {
        return tr( "Offline installation (no internet connection)." );
    }
    switch ( selectedMode() )
    {
    case Mode::Wired:
        return tr( "Online installation using wired connection (%1)." ).arg( m_wiredDevice );
    case Mode::Wifi:
        return tr( "Online installation using Wi-Fi (%1)." ).arg( m_activeWifiSsid );
    case Mode::Offline:
        break;
    }
    return tr( "Offline installation (no internet connection)." );
}

void NetworkPage::onModeChanged()
{
    m_lastError = ConnectionError::None;
    m_lastErrorCode = 0;
    updateUiState();

    if ( m_wifiRadio->isChecked() && m_hasWifiDevice && m_wifiNetworks.isEmpty() && !m_busy )
    {
        onScanWifi();
    }

    emit statusChanged();
}

void NetworkPage::onConnectWired()
{
    if ( !m_hasWiredDevice || m_wiredDevice.isEmpty() || m_busy )
    {
        return;
    }
    clearWifiPasswdFile();
    m_pendingWifiConnUuid.clear();
    m_pendingWifiConnSucceeded = false;
    m_lastError = ConnectionError::None;
    m_lastErrorCode = 0;
    m_busy = true;
    m_actionStage = ActionStage::ConnectWired;
    updateUiState();
    emit statusChanged();

    m_actionProcess->start( QStringLiteral( "nmcli" ),
                            { QStringLiteral( "device" ), QStringLiteral( "connect" ), m_wiredDevice } );
}

void NetworkPage::onScanWifi()
{
    if ( !m_hasWifiDevice || m_busy )
    {
        return;
    }
    m_lastError = ConnectionError::None;
    m_lastErrorCode = 0;
    m_busy = true;
    updateUiState();
    emit statusChanged();

    m_scanProcess->start( QStringLiteral( "nmcli" ),
                          { QStringLiteral( "-t" ),
                            QStringLiteral( "-f" ),
                            QStringLiteral( "ACTIVE,SSID,SIGNAL,SECURITY" ),
                            QStringLiteral( "device" ),
                            QStringLiteral( "wifi" ),
                            QStringLiteral( "list" ),
                            QStringLiteral( "--rescan" ),
                            QStringLiteral( "yes" ) } );
}

void NetworkPage::populateWifiList( const QString& nmcliOutput )
{
    QHash< QString, WifiNetworkInfo > bySsid;
    const QStringList lines = nmcliOutput.split( QLatin1Char( '\n' ), Qt::SkipEmptyParts );
    for ( const QString& line : lines )
    {
        const QStringList cols = splitNmcliEscaped( line.trimmed() );
        if ( cols.size() < 4 )
        {
            continue;
        }
        const bool active = ( cols.at( 0 ) == QStringLiteral( "yes" ) );
        const QString ssid = cols.at( 1 ).trimmed();
        const int signal = cols.at( 2 ).toInt();
        const QString security = cols.at( 3 ).trimmed();

        if ( ssid.isEmpty() )
        {
            continue;
        }

        if ( !bySsid.contains( ssid ) )
        {
            WifiNetworkInfo info;
            info.ssid = ssid;
            info.signal = signal;
            info.security = security;
            info.active = active;
            bySsid.insert( ssid, info );
        }
        else
        {
            auto& existing = bySsid[ ssid ];
            if ( active && !existing.active )
            {
                existing.signal = signal;
                existing.security = security;
                existing.active = true;
            }
            else if ( active == existing.active && signal > existing.signal )
            {
                existing.signal = signal;
                existing.security = security;
            }
        }
    }

    m_wifiNetworks = bySsid.values();
    std::sort( m_wifiNetworks.begin(),
               m_wifiNetworks.end(),
               []( const WifiNetworkInfo& a, const WifiNetworkInfo& b ) {
                   if ( a.active != b.active )
                   {
                       return a.active > b.active;
                   }
                   return a.signal > b.signal;
               } );

    rebuildWifiListWidget();
}

void NetworkPage::rebuildWifiListWidget()
{
    if ( !m_wifiList )
    {
        return;
    }

    QString selectedSsid;
    if ( auto* cur = m_wifiList->currentItem() )
    {
        selectedSsid = cur->data( Qt::UserRole + 1 ).toString();
    }

    const QSignalBlocker blocker( m_wifiList );
    m_wifiList->clear();
    QListWidgetItem* itemToSelect = nullptr;
    for ( int i = 0; i < m_wifiNetworks.size(); ++i )
    {
        const auto& net = m_wifiNetworks.at( i );
        const bool isSecured = !net.security.isEmpty() && net.security != QStringLiteral( "--" );
        const QString secLabel = isSecured ? net.security : tr( "Open" );
        QString label = QStringLiteral( "%1  (%2% | %3)" ).arg( net.ssid ).arg( net.signal ).arg( secLabel );
        if ( net.active )
        {
            label += QStringLiteral( "  [%1]" ).arg( tr( "Connected" ) );
        }
        auto* item = new QListWidgetItem( label, m_wifiList );
        item->setData( Qt::UserRole, i );
        item->setData( Qt::UserRole + 1, net.ssid );
        if ( !selectedSsid.isEmpty() && net.ssid == selectedSsid )
        {
            itemToSelect = item;
        }
        else if ( !itemToSelect && net.active )
        {
            itemToSelect = item;
        }
    }
    if ( itemToSelect )
    {
        m_wifiList->setCurrentItem( itemToSelect );
    }
}

void NetworkPage::onWifiSelectionChanged()
{
    auto* item = m_wifiList->currentItem();
    if ( !item )
    {
        m_passwordEdit->setEnabled( false );
        m_showPasswordCheck->setEnabled( false );
        m_wifiConnectBtn->setEnabled( false );
        return;
    }

    const int idx = item->data( Qt::UserRole ).toInt();
    if ( idx < 0 || idx >= m_wifiNetworks.size() )
    {
        m_wifiConnectBtn->setEnabled( false );
        return;
    }

    const auto& net = m_wifiNetworks.at( idx );
    const bool isEnterprise = isEnterpriseSecurity( net.security );
    const bool isSecured = !net.security.isEmpty() && net.security != QStringLiteral( "--" );
    m_passwordEdit->setEnabled( isSecured && !isEnterprise && !m_busy );
    m_showPasswordCheck->setEnabled( isSecured && !isEnterprise && !m_busy );
    m_wifiConnectBtn->setEnabled( !m_busy );
    if ( !isEnterprise && m_lastError == ConnectionError::EnterpriseNotSupported )
    {
        m_lastError = ConnectionError::None;
        m_lastErrorCode = 0;
        updateStatusBanner();
    }
}

void NetworkPage::onConnectWifi()
{
    if ( !m_hasWifiDevice || m_busy )
    {
        return;
    }
    auto* item = m_wifiList->currentItem();
    if ( !item )
    {
        return;
    }
    const int idx = item->data( Qt::UserRole ).toInt();
    if ( idx < 0 || idx >= m_wifiNetworks.size() )
    {
        return;
    }

    const auto& net = m_wifiNetworks.at( idx );
    const bool isSecured = !net.security.isEmpty() && net.security != QStringLiteral( "--" );

    if ( isEnterpriseSecurity( net.security ) )
    {
        m_lastError = ConnectionError::EnterpriseNotSupported;
        m_lastErrorCode = 0;
        updateUiState();
        emit statusChanged();
        return;
    }

    QString password = m_passwordEdit->text();
    password.remove( QLatin1Char( '\r' ) );
    password.remove( QLatin1Char( '\n' ) );
    const bool usePasswdFile = isSecured && !password.isEmpty();

    clearWifiPasswdFile();
    m_pendingWifiConnUuid.clear();
    m_pendingWifiConnSucceeded = false;
    m_pendingWifiAddArgs.clear();
    m_pendingWifiUpArgs.clear();

    if ( usePasswdFile )
    {
        const bool hasWpa1Or2 = net.security.contains( QStringLiteral( "WPA1" ), Qt::CaseInsensitive )
            || net.security.contains( QStringLiteral( "WPA2" ), Qt::CaseInsensitive );
        const bool hasWpa3OrSae = net.security.contains( QStringLiteral( "SAE" ), Qt::CaseInsensitive )
            || net.security.contains( QStringLiteral( "WPA3" ), Qt::CaseInsensitive );
        const bool isWepOnly = net.security.contains( QStringLiteral( "WEP" ), Qt::CaseInsensitive )
            && !net.security.contains( QStringLiteral( "WPA" ), Qt::CaseInsensitive ) && !hasWpa3OrSae;

        QString keyMgmt = QStringLiteral( "wpa-psk" );
        QString secretProp = QStringLiteral( "802-11-wireless-security.psk" );
        if ( isWepOnly )
        {
            keyMgmt = QStringLiteral( "none" );
            secretProp = QStringLiteral( "802-11-wireless-security.wep-key0" );
        }
        else if ( hasWpa3OrSae && !hasWpa1Or2 )
        {
            keyMgmt = QStringLiteral( "sae" );
        }

        // Write password into a 0600 temporary file (never pass secrets via argv or --ask pipe)
        auto tmpFile = std::make_unique< QTemporaryFile >(
            QDir::tempPath() + QStringLiteral( "/lsd-nm-passwd-XXXXXX" ) );
        tmpFile->setAutoRemove( true );
        if ( !tmpFile->open() )
        {
            password.fill( QLatin1Char( '\0' ) );
            m_lastError = ConnectionError::PasswdFileFailed;
            m_lastErrorCode = 0;
            cWarning() << "lsdnetwork: failed to create temporary passwd-file:" << tmpFile->errorString();
            updateUiState();
            emit statusChanged();
            return;
        }
        tmpFile->setPermissions( QFileDevice::ReadOwner | QFileDevice::WriteOwner );

        QByteArray payload = secretProp.toUtf8() + ':' + password.toUtf8() + '\n';
        password.fill( QLatin1Char( '\0' ) );
        const qint64 written = tmpFile->write( payload );
        payload.fill( '\0' );
        payload.clear();
        if ( written < 0 || !tmpFile->flush() )
        {
            m_lastError = ConnectionError::PasswdFileFailed;
            m_lastErrorCode = 0;
            cWarning() << "lsdnetwork: failed to write temporary passwd-file:" << tmpFile->errorString();
            tmpFile->close();
            updateUiState();
            emit statusChanged();
            return;
        }

        const QString connUuid = QUuid::createUuid().toString( QUuid::WithoutBraces );
        m_pendingWifiAddArgs = { QStringLiteral( "connection" ),
                                 QStringLiteral( "add" ),
                                 QStringLiteral( "type" ),
                                 QStringLiteral( "wifi" ),
                                 QStringLiteral( "con-name" ),
                                 net.ssid,
                                 QStringLiteral( "connection.uuid" ),
                                 connUuid,
                                 QStringLiteral( "connection.autoconnect" ),
                                 QStringLiteral( "no" ),
                                 QStringLiteral( "ssid" ),
                                 net.ssid,
                                 QStringLiteral( "wifi-sec.key-mgmt" ),
                                 keyMgmt };
        if ( !m_wifiDevice.isEmpty() )
        {
            m_pendingWifiAddArgs << QStringLiteral( "ifname" ) << m_wifiDevice;
        }

        m_wifiPasswdFile = std::move( tmpFile );
        m_pendingWifiConnUuid = connUuid;

        m_pendingWifiUpArgs = { QStringLiteral( "connection" ),
                                QStringLiteral( "up" ),
                                QStringLiteral( "uuid" ),
                                connUuid };
        if ( !m_wifiDevice.isEmpty() )
        {
            m_pendingWifiUpArgs << QStringLiteral( "ifname" ) << m_wifiDevice;
        }
        m_pendingWifiUpArgs << QStringLiteral( "passwd-file" ) << m_wifiPasswdFile->fileName();

        m_lastError = ConnectionError::None;
        m_lastErrorCode = 0;
        m_busy = true;
        m_actionStage = ActionStage::WifiDeleteStale;
        updateUiState();
        emit statusChanged();

        // Step 1 (async): remove any stale profile with the same SSID name before creating a clean one
        m_actionProcess->start( QStringLiteral( "nmcli" ),
                                { QStringLiteral( "connection" ),
                                  QStringLiteral( "delete" ),
                                  QStringLiteral( "id" ),
                                  net.ssid } );
        return;
    }

    password.fill( QLatin1Char( '\0' ) );
    QStringList args = { QStringLiteral( "device" ), QStringLiteral( "wifi" ), QStringLiteral( "connect" ), net.ssid };
    if ( !m_wifiDevice.isEmpty() )
    {
        args << QStringLiteral( "ifname" ) << m_wifiDevice;
    }

    m_lastError = ConnectionError::None;
    m_lastErrorCode = 0;
    m_busy = true;
    m_actionStage = ActionStage::WifiConnectOpen;
    updateUiState();
    emit statusChanged();

    m_actionProcess->start( QStringLiteral( "nmcli" ), args );
}

void NetworkPage::clearWifiPasswdFile()
{
    if ( m_wifiPasswdFile )
    {
        if ( m_wifiPasswdFile->isOpen() )
        {
            const qint64 sz = m_wifiPasswdFile->size();
            if ( sz > 0 && m_wifiPasswdFile->seek( 0 ) )
            {
                m_wifiPasswdFile->write( QByteArray( static_cast< int >( sz ), '\0' ) );
                m_wifiPasswdFile->flush();
            }
            m_wifiPasswdFile->close();
        }
        m_wifiPasswdFile.reset();
    }
}

void NetworkPage::detachDeleteConnectionByUuid( const QString& uuid )
{
    if ( uuid.isEmpty() )
    {
        return;
    }
    QProcess::startDetached( QStringLiteral( "nmcli" ),
                             { QStringLiteral( "connection" ),
                               QStringLiteral( "delete" ),
                               QStringLiteral( "uuid" ),
                               uuid } );
}

void NetworkPage::onActionProcessError( QProcess::ProcessError error )
{
    if ( error != QProcess::FailedToStart )
    {
        return;
    }

    clearWifiPasswdFile();
    if ( !m_pendingWifiConnUuid.isEmpty() && !m_pendingWifiConnSucceeded
         && m_actionStage != ActionStage::WifiCleanupUuid )
    {
        detachDeleteConnectionByUuid( m_pendingWifiConnUuid );
    }
    m_pendingWifiConnUuid.clear();
    m_pendingWifiConnSucceeded = false;
    m_pendingWifiAddArgs.clear();
    m_pendingWifiUpArgs.clear();
    m_actionStage = ActionStage::None;
    m_busy = false;
    m_lastError = ConnectionError::NmcliStartFailed;
    m_lastErrorCode = 0;
    cWarning() << "lsdnetwork: failed to start nmcli:" << m_actionProcess->errorString();
    updateUiState();
    emit statusChanged();
}

void NetworkPage::onShowPasswordToggled( bool checked )
{
    m_passwordEdit->setEchoMode( checked ? QLineEdit::Normal : QLineEdit::Password );
}

void NetworkPage::onActionProcessFinished( int exitCode, QProcess::ExitStatus exitStatus )
{
    const bool ok = ( exitStatus == QProcess::NormalExit && exitCode == 0 );
    const QString stderrText = QString::fromUtf8( m_actionProcess->readAllStandardError() ).trimmed();
    const ActionStage stage = m_actionStage;

    switch ( stage )
    {
    case ActionStage::WifiDeleteStale:
        // Stale profile deletion is best-effort; proceed to creating the new profile
        m_actionStage = ActionStage::WifiAddProfile;
        m_actionProcess->start( QStringLiteral( "nmcli" ), m_pendingWifiAddArgs );
        return;

    case ActionStage::WifiAddProfile:
        m_pendingWifiAddArgs.clear();
        if ( !ok )
        {
            clearWifiPasswdFile();
            m_pendingWifiConnUuid.clear();
            m_pendingWifiUpArgs.clear();
            m_actionStage = ActionStage::None;
            m_busy = false;
            m_lastError = ConnectionError::ProfileCreateFailed;
            m_lastErrorCode = exitCode;
            cWarning() << "lsdnetwork: failed to create Wi-Fi connection profile:" << stderrText;
            updateUiState();
            emit statusChanged();
            return;
        }
        m_actionStage = ActionStage::WifiUp;
        m_actionProcess->start( QStringLiteral( "nmcli" ), m_pendingWifiUpArgs );
        return;

    case ActionStage::WifiUp:
        clearWifiPasswdFile();
        m_pendingWifiUpArgs.clear();
        if ( !ok )
        {
            setNmcliError( stderrText, exitCode );
            cWarning() << "lsdnetwork: Wi-Fi connection failed (exit" << exitCode << "):" << stderrText;
            if ( !m_pendingWifiConnUuid.isEmpty() )
            {
                m_actionStage = ActionStage::WifiCleanupUuid;
                m_actionProcess->start( QStringLiteral( "nmcli" ),
                                        { QStringLiteral( "connection" ),
                                          QStringLiteral( "delete" ),
                                          QStringLiteral( "uuid" ),
                                          m_pendingWifiConnUuid } );
                return;
            }
            m_actionStage = ActionStage::None;
            m_busy = false;
            detectNetworkDevices( true );
            updateUiState();
            emit statusChanged();
            return;
        }
        m_pendingWifiConnSucceeded = true;
        m_lastError = ConnectionError::None;
        m_lastErrorCode = 0;
        m_passwordEdit->clear();
        if ( !m_pendingWifiConnUuid.isEmpty() )
        {
            m_actionStage = ActionStage::WifiEnableAutoconnect;
            m_actionProcess->start( QStringLiteral( "nmcli" ),
                                    { QStringLiteral( "connection" ),
                                      QStringLiteral( "modify" ),
                                      QStringLiteral( "uuid" ),
                                      m_pendingWifiConnUuid,
                                      QStringLiteral( "connection.autoconnect" ),
                                      QStringLiteral( "yes" ) } );
            return;
        }
        break;

    case ActionStage::WifiEnableAutoconnect:
        if ( !ok )
        {
            cWarning() << "lsdnetwork: failed to re-enable autoconnect on Wi-Fi profile:" << stderrText;
        }
        m_pendingWifiConnUuid.clear();
        m_pendingWifiConnSucceeded = false;
        m_actionStage = ActionStage::None;
        m_busy = false;
        detectNetworkDevices( true );
        updateUiState();
        emit statusChanged();
        return;

    case ActionStage::WifiCleanupUuid:
        m_pendingWifiConnUuid.clear();
        m_pendingWifiConnSucceeded = false;
        m_actionStage = ActionStage::None;
        m_busy = false;
        detectNetworkDevices( true );
        updateUiState();
        emit statusChanged();
        return;

    case ActionStage::ConnectWired:
    case ActionStage::WifiConnectOpen:
    case ActionStage::None:
        clearWifiPasswdFile();
        m_pendingWifiConnUuid.clear();
        m_pendingWifiConnSucceeded = false;
        m_actionStage = ActionStage::None;
        m_busy = false;
        if ( !ok )
        {
            setNmcliError( stderrText, exitCode );
            cWarning() << "lsdnetwork: connection failed (exit" << exitCode << "):" << stderrText;
        }
        else
        {
            m_lastError = ConnectionError::None;
            m_lastErrorCode = 0;
            m_passwordEdit->clear();
        }
        detectNetworkDevices( true );
        updateUiState();
        emit statusChanged();
        return;
    }

    m_pendingWifiConnUuid.clear();
    m_pendingWifiConnSucceeded = false;
    m_actionStage = ActionStage::None;
    m_busy = false;
    detectNetworkDevices( true );
    updateUiState();
    emit statusChanged();
}

void NetworkPage::onScanProcessError( QProcess::ProcessError error )
{
    if ( error == QProcess::FailedToStart )
    {
        m_busy = false;
        m_lastError = ConnectionError::NmcliStartFailed;
        m_lastErrorCode = 0;
        cWarning() << "lsdnetwork: failed to start nmcli for wifi scan:" << m_scanProcess->errorString();
        updateUiState();
        emit statusChanged();
    }
}

void NetworkPage::onScanProcessFinished( int exitCode, QProcess::ExitStatus exitStatus )
{
    m_busy = false;
    if ( exitStatus == QProcess::NormalExit && exitCode == 0 )
    {
        populateWifiList( QString::fromUtf8( m_scanProcess->readAllStandardOutput() ) );
    }
    else
    {
        cWarning() << "lsdnetwork: wifi scan failed:" << QString::fromUtf8( m_scanProcess->readAllStandardError() );
    }

    detectNetworkDevices( false );
    updateUiState();
    emit statusChanged();
}
