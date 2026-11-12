#include "webcraft/wc_game.h"

// the player's 36 slots (9 hotbar + 27 backpack), stacks of up to 64, and minecraft's click rules

force_inline u32 m_minu(u32 a, u32 b) { return a < b ? a : b; }

force_inline b32 wc_slot_empty(const WcSlot *s) { return s->item == 0 || s->count == 0; }

force_inline void wc_slot_clear(WcSlot *s) { *s = (WcSlot){0}; }

void wc_inv_clear(WcInventory *inv) { memzero_struct(inv); }

void wc_inv_creative_hotbar(WcInventory *inv) {
  wc_inv_clear(inv);
  for (u32 i = 0; i < WC_HOTBAR_SLOTS; i++) inv->slots[i] = (WcSlot){wc_default_hotbar[i], 1};
}

// room for count more of item: first the partial stacks of it, then the empty slots
u32 wc_inv_room(const WcInventory *inv, u16 item) {
  u32 room = 0;
  for (u32 i = 0; i < WC_INV_SLOTS; i++) {
    const WcSlot *s = &inv->slots[i];
    if (wc_slot_empty(s)) room += WC_STACK_MAX;
    else if (s->item == item) room += WC_STACK_MAX - s->count;
  }
  return room;
}

u32 wc_inv_add(WcInventory *inv, u16 item, u32 count) {
  if (item == 0) return count;
  for (u32 i = 0; i < WC_INV_SLOTS && count > 0; i++) {
    WcSlot *s = &inv->slots[i];
    if (wc_slot_empty(s) || s->item != item) continue;
    u32 put = m_minu(count, (u32)(WC_STACK_MAX - s->count));
    s->count = (u16)(s->count + put);
    count -= put;
  }
  for (u32 i = 0; i < WC_INV_SLOTS && count > 0; i++) {
    WcSlot *s = &inv->slots[i];
    if (!wc_slot_empty(s)) continue;
    u32 put = m_minu(count, (u32)WC_STACK_MAX);
    *s = (WcSlot){item, (u16)put};
    count -= put;
  }
  return count;
}

u32 wc_inv_count(const WcInventory *inv, u16 item) {
  u32 n = 0;
  for (u32 i = 0; i < WC_INV_SLOTS; i++)
    if (!wc_slot_empty(&inv->slots[i]) && inv->slots[i].item == item) n += inv->slots[i].count;
  return n;
}

// removes count of item over the slots, back to front so the hotbar keeps its stacks longest; false when short
b32 wc_inv_take(WcInventory *inv, u16 item, u32 count) {
  if (wc_inv_count(inv, item) < count) return false;
  for (i32 i = WC_INV_SLOTS - 1; i >= 0 && count > 0; i--) {
    WcSlot *s = &inv->slots[i];
    if (wc_slot_empty(s) || s->item != item) continue;
    u32 took = m_minu(count, (u32)s->count);
    s->count = (u16)(s->count - took);
    if (s->count == 0) wc_slot_clear(s);
    count -= took;
  }
  return true;
}

// removes one from a slot; false when it was empty
b32 wc_inv_take_one(WcInventory *inv, u32 slot) {
  WcSlot *s = &inv->slots[slot];
  if (wc_slot_empty(s)) return false;
  if (--s->count == 0) wc_slot_clear(s);
  return true;
}

// shift-click: the stack moves between the hotbar and the backpack, merging first
hz_internal void wc_inv_shift_move(WcInventory *inv, u32 slot) {
  WcSlot *s = &inv->slots[slot];
  if (wc_slot_empty(s)) return;
  u32 lo = slot < WC_HOTBAR_SLOTS ? WC_HOTBAR_SLOTS : 0;
  u32 hi = slot < WC_HOTBAR_SLOTS ? WC_INV_SLOTS : WC_HOTBAR_SLOTS;
  for (u32 pass = 0; pass < 2 && s->count > 0; pass++) {
    for (u32 i = lo; i < hi && s->count > 0; i++) {
      WcSlot *d = &inv->slots[i];
      b32 ok = pass == 0 ? (!wc_slot_empty(d) && d->item == s->item) : wc_slot_empty(d);
      if (!ok) continue;
      u32 room = pass == 0 ? (u32)(WC_STACK_MAX - d->count) : (u32)WC_STACK_MAX;
      u32 put = m_minu(room, (u32)s->count);
      if (pass == 1) d->item = s->item;
      d->count = (u16)(d->count + put);
      s->count = (u16)(s->count - put);
    }
  }
  if (s->count == 0) wc_slot_clear(s);
}

void wc_inv_click(WcInventory *inv, u32 slot, b32 right, b32 shift) {
  if (slot >= WC_INV_SLOTS) return;
  WcSlot *s = &inv->slots[slot];
  WcSlot *h = &inv->held;
  if (shift) {
    wc_inv_shift_move(inv, slot);
    return;
  }
  if (wc_slot_empty(h)) {
    if (wc_slot_empty(s)) return;
    u32 take = right ? ((u32)s->count + 1) / 2 : s->count;
    *h = (WcSlot){s->item, (u16)take};
    s->count = (u16)(s->count - take);
    if (s->count == 0) wc_slot_clear(s);
    return;
  }
  if (wc_slot_empty(s)) {
    u32 put = right ? 1 : h->count;
    *s = (WcSlot){h->item, (u16)put};
    h->count = (u16)(h->count - put);
  } else if (s->item == h->item) {
    u32 put = m_minu(right ? 1u : (u32)h->count, (u32)(WC_STACK_MAX - s->count));
    s->count = (u16)(s->count + put);
    h->count = (u16)(h->count - put);
  } else if (!right) {
    WcSlot t = *s;
    *s = *h;
    *h = t;
  }
  if (h->count == 0) wc_slot_clear(h);
}

// closing the screen: the carried stack goes back into the bag, what does not fit stays carried
void wc_inv_return_held(WcInventory *inv) {
  if (wc_slot_empty(&inv->held)) return;
  u32 left = wc_inv_add(inv, inv->held.item, inv->held.count);
  if (left == 0) wc_slot_clear(&inv->held);
  else inv->held.count = (u16)left;
}

hz_internal const char *const WC_ITEM_LABELS[WC_ITEM_END - WC_ITEM_FIRST] = {
    "Wooden Pickaxe", "Stone Pickaxe", "Iron Pickaxe", "Wooden Axe", "Stone Axe", "Iron Axe"};

b32 wc_item_valid(u32 id) { return (id >= 1 && id < B_COUNT) || (id >= WC_ITEM_FIRST && id < WC_ITEM_END); }

const char *wc_item_label(u32 id) {
  if (id >= 1 && id < B_COUNT) return wc_block_label[id];
  if (id >= WC_ITEM_FIRST && id < WC_ITEM_END) return WC_ITEM_LABELS[id - WC_ITEM_FIRST];
  return "?";
}

// pickaxes work on stone and ore, axes on wood; wood x2, stone x3, iron x5
f32 wc_tool_speed(u16 item, u8 block) {
  if (item < WC_ITEM_FIRST || item >= WC_ITEM_END) return 1.0f;
  u32 k = item - WC_ITEM_FIRST;
  b32 axe = k >= 3;
  WcMaterial m = wc_material_of(block);
  if (axe ? m != WC_MAT_WOOD : m != WC_MAT_STONE) return 1.0f;
  return k % 3 == 0 ? 2.0f : k % 3 == 1 ? 3.0f : 5.0f;
}

// seconds to break a block by hand in survival; 0 breaks at once. creative always breaks at once
f32 wc_block_hardness(u8 id) {
  switch (id) {
  case B_OAK_LEAVES:
  case B_BIRCH_LEAVES:
  case B_SPRUCE_LEAVES: return 0.3f;
  case B_CACTUS: return 0.4f;
  case B_PUMPKIN:
  case B_JACK_O_LANTERN: return 1.0f;
  case B_BOOKSHELF: return 1.5f;
  case B_GRAVEL: return 0.7f;
  case B_COAL_ORE:
  case B_IRON_ORE:
  case B_GOLD_ORE:
  case B_DIAMOND_ORE:
  case B_LAPIS_ORE:
  case B_REDSTONE_ORE:
  case B_EMERALD_ORE: return 5.0f;
  default: break;
  }
  switch (wc_material_of(id)) {
  case WC_MAT_STONE: return 3.5f;
  case WC_MAT_DIRT:
  case WC_MAT_GRASS: return 0.6f;
  case WC_MAT_WOOD: return 2.0f;
  case WC_MAT_SAND: return 0.5f;
  case WC_MAT_GLASS: return 0.5f;
  case WC_MAT_WOOL: return 0.8f;
  case WC_MAT_SNOW: return 0.3f;
  default: return 0.0f;
  }
}

// what breaking a block puts in the bag: 0 for nothing
u16 wc_block_drop(u8 id) {
  switch (id) {
  case B_STONE: return B_COBBLESTONE;
  case B_GRASS: return B_DIRT;
  case B_WATER:
  case B_OAK_LEAVES:
  case B_BIRCH_LEAVES:
  case B_SPRUCE_LEAVES: return 0;
  default: return wc_shape[id] == WC_SHAPE_LIQUID ? 0 : id;
  }
}
