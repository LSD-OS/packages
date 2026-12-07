/* === LSD_OS Calamares Network Module ===
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "NetworkPage.h"

#include "network/Manager.h"
#include "utils/Logger.h"
#include "utils/Retranslator.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

namespace
{
QString currentLangCode()
{
    const QString name = Calamares::translatorLocaleName().name;
    if ( name.startsWith( QStringLiteral( "pt_BR" ), Qt::CaseInsensitive ) )
    {
        return QStringLiteral( "pt_BR" );
    }
    if ( name.startsWith( QStringLiteral( "pt" ), Qt::CaseInsensitive ) )
    {
        return QStringLiteral( "pt" );
    }
    if ( name.startsWith( QStringLiteral( "es" ), Qt::CaseInsensitive ) )
    {
        return QStringLiteral( "es" );
    }
    if ( name.startsWith( QStringLiteral( "fr" ), Qt::CaseInsensitive ) )
    {
        return QStringLiteral( "fr" );
    }
    if ( name.startsWith( QStringLiteral( "de" ), Qt::CaseInsensitive ) )
    {
        return QStringLiteral( "de" );
    }
    if ( name.startsWith( QStringLiteral( "it" ), Qt::CaseInsensitive ) )
    {
        return QStringLiteral( "it" );
    }
    return QStringLiteral( "en" );
}

const QHash< QString, QHash< QString, QString > >& translationsTable()
{
    static const QHash< QString, QHash< QString, QString > > table = {
        { QStringLiteral( "sidebar" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Internet" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Internet" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Internet" ) },
            { QStringLiteral( "es" ), QStringLiteral( "Internet" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Internet" ) },
            { QStringLiteral( "de" ), QStringLiteral( "Internet" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Internet" ) } } },
        { QStringLiteral( "title" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Internet Connection" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Conexão com a Internet" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Ligação à Internet" ) },
            { QStringLiteral( "es" ), QStringLiteral( "Conexión a Internet" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Connexion Internet" ) },
            { QStringLiteral( "de" ), QStringLiteral( "Internetverbindung" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Connessione Internet" ) } } },
        { QStringLiteral( "subtitle" ),
          { { QStringLiteral( "en" ),
              QStringLiteral( "Connect to the internet to select optional Development and Gaming applications, or continue offline with the base system." ) },
            { QStringLiteral( "pt_BR" ),
              QStringLiteral( "Conecte-se à internet para selecionar aplicativos opcionais de Development e Gaming, ou prossiga offline com o sistema base." ) },
            { QStringLiteral( "pt" ),
              QStringLiteral( "Ligue-se à internet para selecionar aplicações opcionais de Development e Gaming, ou prossiga offline com o sistema base." ) },
            { QStringLiteral( "es" ),
              QStringLiteral( "Conéctese a internet para seleccionar aplicaciones opcionales de Development y Gaming, o continúe sin conexión con el sistema base." ) },
            { QStringLiteral( "fr" ),
              QStringLiteral( "Connectez-vous à Internet pour sélectionner des applications optionnelles de Development et Gaming, ou continuez hors ligne avec le système de base." ) },
            { QStringLiteral( "de" ),
              QStringLiteral( "Verbinden Sie sich mit dem Internet, um optionale Development- und Gaming-Anwendungen auszuwählen, oder fahren Sie offline mit dem Basissystem fort." ) },
            { QStringLiteral( "it" ),
              QStringLiteral( "Connettiti a Internet per selezionare le applicazioni opzionali di Development e Gaming, oppure continua offline con il sistema base." ) } } },
        { QStringLiteral( "wired_radio" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Use wired connection" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Usar conexão com fio" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Usar ligação com fios" ) },
            { QStringLiteral( "es" ), QStringLiteral( "Usar conexión por cable" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Utiliser une connexion filaire" ) },
            { QStringLiteral( "de" ), QStringLiteral( "Kabelgebundene Verbindung verwenden" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Usa connessione cablata" ) } } },
        { QStringLiteral( "wired_none" ),
          { { QStringLiteral( "en" ), QStringLiteral( "No wired network interface detected." ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Nenhuma interface de rede com fio detectada." ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Nenhuma interface de rede com fios detetada." ) },
            { QStringLiteral( "es" ), QStringLiteral( "No se detectó ninguna interfaz de red por cable." ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Aucune interface réseau filaire détectée." ) },
            { QStringLiteral( "de" ), QStringLiteral( "Keine kabelgebundene Netzwerkschnittstelle erkannt." ) },
            { QStringLiteral( "it" ), QStringLiteral( "Nessuna interfaccia di rete cablata rilevata." ) } } },
        { QStringLiteral( "wired_connected" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Connected via %1" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Conectado via %1" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Ligado via %1" ) },
            { QStringLiteral( "es" ), QStringLiteral( "Conectado mediante %1" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Connecté via %1" ) },
            { QStringLiteral( "de" ), QStringLiteral( "Verbunden über %1" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Connesso tramite %1" ) } } },
        { QStringLiteral( "wired_available" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Interface %1 detected (disconnected)" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Interface %1 detectada (desconectada)" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Interface %1 detetada (desligada)" ) },
            { QStringLiteral( "es" ), QStringLiteral( "Interfaz %1 detectada (desconectada)" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Interface %1 détectée (déconnectée)" ) },
            { QStringLiteral( "de" ), QStringLiteral( "Schnittstelle %1 erkannt (getrennt)" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Interfaccia %1 rilevata (disconnessa)" ) } } },
        { QStringLiteral( "wifi_radio" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Wi-Fi connection" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Conexão Wi-Fi" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Ligação Wi-Fi" ) },
            { QStringLiteral( "es" ), QStringLiteral( "Conexión Wi-Fi" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Connexion Wi-Fi" ) },
            { QStringLiteral( "de" ), QStringLiteral( "WLAN-Verbindung" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Connessione Wi-Fi" ) } } },
        { QStringLiteral( "wifi_none" ),
          { { QStringLiteral( "en" ), QStringLiteral( "No Wi-Fi devices detected" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Nenhum dispositivo Wi-Fi detectado" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Nenhum dispositivo Wi-Fi detetado" ) },
            { QStringLiteral( "es" ), QStringLiteral( "No se detectaron dispositivos Wi-Fi" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Aucun périphérique Wi-Fi détecté" ) },
            { QStringLiteral( "de" ), QStringLiteral( "Keine WLAN-Geräte erkannt" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Nessun dispositivo Wi-Fi rilevato" ) } } },
        { QStringLiteral( "wifi_connected" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Connected to Wi-Fi network: %1" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Conectado à rede Wi-Fi: %1" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Ligado à rede Wi-Fi: %1" ) },
            { QStringLiteral( "es" ), QStringLiteral( "Conectado a la red Wi-Fi: %1" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Connecté au réseau Wi-Fi : %1" ) },
            { QStringLiteral( "de" ), QStringLiteral( "Verbunden mit WLAN-Netzwerk: %1" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Connesso alla rete Wi-Fi: %1" ) } } },
        { QStringLiteral( "wifi_select_hint" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Select a Wi-Fi network below and click Connect." ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Selecione uma rede Wi-Fi abaixo e clique em Conectar." ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Selecione uma rede Wi-Fi abaixo e clique em Ligar." ) },
            { QStringLiteral( "es" ), QStringLiteral( "Seleccione una red Wi-Fi abajo y haga clic en Conectar." ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Sélectionnez un réseau Wi-Fi ci-dessous et cliquez sur Connecter." ) },
            { QStringLiteral( "de" ), QStringLiteral( "Wählen Sie unten ein WLAN-Netzwerk aus und klicken Sie auf Verbinden." ) },
            { QStringLiteral( "it" ), QStringLiteral( "Seleziona una rete Wi-Fi qui sotto e fai clic su Connetti." ) } } },
        { QStringLiteral( "offline_radio" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Do not connect to the internet" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Não conectar à internet" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Não ligar à internet" ) },
            { QStringLiteral( "es" ), QStringLiteral( "No conectar a internet" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Ne pas se connecter à Internet" ) },
            { QStringLiteral( "de" ), QStringLiteral( "Nicht mit dem Internet verbinden" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Non connetterti a Internet" ) } } },
        { QStringLiteral( "offline_desc" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Install offline using only the base packages included in the ISO. Optional package selection will be skipped." ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Instalar no modo offline usando apenas os pacotes padrão da ISO. A seleção de aplicativos opcionais será pulada." ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Instalar no modo offline usando apenas os pacotes padrão da ISO. A seleção de aplicações opcionais será ignorada." ) },
            { QStringLiteral( "es" ), QStringLiteral( "Instalar sin conexión usando solo los paquetes base de la ISO. Se omitirá la selección de aplicaciones opcionales." ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Installer hors ligne avec uniquement les paquets de base de l'ISO. La sélection d'applications optionnelles sera ignorée." ) },
            { QStringLiteral( "de" ), QStringLiteral( "Offline nur mit den Basispaketen der ISO installieren. Die Auswahl optionaler Anwendungen wird übersprungen." ) },
            { QStringLiteral( "it" ), QStringLiteral( "Installa offline usando solo i pacchetti base dell'ISO. La selezione delle applicazioni opzionali verrà saltata." ) } } },
        { QStringLiteral( "btn_connect" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Connect" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Conectar" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Ligar" ) },
            { QStringLiteral( "es" ), QStringLiteral( "Conectar" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Connecter" ) },
            { QStringLiteral( "de" ), QStringLiteral( "Verbinden" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Connetti" ) } } },
        { QStringLiteral( "btn_scan" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Refresh networks" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Atualizar redes" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Atualizar redes" ) },
            { QStringLiteral( "es" ), QStringLiteral( "Actualizar redes" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Actualiser les réseaux" ) },
            { QStringLiteral( "de" ), QStringLiteral( "Netzwerke aktualisieren" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Aggiorna reti" ) } } },
        { QStringLiteral( "password_label" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Password:" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Senha:" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Palavra-passe:" ) },
            { QStringLiteral( "es" ), QStringLiteral( "Contraseña:" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Mot de passe :" ) },
            { QStringLiteral( "de" ), QStringLiteral( "Passwort:" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Password:" ) } } },
        { QStringLiteral( "password_placeholder" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Enter Wi-Fi password" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Digite a senha do Wi-Fi" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Introduza a palavra-passe do Wi-Fi" ) },
            { QStringLiteral( "es" ), QStringLiteral( "Ingrese la contraseña de Wi-Fi" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Entrez le mot de passe Wi-Fi" ) },
            { QStringLiteral( "de" ), QStringLiteral( "WLAN-Passwort eingeben" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Inserisci la password Wi-Fi" ) } } },
        { QStringLiteral( "show_password" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Show password" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Mostrar senha" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Mostrar palavra-passe" ) },
            { QStringLiteral( "es" ), QStringLiteral( "Mostrar contraseña" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Afficher le mot de passe" ) },
            { QStringLiteral( "de" ), QStringLiteral( "Passwort anzeigen" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Mostra password" ) } } },
        { QStringLiteral( "status_connecting" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Connecting to network..." ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Conectando à rede..." ) },
            { QStringLiteral( "pt" ), QStringLiteral( "A ligar à rede..." ) },
            { QStringLiteral( "es" ), QStringLiteral( "Conectando a la red..." ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Connexion au réseau..." ) },
            { QStringLiteral( "de" ), QStringLiteral( "Verbindung zum Netzwerk wird hergestellt..." ) },
            { QStringLiteral( "it" ), QStringLiteral( "Connessione alla rete in corso..." ) } } },
        { QStringLiteral( "status_scanning" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Scanning for Wi-Fi networks..." ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Procurando redes Wi-Fi..." ) },
            { QStringLiteral( "pt" ), QStringLiteral( "A procurar redes Wi-Fi..." ) },
            { QStringLiteral( "es" ), QStringLiteral( "Buscando redes Wi-Fi..." ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Recherche de réseaux Wi-Fi..." ) },
            { QStringLiteral( "de" ), QStringLiteral( "Suche nach WLAN-Netzwerken..." ) },
            { QStringLiteral( "it" ), QStringLiteral( "Ricerca reti Wi-Fi in corso..." ) } } },
        { QStringLiteral( "status_online" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Status: Connected to the internet." ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Status: Conectado à internet." ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Estado: Ligado à internet." ) },
            { QStringLiteral( "es" ), QStringLiteral( "Estado: Conectado a internet." ) },
            { QStringLiteral( "fr" ), QStringLiteral( "État : Connecté à Internet." ) },
            { QStringLiteral( "de" ), QStringLiteral( "Status: Mit dem Internet verbunden." ) },
            { QStringLiteral( "it" ), QStringLiteral( "Stato: Connesso a Internet." ) } } },
        { QStringLiteral( "status_offline_mode" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Status: Offline installation selected." ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Status: Instalação offline selecionada." ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Estado: Instalação offline selecionada." ) },
            { QStringLiteral( "es" ), QStringLiteral( "Estado: Instalación sin conexión seleccionada." ) },
            { QStringLiteral( "fr" ), QStringLiteral( "État : Installation hors ligne sélectionnée." ) },
            { QStringLiteral( "de" ), QStringLiteral( "Status: Offline-Installation ausgewählt." ) },
            { QStringLiteral( "it" ), QStringLiteral( "Stato: Installazione offline selezionata." ) } } },
        { QStringLiteral( "status_disconnected" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Status: Not connected. Connect to a network or choose offline installation." ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Status: Desconectado. Conecte-se a uma rede ou escolha a instalação offline." ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Estado: Desligado. Ligue-se a uma rede ou escolha a instalação offline." ) },
            { QStringLiteral( "es" ), QStringLiteral( "Estado: Desconectado. Conéctese a una red o elija la instalación sin conexión." ) },
            { QStringLiteral( "fr" ), QStringLiteral( "État : Déconnecté. Connectez-vous à un réseau ou choisissez l'installation hors ligne." ) },
            { QStringLiteral( "de" ), QStringLiteral( "Status: Nicht verbunden. Verbinden Sie sich mit einem Netzwerk oder wählen Sie die Offline-Installation." ) },
            { QStringLiteral( "it" ), QStringLiteral( "Stato: Non connesso. Connettiti a una rete o scegli l'installazione offline." ) } } },
        { QStringLiteral( "status_error" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Connection failed: %1" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Falha na conexão: %1" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Falha na ligação: %1" ) },
            { QStringLiteral( "es" ), QStringLiteral( "Error de conexión: %1" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Échec de la connexion : %1" ) },
            { QStringLiteral( "de" ), QStringLiteral( "Verbindung fehlgeschlagen: %1" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Connessione non riuscita: %1" ) } } },
        { QStringLiteral( "wifi_open" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Open" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Aberta" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Aberta" ) },
            { QStringLiteral( "es" ), QStringLiteral( "Abierta" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Ouvert" ) },
            { QStringLiteral( "de" ), QStringLiteral( "Offen" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Aperta" ) } } },
        { QStringLiteral( "wifi_active_tag" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Connected" ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Conectado" ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Ligado" ) },
            { QStringLiteral( "es" ), QStringLiteral( "Conectado" ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Connecté" ) },
            { QStringLiteral( "de" ), QStringLiteral( "Verbunden" ) },
            { QStringLiteral( "it" ), QStringLiteral( "Connesso" ) } } },
        { QStringLiteral( "summary_wired" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Online installation using wired connection (%1)." ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Instalação online usando conexão com fio (%1)." ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Instalação online usando ligação com fios (%1)." ) },
            { QStringLiteral( "es" ), QStringLiteral( "Instalación en línea mediante conexión por cable (%1)." ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Installation en ligne via connexion filaire (%1)." ) },
            { QStringLiteral( "de" ), QStringLiteral( "Online-Installation über Kabelverbindung (%1)." ) },
            { QStringLiteral( "it" ), QStringLiteral( "Installazione online tramite connessione cablata (%1)." ) } } },
        { QStringLiteral( "summary_wifi" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Online installation using Wi-Fi (%1)." ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Instalação online usando Wi-Fi (%1)." ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Instalação online usando Wi-Fi (%1)." ) },
            { QStringLiteral( "es" ), QStringLiteral( "Instalación en línea mediante Wi-Fi (%1)." ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Installation en ligne via Wi-Fi (%1)." ) },
            { QStringLiteral( "de" ), QStringLiteral( "Online-Installation über WLAN (%1)." ) },
            { QStringLiteral( "it" ), QStringLiteral( "Installazione online tramite Wi-Fi (%1)." ) } } },
        { QStringLiteral( "summary_offline" ),
          { { QStringLiteral( "en" ), QStringLiteral( "Offline installation (no internet connection)." ) },
            { QStringLiteral( "pt_BR" ), QStringLiteral( "Instalação offline (sem conexão com a internet)." ) },
            { QStringLiteral( "pt" ), QStringLiteral( "Instalação offline (sem ligação à internet)." ) },
            { QStringLiteral( "es" ), QStringLiteral( "Instalación sin conexión (sin conexión a internet)." ) },
            { QStringLiteral( "fr" ), QStringLiteral( "Installation hors ligne (sans connexion Internet)." ) },
            { QStringLiteral( "de" ), QStringLiteral( "Offline-Installation (keine Internetverbindung)." ) },
            { QStringLiteral( "it" ), QStringLiteral( "Installazione offline (senza connessione Internet)." ) } } },
    };
    return table;
}
}  // namespace

QString NetworkPage::trKey( const QString& key )
{
    const auto& table = translationsTable();
    const auto it = table.constFind( key );
    if ( it == table.constEnd() )
    {
        return key;
    }
    const QString lang = currentLangCode();
    if ( it->contains( lang ) )
    {
        return it->value( lang );
    }
    return it->value( QStringLiteral( "en" ), key );
}

NetworkPage::NetworkPage( QWidget* parent )
    : QWidget( parent )
    , m_actionProcess( new QProcess( this ) )
    , m_scanProcess( new QProcess( this ) )
{
    setupUi();

    connect( m_actionProcess, &QProcess::started, this, &NetworkPage::onActionProcessStarted );
    connect( m_actionProcess, &QProcess::errorOccurred, this, &NetworkPage::onActionProcessError );
    connect( m_actionProcess,
             QOverload< int, QProcess::ExitStatus >::of( &QProcess::finished ),
             this,
             &NetworkPage::onActionProcessFinished );
    connect( m_scanProcess,
             QOverload< int, QProcess::ExitStatus >::of( &QProcess::finished ),
             this,
             &NetworkPage::onScanProcessFinished );

    CALAMARES_RETRANSLATE( retranslate(); );

    retranslate();
    refreshDevices();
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

void NetworkPage::detectNetworkDevices()
{
    m_hasWiredDevice = false;
    m_wiredConnected = false;
    m_wiredDevice.clear();

    m_hasWifiDevice = false;
    m_wifiConnected = false;
    m_wifiDevice.clear();
    m_activeWifiSsid.clear();

    QProcess proc;
    proc.start( QStringLiteral( "nmcli" ),
                { QStringLiteral( "-t" ),
                  QStringLiteral( "-f" ),
                  QStringLiteral( "DEVICE,TYPE,STATE,CONNECTION" ),
                  QStringLiteral( "device" ),
                  QStringLiteral( "status" ) } );
    if ( !proc.waitForFinished( 4000 ) )
    {
        cWarning() << "lsdnetwork: nmcli device status timed out";
        return;
    }

    const QString output = QString::fromUtf8( proc.readAllStandardOutput() );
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

bool NetworkPage::checkInternetReachable()
{
    Calamares::Network::Manager netMgr;
    if ( netMgr.checkHasInternet() )
    {
        return true;
    }

    QProcess proc;
    proc.start( QStringLiteral( "nmcli" ),
                { QStringLiteral( "-t" ), QStringLiteral( "networking" ), QStringLiteral( "connectivity" ), QStringLiteral( "check" ) } );
    if ( proc.waitForFinished( 3000 ) )
    {
        const QString out = QString::fromUtf8( proc.readAllStandardOutput() ).trimmed();
        if ( out == QStringLiteral( "full" ) )
        {
            return true;
        }
    }

    return m_wiredConnected || m_wifiConnected;
}

void NetworkPage::refreshDevices()
{
    detectNetworkDevices();

    if ( !m_initialSelectionDone )
    {
        m_initialSelectionDone = true;
        if ( m_hasWiredDevice && ( m_wiredConnected || !m_wifiConnected ) )
        {
            m_wiredRadio->setChecked( true );
        }
        else if ( m_hasWifiDevice && m_wifiConnected )
        {
            m_wifiRadio->setChecked( true );
        }
        else if ( m_hasWifiDevice )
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

    updateUiState();

    if ( m_hasWifiDevice && m_wifiRadio->isChecked() && m_wifiNetworks.isEmpty() )
    {
        onScanWifi();
    }

    emit statusChanged();
}

void NetworkPage::retranslate()
{
    m_titleLabel->setText( trKey( QStringLiteral( "title" ) ) );
    m_subtitleLabel->setText( trKey( QStringLiteral( "subtitle" ) ) );
    m_wiredRadio->setText( trKey( QStringLiteral( "wired_radio" ) ) );
    m_wiredConnectBtn->setText( trKey( QStringLiteral( "btn_connect" ) ) );
    m_offlineRadio->setText( trKey( QStringLiteral( "offline_radio" ) ) );
    m_offlineInfoLabel->setText( trKey( QStringLiteral( "offline_desc" ) ) );
    m_scanBtn->setText( trKey( QStringLiteral( "btn_scan" ) ) );
    m_passwordLabel->setText( trKey( QStringLiteral( "password_label" ) ) );
    m_passwordEdit->setPlaceholderText( trKey( QStringLiteral( "password_placeholder" ) ) );
    m_showPasswordCheck->setText( trKey( QStringLiteral( "show_password" ) ) );
    m_wifiConnectBtn->setText( trKey( QStringLiteral( "btn_connect" ) ) );

    updateUiState();
}

void NetworkPage::updateUiState()
{
    m_wiredRadio->setEnabled( m_hasWiredDevice && !m_busy );
    if ( !m_hasWiredDevice )
    {
        m_wiredInfoLabel->setText( trKey( QStringLiteral( "wired_none" ) ) );
        m_wiredConnectBtn->setVisible( false );
    }
    else if ( m_wiredConnected )
    {
        m_wiredInfoLabel->setText( trKey( QStringLiteral( "wired_connected" ) ).arg( m_wiredDevice ) );
        m_wiredConnectBtn->setVisible( false );
    }
    else
    {
        m_wiredInfoLabel->setText( trKey( QStringLiteral( "wired_available" ) ).arg( m_wiredDevice ) );
        m_wiredConnectBtn->setVisible( m_wiredRadio->isChecked() );
        m_wiredConnectBtn->setEnabled( !m_busy );
    }

    if ( !m_hasWifiDevice )
    {
        m_wifiRadio->setText( trKey( QStringLiteral( "wifi_none" ) ) );
        m_wifiRadio->setEnabled( false );
        m_wifiInfoLabel->setVisible( false );
        m_wifiPanel->setVisible( false );
    }
    else
    {
        m_wifiRadio->setText( trKey( QStringLiteral( "wifi_radio" ) ) );
        m_wifiRadio->setEnabled( !m_busy );
        m_wifiInfoLabel->setVisible( true );
        if ( m_wifiConnected && !m_activeWifiSsid.isEmpty() )
        {
            m_wifiInfoLabel->setText( trKey( QStringLiteral( "wifi_connected" ) ).arg( m_activeWifiSsid ) );
        }
        else
        {
            m_wifiInfoLabel->setText( trKey( QStringLiteral( "wifi_select_hint" ) ) );
        }
        m_wifiPanel->setVisible( m_wifiRadio->isChecked() );
        m_wifiPanel->setEnabled( !m_busy );
    }

    m_offlineRadio->setEnabled( !m_busy );
    onWifiSelectionChanged();
    updateStatusBanner();
}

void NetworkPage::updateStatusBanner()
{
    if ( m_busy )
    {
        if ( m_scanProcess->state() != QProcess::NotRunning )
        {
            m_statusBanner->setText( trKey( QStringLiteral( "status_scanning" ) ) );
        }
        else
        {
            m_statusBanner->setText( trKey( QStringLiteral( "status_connecting" ) ) );
        }
        return;
    }

    if ( !m_lastError.isEmpty() )
    {
        m_statusBanner->setText( trKey( QStringLiteral( "status_error" ) ).arg( m_lastError ) );
        return;
    }

    if ( selectedMode() == Mode::Offline )
    {
        m_statusBanner->setText( trKey( QStringLiteral( "status_offline_mode" ) ) );
        return;
    }

    if ( isConnected() )
    {
        m_statusBanner->setText( trKey( QStringLiteral( "status_online" ) ) );
    }
    else
    {
        m_statusBanner->setText( trKey( QStringLiteral( "status_disconnected" ) ) );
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
    return isConnected();
}

QString NetworkPage::summaryText() const
{
    switch ( selectedMode() )
    {
    case Mode::Wired:
        return trKey( QStringLiteral( "summary_wired" ) ).arg( m_wiredDevice );
    case Mode::Wifi:
        return trKey( QStringLiteral( "summary_wifi" ) ).arg( m_activeWifiSsid );
    case Mode::Offline:
        return trKey( QStringLiteral( "summary_offline" ) );
    }
    return trKey( QStringLiteral( "summary_offline" ) );
}

void NetworkPage::onModeChanged()
{
    m_lastError.clear();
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
    clearPendingWifiPassword();
    m_lastError.clear();
    m_busy = true;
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
    m_lastError.clear();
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

        if ( !bySsid.contains( ssid ) || active || signal > bySsid.value( ssid ).signal )
        {
            WifiNetworkInfo info;
            info.ssid = ssid;
            info.signal = signal;
            info.security = security;
            info.active = active;
            bySsid.insert( ssid, info );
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

    m_wifiList->clear();
    for ( int i = 0; i < m_wifiNetworks.size(); ++i )
    {
        const auto& net = m_wifiNetworks.at( i );
        const bool isSecured = !net.security.isEmpty() && net.security != QStringLiteral( "--" );
        const QString secLabel = isSecured ? net.security : trKey( QStringLiteral( "wifi_open" ) );
        QString label = QStringLiteral( "%1  (%2% | %3)" ).arg( net.ssid ).arg( net.signal ).arg( secLabel );
        if ( net.active )
        {
            label += QStringLiteral( "  [%1]" ).arg( trKey( QStringLiteral( "wifi_active_tag" ) ) );
        }
        auto* item = new QListWidgetItem( label, m_wifiList );
        item->setData( Qt::UserRole, i );
        if ( net.active )
        {
            m_wifiList->setCurrentItem( item );
        }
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
    const bool isSecured = !net.security.isEmpty() && net.security != QStringLiteral( "--" );
    m_passwordEdit->setEnabled( isSecured && !m_busy );
    m_showPasswordCheck->setEnabled( isSecured && !m_busy );
    m_wifiConnectBtn->setEnabled( !m_busy );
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

    QString password = m_passwordEdit->text();
    password.remove( QLatin1Char( '\r' ) );
    password.remove( QLatin1Char( '\n' ) );
    const bool sendPasswordViaStdin = isSecured && !password.isEmpty();

    QStringList args;
    if ( sendPasswordViaStdin )
    {
        args << QStringLiteral( "--ask" );
    }
    args << QStringLiteral( "device" ) << QStringLiteral( "wifi" ) << QStringLiteral( "connect" ) << net.ssid;
    if ( !m_wifiDevice.isEmpty() )
    {
        args << QStringLiteral( "ifname" ) << m_wifiDevice;
    }

    clearPendingWifiPassword();
    if ( sendPasswordViaStdin )
    {
        m_pendingWifiPassword = password.toUtf8();
        m_pendingWifiPassword.append( '\n' );
    }
    password.fill( QLatin1Char( '\0' ) );

    m_lastError.clear();
    m_busy = true;
    updateUiState();
    emit statusChanged();

    m_actionProcess->start( QStringLiteral( "nmcli" ), args );
}

void NetworkPage::clearPendingWifiPassword()
{
    if ( !m_pendingWifiPassword.isEmpty() )
    {
        m_pendingWifiPassword.fill( '\0' );
        m_pendingWifiPassword.clear();
    }
}

void NetworkPage::onActionProcessStarted()
{
    if ( !m_pendingWifiPassword.isEmpty() )
    {
        m_actionProcess->write( m_pendingWifiPassword );
        clearPendingWifiPassword();
    }
    m_actionProcess->closeWriteChannel();
}

void NetworkPage::onActionProcessError( QProcess::ProcessError error )
{
    clearPendingWifiPassword();
    if ( error == QProcess::FailedToStart )
    {
        m_busy = false;
        m_lastError = m_actionProcess->errorString();
        cWarning() << "lsdnetwork: failed to start nmcli:" << m_lastError;
        updateUiState();
        emit statusChanged();
    }
}

void NetworkPage::onShowPasswordToggled( bool checked )
{
    m_passwordEdit->setEchoMode( checked ? QLineEdit::Normal : QLineEdit::Password );
}

void NetworkPage::onActionProcessFinished( int exitCode, QProcess::ExitStatus exitStatus )
{
    clearPendingWifiPassword();
    m_busy = false;
    if ( exitStatus != QProcess::NormalExit || exitCode != 0 )
    {
        const QString err = QString::fromUtf8( m_actionProcess->readAllStandardError() ).trimmed();
        m_lastError = err.isEmpty() ? QStringLiteral( "nmcli exited with code %1" ).arg( exitCode ) : err;
        cWarning() << "lsdnetwork: connection failed:" << m_lastError;
    }
    else
    {
        m_lastError.clear();
        m_passwordEdit->clear();
    }

    detectNetworkDevices();
    if ( m_wiredConnected || m_wifiConnected )
    {
        checkInternetReachable();
    }
    updateUiState();
    emit statusChanged();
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

    detectNetworkDevices();
    updateUiState();
    emit statusChanged();
}
