#ifndef WC_THEME_H
#define WC_THEME_H

#include "lib/typedefs.h"
#include "lib/reflect.h"
#include "lib/blob_asset.h"

HZ_REFLECT()
typedef enum {
  WC_DEVICE_DESKTOP,
  WC_DEVICE_TABLET,
  WC_DEVICE_PHONE_LANDSCAPE,
  WC_DEVICE_PHONE_PORTRAIT,
  WC_DEVICE_COUNT,
} WcDeviceClass;

// 0..255 per channel, alpha 255 is opaque
HZ_REFLECT()
typedef struct WcColor {
  u32 r, g, b, a;
} WcColor;

// every look knob of the ui for one device class; assets/ui_theme.hzt holds one per class
HZ_STRUCT_TYPEDEF(WcUiProfile) {
  WcDeviceClass device;
  f32 scale; // multiplies the hud's sizes
  WcColor text, muted, accent, panel, panel_border, button, button_hover, button_border, inset, popup;
  WcColor primary_top, primary_bottom, primary_top_hover, primary_bottom_hover;
  WcColor text_outline;
  f32 text_outline_width;
  WcColor hp_fill, hp_fill_low, hp_back, hp_border;
  f32 hp_low_threshold, hp_width, hp_height, hp_radius, hp_border_width;
  WcColor hotbar_bg, hotbar_border, slot_bg, slot_selected_bg, slot_border, slot_selected_border;
  f32 slot_size, slot_radius, hotbar_radius, slot_border_width;
  WcColor hurt_flash;
};

HZ_STRUCT_TYPEDEF(WcUiThemeAsset) {
  BlobAssetHeader header;
  BlobArray(WcUiProfile) profiles;
};

#endif
