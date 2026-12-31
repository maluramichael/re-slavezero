#include <re/ci_path.h>

#include "assets/language.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <stdexcept>

#include "assets/level.h"
#include "assets/menu_data.h"
#include "assets/zip.h"
#include "platform/system.h"
#include "re/log.h"

namespace sz {
namespace {

constexpr int kLanguages = 5;
constexpr const char* kStrings[kLanguages] = {"strings.dat", "GermanStrings.dat", "FrenchStrings.dat",
                                              "ItalianStrings.dat", "SpanishStrings.dat"};
constexpr const char* kSpeech[kLanguages] = {"vo.zip", "vo_gr.zip", "vo_fr.zip", "vo_it.zip", "vo_sp.zip"};
constexpr const char* kPrologue[kLanguages] = {"prologue.txt", "GermanPrologue.txt", "FrenchPrologue.txt",
                                               "ItalianPrologue.txt", "SpanishPrologue.txt"};
constexpr const char* kCredits[kLanguages] = {"credits.txt", "GermanCredits.txt", "FrenchCredits.txt",
                                              "ItalianCredits.txt", "SpanishCredits.txt"};

// English, German, French, Italian, Spanish; in the letter case the original's tables of each language have.
constexpr const char* kWords[][kLanguages] = {
    {"music", "MUSIK", "Musique", "musica", "música"},
    {"ambient sound", "UMGEBUNGSGERÄUSCHE", "Sons d'ambiance", "suoni ambientali", "sonido ambiente"},
    {"reverb", "HALL", "Réverbération", "riverbero", "reverberación"},
    {"fullscreen", "VOLLBILD", "Plein écran", "schermo intero", "pantalla completa"},
    {"widescreen", "BREITBILD", "Écran large", "schermo largo", "pantalla ancha"},
    {"bump mapping", "BUMP-MAPPING", "Bump mapping", "bump mapping", "bump mapping"},
    {"renderer", "RENDERER", "Moteur de rendu", "renderer", "renderizador"},
    {"performance display", "LEISTUNGSANZEIGE", "Affichage des performances", "indicatore prestazioni",
     "indicador de rendimiento"},
    {"corner of the display", "ECKE DER ANZEIGE", "Coin de l'affichage", "angolo dell'indicatore",
     "esquina del indicador"},
    {"small", "KLEIN", "Petit", "piccolo", "pequeño"},
    {"detailed", "AUSFÜHRLICH", "Détaillé", "dettagliato", "detallado"},
    {"top left", "OBEN LINKS", "En haut à gauche", "in alto a sinistra", "arriba a la izquierda"},
    {"top right", "OBEN RECHTS", "En haut à droite", "in alto a destra", "arriba a la derecha"},
    {"bottom left", "UNTEN LINKS", "En bas à gauche", "in basso a sinistra", "abajo a la izquierda"},
    {"bottom right", "UNTEN RECHTS", "En bas à droite", "in basso a destra", "abajo a la derecha"},
    {"skip movies", "FILME ÜBERSPRINGEN", "Passer les films", "salta i filmati", "saltar vídeos"},
    {"modern controls", "MODERNE STEUERUNG", "Commandes modernes", "comandi moderni", "controles modernos"},
    {"forward", "VORWÄRTS", "Avancer", "avanti", "adelante"},
    {"backward", "RÜCKWÄRTS", "Reculer", "indietro", "atrás"},
    {"strafe left", "SCHRITT LINKS", "Pas à gauche", "passo a sinistra", "paso a la izquierda"},
    {"strafe right", "SCHRITT RECHTS", "Pas à droite", "passo a destra", "paso a la derecha"},
    {"turn left", "NACH LINKS DREHEN", "Tourner à gauche", "gira a sinistra", "girar a la izquierda"},
    {"turn right", "NACH RECHTS DREHEN", "Tourner à droite", "gira a destra", "girar a la derecha"},
    {"look up", "NACH OBEN SEHEN", "Regarder en haut", "guarda in alto", "mirar arriba"},
    {"look down", "NACH UNTEN SEHEN", "Regarder en bas", "guarda in basso", "mirar abajo"},
    {"look ahead", "GERADEAUS SEHEN", "Regarder devant", "guarda avanti", "mirar al frente"},
    {"jump", "SPRINGEN", "Sauter", "salta", "saltar"},
    {"fire", "FEUERN", "Tirer", "fuoco", "disparar"},
    {"rockets", "RAKETEN", "Roquettes", "razzi", "cohetes"},
    {"stomp", "STAMPFEN", "Piétiner", "calpesta", "pisotón"},
    {"change weapon", "WAFFE WECHSELN", "Changer d'arme", "cambia arma", "cambiar arma"},
    {"change view", "ANSICHT WECHSELN", "Changer de vue", "cambia visuale", "cambiar vista"},
    {"on", "AN", "Oui", "sì", "sí"},
    {"off", "AUS", "Non", "no", "no"},
    {"software", "SOFTWARE", "Logiciel", "software", "software"},
    {"press a key", "TASTE DRÜCKEN", "Appuyez sur une touche", "premi un tasto", "pulsa una tecla"},
    {"lines", "ZEILEN", "lignes", "righe", "líneas"},
    {"Quick save", "SCHNELLSPEICHERN", "Sauvegarde rapide", "salvataggio rapido", "guardado rápido"},
    {"Quick load", "SCHNELLLADEN", "Chargement rapide", "caricamento rapido", "carga rápida"},
    {"QUICK: ", "SCHNELL: ", "Rapide : ", "rapido: ", "rápido: "},
    {"left mouse", "MAUS LINKS", "souris gauche", "mouse sinistro", "ratón izquierdo"},
    {"right mouse", "MAUS RECHTS", "souris droite", "mouse destro", "ratón derecho"},
    {"middle mouse", "MAUS MITTE", "souris milieu", "mouse centrale", "ratón central"},
    {"space", "LEERTASTE", "espace", "spazio", "espacio"},
    {"left", "PFEIL LINKS", "flèche gauche", "freccia sinistra", "flecha izquierda"},
    {"right", "PFEIL RECHTS", "flèche droite", "freccia destra", "flecha derecha"},
    {"up", "PFEIL OBEN", "flèche haut", "freccia su", "flecha arriba"},
    {"down", "PFEIL UNTEN", "flèche bas", "freccia giù", "flecha abajo"},
    {"home", "POS1", "Origine", "inizio", "inicio"},
    {"end", "ENDE", "Fin", "fine", "fin"},
    {"insert", "EINFG", "Inser", "ins", "insertar"},
    {"delete", "ENTF", "Suppr", "canc", "supr"},
    {"pageup", "BILD AUF", "Page préc", "pag su", "re pág"},
    {"pagedown", "BILD AB", "Page suiv", "pag giù", "av pág"},
    {"enter", "EINGABE", "Entrée", "invio", "intro"},
    {"shift", "UMSCHALT", "Maj", "maiusc", "mayús"},
    {"control", "STRG", "Ctrl", "ctrl", "control"},
    {"play the music", "MUSIK ABSPIELEN", "Jouer la musique", "riproduci la musica", "reproducir la música"},
    {"play the sounds of the surroundings", "GERÄUSCHE DER UMGEBUNG ABSPIELEN", "Jouer les sons d'ambiance",
     "riproduci i suoni dell'ambiente", "reproducir los sonidos del entorno"},
    {"sounds echo in halls and streets, only with modern controls",
     "KLÄNGE HALLEN IN GEBÄUDEN UND STRASSEN, NUR MIT MODERNER STEUERUNG",
     "Les sons résonnent dans les salles et les rues, avec les commandes modernes",
     "i suoni riecheggiano in sale e strade, solo con i comandi moderni",
     "los sonidos resuenan en salas y calles, solo con controles modernos"},
    {"show the game over the whole screen, without a frame", "DAS SPIEL AUF DEM GANZEN BILDSCHIRM ZEIGEN, OHNE RAHMEN",
     "Afficher le jeu sur tout l'écran, sans cadre", "mostra il gioco a tutto schermo, senza cornice",
     "mostrar el juego en toda la pantalla, sin marco"},
    {"a wider screen shows more to the sides instead of black bars",
     "EIN BREITERER BILDSCHIRM ZEIGT AN DEN SEITEN MEHR STATT SCHWARZER BALKEN",
     "Un écran large montre plus sur les côtés au lieu de bandes noires",
     "uno schermo più largo mostra di più ai lati invece di bande nere",
     "una pantalla ancha muestra más a los lados en vez de franjas negras"},
    {"the armour of your mech gets a relief", "DIE PANZERUNG DEINES MECHS BEKOMMT EIN RELIEF",
     "Le blindage de votre robot prend du relief", "la corazza del tuo robot acquista rilievo",
     "el blindaje de tu robot adquiere relieve"},
    {"direct3d 9 or the software renderer", "DIRECT3D 9 ODER DER SOFTWARE-RENDERER", "Direct3D 9 ou le rendu logiciel",
     "direct3d 9 o il rendering software", "direct3d 9 o el renderizado por software"},
    {"a new game starts in the first mission, without the intro",
     "EIN NEUES SPIEL BEGINNT IN DER ERSTEN MISSION, OHNE VORSPANN",
     "Une nouvelle partie commence à la première mission, sans l'intro",
     "una nuova partita inizia dalla prima missione, senza l'introduzione",
     "un juego nuevo empieza en la primera misión, sin la introducción"},
    {"space jumps, v changes the view, f5 and f9 save and load, the mouse moves as in other games",
     "LEERTASTE SPRINGT, V WECHSELT DIE ANSICHT, F5 SPEICHERT, F9 LÄDT, MAUS WIE IN ANDEREN SPIELEN",
     "Espace saute, V change la vue, F5 et F9 sauvent et chargent, souris habituelle",
     "spazio salta, v cambia visuale, f5 e f9 salvano e caricano, mouse come in altri giochi",
     "espacio salta, v cambia la vista, f5 y f9 guardan y cargan, ratón como en otros juegos"},
    {"enter or click, then press the new key", "EINGABE ODER KLICK, DANN DIE NEUE TASTE DRÜCKEN",
     "Entrée ou clic, puis la nouvelle touche", "invio o clic, poi premi il nuovo tasto",
     "intro o clic, luego pulsa la nueva tecla"},
};

// From this file's UTF-8 to Latin-1, which is all these words need.
std::string latin1(const char* text) {
    std::string out;
    for (; *text; ++text) {
        const auto byte = static_cast<unsigned char>(*text);
        if (byte >= 0xC0 && text[1])
            out += static_cast<char>((byte & 0x03) << 6 | (static_cast<unsigned char>(*++text) & 0x3F));
        else
            out += *text;
    }
    return out;
}

}  // namespace

int language_of(const std::string& game) {
    std::ifstream in(stream_name(re::ci_path(game + "/szOptions.ini")));
    int language = 0;
    bool here = false;
    for (std::string line; std::getline(in, line);) {
        line.erase(std::remove_if(line.begin(), line.end(), [](char c) { return c == ' ' || c == '\r'; }), line.end());
        line = lower(line);
        if (!line.empty() && line[0] == '[')
            here = line == "[localization]";
        else if (here && line.rfind("version=", 0) == 0)
            language = std::atoi(line.c_str() + 8);
    }
    return language >= 0 && language < kLanguages ? language : 0;
}

std::map<std::string, std::string> game_texts(const std::string& game) {
    ZipArchive tables(game + "/Data/dat.zip");
    std::map<std::string, std::string> texts = read_dat(tables.read(kStrings[0]))["English"];
    const int language = language_of(game);
    if (!language) return texts;
    // The tables of the languages spell a few keys in another case.
    std::map<std::string, std::string> keys;
    for (const auto& entry : texts) keys[lower(entry.first)] = entry.first;
    try {
        Dat table = read_dat(tables.read(kStrings[language]));
        for (const auto& [key, value] : table["English"]) {
            const auto found = keys.find(lower(key));
            texts[found == keys.end() ? key : found->second] = value;
        }
    } catch (const std::runtime_error& error) {
        re::log_line("no %s, the texts are English: %s", kStrings[language], error.what());
    }
    return texts;
}

std::string speech_archive(const std::string& game) {
    const std::string data = game + "/Data/";
    for (const char* name : {kSpeech[language_of(game)], kSpeech[0], kSpeech[1], kSpeech[2], kSpeech[3], kSpeech[4]})
        if (std::ifstream(stream_name(re::ci_path(data + name)))) return data + name;
    return data + kSpeech[0];
}

std::string prologue_file(const std::string& game) {
    const std::string own = game + "/" + kPrologue[language_of(game)];
    return std::ifstream(stream_name(re::ci_path(own))) ? own : game + "/" + kPrologue[0];
}

std::string credits_file(const std::string& game) {
    const std::string own = game + "/" + kCredits[language_of(game)];
    return std::ifstream(stream_name(re::ci_path(own))) ? own : game + "/" + kCredits[0];
}

std::string own_word(int language, const std::string& english) {
    if (language > 0 && language < kLanguages)
        for (const auto& word : kWords)
            if (english == word[0]) return latin1(word[language]);
    return english;
}

}  // namespace sz
