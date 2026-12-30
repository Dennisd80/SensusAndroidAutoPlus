/* turnpic.h - the way out of a roundabout, read from the navigation app's own picture of it.
 * Waze says neither the angle nor the number of the exit, seen in a car in the newer messages and in the older ones. With the older ones it sends a picture:
 * a ring, faint, with the route on it in full ink, from the bottom to an arrowhead. That is looked for here. What does not look like that has no way out: no arrow
 * is better than a wrong one. */
#pragma once

enum { TURNPIC_MOST = 512, TURNPIC_WORK = 256 * 256 * (4 + 6) };      /* the longest side that is read; and the room that a picture of 256x256, as asked for, needs for both. work is on a multiple of four */

/* A PNG, into work: wide x high points of four bytes, red, green, blue, and how solid. 0: it cannot be read */
int turnpic_read(const unsigned char *png, unsigned n, unsigned char *work, unsigned size, int *wide, int *high);

/* 15 to 360 degrees from the way in to the way out, as one drives; cw: the ring turns clockwise. Below 0: not found, and the number says where it ended.
 * work: 6 bytes for each point */
int turnpic_way(const unsigned char *rgba, int wide, int high, int cw, unsigned char *work, unsigned size);
