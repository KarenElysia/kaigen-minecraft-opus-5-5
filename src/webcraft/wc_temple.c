#include "webcraft/wc_game.h"

// ancient temples: three ruins between the sanctuary and the enemy camp, each with a sealed relic; opening one
// (a click on the glowing lantern) unlocks a divine power and gives a few iron ore

#define WC_TEMPLE_SIZE 7
#define WC_TEMPLE_CLEAR 6
#define WC_TEMPLE_CELLS (49 + 49 + 49 * WC_TEMPLE_CLEAR + 16 + 2)
#define WC_TEMPLE_CHECKS 120   // cells looked at per frame
#define WC_TEMPLE_CHANGES 6    // cells actually changed per frame (each one relights the chunk)
#define WC_TEMPLE_ORE_REWARD 3

// where each temple is meant to stand; moved aside when that spot is water
hz_internal const i32 WC_TEMPLE_SPOT[WC_TEMPLES][2] = {{-12, -20}, {6, 22}, {22, -10}};
hz_internal const i32 WC_TEMPLE_SHIFT[5][2] = {{0, 0}, {8, 0}, {-8, 0}, {0, 8}, {0, -8}};

typedef struct {
  i32 dx, dy, dz;
  u8 id;
} WcTempleCell;

// the i-th cell: floor, a second layer under it, the air above, four pillars, the pedestal and the relic
hz_internal void wc_temple_cell(u32 i, b32 opened, WcTempleCell *c) {
  const i32 h = WC_TEMPLE_SIZE / 2;
  if (i < 49) {
    *c = (WcTempleCell){(i32)(i % 7) - h, -1, (i32)(i / 7) - h, B_STONE_BRICKS};
    return;
  }
  i -= 49;
  if (i < 49) {
    *c = (WcTempleCell){(i32)(i % 7) - h, -2, (i32)(i / 7) - h, B_COBBLESTONE};
    return;
  }
  i -= 49;
  if (i < 49 * WC_TEMPLE_CLEAR) {
    u32 cell = i % 49;
    *c = (WcTempleCell){(i32)(cell % 7) - h, (i32)(i / 49), (i32)(cell / 7) - h, B_AIR};
    return;
  }
  i -= 49 * WC_TEMPLE_CLEAR;
  if (i < 16) {
    u32 corner = i / 4;
    *c = (WcTempleCell){(corner & 1) ? h : -h, (i32)(i % 4), (corner & 2) ? h : -h, B_QUARTZ_BLOCK};
    return;
  }
  i -= 16;
  if (i == 0) {
    *c = (WcTempleCell){0, 0, 0, B_STONE_BRICKS};
    return;
  }
  *c = (WcTempleCell){0, 1, 0, opened ? B_STONE_BRICKS : B_SEA_LANTERN};
}

hz_internal b32 wc_temple_site(const WcWorld *w, u32 k, i32 *cx, i32 *cz, i32 *base) {
  for (u32 s = 0; s < 5; s++) {
    i32 x = WC_TEMPLE_SPOT[k][0] + WC_TEMPLE_SHIFT[s][0], z = WC_TEMPLE_SPOT[k][1] + WC_TEMPLE_SHIFT[s][1];
    WcColumnSample c = wc_sample_column(&w->terrain, x, z);
    if (c.height < WC_SEA_LEVEL + 2) continue;
    *cx = x;
    *cz = z;
    *base = c.height + 1;
    return true;
  }
  return false;
}

void wc_temples_update(WcGame *g) {
  WcTribe *t = &g->tribe;
  WcWorld *w = &g->world;
  for (u32 k = 0; k < WC_TEMPLES; k++) {
    WcTemple *tp = &t->temples[k];
    if (tp->placed) continue;
    if (tp->cell == 0) {
      i32 cx, cz, base;
      if (!wc_temple_site(w, k, &cx, &cz, &base)) continue;
      if (!wc_world_is_ready(w, cx, cz)) continue;
      tp->x = cx;
      tp->z = cz;
      tp->y = base;
    } else if (!wc_world_is_ready(w, tp->x, tp->z)) {
      continue;
    }
    b32 opened = (t->temples_opened >> k) & 1;
    u32 checks = 0, changes = 0;
    while (tp->cell < WC_TEMPLE_CELLS && checks < WC_TEMPLE_CHECKS && changes < WC_TEMPLE_CHANGES) {
      WcTempleCell c;
      wc_temple_cell(tp->cell, opened, &c);
      checks++;
      i32 x = tp->x + c.dx, y = tp->y + c.dy, z = tp->z + c.dz;
      if (wc_world_block(w, x, y, z) != c.id) {
        if (!wc_world_set_block(w, x, y, z, c.id, false)) break; // the chunk is not lit yet: try again next frame
        changes++;
      }
      tp->cell++;
    }
    if (tp->cell >= WC_TEMPLE_CELLS) tp->placed = true;
    return; // one temple per frame
  }
}

b32 wc_temple_interact(WcGame *g, i32 x, i32 y, i32 z) {
  WcTribe *t = &g->tribe;
  if (!g->island) return false;
  for (u32 k = 0; k < WC_TEMPLES; k++) {
    const WcTemple *tp = &t->temples[k];
    if (!tp->placed || x != tp->x || z != tp->z || y != tp->y + 1) continue;
    if ((t->temples_opened >> k) & 1) return true; // already open: the stone is just stone
    if (wc_world_block(&g->world, x, y, z) != B_SEA_LANTERN) return false;
    wc_world_set_block(&g->world, x, y, z, B_STONE_BRICKS, false);
    t->temples_opened |= 1u << k;
    wc_entities_spawn_break(&g->ents, B_SEA_LANTERN, x, y, z);
    wc_audio_thunder(&g->audio, 0, 0.5f);
    Allocator fa = tctx_temp_allocator(NULL);
    if (t->victory) {
      wc_game_toast(g, "The temple is quiet. Nothing more will grow");
      return true;
    }
    u32 power = WC_POWER_LIGHT + k;
    t->powers_unlocked |= 1u << power;
    wc_inv_add(&g->inv, B_IRON_ORE, WC_TEMPLE_ORE_REWARD);
    String msg = str_format(&fa, "Temple opened: % unlocked, +% iron ore", fmt_cstr(t->power_name[power]),
                            fmt_u32(WC_TEMPLE_ORE_REWARD));
    wc_game_toast(g, msg.value);
    return true;
  }
  return false;
}
