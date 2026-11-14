#include "webcraft/wc_game.h"

// the enemy camp on the east pad: a totem that wears down under blows, guards that gather round it and march on the
// village at night; breaking the totem wins the game

#define WC_TOTEM_HEIGHT 6
#define WC_TOTEM_RING_MIN 3.0f
#define WC_TOTEM_RING_MAX 6.0f

typedef struct {
  i32 dx, dy, dz;
  u8 id;
} WcTotemBlock;

// a 3x3 black-wool base, a four-high red-wool pillar, a jack-o'-lantern on top
hz_internal b32 wc_totem_block(u32 i, WcTotemBlock *out) {
  if (i < 9) {
    *out = (WcTotemBlock){(i32)(i % 3) - 1, 0, (i32)(i / 3) - 1, B_BLACK_WOOL};
    return true;
  }
  if (i < 13) {
    *out = (WcTotemBlock){0, (i32)(i - 9) + 1, 0, B_RED_WOOL};
    return true;
  }
  if (i == 13) {
    *out = (WcTotemBlock){0, 5, 0, B_JACK_O_LANTERN};
    return true;
  }
  return false;
}

b32 wc_camp_is_totem(const WcGame *g, i32 x, i32 y, i32 z) {
  const WcTribe *t = &g->tribe;
  if (!g->island || !t->camp_founded || t->victory) return false;
  i32 cx = wc_floor_i(t->totem.x), cz = wc_floor_i(t->totem.z), gy = (i32)t->totem.y;
  if (x < cx - 1 || x > cx + 1 || z < cz - 1 || z > cz + 1 || y < gy || y >= gy + WC_TOTEM_HEIGHT) return false;
  return wc_world_block(&g->world, x, y, z) != B_AIR;
}

// raises the totem once its pad's chunks are lit (after a win it never comes back)
hz_internal b32 wc_found_camp(WcGame *g) {
  WcTribe *t = &g->tribe;
  WcWorld *w = &g->world;
  i32 cx = (i32)WC_ARENA_CAMP_X, cz = 0;
  i32 gy = wc_ground_y(w, cx, cz, WC_ARENA_PAD_Y + 1);
  if (gy < 0) return false;
  if (!t->victory) {
    b32 all = true;
    WcTotemBlock b;
    for (u32 i = 0; wc_totem_block(i, &b); i++) {
      i32 x = cx + b.dx, y = gy + b.dy, z = cz + b.dz;
      if (wc_world_block(w, x, y, z) == b.id) continue;
      all &= wc_world_set_block(w, x, y, z, b.id, false);
    }
    if (!all) return false;
  }
  t->totem = (WcV3d){cx + 0.5, gy, cz + 0.5};
  if (t->camp_hp <= 0 && !t->victory) t->camp_hp = t->def.camp_hp;
  t->camp_founded = true;
  return true;
}

void wc_camp_hit(WcGame *g, f32 damage) {
  WcTribe *t = &g->tribe;
  if (!t->camp_founded || t->victory) return;
  t->camp_hp -= damage;
  i32 cx = wc_floor_i(t->totem.x), cz = wc_floor_i(t->totem.z), gy = (i32)t->totem.y;
  wc_entities_spawn_break(&g->ents, B_RED_WOOL, cx, gy + 2, cz);
  wc_audio_break(&g->audio, B_RED_WOOL);
  if (t->camp_hp > 0) {
    Allocator fa = tctx_temp_allocator(NULL);
    String msg = str_format(&fa, "Totem: % / %", fmt_u32((u32)(t->camp_hp + 0.99f)), fmt_u32((u32)t->def.camp_hp));
    wc_game_toast(g, msg.value);
    return;
  }
  // the totem falls: the game is won, the world carries on without growth
  t->victory = true;
  t->camp_hp = 0;
  WcTotemBlock b;
  for (u32 i = 0; wc_totem_block(i, &b); i++) {
    wc_world_set_block(&g->world, cx + b.dx, gy + b.dy, cz + b.dz, B_AIR, false);
    wc_entities_spawn_break(&g->ents, b.id, cx + b.dx, gy + b.dy, cz + b.dz);
  }
  wc_audio_thunder(&g->audio, 0, 1.0f);
  g->flash = 1;
  g->mobs.raid_active = false;
  for (u32 i = 0; i < g->mobs.count; i++) g->mobs.items[i].camp = false; // the guards burn at the next dawn
  wc_game_toast(g, "VICTORY! The enemy tribe has fallen");
}

hz_internal b32 wc_is_night(const WcGame *g) { return g->day_time > 0.53f && g->day_time < 0.97f; }

// a guard appears on the ground a few blocks from the totem
hz_internal void wc_camp_spawn_guard(WcGame *g) {
  WcTribe *t = &g->tribe;
  f32 a = random_f32(&t->rng) * PI * 2;
  f32 r = WC_TOTEM_RING_MIN + random_f32(&t->rng) * (WC_TOTEM_RING_MAX - WC_TOTEM_RING_MIN);
  i32 x = wc_floor_i(t->totem.x + m_cosf(a) * r), z = wc_floor_i(t->totem.z + m_sinf(a) * r);
  i32 gy = wc_ground_y(&g->world, x, z, (i32)t->totem.y);
  if (gy < 0) return;
  wc_mobs_spawn_kind(&g->mobs, (WcV3d){x + 0.5, gy + 0.001, z + 0.5}, wc_mobs_pick_kind(&g->mobs), true);
}

// the totem's drum within 40 blocks (faster on a raid) and the groan of the nearest guard within 20
hz_internal void wc_camp_sounds(WcGame *g, f32 dt_real, b32 raid) {
  WcTribe *t = &g->tribe;
  WcV3d p = g->player.pos;
  f64 dx = p.x - t->totem.x, dz = p.z - t->totem.z;
  f32 dist = (f32)m_sqrt(dx * dx + dz * dz);
  t->drum_t -= dt_real;
  if (t->drum_t <= 0 && dist < 40) {
    t->drum_t = raid ? 0.9f : 2.0f;
    wc_audio_drum(&g->audio, 0.9f * (1 - dist / 40), raid ? 1.15f : 1.0f);
  }
  t->groan_t -= dt_real;
  if (t->groan_t > 0) return;
  f32 best = 20;
  for (u32 i = 0; i < g->mobs.count; i++) {
    f64 mx = g->mobs.items[i].pos.x - p.x, mz = g->mobs.items[i].pos.z - p.z;
    f32 d = (f32)m_sqrt(mx * mx + mz * mz);
    if (d < best) best = d;
  }
  t->groan_t = 3.0f + 3.0f * random_f32(&g->audio.rng);
  if (best < 20) wc_audio_groan(&g->audio, 0.8f * (1 - best / 20), 1.0f);
}

void wc_camp_update(WcGame *g, f32 dt_real) {
  WcTribe *t = &g->tribe;
  WcMobs *m = &g->mobs;
  if (!g->island || !g->started || g->mode != WC_MODE_PLAYING || !t->founded) return;
  if (!t->camp_founded && !wc_found_camp(g)) return;
  f32 dt = dt_real * t->time_scale;
  b32 night = wc_is_night(g);
  // each dawn the camp can hold one more guard
  if (t->night_prev && !night) {
    t->raided = false;
    u32 room = t->def.camp_cap_max > t->def.camp_cap_start ? t->def.camp_cap_max - t->def.camp_cap_start : 0;
    if (!t->victory && t->camp_nights < room) t->camp_nights++;
  }
  t->night_prev = night;
  m->totem = t->totem;
  m->guard_radius = t->def.camp_guard_radius;
  if (t->victory) {
    m->raid_active = false;
    return;
  }
  u32 cap = t->def.camp_cap_start + t->camp_nights;
  if (cap > t->def.camp_cap_max) cap = t->def.camp_cap_max;
  u32 guards = wc_mobs_camp_count(m);
  t->camp_spawn_t += dt;
  if (guards < cap && t->camp_spawn_t >= t->def.camp_spawn_period) {
    t->camp_spawn_t = 0;
    wc_camp_spawn_guard(g);
  }
  // at night with enough guards they march on the nearest finished hut, or the sanctuary
  b32 raid = night && guards >= t->def.camp_raid_min;
  if (raid) {
    WcV3d target = t->sanctuary;
    f64 best = 1e30;
    for (u32 i = 0; i < WC_MAX_HUTS; i++) {
      const WcHut *h = &t->huts[i];
      if (!h->active || !h->done) continue;
      f64 dx = h->x - t->totem.x, dz = h->z - t->totem.z;
      if (dx * dx + dz * dz < best) {
        best = dx * dx + dz * dz;
        target = (WcV3d){h->x + 0.5, h->y, h->z + 0.5};
      }
    }
    m->raid_target = target;
    if (!t->raided) {
      t->raided = true;
      wc_game_toast(g, "Raid! The Gloom march on your village");
    }
  }
  m->raid_active = raid;
  wc_camp_sounds(g, dt_real, raid);
}
