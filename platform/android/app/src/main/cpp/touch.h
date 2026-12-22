/* Fingers -> the game's mouse, keys and list panning. No Android in here, so
 * it can be tested on a desktop (platform/android/test/touchtest.c). */
#pragma once
#include <stdint.h>
enum { T_DOWN, T_MOVE, T_UP, T_CANCEL, T_PINCH };
void touch_setup(float density);          /* screen pixels per dp */
/* one finger: x, y in window pixels. T_PINCH: x, y is the middle, span the distance. */
void touch_event(int act, float x, float y, float span, uint32_t ms);
int  touch_frame(uint32_t ms);            /* once a frame; 1 while a fling is still moving */
int  touch_pending(void);              /* mouse events the game has not taken yet */
