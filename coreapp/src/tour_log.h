// T299 S10, S11: every tour_place call as one line of integers, for the menu simulator (--tour-layouts FILE), whose lines are the real screens the unit
// plays again (tests/coreapp/tour_layouts.inc in test_tour.cc). Null on the board: the player costs one test of a pointer. Not a header of the SDK.
#ifndef COREAPP_TOUR_LOG_H
#define COREAPP_TOUR_LOG_H

// "found ex ey ew eh  ax ay aw ah  cx cy cw ch  pw ph  side cover  navoid {x y w h}*  nlabels {x y w h}*" (elem, markarea, content, the result's side and cover)
extern void (*tour_place_log)(const char *line);

#endif
