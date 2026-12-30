/* strip.h - the next turn over the map on the driver display: a sign, how far, and the street, on a veil along the upper
 * edge between the gauges. In place of the phone's own card, which covers the middle of the map.
 * And the song with its cover, below the map.
 * One thread uses it, the one that draws the map. */
#pragma once
#include "unit.h"

enum { STRIP_X = 100, STRIP_Y = 50, STRIP_W = 440, STRIP_H = 84,
       SONG_Y = 274, SONG_H = 134, SONG_ART = 100, SONG_IN = 30, ALONE_Y = 160,
       WHEN_X = STRIP_X + 26, WHEN_Y = 298, WHEN_W = 160, WHEN_H = 68 };      /* the arrival, in the lower left corner: beside the car, which the phone puts in the middle, and above row 374, where the car's own line for the next turn begins while hud.c speaks to it (on a photograph) */      /* where the map ends if a song is below it; the cover's side; what is written of the song keeps SONG_IN from the strip's ends: there the gauges are widest, and in a car (IHU 3.2, the ordinary theme) the first letter was gone and half of the second (on a photograph). The car's own frame covers the rows from 411 on (on a photograph) */

/* picture: CAR_SIGN x CAR_SIGN bytes to show in place of our own sign, or 0. It must stay as it is. angle: a roundabout's exit angle, 1..360 (0: not said), used only for a roundabout sign. lanes: as in AA_EV_LANES. clear: how transparent its ground is, in percent. 1: it is there now; 0: nothing to say, so it is not */
int  strip_set(int sign, const u8 *picture, int angle, const char *distance, const char *road, const char *lanes, int clear);
int  strip_when(const char *arrival);                    /* "19:34 · 5,2 km" on two lines, or "": it is not there. 1: it is */
int  strip_song(const char *title, const char *artist, const char *arrival, const u32 *art, u32 number);     /* arrival: a third line, and alone enough only without the map. art: SONG_ART x SONG_ART points, or 0; another number for another picture. 1: it is there now */
void strip_alone(int on);                                /* 1: no map and no turn, the song alone in the middle of what the gauges leave free */
void strip_light(int on);                                /* 1: the song on light, as the map is by day; the card with the turn stays dark. Before strip_song */
int  strip_solid(int y);                                 /* 1: the row is ours from edge to edge, nothing of the map is seen in it */
u32  strip_look(void);                                   /* another number whenever such rows look different */
void strip_row(int y, u32 *line, int from, int to);     /* lays it over row y of the 640 x 480 points, columns from to to-1 only */
