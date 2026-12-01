<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="tr_TR">
<context>
    <name>AddressCard</name>
    <message>
        <location filename="../qml/AddressCard.qml" line="23"/>
        <source>Local IP:</source>
        <translation>İç IP:</translation>
    </message>
    <message>
        <location filename="../qml/AddressCard.qml" line="32"/>
        <source>No network connection</source>
        <translation>Ağ bağlantısı yok</translation>
    </message>
    <message>
        <location filename="../qml/AddressCard.qml" line="53"/>
        <location filename="../qml/AddressCard.qml" line="104"/>
        <source>Copy</source>
        <translation>Kopyala</translation>
    </message>
    <message>
        <location filename="../qml/AddressCard.qml" line="65"/>
        <source>Refresh</source>
        <translation>Yenile</translation>
    </message>
    <message>
        <location filename="../qml/AddressCard.qml" line="71"/>
        <source>External IP:</source>
        <translation>Dış IP:</translation>
    </message>
    <message>
        <location filename="../qml/AddressCard.qml" line="97"/>
        <source>(from the router)</source>
        <translation>(modemden)</translation>
    </message>
    <message>
        <location filename="../qml/AddressCard.qml" line="98"/>
        <source>(from the internet)</source>
        <translation>(internetten)</translation>
    </message>
    <message>
        <location filename="../qml/AddressCard.qml" line="109"/>
        <source>Asking the router...</source>
        <translation>Modeme soruluyor...</translation>
    </message>
    <message>
        <location filename="../qml/AddressCard.qml" line="114"/>
        <source>The router did not tell (UPnP is off or unsupported).</source>
        <translation>Modem bildirmedi (UPnP kapalı veya desteklenmiyor).</translation>
    </message>
    <message>
        <location filename="../qml/AddressCard.qml" line="121"/>
        <source>Find out via the internet</source>
        <translation>İnternetten öğren</translation>
    </message>
    <message>
        <location filename="../qml/AddressCard.qml" line="123"/>
        <source>Sends one request to api.ipify.org, which replies with your public IP address.</source>
        <translation>api.ipify.org adresine tek bir istek gönderir; yanıt olarak dış IP adresiniz gelir.</translation>
    </message>
    <message>
        <location filename="../qml/AddressCard.qml" line="134"/>
        <source>The router&apos;s own address is not public: your provider shares one IP between customers (CGNAT). Connections from the internet cannot reach this computer even with port forwarding; use a VPN such as Tailscale or ZeroTier instead.</source>
        <translation>Modemin kendi adresi herkese açık değil: internet sağlayıcınız bir IP&apos;yi birden fazla müşteriyle paylaşıyor (CGNAT). Port yönlendirme yapılsa bile internetten bu bilgisayara ulaşılamaz; bunun yerine Tailscale veya ZeroTier gibi bir VPN kullanın.</translation>
    </message>
    <message>
        <location filename="../qml/AddressCard.qml" line="135"/>
        <source>To connect from outside this network: forward TCP port %1 on the router to %2, and turn off &quot;Accept connections only from the local network&quot;.</source>
        <translation>Bu ağın dışından bağlanmak için: modemde TCP %1 portunu %2 adresine yönlendirin ve &quot;Sadece yerel ağdan gelen bağlantıları kabul et&quot; seçeneğini kapatın.</translation>
    </message>
</context>
<context>
    <name>ConnectPanel</name>
    <message>
        <location filename="../qml/ConnectPanel.qml" line="8"/>
        <source>Connect to a remote computer</source>
        <translation>Uzak bilgisayara bağlan</translation>
    </message>
    <message>
        <location filename="../qml/ConnectPanel.qml" line="22"/>
        <source>IP address or computer name (optionally with :port):</source>
        <translation>IP adresi veya bilgisayar adı (isteğe bağlı :port ile):</translation>
    </message>
    <message>
        <location filename="../qml/ConnectPanel.qml" line="31"/>
        <source>e.g. 192.168.1.20</source>
        <translation>örn. 192.168.1.20</translation>
    </message>
    <message>
        <location filename="../qml/ConnectPanel.qml" line="37"/>
        <source>Cancel</source>
        <translation>İptal</translation>
    </message>
    <message>
        <location filename="../qml/ConnectPanel.qml" line="37"/>
        <source>Connect</source>
        <translation>Bağlan</translation>
    </message>
    <message>
        <location filename="../qml/ConnectPanel.qml" line="47"/>
        <source>Checking the PIN...</source>
        <translation>PIN kontrol ediliyor...</translation>
    </message>
    <message>
        <location filename="../qml/ConnectPanel.qml" line="48"/>
        <source>Connecting to %1...</source>
        <translation>%1 adresine bağlanılıyor...</translation>
    </message>
    <message>
        <location filename="../qml/ConnectPanel.qml" line="61"/>
        <source>Computers on this network</source>
        <translation>Bu ağdaki bilgisayarlar</translation>
    </message>
    <message>
        <location filename="../qml/ConnectPanel.qml" line="69"/>
        <source>No computers found yet. The other computer must have &quot;Allow remote connections&quot; turned on.</source>
        <translation>Henüz bilgisayar bulunamadı. Diğer bilgisayarda &quot;Uzak bağlantılara izin ver&quot; açık olmalıdır.</translation>
    </message>
    <message>
        <location filename="../qml/ConnectPanel.qml" line="70"/>
        <source>Network discovery is unavailable (the port is in use).</source>
        <translation>Ağ keşfi kullanılamıyor (port kullanımda).</translation>
    </message>
</context>
<context>
    <name>FileTransfer</name>
    <message>
        <location filename="../src/common/FileTransfer.cpp" line="86"/>
        <source>Connection closed</source>
        <translation>Bağlantı kapandı</translation>
    </message>
    <message>
        <location filename="../src/common/FileTransfer.cpp" line="130"/>
        <source>Not connected</source>
        <translation>Bağlı değil</translation>
    </message>
    <message>
        <location filename="../src/common/FileTransfer.cpp" line="235"/>
        <source>Interrupted</source>
        <translation>Yarıda kesildi</translation>
    </message>
    <message>
        <location filename="../src/common/FileTransfer.cpp" line="283"/>
        <source>Cancelled by the other side</source>
        <translation>Karşı taraf iptal etti</translation>
    </message>
    <message>
        <location filename="../src/common/FileTransfer.cpp" line="291"/>
        <source>Nobody is signed in on the other computer to receive files</source>
        <translation>Diğer bilgisayarda dosyayı alacak oturum açmış kimse yok</translation>
    </message>
</context>
<context>
    <name>HostCore</name>
    <message>
        <location filename="../src/host/HostCore.cpp" line="49"/>
        <source>Screen capture: %1</source>
        <translation>Ekran yakalama: %1</translation>
    </message>
    <message>
        <location filename="../src/host/HostCore.cpp" line="176"/>
        <source>Could not create the security certificate: %1</source>
        <translation>Güvenlik sertifikası oluşturulamadı: %1</translation>
    </message>
    <message>
        <location filename="../src/host/HostCore.cpp" line="201"/>
        <source>Could not open a network port: %1</source>
        <translation>Ağ portu açılamadı: %1</translation>
    </message>
</context>
<context>
    <name>HostPanel</name>
    <message>
        <location filename="../qml/HostPanel.qml" line="9"/>
        <source>This computer</source>
        <translation>Bu bilgisayar</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="17"/>
        <source>Allow remote connections</source>
        <translation>Uzak bağlantılara izin ver</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="32"/>
        <source>Starting the service...</source>
        <translation>Servis başlatılıyor...</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="39"/>
        <source>Keep this app open: closing it stops sharing.</source>
        <translation>Bu uygulamayı açık tutun: kapatınca paylaşım durur.</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="56"/>
        <source>Turn this on to let another computer view and control this screen.</source>
        <translation>Başka bir bilgisayarın bu ekranı görmesine ve kontrol etmesine izin vermek için açın.</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="69"/>
        <source>Computer name:</source>
        <translation>Bilgisayar adı:</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="72"/>
        <source>Address:</source>
        <translation>Adres:</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="76"/>
        <source>No network connection</source>
        <translation>Ağ bağlantısı yok</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="81"/>
        <source>PIN:</source>
        <translation>PIN:</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="93"/>
        <source>Generate a new PIN</source>
        <translation>Yeni PIN oluştur</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="98"/>
        <source>Security code:</source>
        <translation>Güvenlik kodu:</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="103"/>
        <source>The connecting person should see the same code on their screen.</source>
        <translation>Bağlanan kişi kendi ekranında aynı kodu görmelidir.</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="122"/>
        <source>Waiting for a connection...</source>
        <translation>Bağlantı bekleniyor...</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="124"/>
        <source>%1 is connecting and entering the PIN...</source>
        <translation>%1 bağlanıyor ve PIN giriyor...</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="127"/>
        <source>Connected: %1 (%2)</source>
        <translation>Bağlı: %1 (%2)</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="134"/>
        <source>Encoder: %1</source>
        <translation>Kodlayıcı: %1</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="138"/>
        <source>Allow mouse and keyboard control</source>
        <translation>Fare ve klavye kontrolüne izin ver</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="148"/>
        <source>Disconnect</source>
        <translation>Bağlantıyı kes</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="152"/>
        <source>Send file...</source>
        <translation>Dosya gönder...</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="167"/>
        <source>Security</source>
        <translation>Güvenlik</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="173"/>
        <source>Accept connections only from the local network</source>
        <translation>Sadece yerel ağdan gelen bağlantıları kabul et</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="180"/>
        <source>Home/office networks and VPNs such as Tailscale are allowed; connections from the internet are refused.</source>
        <translation>Ev/ofis ağları ve Tailscale gibi VPN&apos;ler kabul edilir; internetten gelen bağlantılar reddedilir.</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="185"/>
        <source>Permanent password: set. It works like the PIN, also when nobody is at this computer.</source>
        <translation>Kalıcı şifre: ayarlı. PIN gibi çalışır, bilgisayarın başında kimse yokken de kullanılabilir.</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="186"/>
        <source>Permanent password: not set. Set one to connect when nobody can read the PIN (e.g. lock screen).</source>
        <translation>Kalıcı şifre: ayarlı değil. PIN&apos;i okuyacak kimse yokken (ör. kilit ekranı) bağlanabilmek için bir şifre belirleyin.</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="197"/>
        <source>New password (at least 8 characters)</source>
        <translation>Yeni şifre (en az 8 karakter)</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="200"/>
        <source>Save</source>
        <translation>Kaydet</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="208"/>
        <source>Remove</source>
        <translation>Kaldır</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="216"/>
        <source>Background service</source>
        <translation>Arka plan servisi</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="224"/>
        <source>Running while this app is open. The UAC prompt, lock/sign-in screen and Ctrl+Alt+Del can be controlled. It stops when you quit the app.</source>
        <translation>Bu uygulama açıkken çalışır. UAC onay ekranı, kilit/giriş ekranı ve Ctrl+Alt+Del kontrol edilebilir. Uygulamadan çıkınca durur.</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="226"/>
        <source>Installed. Starting...</source>
        <translation>Kurulu. Başlatılıyor...</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="227"/>
        <source>Not installed. Install it to control the UAC prompt, the lock/sign-in screen and to send Ctrl+Alt+Del. Requires administrator permission.</source>
        <translation>Kurulu değil. UAC onay ekranını ve kilit/giriş ekranını kontrol etmek ve Ctrl+Alt+Del gönderebilmek için kurun. Yönetici izni gerekir.</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="231"/>
        <source>Reinstall service</source>
        <translation>Servisi yeniden kur</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="231"/>
        <source>Install service</source>
        <translation>Servisi kur</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="237"/>
        <source>Remove service</source>
        <translation>Servisi kaldır</translation>
    </message>
    <message>
        <location filename="../qml/HostPanel.qml" line="259"/>
        <source>Choose files to send</source>
        <translation>Gönderilecek dosyaları seçin</translation>
    </message>
</context>
<context>
    <name>HostService</name>
    <message>
        <location filename="../src/host/HostService.cpp" line="313"/>
        <source>Installing the service...</source>
        <translation>Servis kuruluyor...</translation>
    </message>
    <message>
        <location filename="../src/host/HostService.cpp" line="318"/>
        <source>Removing the service...</source>
        <translation>Servis kaldırılıyor...</translation>
    </message>
    <message>
        <location filename="../src/host/HostService.cpp" line="335"/>
        <source>Administrator permission was not given.</source>
        <translation>Yönetici izni verilmedi.</translation>
    </message>
    <message>
        <location filename="../src/host/HostService.cpp" line="336"/>
        <source>Could not start the installer.</source>
        <translation>Kurulum başlatılamadı.</translation>
    </message>
    <message>
        <location filename="../src/host/HostService.cpp" line="361"/>
        <source>The service is installed and running.</source>
        <translation>Servis kuruldu ve çalışıyor.</translation>
    </message>
    <message>
        <location filename="../src/host/HostService.cpp" line="361"/>
        <source>The service was removed.</source>
        <translation>Servis kaldırıldı.</translation>
    </message>
    <message>
        <location filename="../src/host/HostService.cpp" line="363"/>
        <source>Installing the service failed (code %1). Details: %2</source>
        <translation>Servis kurulamadı (kod %1). Ayrıntılar: %2</translation>
    </message>
    <message>
        <location filename="../src/host/HostService.cpp" line="364"/>
        <source>Removing the service failed (code %1). Details: %2</source>
        <translation>Servis kaldırılamadı (kod %1). Ayrıntılar: %2</translation>
    </message>
</context>
<context>
    <name>Main</name>
    <message>
        <location filename="../qml/Main.qml" line="14"/>
        <source>%1 - Remote Desktop</source>
        <translation>%1 - Uzak Masaüstü</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="15"/>
        <location filename="../qml/Main.qml" line="31"/>
        <source>Remote Desktop</source>
        <translation>Uzak Masaüstü</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="36"/>
        <source>Language:</source>
        <translation>Dil:</translation>
    </message>
</context>
<context>
    <name>MessageChannel</name>
    <message>
        <location filename="../src/common/MessageChannel.cpp" line="16"/>
        <location filename="../src/common/MessageChannel.cpp" line="19"/>
        <location filename="../src/common/MessageChannel.cpp" line="36"/>
        <location filename="../src/common/MessageChannel.cpp" line="39"/>
        <source>The connection was closed.</source>
        <translation>Bağlantı kapandı.</translation>
    </message>
    <message>
        <location filename="../src/common/MessageChannel.cpp" line="158"/>
        <source>Protocol error.</source>
        <translation>Protokol hatası.</translation>
    </message>
</context>
<context>
    <name>PinDialog</name>
    <message>
        <location filename="../qml/PinDialog.qml" line="9"/>
        <source>Enter PIN or password</source>
        <translation>PIN veya şifre girin</translation>
    </message>
    <message>
        <location filename="../qml/PinDialog.qml" line="39"/>
        <source>Enter the PIN shown on &lt;b&gt;%1&lt;/b&gt;, or its permanent password.</source>
        <translation>&lt;b&gt;%1&lt;/b&gt; ekranında görünen PIN&apos;i veya kalıcı şifresini girin.</translation>
    </message>
    <message>
        <location filename="../qml/PinDialog.qml" line="65"/>
        <source>Security code: &lt;b&gt;%1&lt;/b&gt;</source>
        <translation>Güvenlik kodu: &lt;b&gt;%1&lt;/b&gt;</translation>
    </message>
    <message>
        <location filename="../qml/PinDialog.qml" line="70"/>
        <source>Check that the remote screen shows the same security code. If it differs, someone may be intercepting the connection: cancel.</source>
        <translation>Uzak ekranda aynı güvenlik kodunun göründüğünü kontrol edin. Farklıysa biri bağlantıyı dinliyor olabilir: iptal edin.</translation>
    </message>
</context>
<context>
    <name>SessionPage</name>
    <message>
        <location filename="../qml/SessionPage.qml" line="30"/>
        <source>%1x%2  •  %3 fps  •  %4 Mbit/s</source>
        <translation>%1x%2  •  %3 fps  •  %4 Mbit/sn</translation>
    </message>
    <message>
        <location filename="../qml/SessionPage.qml" line="33"/>
        <source>Waiting for the image...</source>
        <translation>Görüntü bekleniyor...</translation>
    </message>
    <message>
        <location filename="../qml/SessionPage.qml" line="40"/>
        <source>Monitor:</source>
        <translation>Monitör:</translation>
    </message>
    <message>
        <location filename="../qml/SessionPage.qml" line="52"/>
        <source>Monitor %1 (primary): %2x%3</source>
        <translation>Monitör %1 (ana): %2x%3</translation>
    </message>
    <message>
        <location filename="../qml/SessionPage.qml" line="53"/>
        <source>Monitor %1: %2x%3</source>
        <translation>Monitör %1: %2x%3</translation>
    </message>
    <message>
        <location filename="../qml/SessionPage.qml" line="63"/>
        <source>Control</source>
        <translation>Kontrol</translation>
    </message>
    <message>
        <location filename="../qml/SessionPage.qml" line="72"/>
        <source>Sends Ctrl+Alt+Del to the remote computer (needs its background service).</source>
        <translation>Uzak bilgisayara Ctrl+Alt+Del gönderir (orada arka plan servisi kurulu olmalı).</translation>
    </message>
    <message>
        <location filename="../qml/SessionPage.qml" line="76"/>
        <source>Send file...</source>
        <translation>Dosya gönder...</translation>
    </message>
    <message>
        <location filename="../qml/SessionPage.qml" line="82"/>
        <source>Exit full screen</source>
        <translation>Tam ekrandan çık</translation>
    </message>
    <message>
        <location filename="../qml/SessionPage.qml" line="82"/>
        <source>Full screen</source>
        <translation>Tam ekran</translation>
    </message>
    <message>
        <location filename="../qml/SessionPage.qml" line="87"/>
        <source>Disconnect</source>
        <translation>Bağlantıyı kes</translation>
    </message>
    <message>
        <location filename="../qml/SessionPage.qml" line="141"/>
        <source>Choose files to send</source>
        <translation>Gönderilecek dosyaları seçin</translation>
    </message>
</context>
<context>
    <name>TransferList</name>
    <message>
        <location filename="../qml/TransferList.qml" line="21"/>
        <source>File transfers</source>
        <translation>Dosya aktarımları</translation>
    </message>
    <message>
        <location filename="../qml/TransferList.qml" line="22"/>
        <source>Open downloads</source>
        <translation>İndirilenleri aç</translation>
    </message>
    <message>
        <location filename="../qml/TransferList.qml" line="23"/>
        <source>Clear</source>
        <translation>Temizle</translation>
    </message>
    <message>
        <location filename="../qml/TransferList.qml" line="46"/>
        <source>Sent</source>
        <translation>Gönderildi</translation>
    </message>
    <message>
        <location filename="../qml/TransferList.qml" line="46"/>
        <source>Received</source>
        <translation>Alındı</translation>
    </message>
    <message>
        <location filename="../qml/TransferList.qml" line="47"/>
        <source>Failed: %1</source>
        <translation>Başarısız: %1</translation>
    </message>
</context>
<context>
    <name>ViewerSession</name>
    <message>
        <location filename="../src/viewer/ViewerSession.cpp" line="43"/>
        <source>Connection timed out.</source>
        <translation>Bağlantı zaman aşımına uğradı.</translation>
    </message>
    <message>
        <location filename="../src/viewer/ViewerSession.cpp" line="96"/>
        <source>Invalid address.</source>
        <translation>Geçersiz adres.</translation>
    </message>
    <message>
        <location filename="../src/viewer/ViewerSession.cpp" line="120"/>
        <source>Could not connect: %1</source>
        <translation>Bağlanılamadı: %1</translation>
    </message>
    <message>
        <location filename="../src/viewer/ViewerSession.cpp" line="125"/>
        <source>Computer &quot;%1&quot; was not found on the network. Try its IP address.</source>
        <translation>&quot;%1&quot; adlı bilgisayar ağda bulunamadı. IP adresini deneyin.</translation>
    </message>
    <message>
        <location filename="../src/viewer/ViewerSession.cpp" line="141"/>
        <source>The remote computer did not present a certificate.</source>
        <translation>Uzak bilgisayar sertifika sunmadı.</translation>
    </message>
    <message>
        <location filename="../src/viewer/ViewerSession.cpp" line="173"/>
        <source>Wrong PIN or password.</source>
        <translation>Yanlış PIN veya şifre.</translation>
    </message>
    <message>
        <location filename="../src/viewer/ViewerSession.cpp" line="175"/>
        <source>The remote computer only accepts connections from its local network.</source>
        <translation>Uzak bilgisayar sadece kendi yerel ağından gelen bağlantıları kabul ediyor.</translation>
    </message>
    <message>
        <location filename="../src/viewer/ViewerSession.cpp" line="177"/>
        <source>Too many failed attempts. The remote computer is refusing logins for a while.</source>
        <translation>Çok fazla hatalı deneme. Uzak bilgisayar bir süre giriş kabul etmeyecek.</translation>
    </message>
    <message>
        <location filename="../src/viewer/ViewerSession.cpp" line="179"/>
        <source>The remote computer already has an active connection.</source>
        <translation>Uzak bilgisayarın zaten etkin bir bağlantısı var.</translation>
    </message>
    <message>
        <location filename="../src/viewer/ViewerSession.cpp" line="181"/>
        <source>Too many wrong attempts. The remote computer generated a new PIN.</source>
        <translation>Çok fazla hatalı deneme. Uzak bilgisayar yeni bir PIN oluşturdu.</translation>
    </message>
    <message>
        <location filename="../src/viewer/ViewerSession.cpp" line="183"/>
        <source>The remote computer runs an incompatible version.</source>
        <translation>Uzak bilgisayar uyumsuz bir sürüm çalıştırıyor.</translation>
    </message>
    <message>
        <location filename="../src/viewer/ViewerSession.cpp" line="184"/>
        <source>Connection refused.</source>
        <translation>Bağlantı reddedildi.</translation>
    </message>
    <message>
        <location filename="../src/viewer/ViewerSession.cpp" line="300"/>
        <source>The connection was closed by the remote computer.</source>
        <translation>Bağlantı uzak bilgisayar tarafından kapatıldı.</translation>
    </message>
    <message>
        <location filename="../src/viewer/ViewerSession.cpp" line="378"/>
        <source>Check on the other computer that the app is open (sharing stops when it is closed) and &quot;Allow remote connections&quot; is on, and use the address shown there.</source>
        <translation>Diğer bilgisayarda uygulamanın açık olduğunu (kapanınca paylaşım durur), &quot;Uzak bağlantılara izin ver&quot; düğmesinin açık olduğunu kontrol edin ve orada gösterilen adresi kullanın.</translation>
    </message>
</context>
</TS>
