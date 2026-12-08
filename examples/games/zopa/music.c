/* Dangerous Dev: the music. A little tracker of four voices (a bass, a lead
 * of two detuned pulses, an arpeggio of the chord, drums), with an echo,
 * played as a stream made as the game goes. Each part of a level has a song;
 * crossing into another changes it on the beat.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "game.h"

#define RATE 22050
int music_on = 1;

typedef struct {
    const char *bass, *lead, *drums;
    const char *chords;   /* four, one each eight steps: "Am F Dm E" */
} pattern_t;
typedef struct {
    const unsigned char *order;
    int n, loop;          /* the patterns in turn; where it goes on from at the end (-1: it stops) */
    int bpm, duty;        /* the lead's pulse: 0 an eighth, 1 a quarter, 2 a half */
    int detune, lead_vol, square_bass, arp, echo;   /* echo 0..100 */
} song_t;

/* the patterns: 32 sixteenths each; bass, lead, drums (K kick, S snare, H hat, O open hat, C clap, T tom), and four chords for the arpeggio */
static const pattern_t patterns[] = {
    {   /* title intro */
        "A-2 ... ... ... E-3 ... ... ... F-2 ... ... ... C-3 ... ... ... D-2 ... ... ... A-2 ... ... ... E-2 ... ... ... B-2 ... ... ...",
        "... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ...",
        "K . . . H . . . S . . . H . . . K . . . H . . . S . . . H . H H",
        "Am F Dm E",
    },
    {   /* title A */
        "A-2 ... A-2 A-3 ... A-2 A-3 A-2 F-2 ... F-2 F-3 ... F-2 F-3 F-2 D-2 ... D-2 D-3 ... D-2 D-3 D-2 E-2 ... E-2 E-3 ... E-2 E-3 E-2",
        "A-4 ... C-5 ... E-5 ... D-5 C-5 B-4 ... A-4 ... G-4 ... A-4 ... --- ... ... ... F-4 ... A-4 ... C-5 ... B-4 A-4 G#4 ... E-4 ...",
        "K . H . S . H . K . K H S . H H K . H . S . H . K . K H S H S S",
        "Am F Dm E",
    },
    {   /* title B */
        "C-2 ... C-2 C-3 ... C-2 C-3 C-2 A-2 ... A-2 A-3 ... A-2 A-3 A-2 F-2 ... F-2 F-3 ... F-2 F-3 F-2 E-2 ... E-2 E-3 ... E-2 E-3 E-2",
        "E-5 ... E-5 F-5 E-5 ... D-5 ... C-5 ... D-5 ... B-4 ... ... ... C-5 ... A-4 ... F-4 ... A-4 ... G#4 ... B-4 ... E-5 ... ... ...",
        "K . H . S . H . K . K H S . H H K . H . S . H . K . K H S H S S",
        "C Am F E",
    },
    {   /* title C */
        "D-1 D-2 D-1 D-2 D-1 D-2 D-1 D-2 C-1 C-2 C-1 C-2 C-1 C-2 C-1 C-2 A#1 A#2 A#1 A#2 A#1 A#2 A#1 A#2 E-1 E-2 E-1 E-2 E-1 E-2 E-1 E-2",
        "F-5 ... A-5 ... G-5 ... F-5 ... E-5 ... G-5 ... E-5 ... C-5 ... D-5 ... F-5 ... A-5 ... G#5 ... B-5 ... G#5 ... E-5 ... ... ...",
        "K . H K S . H . K . H K S . H O K . H K S . H . K K H K S T C C",
        "Dm C A# E",
    },
    {   /* wh intro */
        "A-2 ... A-2 A-3 ... A-2 A-3 A-2 F-2 ... F-2 F-3 ... F-2 F-3 F-2 C-2 ... C-2 C-3 ... C-2 C-3 C-2 G-2 ... G-2 G-3 ... G-2 G-3 G-2",
        "... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ...",
        "K . . . H . . . S . . . H . . . K . . . H . . . S . . . H . H H",
        "Am F C G",
    },
    {   /* wh A */
        "A-2 ... A-2 A-3 ... A-2 A-3 A-2 F-2 ... F-2 F-3 ... F-2 F-3 F-2 C-2 ... C-2 C-3 ... C-2 C-3 C-2 G-2 ... G-2 G-3 ... G-2 G-3 G-2",
        "A-4 ... C-5 ... E-5 ... A-5 ... G-5 ... F-5 ... E-5 ... C-5 ... E-5 ... D-5 ... C-5 ... G-4 ... B-4 ... D-5 ... G-5 ... ... ...",
        "K . H . S . H . K . K H S . H H K . H . S . H . K . K H S H S S",
        "Am F C G",
    },
    {   /* wh B */
        "D-2 ... D-2 D-3 ... D-2 D-3 D-2 A-2 ... A-2 A-3 ... A-2 A-3 A-2 E-2 ... E-2 E-3 ... E-2 E-3 E-2 A-2 ... A-2 A-3 ... A-2 A-3 A-2",
        "F-5 ... E-5 D-5 ... C-5 D-5 ... E-5 ... ... ... A-4 ... C-5 ... G#4 ... B-4 ... E-5 ... D-5 ... C-5 ... B-4 ... A-4 ... ... ...",
        "K . H . S . H . K . K H S . H H K . H . S . H . K . K H S H S S",
        "Dm Am E Am",
    },
    {   /* wh bridge */
        "F-2 ... ... F-2 ... ... F-3 ... G-2 ... ... G-2 ... ... G-3 ... E-2 ... ... E-2 ... ... E-3 ... A-2 ... ... A-2 ... ... A-3 ...",
        "C-5 ... ... A-4 C-5 ... D-5 ... D-5 ... ... B-4 D-5 ... G-5 ... E-5 ... ... ... G-5 ... E-5 ... A-5 ... G-5 ... E-5 ... C-5 ...",
        "K . . H S . . H K . K H S . . H K . . H S . . H K . K H S T C C",
        "F G Em Am",
    },
    {   /* wh break */
        "A-2 ... ... ... ... ... ... ... F-2 ... ... ... ... ... ... ... C-2 ... ... ... ... ... ... ... E-2 ... ... ... ... ... ... ...",
        "E-6 ... ... ... ... ... ... ... C-6 ... ... ... ... ... ... ... G-5 ... ... ... ... ... ... ... G#5 ... ... ... B-5 ... ... ...",
        "K . . . . . . . S . . . . . . . K . . K . . . . S . . . C . C C",
        "Am F C E",
    },
    {   /* wh counter */
        "A-2 A-3 A-2 A-3 A-2 A-3 A-2 A-3 F-2 F-3 F-2 F-3 F-2 F-3 F-2 F-3 C-2 C-3 C-2 C-3 C-2 C-3 C-2 C-3 G-2 G-3 G-2 G-3 G-2 G-3 G-2 G-3",
        "E-5 E-5 ... A-5 ... E-5 C-5 ... F-5 F-5 ... A-5 ... F-5 C-5 ... G-5 G-5 ... C-6 ... G-5 E-5 ... D-5 ... B-4 ... G-4 ... B-4 ...",
        "K . H K S . H . K . H K S . H O K . H K S . H . K K H K S T C C",
        "Am F C G",
    },
    {   /* wh groove */
        "A-2 ... A-2 A-2 ... A-2 A-2 ... A-2 ... A-2 A-2 ... A-2 A-2 ... F-2 ... F-2 F-2 ... F-2 F-2 ... G-2 ... G-2 G-2 ... G-2 G-2 ...",
        "A-4 ... A-4 C-5 ... A-4 D-5 ... E-5 ... ... D-5 C-5 ... A-4 ... F-4 ... A-4 C-5 ... F-5 ... E-5 ... D-5 ... ... B-4 ... G-4 B-4",
        "K . H . S . H . K . K H S . H H K . H . S . H . K . K H S H S S",
        "Am Am F G",
    },
    {   /* st intro */
        "E-2 ... ... E-2 ... ... E-3 ... C-2 ... ... C-2 ... ... C-3 ... D-2 ... ... D-2 ... ... D-3 ... B-2 ... ... B-2 ... ... B-3 ...",
        "... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ...",
        "K . . . O . . . K . . . O . . . K . . . O . . . K . . . O . O .",
        "Em C D B",
    },
    {   /* st A */
        "E-2 ... ... E-2 ... ... E-3 ... C-2 ... ... C-2 ... ... C-3 ... D-2 ... ... D-2 ... ... D-3 ... B-2 ... ... B-2 ... ... B-3 ...",
        "E-4 ... G-4 ... B-4 ... E-5 ... D-5 ... ... ... C-5 ... B-4 ... C-5 ... ... ... E-5 ... G-5 ... F#5 ... ... ... D#5 ... B-4 ...",
        "K . . . H . . . S . . . H . . . K . . . H . . . S . . . H . H H",
        "Em C D B",
    },
    {   /* st B */
        "C-2 ... ... C-2 ... ... C-3 ... A-2 ... ... A-2 ... ... A-3 ... B-2 ... ... B-2 ... ... B-3 ... E-2 ... ... E-2 ... ... E-3 ...",
        "G-5 ... F#5 ... E-5 ... C-5 ... E-5 ... ... ... A-4 ... C-5 ... D#5 ... F#5 ... B-5 ... A-5 ... G-5 ... F#5 ... E-5 ... ... ...",
        "K . H . S . H . K . K H S . H H K . H . S . H . K . K H S H S S",
        "C Am B Em",
    },
    {   /* st C */
        "A-2 ... E-3 ... A-3 ... E-3 ... E-2 ... B-2 ... E-3 ... B-2 ... C-2 ... G-2 ... C-3 ... G-2 ... B-2 ... F#3 ... B-3 ... F#3 ...",
        "A-4 ... ... C-5 E-5 ... ... A-5 G-5 ... ... E-5 B-4 ... ... G-4 C-5 ... E-5 ... G-5 ... E-5 ... D#5 ... F#5 ... A-5 ... F#5 ...",
        "K . . H S . . H K . K H S . . H K . . H S . . H K . K H S T C C",
        "Am Em C B",
    },
    {   /* st eerie */
        "E-2 ... ... ... ... ... ... ... C-2 ... ... ... ... ... ... ... A-2 ... ... ... ... ... ... ... B-2 ... ... ... ... ... ... ...",
        "B-5 ... ... ... ... ... ... ... G-5 ... ... ... ... ... ... ... A-5 ... ... ... G-5 ... ... ... F#5 ... ... ... ... ... ... ...",
        "K . . . O . . . K . . . O . . . K . . . O . . . K . . . O . O .",
        "Em C Am B",
    },
    {   /* rf intro */
        "D-2 ... D-2 D-3 ... D-2 D-3 D-2 A#2 ... A#2 A#3 ... A#2 A#3 A#2 C-2 ... C-2 C-3 ... C-2 C-3 C-2 A-2 ... A-2 A-3 ... A-2 A-3 A-2",
        "... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ...",
        "K . H K S . H . K . H K S . H O K . H K S . H . K K H K S T C C",
        "Dm A# C A",
    },
    {   /* rf A */
        "D-2 ... D-2 D-3 ... D-2 D-3 D-2 A#2 ... A#2 A#3 ... A#2 A#3 A#2 C-2 ... C-2 C-3 ... C-2 C-3 C-2 A-2 ... A-2 A-3 ... A-2 A-3 A-2",
        "D-5 ... D-5 F-5 ... D-5 A-5 ... G-5 ... F-5 ... E-5 ... C-5 ... E-5 ... E-5 G-5 ... E-5 C-6 ... A-5 ... G-5 ... E-5 ... C#5 ...",
        "K . H K S . H . K . H K S . H O K . H K S . H . K K H K S T C C",
        "Dm A# C A",
    },
    {   /* rf B */
        "D-2 D-3 D-2 D-3 D-2 D-3 D-2 D-3 G-2 G-3 G-2 G-3 G-2 G-3 G-2 G-3 A#2 A#3 A#2 A#3 A#2 A#3 A#2 A#3 A-2 A-3 A-2 A-3 A-2 A-3 A-2 A-3",
        "F-5 ... A-5 ... D-6 ... ... C-6 A#5 ... A-5 G-5 ... F-5 ... E-5 F-5 ... ... ... G-5 ... F-5 E-5 ... D-5 E-5 ... F-5 ... E-5 C#5",
        "K . H K S . H . K . H K S . H O K . H K S . H . K K H K S T C C",
        "Dm Gm A# A",
    },
    {   /* rf C */
        "G-2 ... G-2 G-2 ... G-2 G-2 ... D-2 ... D-2 D-2 ... D-2 D-2 ... A#2 ... A#2 A#2 ... A#2 A#2 ... C-2 ... C-2 C-2 ... C-2 C-2 ...",
        "A#4 ... D-5 ... G-5 ... A#5 ... A-5 ... F-5 ... D-5 ... F-5 ... F-5 ... A#5 ... D-6 ... C-6 ... C-6 ... A#5 ... A-5 ... G-5 ...",
        "K H O H S H O H K H O H S H O H K H O H S H O H K H O H S S T T",
        "Gm Dm A# C",
    },
    {   /* rf riff */
        "D-2 ... D-2 ... D-2 ... D-2 ... D-2 ... D-2 ... D-2 ... D-2 ... C-2 ... C-2 ... C-2 ... C-2 ... A-2 ... A-2 ... A-2 ... A-2 ...",
        "D-4 D-4 F-4 D-4 G-4 D-4 A-4 G-4 D-4 D-4 F-4 D-4 A#4 A-4 G-4 F-4 C-4 C-4 E-4 C-4 G-4 C-4 A#4 G-4 A-4 ... ... A-4 C#5 ... E-5 ...",
        "K . . . . . . . S . . . . . . . K . . K . . . . S . . . C . C C",
        "Dm Dm C A",
    },
    {   /* ov intro */
        "G-2 ... D-3 ... G-3 ... D-3 ... D#2 ... A#2 ... D#3 ... A#2 ... F-2 ... C-3 ... F-3 ... C-3 ... D-2 ... A-2 ... D-3 ... A-2 ...",
        "... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ...",
        "K . . . O . . . K . . . O . . . K . . . O . . . K . . . O . O .",
        "Gm D# F D",
    },
    {   /* ov A */
        "G-2 ... D-3 ... G-3 ... D-3 ... D#2 ... A#2 ... D#3 ... A#2 ... F-2 ... C-3 ... F-3 ... C-3 ... D-2 ... A-2 ... D-3 ... A-2 ...",
        "G-4 ... A#4 ... D-5 ... G-5 ... F-5 ... D#5 ... D-5 ... A#4 ... C-5 ... D-5 ... F-5 ... A-5 ... F#5 ... ... ... D-5 ... ... ...",
        "K . H . S . H . K . K H S . H H K . H . S . H . K . K H S H S S",
        "Gm D# F D",
    },
    {   /* ov B */
        "C-2 ... C-2 C-3 ... C-2 C-3 C-2 G-2 ... G-2 G-3 ... G-2 G-3 G-2 D#2 ... D#2 D#3 ... D#2 D#3 D#2 D-2 ... D-2 D-3 ... D-2 D-3 D-2",
        "D#5 ... ... D-5 C-5 ... A#4 ... D-5 ... ... G-4 A#4 ... D-5 ... G-5 ... F-5 ... D#5 ... D-5 ... C-5 ... A-4 ... F#4 ... A-4 ...",
        "K . H . S . H . K . K H S . H H K . H . S . H . K . K H S H S S",
        "Cm Gm D# D",
    },
    {   /* ov C */
        "D#2 D#3 D#2 D#3 D#2 D#3 D#2 D#3 F-2 F-3 F-2 F-3 F-2 F-3 F-2 F-3 G-2 G-3 G-2 G-3 G-2 G-3 G-2 G-3 G-2 G-3 G-2 G-3 G-2 G-3 G-2 G-3",
        "A#4 ... D#5 ... G-5 ... A#5 ... A-5 ... F-5 ... C-6 ... A-5 ... G-5 ... ... ... ... ... D-5 ... G-5 ... A#5 ... A-5 ... G-5 ...",
        "K . . H S . . H K . K H S . . H K . . H S . . H K . K H S T C C",
        "D# F Gm Gm",
    },
    {   /* ov riff */
        "G-2 ... G-2 G-2 ... G-2 G-2 ... D#2 ... D#2 D#2 ... D#2 D#2 ... F-2 ... F-2 F-2 ... F-2 F-2 ... D-2 ... D-2 D-2 ... D-2 D-2 ...",
        "G-3 ... G-3 A#3 ... G-3 C-4 ... D#4 ... D-4 ... C-4 ... A#3 ... G-3 ... G-3 A#3 ... G-3 F-4 ... F#4 ... D-4 ... A-3 ... F#3 ...",
        "K . H K S . H . K . H K S . H O K . H K S . H . K K H K S T C C",
        "Gm D# F D",
    },
    {   /* dg intro */
        "E-2 E-3 E-2 E-3 E-2 E-3 E-2 E-3 F-2 F-3 F-2 F-3 F-2 F-3 F-2 F-3 E-2 E-3 E-2 E-3 E-2 E-3 E-2 E-3 F-2 F-3 F-2 F-3 F-2 F-3 F-2 F-3",
        "... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ...",
        "K H O H S H O H K H O H S H O H K H O H S H O H K H O H S S T T",
        "Em F Em F",
    },
    {   /* dg A */
        "E-2 E-3 E-2 E-3 E-2 E-3 E-2 E-3 F-2 F-3 F-2 F-3 F-2 F-3 F-2 F-3 E-2 E-3 E-2 E-3 E-2 E-3 E-2 E-3 F-2 F-3 F-2 F-3 F-2 F-3 F-2 F-3",
        "E-5 ... ... E-5 F-5 ... E-5 ... F-5 ... ... G-5 A-5 ... G-5 F-5 E-5 ... ... E-5 F-5 ... E-5 ... C-6 ... B-5 ... A-5 ... F-5 ...",
        "K H O H S H O H K H O H S H O H K H O H S H O H K H O H S S T T",
        "Em F Em F",
    },
    {   /* dg B */
        "E-2 ... E-2 E-2 ... E-2 E-2 ... D-2 ... D-2 D-2 ... D-2 D-2 ... C-2 ... C-2 C-2 ... C-2 C-2 ... B-2 ... B-2 B-2 ... B-2 B-2 ...",
        "B-5 ... A-5 ... G-5 ... E-5 ... A-5 ... G-5 ... F#5 ... D-5 ... G-5 ... F#5 ... E-5 ... C-5 ... D#5 ... F#5 ... B-5 ... ... ...",
        "K . H K S . H . K . H K S . H O K . H K S . H . K K H K S T C C",
        "Em D C B",
    },
    {   /* dg C */
        "A-2 A-3 A-2 A-3 A-2 A-3 A-2 A-3 F-2 F-3 F-2 F-3 F-2 F-3 F-2 F-3 B-2 B-3 B-2 B-3 B-2 B-3 B-2 B-3 B-2 B-3 B-2 B-3 B-2 B-3 B-2 B-3",
        "E-6 ... D-6 ... B-5 ... ... ... C-6 ... B-5 ... A-5 ... ... ... B-5 ... A-5 ... F#5 ... D#5 ... E-5 ... ... ... ... ... ... ...",
        "K H O H S H O H K H O H S H O H K H O H S H O H K H O H S S T T",
        "Am F B B",
    },
    {   /* tally A */
        "C-2 ... G-2 ... C-3 ... G-2 ... A-2 ... E-3 ... A-3 ... E-3 ... F-2 ... C-3 ... F-3 ... C-3 ... G-2 ... D-3 ... G-3 ... D-3 ...",
        "E-5 ... G-5 ... C-6 ... G-5 ... A-5 ... E-5 ... C-5 ... E-5 ... F-5 ... A-5 ... C-6 ... A-5 ... G-5 ... B-5 ... D-6 ... B-5 ...",
        "K . H . S . H . K . K H S . H H K . H . S . H . K . K H S H S S",
        "C Am F G",
    },
    {   /* tally B */
        "F-2 ... C-3 ... F-3 ... C-3 ... G-2 ... D-3 ... G-3 ... D-3 ... E-2 ... B-2 ... E-3 ... B-2 ... A-2 ... E-3 ... A-3 ... E-3 ...",
        "A-5 ... ... F-5 A-5 ... C-6 ... B-5 ... ... G-5 B-5 ... D-6 ... C-6 ... B-5 ... G-5 ... E-5 ... A-5 ... G-5 ... E-5 ... C-5 ...",
        "K . H . S . H . K . K H S . H H K . H . S . H . K . K H S H S S",
        "F G Em Am",
    },
    {   /* game over */
        "A-1 ... ... ... ... ... ... ... D-1 ... ... ... ... ... ... ... E-1 ... ... ... ... ... ... ... A-1 ... ... ... ... ... ... ...",
        "E-5 ... ... ... D-5 ... ... ... F-5 ... ... ... E-5 ... D-5 ... B-4 ... ... ... G#4 ... ... ... A-4 ... ... ... ... ... ... ...",
        ". . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . .",
        "Am Dm E Am",
    },
    {   /* end A */
        "C-2 ... G-2 ... C-3 ... G-2 ... G-2 ... D-3 ... G-3 ... D-3 ... A-2 ... E-3 ... A-3 ... E-3 ... F-2 ... C-3 ... F-3 ... C-3 ...",
        "C-5 ... E-5 ... G-5 ... C-6 ... B-5 ... G-5 ... D-5 ... G-5 ... A-5 ... E-5 ... C-5 ... E-5 ... F-5 ... A-5 ... C-6 ... A-5 ...",
        "K . H . S . H . K . H . S . H . K . H . S . H . K . H . S S S S",
        "C G Am F",
    },
    {   /* end B */
        "C-2 ... C-2 C-3 ... C-2 C-3 C-2 G-2 ... G-2 G-3 ... G-2 G-3 G-2 F-2 ... F-2 F-3 ... F-2 F-3 F-2 C-2 ... C-2 C-3 ... C-2 C-3 C-2",
        "G-5 ... ... ... E-5 ... G-5 ... D-6 ... ... ... B-5 ... G-5 ... A-5 ... F-5 ... A-5 ... C-6 ... C-6 ... ... ... ... ... ... ...",
        "K . H . S . H . K . H . S . H . K . H . S . H . K . H . S S S S",
        "C G F C",
    },
    {   /* boss intro */
        "B-1 B-2 B-1 B-2 B-1 B-2 B-1 B-2 B-1 B-2 B-1 B-2 B-1 B-2 B-1 B-2 C-1 C-2 C-1 C-2 C-1 C-2 C-1 C-2 C-1 C-2 C-1 C-2 C-1 C-2 C-1 C-2",
        "... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ... ...",
        "K H O H S H O H K H O H S H O H K H O H S H O H K H O H S S T T",
        "Bm Bm C C",
    },
    {   /* boss A */
        "B-1 B-2 B-1 B-2 B-1 B-2 B-1 B-2 C-1 C-2 C-1 C-2 C-1 C-2 C-1 C-2 B-1 B-2 B-1 B-2 B-1 B-2 B-1 B-2 C-1 C-2 C-1 C-2 C-1 C-2 C-1 C-2",
        "B-4 ... B-4 D-5 ... B-4 F-5 ... E-5 ... D-5 ... C-5 ... ... ... B-4 ... B-4 D-5 ... B-4 F#5 ... G-5 ... F#5 ... E-5 ... C-5 ...",
        "K H O H S H O H K H O H S H O H K H O H S H O H K H O H S S T T",
        "Bm C Bm C",
    },
    {   /* boss B */
        "G-1 ... G-1 G-1 ... G-1 G-1 ... A#1 ... A#1 A#1 ... A#1 A#1 ... B-1 ... B-1 B-1 ... B-1 B-1 ... B-1 ... B-1 B-1 ... B-1 B-1 ...",
        "D-6 ... ... B-5 D-6 ... G-6 ... F-6 ... ... D-6 F-6 ... A#5 ... B-5 ... C-6 ... D-6 ... F-6 ... F#6 ... E-6 ... D-6 ... B-5 ...",
        "K . H K S . H . K . H K S . H O K . H K S . H . K K H K S T C C",
        "G A# Bm Bm",
    },
    {   /* boss C */
        "E-1 E-2 E-1 E-2 E-1 E-2 E-1 E-2 C-1 C-2 C-1 C-2 C-1 C-2 C-1 C-2 F#1 F#2 F#1 F#2 F#1 F#2 F#1 F#2 F#1 F#2 F#1 F#2 F#1 F#2 F#1 F#2",
        "E-5 G-5 B-5 E-6 ... B-5 G-5 E-5 C-5 E-5 G-5 C-6 ... G-5 E-5 C-5 F#5 A#5 C#6 F#6 ... C#6 A#5 F#5 A#5 ... C#6 ... F#6 ... ... ...",
        "K H O H S H O H K H O H S H O H K H O H S H O H K H O H S S T T",
        "Em C F# F#",
    },
};
static const unsigned char order_title[] = {0, 0, 1, 2, 1, 3, 2};
static const unsigned char order_warehouse[] = {4, 4, 5, 6, 5, 7, 9, 10, 6, 8, 10, 9, 7, 5, 6};
static const unsigned char order_storage[] = {11, 11, 12, 13, 14, 12, 15, 13, 14, 15, 12, 13};
static const unsigned char order_reflow[] = {16, 20, 17, 18, 17, 19, 20, 18, 19, 17, 20, 18};
static const unsigned char order_oven[] = {21, 25, 22, 23, 25, 24, 22, 23, 24, 25, 23};
static const unsigned char order_danger[] = {26, 27, 28, 27, 29, 28, 27, 29};
static const unsigned char order_tally[] = {30, 31};
static const unsigned char order_gameover[] = {32};
static const unsigned char order_ending[] = {33, 34, 33, 34};
static const unsigned char order_boss[] = {35, 36, 37, 36, 38, 37, 38};
static const song_t songs[] = {
    {order_title, 7, 2, 112, 1, 1, 90, 0, 1, 40},   /* TITLE */
    {order_warehouse, 15, 2, 128, 1, 1, 85, 0, 1, 35},   /* WAREHOUSE */
    {order_storage, 12, 2, 118, 2, 0, 70, 0, 1, 60},   /* STORAGE */
    {order_reflow, 12, 1, 138, 0, 1, 80, 1, 1, 30},   /* REFLOW */
    {order_oven, 11, 1, 132, 1, 1, 85, 0, 1, 45},   /* OVEN */
    {order_danger, 8, 1, 152, 0, 1, 80, 1, 1, 25},   /* DANGER */
    {order_tally, 2, 0, 120, 2, 1, 75, 0, 1, 30},   /* TALLY */
    {order_gameover, 1, -1, 76, 2, 0, 80, 0, 0, 55},   /* GAMEOVER */
    {order_ending, 4, 0, 108, 1, 1, 85, 0, 1, 40},   /* ENDING */
    {order_boss, 7, 1, 160, 0, 1, 85, 1, 1, 25},   /* BOSS */
};

static int cur = -1, pending = -1, ord, step, step_left;
static unsigned freq_inc[110];      /* phase steps by MIDI note, 32-bit phase */
/* The synth works on blocks of 32 samples: envelopes, the drums' pitch and
 * the vibrato change between blocks, so a sample is a few integer sums (this
 * is TinyCC's unoptimised code, every frame). */
#define BLK 32
static unsigned bph, binc, lph, lph2, linc, aph;
static int benv, lenv, bon, lon;    /* 0..4096 */
static int kick_b = 999, snare_b = 999, hat_b = 999, open_b = 999, clap_b = 999, tom_b = 999, lead_b;
static unsigned kph, tph;
static int arp_root, arp_minor, arp_cnt;
#define KB 104
static unsigned kick_inc[KB], tom_inc[KB];
static int kick_amp[KB], snare_amp[KB], hat_amp[KB], open_amp[KB], clap_amp[KB], tom_amp[KB];
static short sine[256];
static unsigned nzi = 12345;
#define ECHO 8192
static short echo[ECHO];
static int epos, edelay;

static int parse_note(const char *s) {   /* "A-2", "G#2": the MIDI number; -1 off; 0 held */
    if (s[0] == '-') return -1;
    if (s[0] == '.') return 0;
    static const int base[7] = {9, 11, 0, 2, 4, 5, 7};   /* A B C D E F G */
    const int n = base[s[0] - 'A'] + (s[1] == '#' ? 1 : 0);
    return 12 * (s[2] - '0' + 1) + n;
}
static const char *token(const char *s, int i) {   /* the i-th word */
    while (i > 0) {
        while (*s && *s != ' ') s++;
        while (*s == ' ') s++;
        i--;
    }
    return s;
}

static void tables(void) {
    for (int n = 0; n < 110; n++) freq_inc[n] = (unsigned)(440.0 * pow(2.0, (n - 69) / 12.0) * 4294967296.0 / RATE);
    for (int i = 0; i < 256; i++) sine[i] = (short)(sinf(i * 6.2831853f / 256) * 32767);
    for (int b = 0; b < KB; b++) {
        const float t = (float)(b * BLK) / RATE;
        kick_inc[b] = (unsigned)((150 * powf(0.3f, t / 0.08f) + 40) * 4294967296.0f / RATE);
        kick_amp[b] = t < 0.15f ? (int)(0.45f * (1 - t / 0.15f) * 24000) : 0;
        tom_inc[b] = (unsigned)((190 * powf(0.5f, t / 0.12f) + 70) * 4294967296.0f / RATE);
        tom_amp[b] = t < 0.2f ? (int)(0.32f * (1 - t / 0.2f) * 24000) : 0;
        snare_amp[b] = t < 0.14f ? (int)(0.22f * (1 - t / 0.14f) * (1 - t / 0.14f) * 24000) : 0;
        hat_amp[b] = t < 0.03f ? (int)(0.05f * (1 - t / 0.03f) * 24000) : 0;
        open_amp[b] = t < 0.16f ? (int)(0.045f * (1 - t / 0.16f) * 24000) : 0;
        /* a clap: three quick slaps, then the tail */
        const int slap = (b == 0 || b == 4 || b == 8);
        clap_amp[b] = t < 0.12f ? (int)((slap ? 0.26f : 0.16f) * (1 - t / 0.12f) * 24000) : 0;
    }
}

static void start(int song, int at) {
    cur = song, ord = at, step = 0, step_left = 0;
    if (song < 0) return;
    edelay = RATE * 60 / songs[song].bpm / 4 * 3;   /* a dotted eighth */
    if (edelay >= ECHO) edelay = ECHO - 1;
}
void music_play(int song) {
    if (!freq_inc[69]) tables();
    pending = -1;
    bon = lon = 0, benv = lenv = 0, arp_root = 0;
    memset(echo, 0, sizeof echo);
    start(song, 0);
}
/* this part of the level wants that song: on the next half pattern, from its
 * main part (not its intro) */
void music_area(int song) {
    if (song != cur) pending = song;
    else pending = -1;
}

static void do_step(void) {
    if (pending >= 0 && (step == 0 || step == 16)) {
        const int p = pending;
        pending = -1;
        start(p, songs[p].loop > 0 ? songs[p].loop : 0);
    }
    if (cur < 0) return;
    const song_t *s = &songs[cur];
    const pattern_t *p = &patterns[s->order[ord]];
    int n = parse_note(token(p->bass, step));
    if (n > 0) binc = freq_inc[n], benv = 4096, bon = 1;
    else if (n < 0) bon = 0;
    n = parse_note(token(p->lead, step));
    if (n > 0) linc = freq_inc[n], lenv = 4096, lon = 1, lead_b = 0;
    else if (n < 0) lon = 0;
    const char d = *token(p->drums, step);
    if (d == 'K') kick_b = 0, kph = 0;
    if (d == 'S') snare_b = 0;
    if (d == 'H' || d == 'K') hat_b = 0;
    if (d == 'O') open_b = 0;
    if (d == 'C') clap_b = 0;
    if (d == 'T') tom_b = 0, tph = 0;
    if (step % 8 == 0 && s->arp) {   /* the chord for the arpeggio */
        const char *c = token(p->chords, step / 8);
        static const int base[7] = {9, 11, 0, 2, 4, 5, 7};
        arp_root = 48 + base[c[0] - 'A'] + (c[1] == '#');
        arp_minor = c[1] == 'm' || (c[1] == '#' && c[2] == 'm');
    }
    if (++step == 32) {
        step = 0;
        if (++ord == s->n) {
            if (s->loop < 0) { cur = -1, bon = lon = 0, arp_root = 0; return; }
            ord = s->loop;
        }
    }
}

void music_pump(void) {
    static short buf[2 * 512];
    if (!music_on) return;
    /* as much as the queue has room for: a slow frame must not starve it */
    for (int round = 0; round < 4; round++) {
        unsigned want = fk_audio_free();
        if (want < BLK) return;
        if (want > 512) want = 512;
        want -= want % BLK;
        static const int maj[3] = {0, 4, 7}, mnr[3] = {0, 3, 7};
        for (unsigned at = 0; at < want; at += BLK) {
            if (step_left <= 0) {
                do_step();
                step_left += cur >= 0 ? RATE * 60 / songs[cur].bpm / 4 : RATE / 8;
            }
            step_left -= BLK;
            const song_t *sg = cur >= 0 ? &songs[cur] : &songs[0];
            /* this block's settings */
            const int bamp = bon || benv > 40 ? 7200 * benv >> 12 : 0;
            benv = benv * (bon ? 4089 : 3966) >> 12;
            const int lamp = lon || lenv > 40 ? 22 * sg->lead_vol * lenv >> 12 : 0;
            lenv = lon ? (lenv * 4092 >> 12 < 2253 ? 2253 : lenv * 4092 >> 12) : lenv * 4006 >> 12;
            unsigned li = linc;
            if (lead_b++ > 100) li += (unsigned)((int)(linc >> 8) * sine[(lead_b * 9) & 255] / 32767 * 2);   /* vibrato */
            const unsigned li2 = sg->detune ? li + (li >> 8) : 0;
            const int duty = 31 - sg->duty;   /* the top bits that are zero for the high part */
            const int ka = kick_b < KB ? kick_amp[kick_b] : 0, sa = snare_b < KB ? snare_amp[snare_b] : 0;
            const int ha = hat_b < KB ? hat_amp[hat_b] : 0, oa = open_b < KB ? open_amp[open_b] : 0;
            const int ca = clap_b < KB ? clap_amp[clap_b] : 0, ta = tom_b < KB ? tom_amp[tom_b] : 0;
            const unsigned ki = kick_b < KB ? kick_inc[kick_b] : 0, ti = tom_b < KB ? tom_inc[tom_b] : 0;
            kick_b++, snare_b++, hat_b++, open_b++, clap_b++, tom_b++;
            unsigned ai = 0;
            if (arp_root && cur >= 0) {
                arp_cnt += BLK;
                const int k = (arp_cnt / (RATE / 40)) % 3;
                ai = freq_inc[arp_root + 12 + (arp_minor ? mnr[k] : maj[k])];
            }
            const int emix = sg->echo * 160 / 100;
            short *o = buf + 2 * at;
            static int last_n;
            for (int i = 0; i < BLK; i++) {
                int l = 0, r = 0, v, wet = 0;
                if (bamp) {
                    bph += binc;
                    const int p = (int)(bph >> 16);
                    if (sg->square_bass) v = (p < 32768 ? bamp : -bamp) * 3 / 5;
                    else v = (p < 32768 ? 2 * p - 32768 : 98303 - 2 * p) * bamp >> 15;
                    l += v, r += v;
                }
                if (lamp) {
                    lph += li;
                    v = (lph >> duty) == 0 ? lamp : -lamp / 3;
                    if (li2) {
                        lph2 += li2;
                        v = (v + ((lph2 >> duty) == 0 ? lamp : -lamp / 3)) * 2 / 3;
                    }
                    l += v + v / 5, r += v - v / 5, wet += v;
                }
                if (ai) {
                    aph += ai;
                    v = (aph >> 29) == 0 ? 720 : -100;
                    l += v / 2, r += v + v / 2, wet += v / 2;
                }
                if (ka) {
                    kph += ki;
                    v = sine[kph >> 24] * ka >> 15;
                    l += v, r += v;
                }
                if (ta) {
                    tph += ti;
                    v = sine[tph >> 24] * ta >> 15;
                    l += v - v / 4, r += v + v / 4;
                }
                if (sa | ha | oa | ca) {
                    nzi = nzi * 1664525u + 1013904223u;
                    const int n = (int)(nzi >> 16) - 32768;
                    v = n * (sa + ca) >> 15;
                    l += v, r += v;
                    v = (n - last_n) * (ha + oa) >> 16;
                    last_n = n;
                    l += v, r += v + v / 2;
                }
                /* the echo: lead and arpeggio, again a dotted eighth later, more on the right */
                const int e = echo[(epos - edelay) & (ECHO - 1)];
                echo[epos & (ECHO - 1)] = (short)(wet + (e * 100 >> 8));
                epos++;
                l += (e * emix >> 8) * 3 / 5, r += e * emix >> 8;
                o[2 * i] = (short)(l > 32767 ? 32767 : l < -32767 ? -32767 : l);
                o[2 * i + 1] = (short)(r > 32767 ? 32767 : r < -32767 ? -32767 : r);
            }
        }
        fk_audio_write(buf, want);
    }
}
