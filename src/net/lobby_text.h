#pragma once
#include "pc_locale.h"

namespace pvz::net::labels {
// English, German, Spanish, French, Italian, Japanese. The lobby has two
// columns of 204 px. Keep button captions short even with the focus marker.
inline constexpr Localized kNetwork{u"Network Play", u"Netzwerk", u"Juego en red", u"Jeu en réseau", u"Gioco in rete", u"ネットワーク"};
inline constexpr Localized kDirect{u"Direct UDP", u"UDP direkt", u"UDP directo", u"UDP direct", u"UDP diretto", u"UDP ちょくせつ"};
inline constexpr Localized kRoom{u"Room name", u"Raumname", u"Nombre", u"Nom", u"Nome stanza", u"ルーム名"};
inline constexpr Localized kPort{u"Port", u"Port", u"Puerto", u"Port", u"Porta", u"ポート"};
inline constexpr Localized kAddress{u"Host:port", u"Host:Port", u"Host:puerto", u"Hôte:port", u"Host:porta", u"ホスト:ポート"};
inline constexpr Localized kBind{u"Local port (0 = auto)", u"Lokaler Port (0 = Auto)", u"Puerto local (0 = auto)", u"Port local (0 = auto)", u"Porta locale (0 = auto)", u"ローカルポート (0 = おまかせ)"};
inline constexpr Localized kCode{u"Room code", u"Raumcode", u"Código", u"Code", u"Codice", u"ルームコード"};
inline constexpr Localized kOn{u"Relay ON", u"Relay EIN", u"Relay sí", u"Relais oui", u"Relay sì", u"リレー ON"};
inline constexpr Localized kOff{u"Relay OFF", u"Relay AUS", u"Relay no", u"Relais non", u"Relay no", u"リレー OFF"};
inline constexpr Localized kRefresh{u"Refresh", u"Neu laden", u"Actualizar", u"Actualiser", u"Aggiorna", u"こうしん"};
inline constexpr Localized kNext{u"Next", u"Weiter", u"Siguiente", u"Suite", u"Avanti", u"次へ"};
inline constexpr Localized kRetry{u"Retry", u"Erneut", u"Reintentar", u"Réessayer", u"Riprova", u"もう一度"};
inline constexpr Localized kId{u"Lobby ID", u"Lobby-ID", u"ID de sala", u"ID du salon", u"ID stanza", u"ロビーID"};
inline constexpr Localized kPublic{u"Public IP", u"Externe IP", u"IP pública", u"IP publique", u"IP pubblico", u"グローバルIP"};
inline constexpr Localized kServer{u"Server", u"Server", u"Servidor", u"Serveur", u"Server", u"サーバー"};
inline constexpr Localized kCanceling{u"Cancelling...", u"Abbruch...", u"Cancelando...", u"Annulation...", u"Annullamento...", u"キャンセル中..."};
inline constexpr Localized kCopy{u"Copy ID", u"ID kopieren", u"Copiar ID", u"Copier ID", u"Copia ID", u"IDをコピー"};
inline constexpr Localized kInvite{u"Invite", u"Einladen", u"Invitar", u"Inviter", u"Invita", u"しょうたい"};
inline constexpr Localized kWait{u"Waiting for player...", u"Warte auf Spieler...", u"Esperando al jugador...", u"En attente du joueur...", u"In attesa del giocatore...", u"プレイヤーを待っています..."};
inline constexpr Localized kConnect{u"Connecting...", u"Verbinde...", u"Conectando...", u"Connexion...", u"Connessione...", u"せつぞく中..."};
inline constexpr Localized kCreate{u"Creating Steam lobby...", u"Erstelle Steam-Lobby...", u"Creando sala de Steam...", u"Création du salon Steam...", u"Creo la stanza Steam...", u"Steam ロビーを作っています..."};
inline constexpr Localized kReplace{u"Type to replace", u"Zum Ersetzen tippen", u"Escribe para cambiar", u"Saisir pour remplacer", u"Scrivi per sostituire", u"入力して変更"};
inline constexpr Localized kClear{u"Clear", u"Löschen", u"Borrar", u"Effacer", u"Cancella", u"けす"};
inline constexpr Localized kPaste{u"Paste", u"Einfügen", u"Pegar", u"Coller", u"Incolla", u"はりつけ"};
inline constexpr Localized kInvalid{u"Invalid value", u"Ungültiger Wert", u"Valor no válido", u"Valeur incorrecte", u"Valore non valido", u"入力をチェックしてください"};
inline constexpr Localized kNoPaste{u"Cannot paste", u"Einfügen nicht möglich", u"No se puede pegar", u"Collage impossible", u"Impossibile incollare", u"はりつけできません"};
inline constexpr Localized kSteam{u"Steam unavailable", u"Steam nicht verfügbar", u"Steam no disponible", u"Steam indisponible", u"Steam non disponibile", u"Steam が使えません"};
inline constexpr Localized kBadId{u"Enter a Steam ID", u"Steam-ID eingeben", u"Introduce un ID de Steam", u"Entrez un ID Steam", u"Inserisci un ID Steam", u"Steam ID を入力してください"};
inline constexpr Localized kBadAddress{u"Enter a host and port", u"Host und Port eingeben", u"Indica host y puerto", u"Entrez un hôte et un port", u"Inserisci host e porta", u"ホストとポートを入力してください"};
inline constexpr Localized kBadRoom{u"Enter the room code", u"Raumcode eingeben", u"Indica el código de sala", u"Entrez le code du salon", u"Inserisci il codice stanza", u"ルームコードを入力してください"};
inline constexpr Localized kFailed{u"Connection failed", u"Verbindung fehlgeschlagen", u"Error de conexión", u"Échec de la connexion", u"Connessione fallita", u"せつぞくできません"};
inline constexpr Localized kLanFailed{u"LAN unavailable", u"LAN nicht verfügbar", u"LAN no disponible", u"LAN indisponible", u"LAN non disponibile", u"LAN が使えません"};
inline constexpr Localized kResolve{u"Server not found", u"Server nicht gefunden", u"Servidor no encontrado", u"Serveur introuvable", u"Server non trovato", u"サーバーが見つかりません"};
inline constexpr Localized kProbe{u"STUN failed", u"STUN fehlgeschlagen", u"Error de STUN", u"Échec du STUN", u"STUN fallito", u"STUN に失敗しました"};
inline constexpr Localized kHost{u"Host P1", u"Host P1", u"Anfitrión J1", u"Hôte J1", u"Host G1", u"ホスト P1"};
inline constexpr Localized kClient{u"Client P2", u"Client P2", u"Cliente J2", u"Client J2", u"Client G2", u"ゲスト P2"};
inline constexpr Localized kDelay{u"Delay", u"Latenz", u"Retardo", u"Délai", u"Ritardo", u"ラグ"};
inline constexpr Localized kTicks{u"Ticks", u"Ticks", u"Pasos", u"Cycles", u"Cicli", u"ステップ"};
inline constexpr Localized kResends{u"Resends", u"Erneut gesendet", u"Reenvíos", u"Renvois", u"Reinvii", u"さいそうしん"};
inline constexpr Localized kDesync{u"Desyncs", u"Asynchron", u"Desajustes", u"Désynchros", u"Disallineamenti", u"ずれ"};
inline constexpr Localized kProtected{u"Local save protected", u"Lokaler Spielstand geschützt", u"Partida local protegida", u"Sauvegarde locale protégée", u"Salvataggio locale protetto", u"セーブデータはそのままです"};
inline constexpr Localized kShortcuts{u"F9 - Hide    D - Disconnect", u"F9 - Ausblenden    D - Trennen", u"F9 - Ocultar    D - Salir", u"F9 - Masquer    D - Quitter", u"F9 - Nascondi    D - Esci", u"F9 - とじる    D - せつだん"};
inline constexpr Localized kReturnToMenu{
    u"Disconnected. Saving is disabled. Return to the main menu to restore your local profile.",
    u"Verbindung getrennt. Speichern deaktiviert. Im Hauptmenü wird dein lokales Profil wieder geladen.",
    u"Desconectado. No se puede guardar. Vuelve al menú principal para recuperar tu perfil local.",
    u"Déconnexion. Sauvegarde désactivée. Revenez au menu principal pour retrouver votre profil local.",
    u"Connessione interrotta. Salvataggio disattivato. Torna al menu principale per ripristinare il tuo profilo.",
    u"接続が切れました。セーブできません。メインメニューにもどると元のプロフィールにもどります。"};
inline constexpr Localized kProfileError{
    u"Cannot load local profile. Saving is disabled. Check your files and press F9 in the main menu to retry.",
    u"Lokales Profil nicht geladen. Speichern deaktiviert. Prüfe deine Dateien und drücke im Hauptmenü F9.",
    u"Error al cargar tu perfil. No se puede guardar. Revisa los archivos y pulsa F9 en el menú principal.",
    u"Profil local illisible. Sauvegarde désactivée. Vérifiez vos fichiers et appuyez sur F9 au menu principal.",
    u"Profilo non caricato. Salvataggio disattivato. Controlla i file e premi F9 nel menu principale.",
    u"プロフィールを読みこめません。セーブできません。ファイルを確認してメインメニューでF9を押してください。"};

// User input and peer-provided LAN names must not introduce guest markup.
inline std::u16string Plain(std::string_view value, size_t limit = 36) {
  std::u16string result;
  for (unsigned char c : value.substr(0, limit))
    result += (c >= 32 && c <= 126 && std::string_view("[]{}<>").find(c) == std::string_view::npos) ? c : '?';
  if (value.size() > limit) result += u"...";
  return result;
}
}  // namespace pvz::net::labels
