#pragma once
#include "pc_locale.h"

namespace pvz::setup {
inline constexpr Localized kChoose{
    u"Choose a Plants vs. Zombies XBLA package or Xbox 360 disc image",
    u"Plants vs. Zombies: XBLA-Paket oder Xbox 360-Disc-Image wählen",
    u"Elige el paquete XBLA o la imagen de disco de Xbox 360 de Plants vs. Zombies",
    u"Choisissez le fichier XBLA ou l'image disque Xbox 360 de Plants vs. Zombies",
    u"Scegli il pacchetto XBLA o l'immagine disco Xbox 360 di Plants vs. Zombies",
    u"Plants vs. Zombies の XBLA パッケージか Xbox 360 ディスクイメージを選んでください"};
inline constexpr Localized kChecking{u"Checking game files...", u"Spieldateien prüfen...", u"Verificando archivos...",
    u"Vérification des fichiers...", u"Verifica dei file...", u"ゲームファイルを確認中..."};
inline constexpr Localized kInstalling{u"Installing game files...", u"Installation läuft...", u"Instalando el juego...",
    u"Installation du jeu...", u"Installazione del gioco...", u"ゲームをインストール中..."};
inline constexpr Localized kEdition{
    u"Did you purchase the full Xbox LIVE Arcade version of Plants vs. Zombies?\n\nChoose Yes for the full game or No for the trial. You can unlock the full game later from the main menu. Cancel exits without installing.",
    u"Hast du die Vollversion von Plants vs. Zombies für Xbox LIVE Arcade gekauft?\n\nJa installiert die Vollversion, Nein die Testversion. Du kannst die Vollversion später im Hauptmenü freischalten. Abbrechen beendet die Installation.",
    u"¿Compraste la versión completa de Plants vs. Zombies para Xbox LIVE Arcade?\n\nElige Sí para la versión completa o No para la prueba. Puedes desbloquear el juego después en el menú principal. Cancelar sale sin instalar.",
    u"Avez-vous acheté la version complète de Plants vs. Zombies sur Xbox LIVE Arcade ?\n\nOui installe le jeu complet, Non la démo. Vous pourrez débloquer le jeu dans le menu principal. Annuler quitte sans installer.",
    u"Hai acquistato la versione completa di Plants vs. Zombies per Xbox LIVE Arcade?\n\nScegli Sì per il gioco completo o No per la prova. Puoi sbloccare il gioco in seguito dal menu principale. Annulla esce senza installare.",
    u"Xbox LIVE Arcade 版 Plants vs. Zombies の完全版を購入しましたか？\n\n「はい」で完全版、「いいえ」で体験版をインストールします。メインメニューから後で完全版に切り替えられます。「キャンセル」でインストールせずに終了します。"};
inline constexpr Localized kInvalid{
    u"Check your XBLA package or Xbox 360 disc image.", u"Prüfe das XBLA-Paket oder das Xbox 360-Disc-Image.",
    u"Comprueba el paquete XBLA o la imagen de disco de Xbox 360.", u"Vérifiez le fichier XBLA ou l'image disque Xbox 360.",
    u"Controlla il pacchetto XBLA o l'immagine disco Xbox 360.", u"XBLA パッケージか Xbox 360 ディスクイメージをチェックしてください。"};
inline constexpr Localized kWrite{
    u"Cannot save the game files. Check folder permissions and free space.",
    u"Speichern fehlgeschlagen. Prüfe Schreibrechte und freien Speicher.",
    u"No se pudo guardar. Comprueba los permisos y el espacio disponible.",
    u"Échec de l'enregistrement. Vérifiez les droits et l'espace libre.",
    u"Salvataggio fallito. Controlla i permessi e lo spazio libero.",
    u"ファイルをセーブできません。ディスクとフォルダの設定をチェックしてください。"};
}  // namespace pvz::setup
