#ifndef MIBTUBE_TOUCH_H
#define MIBTUBE_TOUCH_H
enum { TOUCH_NONE = 0, TOUCH_TAP = 1, TOUCH_RELEASE = 3, TOUCH_PRESS = 4, TOUCH_DRAG = 5 };
struct touch { int action, x, y; };             /* x, y in screen pixels, 1280x640 */
int touch_open(void);                           /* 0 when connected */
int touch_poll(struct touch *t);                /* 1 event, 0 nothing yet, -1 connection lost */
#endif
