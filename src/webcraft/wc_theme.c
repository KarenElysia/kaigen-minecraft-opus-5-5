#include "webcraft/wc_game.h"

// device-class ui themes: in-code defaults until assets/ui_theme.hzt has loaded, then the file's profile wins

#define WC_PHONE_MAX_SHORT_SIDE 600.0f

hz_internal WcColor wc_col(u32 r, u32 g, u32 b, u32 a) { return (WcColor){r, g, b, a}; }

void wc_theme_defaults(WcUiProfile *p, WcDeviceClass d) {
  *p = (WcUiProfile){
      .device = d,
      .scale = d == WC_DEVICE_TABLET ? 1.15f : 1.0f,
      .text = wc_col(242, 242, 242, 255),
      .muted = wc_col(169, 176, 189, 255),
      .accent = wc_col(127, 211, 107, 255),
      .panel = wc_col(12, 14, 20, 184),
      .panel_border = wc_col(255, 255, 255, 31),
      .button = wc_col(255, 255, 255, 20),
      .button_hover = wc_col(255, 255, 255, 41),
      .button_border = wc_col(255, 255, 255, 36),
      .inset = wc_col(255, 255, 255, 20),
      .popup = wc_col(27, 30, 37, 250),
      .primary_top = wc_col(98, 176, 79, 255),
      .primary_bottom = wc_col(63, 138, 51, 255),
      .primary_top_hover = wc_col(111, 195, 91, 255),
      .primary_bottom_hover = wc_col(71, 154, 58, 255),
      .text_outline = wc_col(0, 0, 0, 170),
      .text_outline_width = 1,
      .hp_fill = wc_col(216, 64, 64, 255),
      .hp_fill_low = wc_col(255, 120, 60, 255),
      .hp_back = wc_col(10, 12, 16, 160),
      .hp_border = wc_col(255, 255, 255, 40),
      .hp_low_threshold = 0.3f,
      .hp_width = d == WC_DEVICE_TABLET ? 240.0f : d == WC_DEVICE_PHONE_LANDSCAPE ? 180.0f : d == WC_DEVICE_PHONE_PORTRAIT ? 160.0f : 220.0f,
      .hp_height = d == WC_DEVICE_TABLET ? 12.0f : 10.0f,
      .hp_radius = 5,
      .hp_border_width = 1,
      .hotbar_bg = wc_col(10, 12, 16, 140),
      .hotbar_border = wc_col(255, 255, 255, 26),
      .slot_bg = wc_col(255, 255, 255, 15),
      .slot_selected_bg = wc_col(255, 255, 255, 41),
      .slot_border = wc_col(255, 255, 255, 20),
      .slot_selected_border = wc_col(255, 255, 255, 255),
      .slot_size = d == WC_DEVICE_TABLET ? 56.0f : d == WC_DEVICE_PHONE_LANDSCAPE ? 44.0f : d == WC_DEVICE_PHONE_PORTRAIT ? 40.0f : 50.0f,
      .slot_radius = 7,
      .hotbar_radius = 10,
      .slot_border_width = 2,
      .hurt_flash = wc_col(200, 20, 20, 90),
  };
}

// desktop unless touch; touch splits into phone and tablet by the short side, phones by orientation
WcDeviceClass wc_device_detect(f32 w, f32 h, b32 touch) {
  if (!touch) return WC_DEVICE_DESKTOP;
  if (m_minf(w, h) >= WC_PHONE_MAX_SHORT_SIDE) return WC_DEVICE_TABLET;
  return w >= h ? WC_DEVICE_PHONE_LANDSCAPE : WC_DEVICE_PHONE_PORTRAIT;
}

void wc_theme_init(WcGame *g) {
  wc_theme_defaults(&g->theme, WC_DEVICE_DESKTOP);
  g->theme_asset = asset_load(WcUiThemeAsset, g->assets, .path = "ui_theme.hzt");
}

// applies the profile of the current device class once per change of class or of the file
void wc_theme_update(WcGame *g) {
  if (!g->device_forced)
    g->device = wc_device_detect((f32)g->ui->canvas_width, (f32)g->ui->canvas_height, g->touch_mode);
  b32 ready = asset_is_ready(g->assets, g->theme_asset);
  if (g->theme_applied && g->device == g->device_applied && ready == g->theme_ready) return;
  g->theme_applied = true;
  g->theme_ready = ready;
  g->device_applied = g->device;
  wc_theme_defaults(&g->theme, g->device);
  if (!ready) return;
  WcUiThemeAsset *asset = asset_get(g->assets, g->theme_asset, WcUiThemeAsset);
  if (!asset) return;
  Array(WcUiProfile) profiles = blob_array_get(WcUiProfile, &asset->profiles);
  for (u32 i = 0; i < profiles.len; i++) {
    if (profiles.items[i].device != g->device) continue;
    g->theme = profiles.items[i];
    return;
  }
  log_warn("theme: ui_theme.hzt has no profile for device class %", fmt_u32((u32)g->device));
}
