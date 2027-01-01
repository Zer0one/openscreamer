/* own_texts.h - the port's own words inside a game: see own_texts.c */
#ifndef COMMON_OWN_TEXTS_H
#define COMMON_OWN_TEXTS_H

typedef enum os_own_text {
    OS_TEXT_NOT_SAVED,          /* the player's progress could not be written */
    OS_TEXT_SAVES_DAMAGED,      /* what was kept cannot be read: it is left as it is and nothing is written */
    OS_TEXT_REPLAY_MISSING,     /* a replay that is not there or cannot be played */
    OS_TEXT_REPLAY_OLD,         /* one of an older version */
    OS_TEXT_REPLAY_NOT_SAVED,
    OS_TEXT_LEAGUE_LOCKED,
    OS_TEXT_PAUSED,
    OS_TEXT_RESET,              /* the car's physics failed */
    OS_TEXT_ULTRA_DETAIL,       /* Screamer's fourth detail, after LOW, MID and HI DETAIL */
    /* the notices over the picture (host_notice) */
    OS_NOTICE_FM_PLAYS,         /* Screamer without its CD songs: the sound card's are played */
    OS_NOTICE_NO_MUSIC,
    OS_NOTICE_NO_AWE32,         /* Screamer's AWE32 without its files: the OPL3 plays */
    OS_NOTICE_NO_GRAVIS,        /* ... and its Gravis UltraSound */
    OS_NOTICE_DISC_SILENT,      /* a disc put in that has data alone */
    OS_NOTICE_DISC_UNREADABLE,
    OS_NOTICE_NO_3DFX,          /* 3Dfx or 65K colours without their files: what is drawn instead */
    OS_NOTICE_NO_65K,
    OS_OWN_TEXTS
} os_own_text;

/* in the language of the game being played; it stays there */
const char *os_own_text_of(os_own_text which);
/* in English: what goes to a log or to a frontend, which speak no game's language */
const char *os_own_text_english(os_own_text which);

#endif
