/*
 * own_texts.c - what the port has to say inside a game or over its picture, where the original has
 * no line for it.
 *
 * It is said in the language of the game: every edition of the three games has one, that of its
 * LOCAL container, with no choice of it in the game, and the table of releases names it
 * (engine/releases.c).  Files that are no known release go by the nearest one's.
 *
 * THE WORDS are the game's own wherever its text files have them (NOT AVAILABLE, REPLAY, DETT.).
 * Those of a game's picture are in the plain capitals every font of theirs has, at most 32, what
 * Rally's line holds; the notices are in the port's own letters, which have no accents.  A text
 * without a translation is one that no edition in that language can show, and is in English.
 */
#include <string.h>

#include "common/own_texts.h"
#include "engine/releases.h"
#include "host/port.h"

enum { ENGLISH, ITALIAN, POLISH, LANGUAGES };

static const char *const words[OS_OWN_TEXTS][LANGUAGES] = {
    [OS_TEXT_NOT_SAVED]         = { "PROGRESS NOT SAVED",         "PROGRESSI NON SALVATI" },
    [OS_TEXT_SAVES_DAMAGED]     = { "SAVES DAMAGED: NOT SAVING",  "DATI ROVINATI: NON SALVO" },
    [OS_TEXT_REPLAY_MISSING]    = { "REPLAY NOT AVAILABLE",       "REPLAY NON DISPONIBILE" },
    [OS_TEXT_REPLAY_OLD]        = { "REPLAY OF AN OLDER VERSION", "REPLAY DI VERSIONE VECCHIA" },
    [OS_TEXT_REPLAY_NOT_SAVED]  = { "REPLAY NOT SAVED",           "REPLAY NON SALVATO" },
    [OS_TEXT_LEAGUE_LOCKED]     = { "NOT AVAILABLE",              "NON DISPONIBILE" },
    [OS_TEXT_PAUSED]            = { "PAUSED",                     "PAUSA" },
    [OS_TEXT_RESET]             = { "R TO RESET",                 "R PER RICOMINCIARE" },
    [OS_TEXT_ULTRA_DETAIL]      = { "ULTRA DETAIL",               "DETT. ULTRA" },
    [OS_NOTICE_FM_PLAYS]        = { "CD music not found: FM music plays instead.", "Musica CD non trovata: suona la musica FM." },
    [OS_NOTICE_NO_MUSIC]        = { "CD music not found: the game plays without music.", "Musica CD non trovata: si gioca senza musica.",
                                    "Brak muzyki CD: gra bez muzyki." },
    [OS_NOTICE_NO_AWE32]        = { "AWE32 files not found: OPL3 plays instead.", "File AWE32 non trovati: suona l'OPL3." },
    [OS_NOTICE_NO_GRAVIS]       = { "Gravis UltraSound files not found: OPL3 plays instead.", "File Gravis UltraSound non trovati: suona l'OPL3." },
    [OS_NOTICE_DISC_SILENT]     = { "This disc has no audio tracks.", "Questo disco non ha tracce audio.", "Ta plyta nie ma sciezek audio." },
    [OS_NOTICE_DISC_UNREADABLE] = { "This disc image cannot be read.", "Questa immagine di disco non si legge.", "Nie mozna odczytac obrazu plyty." },
    [OS_NOTICE_NO_3DFX]         = { "3Dfx files not found: software rendering is used.", "File 3Dfx non trovati: si usa il software.",
                                    "Brak plikow 3Dfx: uzyto trybu programowego." },
    [OS_NOTICE_NO_65K]          = { "65K-color files not found: 256 colors are used.", "File a 65K colori non trovati: si usano 256 colori.",
                                    "Brak plikow 65K kolorow: uzyto 256 kolorow." },
};

const char *os_own_text_english(os_own_text which) { return words[which][ENGLISH]; }

const char *os_own_text_of(os_own_text which)
{
    const os_release *const release = os_release_now(NULL);
    const char *const language = release ? release->language : "en";
    const char *const said = words[which][!strcmp(language, "it") ? ITALIAN : !strcmp(language, "pl") ? POLISH : ENGLISH];
    return said ? said : os_own_text_english(which);
}
