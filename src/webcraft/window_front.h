#pragma once
// macOS may leave a new window behind the others: it then gets clicks but neither the pointer's place nor the keys.
#include "app/app.h"

typedef struct WindowFront {
  f64 t; // since it was last in front, or last looked at
  u32 tries, asks, clicks;
  b32 asked, by_script, was; // a scripted or windowless run has no front to ask for
} WindowFront;

#if defined(__APPLE__)
// under names of our own: the compiler knows these three with Objective-C types
extern void *wf_class(const char *name) __asm__("_objc_getClass");
extern void *wf_sel(const char *name) __asm__("_sel_registerName");
extern void wf_send(void) __asm__("_objc_msgSend");
#define WF_SEND(R, ...) ((R(*)(void *, void *, ##__VA_ARGS__))wf_send)

// main lane, after a click in the window: asks the desktop once more to bring the game to the front
hz_internal void window_front_ask(void) {
  void *kind = wf_class("NSApplication");
  if (!kind)
    return;
  void *app = WF_SEND(void *)(kind, wf_sel("sharedApplication")), *list = WF_SEND(void *)(app, wf_sel("windows"));
  if (!list || !WF_SEND(unsigned long)(list, wf_sel("count")))
    return;
  void *win = WF_SEND(void *, unsigned long)(list, wf_sel("objectAtIndex:"), 0);
  b32 active = WF_SEND(signed char)(app, wf_sel("isActive")) != 0, key = WF_SEND(signed char)(win, wf_sel("isKeyWindow")) != 0;
  log_info("not in front: asking again, active %, key %", fmt_u32((u32)active), fmt_u32((u32)key));
  WF_SEND(void, signed char)(app, wf_sel("activateIgnoringOtherApps:"), 1);
  // the engine learns of the front only from the change, so a window that already has the keys lets them go first
  if (key)
    WF_SEND(void)(win, wf_sel("resignKeyWindow"));
  WF_SEND(void, void *)(win, wf_sel("makeKeyAndOrderFront:"), NULL);
  if (key)
    WF_SEND(void)(win, wf_sel("becomeKeyWindow"));
}

// the desktop holds the game for the front one, but never told it so: clicks change nothing then
hz_internal b32 wf_stuck(void *app) {
  void *kind = wf_class("NSRunningApplication"), *self = kind ? WF_SEND(void *)(kind, wf_sel("currentApplication")) : NULL;
  return self && WF_SEND(signed char)(self, wf_sel("isActive")) != 0 && WF_SEND(signed char)(app, wf_sel("isActive")) == 0;
}

// main lane, every frame: gets it out of that state. Never takes the front from another program.
hz_internal void window_front_step(WindowFront *f, b32 focused, f64 dt) {
  f->t = focused ? 0 : f->t + dt;
  if (focused)
    f->tries = f->asks = 0;
  if (focused || f->t < .5 || f->tries >= 6)
    return;
  f->t = 0;
  void *kind = wf_class("NSApplication"), *app = kind ? WF_SEND(void *)(kind, wf_sel("sharedApplication")) : NULL;
  if (!app)
    return;
  if (!wf_stuck(app)) {
    if (f->tries && f->asks < 2) { // our own try may have handed the front to the program behind
      f->asks++;
      log_info("behind after the try: asking for the front, %", fmt_u32(f->asks));
      WF_SEND(void, signed char)(app, wf_sel("activateIgnoringOtherApps:"), 1);
    }
    return;
  }
  f->tries++;
  log_info("in front, but not told: try %", fmt_u32(f->tries));
  // no longer a program with windows, and one again: the desktop then tells it anew
  WF_SEND(signed char, long)(app, wf_sel("setActivationPolicy:"), 1);
  WF_SEND(signed char, long)(app, wf_sel("setActivationPolicy:"), 0);
  WF_SEND(void, signed char)(app, wf_sel("activateIgnoringOtherApps:"), 1);
}
#undef WF_SEND
#else
hz_internal void window_front_ask(void) {}
hz_internal void window_front_step(WindowFront *f, b32 focused, f64 dt) {
  UNUSED(f);
  UNUSED(focused);
  UNUSED(dt);
}
#endif

// main lane, before input_update: the engine reads the pointer only while the window is in front
hz_internal void window_front_pointer(AppMemory *memory) {
#if defined(__APPLE__)
  if (!memory->focused && !os_is_mouse_locked())
    os_get_mouse_pos(&memory->input_events.mouse_x, &memory->input_events.mouse_y);
#else
  UNUSED(memory);
#endif
}

// main lane, in place of input_update
hz_internal void window_front_input(WindowFront *f, InputSystem *input, AppMemory *memory) {
  if (!f->asked) {
    f->asked = true;
    f->by_script = hz_arg_flag("--commands") || hz_arg_flag("--offscreen");
  }
  if (!f->by_script)
    window_front_pointer(memory);
  input_update(input, &memory->input_events, memory->total_time);
  if (f->by_script)
    return;
  if (memory->focused != f->was)
    log_info("window focused: %", fmt_u32((u32)memory->focused));
  f->was = memory->focused;
  window_front_step(f, memory->focused, memory->dt);
  if (!input->buttons[MOUSE_LEFT].pressed_this_frame)
    return;
  if (!memory->focused)
    window_front_ask();
  if (f->clicks++ < 5)
    log_info("click % at % %, focused %", fmt_u32(f->clicks), fmt_f64(input->mouse_pos.x), fmt_f64(input->mouse_pos.y), fmt_u32((u32)memory->focused));
}
