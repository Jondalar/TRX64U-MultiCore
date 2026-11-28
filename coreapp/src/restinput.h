// T268 B3 (TRX64-Ultimate U24 rows 4 and 5): POST and GET /v1/machine:input as trx64g's, derived from the fork's api/route_input.cc (GPL-3.0, PROVENANCE.md).
// The batch is parsed and checked whole by input_api.h (vendor/gideon/software/api, taken unchanged) before any event is applied; then the events go in order to
// the REST sources the base links already: the key matrix of Keyboard_USB (restQueueTap, restPressMatrix, restReleaseMatrix: taps queued, 2 ticks of 20 ms down
// and 1 up, press and release persistent), JoystickOutput's REST lines (setRestPortNPersistent, armRestPortNOverlay) and the virtual USB mouse
// (UsbHidDriver::restMouse, its reports paced from the queue of rest_mouse_queue.h). While the menu is open a keyboard event drives the menu
// (route_input_menu.h: the keys the menu reads, with repeat), as trx64g's does; joystick and mouse events still go to the lines.
// The answer is trx64g's state: {"keyboard":{"inputs":[..]},"joysticks":[{"port":1,"inputs":[..]},{"port":2,..}],"mouse":{"attached":..,"inputs":[..],"pending":n},"errors":[]}.
#ifndef COREAPP_RESTINPUT_H
#define COREAPP_RESTINPUT_H

#include <stdint.h>

// The body of a POST (its Content-Type `ctype`) or a GET (post false, no body): the answer's JSON into out[0..cap), its length (-1: does not fit), the status in *status
// (200; 400 a bad batch, "events[i]: ..." naming the first bad event, nothing applied; 429 the mouse queue has no room for the batch; 500 no memory).
// menu_open: the base's menu is on the screen (CoreCtx::menu_open).
int restinput_serve(bool post, const char *ctype, const char *body, int len, bool menu_open, char *out, int cap, int *status);

// Every REST key, joystick line and mouse button let go, the pending mouse reports dropped (release_all of a batch; a successful machine:reset or :reboot, T268 B7,
// as trx64g's route_machine.cc). Nothing to do before the first request.
void restinput_release_all(void);

// The virtual mouse: the board's is UsbHidDriver::restMouse (restinput.cc); a bench sets its own. Null members: no mouse (its events are taken, nothing moves).
struct RestInputMouse {
    bool (*attached)(void);
    void (*attach)(void);
    void (*detach)(void);
    void (*report)(uint8_t buttons, int dx, int dy, int wheel, int pan);
    uint8_t (*buttons)(void);
};
void restinput_set_mouse(const RestInputMouse *m);

// The 20 ms work the board's timers do (the menu's key repeat, the mouse reports that are due), for a bench that has no timers: `elapsed` ticks since the last report.
void restinput_tick(int elapsed);
int restinput_mouse_pending(void);

#endif
