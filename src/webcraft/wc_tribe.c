#include "webcraft/wc_game.h"

// the tribe: followers walk the island, raise huts on flat ground and pray at the sanctuary; mana follows their number

#define WC_FOL_THINK 0.1f
#define WC_HUT_CELLS (WC_HUT_RING + WC_HUT_SIZE * WC_HUT_SIZE)
#define WC_HUT_RING (4 * (WC_HUT_SIZE - 1))
#define WC_SITE_TRIES 8
#define WC_PRAY_RADIUS 8.0
#define WC_PATHS_PER_FRAME 2
#define WC_WANDER_RADIUS 6

hz_internal void wc_set_power_name(WcTribe *t, u32 i, const char *s) {
  u32 n = cstr_len(s);
  if (n > 23) n = 23;
  mem_cpy(t->power_name[i], s, n);
  t->power_name[i][n] = 0;
}

hz_internal void wc_tribe_defaults(WcTribe *t) {
  t->def = (WcTribeDef){.start_followers = 3, .max_followers = 24, .max_huts = 6, .hut_capacity = 4,
                        .hut_step_seconds = 0.5f, .follower_speed = 2.2f, .spawn_period = 20, .mana_start = 30,
                        .mana_base_max = 50, .mana_per_hut = 10, .mana_per_follower = 0.04f, .mana_pray_mult = 2,
                        .mana_regen = 0.2f, .site_min = 8, .site_max = 24, .follower_hp = 6, .flee_radius = 7,
                        .camp_hp = 60, .camp_spawn_period = 30, .camp_guard_radius = 10, .totem_hit = 6,
                        .camp_cap_start = 4, .camp_cap_max = 12, .camp_raid_min = 4,
                        .thirst_rate = 0.1f, .thirst_floor = 3, .water_radius = 5, .cold_slow = 0.7f, .warm_light = 8,
                        .warrior_every = 3, .warrior_hp = 12, .warrior_damage = 3, .warrior_cooldown = 0.8f,
                        .warrior_sight = 14};
  t->power_count = 6;
  const char *names[6] = {"Raise Land", "Lower Land", "Lightning", "Light", "Flood", "Dawn"};
  const WcPowerDef defs[6] = {{.cost = 8, .range = 30, .cooldown = 0.3f}, {.cost = 8, .range = 30, .cooldown = 0.3f},
                              {.cost = 25, .range = 40, .cooldown = 1},   {.cost = 15, .range = 30, .cooldown = 1},
                              {.cost = 35, .range = 30, .cooldown = 2},   {.cost = 40, .range = 0, .cooldown = 120}};
  for (u32 i = 0; i < 6; i++) {
    wc_set_power_name(t, i, names[i]);
    t->powers[i] = defs[i];
  }
}

void wc_tribe_init(WcGame *g) {
  WcTribe *t = &g->tribe;
  memzero_struct(t);
  t->rng = random_create(os_time_unix_ms() ^ 0x51ed270bu);
  t->time_scale = 1;
  wc_tribe_defaults(t);
  g->tribe_asset = asset_load(WcTribeAsset, g->assets, .path = "tribe.hzt");
  g->power_asset = asset_load(WcPowerAsset, g->assets, .path = "powers.hzt");
}

// a new world: no followers or huts yet, the sanctuary is raised once its chunks are lit
void wc_tribe_reset(WcGame *g) {
  WcTribe *t = &g->tribe;
  memzero_struct(&t->f);
  memzero_struct(&t->huts);
  t->count = 0;
  t->spawned = 0;
  t->founded = false;
  t->mana = t->def.mana_start;
  t->mana_max = t->def.mana_base_max;
  t->power_selected = 0;
  memzero_struct(&t->power_cd);
  memzero_struct(&t->lights);
  memzero_struct(&t->temples);
  t->powers_unlocked = 7;
  t->temples_opened = 0;
  t->camp_founded = false;
  t->restored = false;
  t->camp_hp = 0;
  t->camp_spawn_t = 0;
  t->camp_nights = 0;
  t->night_prev = false;
  t->victory = false;
  t->raided = false;
  t->defeat_t = 0;
  t->bolt_t = 0;
}

hz_internal f32 wc_trand(WcTribe *t) { return random_f32(&t->rng); }

// the data files replace the defaults once loaded
hz_internal void wc_tribe_load(WcGame *g) {
  WcTribe *t = &g->tribe;
  if (g->tribe_loaded || !asset_is_ready(g->assets, g->tribe_asset) || !asset_is_ready(g->assets, g->power_asset)) return;
  g->tribe_loaded = true;
  WcTribeAsset *ta = asset_get(g->assets, g->tribe_asset, WcTribeAsset);
  if (ta && ta->defs.size) {
    Array(WcTribeDef) d = blob_array_get(WcTribeDef, &ta->defs);
    if (d.len > 0) {
      t->def = d.items[0];
      if (t->def.max_followers > WC_MAX_FOLLOWERS) t->def.max_followers = WC_MAX_FOLLOWERS;
      if (t->def.max_huts > WC_MAX_HUTS) t->def.max_huts = WC_MAX_HUTS;
    }
  }
  WcPowerAsset *pa = asset_get(g->assets, g->power_asset, WcPowerAsset);
  if (pa && pa->defs.size) {
    Array(WcPowerDef) d = blob_array_get(WcPowerDef, &pa->defs);
    t->power_count = d.len < WC_MAX_POWERS ? d.len : WC_MAX_POWERS;
    for (u32 i = 0; i < t->power_count; i++) {
      t->powers[i] = d.items[i];
      wc_set_power_name(t, i, string_blob_get(&d.items[i].name));
    }
  }
}

// ---- the sanctuary ----

typedef struct {
  i32 dx, dy, dz;
  u8 id;
} WcAltarBlock;

hz_internal u32 wc_altar_block(u32 i, WcAltarBlock *out) {
  // a 3x3 stone-brick base, a quartz pillar, a glowstone top
  if (i < 9) {
    *out = (WcAltarBlock){(i32)(i % 3) - 1, 0, (i32)(i / 3) - 1, B_STONE_BRICKS};
    return 1;
  }
  if (i < 11) {
    *out = (WcAltarBlock){0, (i32)(i - 9) + 1, 0, B_QUARTZ_BLOCK};
    return 1;
  }
  if (i == 11) {
    *out = (WcAltarBlock){0, 3, 0, B_GLOWSTONE};
    return 1;
  }
  return 0;
}

// raises the altar and the first followers once the pad's chunks are lit; true when it stands
hz_internal f32 wc_fol_max_hp(const WcTribe *t, WcFollowerKind kind) {
  return kind == WC_KIND_WARRIOR ? t->def.warrior_hp : t->def.follower_hp;
}

// every Nth follower to appear is a warrior
hz_internal WcFollower wc_fol_make(WcTribe *t, WcV3d at, f32 think_t) {
  WcFollowerKind kind = t->def.warrior_every && ++t->spawned % t->def.warrior_every == 0 ? WC_KIND_WARRIOR : WC_KIND_WORKER;
  return (WcFollower){.pos = at, .hut = -1, .think_t = think_t, .kind = kind, .hp = wc_fol_max_hp(t, kind)};
}

hz_internal b32 wc_found_sanctuary(WcGame *g) {
  WcTribe *t = &g->tribe;
  WcWorld *w = &g->world;
  i32 sx = (i32)WC_ARENA_SANCTUARY_X, sz = 0;
  i32 gy = wc_ground_y(w, sx, sz, WC_ARENA_PAD_Y + 1);
  if (gy < 0) return false;
  b32 all = true;
  WcAltarBlock a;
  for (u32 i = 0; wc_altar_block(i, &a); i++) {
    i32 x = sx + a.dx, y = gy + a.dy, z = sz + a.dz;
    if (wc_world_block(w, x, y, z) == a.id) continue;
    all &= wc_world_set_block(w, x, y, z, a.id, false);
  }
  if (!all) return false;
  t->sanctuary = (WcV3d){sx + 0.5, gy, sz + 0.5};
  for (u32 i = 0; !t->restored && i < t->def.start_followers && t->count < WC_MAX_FOLLOWERS; i++) {
    f32 ang = (f32)i / (f32)t->def.start_followers * PI * 2 + 0.5f;
    t->f[t->count++] = wc_fol_make(t, (WcV3d){t->sanctuary.x + m_cosf(ang) * 3, gy, t->sanctuary.z + m_sinf(ang) * 3},
                                   0.5f + (f32)i * 0.3f);
  }
  t->founded = true;
  return true;
}

// ---- huts ----

// the i-th block cell of a hut: the wall ring first (clockwise), then the roof rows
hz_internal void wc_hut_cell(u32 i, i32 *dx, i32 *dz, b32 *roof) {
  const i32 h = WC_HUT_SIZE / 2;
  *roof = i >= WC_HUT_RING;
  if (*roof) {
    u32 k = i - WC_HUT_RING;
    *dx = (i32)(k % WC_HUT_SIZE) - h;
    *dz = (i32)(k / WC_HUT_SIZE) - h;
    return;
  }
  u32 side = i / (WC_HUT_SIZE - 1), k = i % (WC_HUT_SIZE - 1);
  switch (side) {
  case 0: *dx = -h + (i32)k; *dz = -h; break;
  case 1: *dx = h; *dz = -h + (i32)k; break;
  case 2: *dx = h - (i32)k; *dz = h; break;
  default: *dx = -h; *dz = h - (i32)k; break;
  }
}

force_inline b32 wc_can_overbuild(u8 b) { return b == B_AIR || wc_replaceable[b]; }

// places one cell of the hut: foundation under a wall cell, the two wall blocks, or a roof block
hz_internal void wc_hut_build_cell(WcGame *g, const WcHut *hut, u32 cell, b32 door_x_axis, i32 door_sign) {
  WcWorld *w = &g->world;
  i32 dx, dz;
  b32 roof;
  wc_hut_cell(cell, &dx, &dz, &roof);
  i32 x = hut->x + dx, z = hut->z + dz, base = hut->y;
  const i32 h = WC_HUT_SIZE / 2;
  if (roof) {
    if (wc_can_overbuild(wc_world_block(w, x, base + 2, z))) wc_world_set_block(w, x, base + 2, z, B_SPRUCE_PLANKS, true);
    return;
  }
  for (i32 y = base - 1; y > base - 5; y--) {
    u8 b = wc_world_block(w, x, y, z);
    if (!wc_can_overbuild(b) && b != B_WATER) break;
    wc_world_set_block(w, x, y, z, B_COBBLESTONE, true);
  }
  b32 door = door_x_axis ? (dx == door_sign * h && dz == 0) : (dz == door_sign * h && dx == 0);
  if (door) return;
  b32 corner = (dx == -h || dx == h) && (dz == -h || dz == h);
  for (i32 y = base; y <= base + 1; y++)
    if (wc_can_overbuild(wc_world_block(w, x, y, z))) wc_world_set_block(w, x, y, z, corner ? B_OAK_LOG : B_OAK_PLANKS, true);
}

// a flat 5x5 site 8..24 blocks from the sanctuary, away from other huts; false when none turned up
hz_internal b32 wc_find_site(WcGame *g, i32 *out_x, i32 *out_z, i32 *out_y) {
  WcTribe *t = &g->tribe;
  WcWorld *w = &g->world;
  const i32 h = WC_HUT_SIZE / 2;
  for (u32 tries = 0; tries < WC_SITE_TRIES; tries++) {
    f32 ang = wc_trand(t) * PI * 2;
    f32 r = t->def.site_min + wc_trand(t) * (t->def.site_max - t->def.site_min);
    i32 cx = (i32)(t->sanctuary.x + m_cosf(ang) * r), cz = (i32)(t->sanctuary.z + m_sinf(ang) * r);
    i32 hint = wc_sample_column(&w->terrain, cx, cz).height + 1;
    i32 g0 = wc_ground_y(w, cx, cz, hint);
    if (g0 < 0) continue;
    b32 ok = true;
    i32 base = g0;
    for (i32 dz = -h; dz <= h && ok; dz++)
      for (i32 dx = -h; dx <= h && ok; dx++) {
        i32 gy = wc_ground_y(w, cx + dx, cz + dz, g0);
        if (gy < 0 || gy < g0 - 1 || gy > g0 + 1) ok = false;
        else if (gy > base) base = gy;
      }
    for (u32 i = 0; i < WC_MAX_HUTS && ok; i++) {
      if (!t->huts[i].active) continue;
      i32 ddx = t->huts[i].x - cx, ddz = t->huts[i].z - cz;
      if (ddx * ddx + ddz * ddz < 8 * 8) ok = false;
    }
    if (!ok) continue;
    *out_x = cx;
    *out_z = cz;
    *out_y = base;
    return true;
  }
  return false;
}

// ---- followers ----

hz_internal b32 wc_fol_request_path(WcGame *g, WcFollower *f, i32 gx, i32 gz) {
  WcWorld *w = &g->world;
  i32 sx = wc_floor_i(f->pos.x), sz = wc_floor_i(f->pos.z);
  i32 sy = wc_ground_y(w, sx, sz, (i32)f->pos.y);
  if (sy < 0) sy = (i32)f->pos.y;
  return wc_path_find(w, sx, sy, sz, gx, gz, &f->path);
}

// walks the path at the follower's speed; y follows the ground under it
// water within radius of the follower's feet
hz_internal b32 wc_water_near(const WcWorld *w, WcV3d p, i32 radius) {
  i32 px = wc_floor_i(p.x), py = wc_floor_i(p.y), pz = wc_floor_i(p.z);
  for (i32 dz = -radius; dz <= radius; dz++)
    for (i32 dx = -radius; dx <= radius; dx++) {
      if (dx * dx + dz * dz > radius * radius) continue;
      for (i32 dy = -3; dy <= 1; dy++)
        if (wc_world_block(w, px + dx, py + dy, pz + dz) == B_WATER) return true;
    }
  return false;
}

// the land decides a follower's health: deserts parch (water or a rest elsewhere cures it), snow slows (light warms)
hz_internal void wc_fol_climate(WcGame *g, WcFollower *f, f32 dt) {
  const WcTribeDef *d = &g->tribe.def;
  f->climate_t -= dt;
  if (f->climate_t <= 0) {
    f->climate_t = 0.5f;
    u8 biome = wc_sample_column(&g->world.terrain, wc_floor_i(f->pos.x), wc_floor_i(f->pos.z)).biome;
    b32 desert = biome == WC_BIOME_DESERT || biome == WC_BIOME_BADLANDS;
    b32 snow = biome == WC_BIOME_SNOWY_PLAINS || biome == WC_BIOME_SNOWY_TAIGA || biome == WC_BIOME_SNOWY_BEACH ||
               biome == WC_BIOME_SNOWY_PEAKS || biome == WC_BIOME_FROZEN_OCEAN || biome == WC_BIOME_FROZEN_RIVER;
    f->parched = desert && !wc_water_near(&g->world, f->pos, (i32)d->water_radius);
    u8 light = wc_world_light(&g->world, wc_floor_i(f->pos.x), wc_floor_i(f->pos.y + 0.5), wc_floor_i(f->pos.z));
    f->cold = snow && (light & 0x0f) < (u8)d->warm_light;
  }
  if (f->parched) {
    f32 room = f->hp - d->thirst_floor;
    f32 take = m_minf(d->thirst_rate * dt, room > 0 ? room : 0);
    f->hp -= take;
    f->thirst_lost += take;
  } else if (f->thirst_lost > 0) {
    f32 give = m_minf(d->thirst_rate * dt, f->thirst_lost);
    f->hp += give;
    f->thirst_lost -= give;
  }
}

hz_internal void wc_fol_walk(WcGame *g, WcFollower *f, f32 dt, f32 pace) {
  WcTribe *t = &g->tribe;
  WcWorld *w = &g->world;
  if (f->path.at < f->path.len) {
    f64 tx = f->path.x[f->path.at] + 0.5, tz = f->path.z[f->path.at] + 0.5;
    f64 dx = tx - f->pos.x, dz = tz - f->pos.z;
    f32 dist = (f32)m_sqrt(dx * dx + dz * dz);
    f32 step = t->def.follower_speed * pace * (f->cold ? t->def.cold_slow : 1.0f) * dt;
    if (dist <= step) {
      f->pos.x = tx;
      f->pos.z = tz;
      f->path.at++;
    } else {
      f->pos.x += dx / dist * step;
      f->pos.z += dz / dist * step;
    }
    f->yaw = m_atan2f((f32)-dx, (f32)-dz);
    f->walk += step;
  }
  i32 gy = wc_ground_y(w, wc_floor_i(f->pos.x), wc_floor_i(f->pos.z), (i32)f->pos.y);
  if (gy >= 0) f->pos.y += (gy - f->pos.y) * (1 - m_expf(-10 * dt));
}

hz_internal b32 wc_fol_arrived(const WcFollower *f) { return f->path.at >= f->path.len; }

hz_internal void wc_fol_idle(WcGame *g, WcFollower *f, u32 *paths_left) {
  WcTribe *t = &g->tribe;
  if (f->think_t > 0 || !wc_fol_arrived(f) || *paths_left == 0) return;
  // wander round the sanctuary, where a follower prays
  f32 ang = wc_trand(t) * PI * 2, r = 2 + wc_trand(t) * WC_WANDER_RADIUS;
  i32 gx = (i32)(t->sanctuary.x + m_cosf(ang) * r), gz = (i32)(t->sanctuary.z + m_sinf(ang) * r);
  (*paths_left)--;
  wc_fol_request_path(g, f, gx, gz);
  f->think_t = 2 + wc_trand(t) * 3;
}

hz_internal void wc_fol_spawn(WcGame *g, WcV3d at) {
  WcTribe *t = &g->tribe;
  if (t->count >= t->def.max_followers) return;
  t->f[t->count++] = wc_fol_make(t, at, 1);
}

hz_internal b32 wc_hut_has_builder(const WcTribe *t, u32 hut) {
  for (u32 i = 0; i < t->count; i++)
    if (t->f[i].hut == (i32)hut && (t->f[i].state == WC_FOL_GO_SITE || t->f[i].state == WC_FOL_BUILD)) return true;
  return false;
}

// distance to the nearest enemy on the ground round the follower, 1e9 when there is none
hz_internal f32 wc_threat_dist(const WcMobs *m, const WcFollower *f) {
  f32 best = 1e9f;
  for (u32 i = 0; i < m->count; i++) {
    f64 dx = m->items[i].pos.x - f->pos.x, dz = m->items[i].pos.z - f->pos.z;
    f32 d = (f32)m_sqrt(dx * dx + dz * dz);
    if (d < best) best = d;
  }
  return best;
}

// the finished hut nearest to the follower, else the sanctuary
hz_internal void wc_refuge(const WcTribe *t, const WcFollower *f, i32 *gx, i32 *gz) {
  *gx = wc_floor_i(t->sanctuary.x);
  *gz = wc_floor_i(t->sanctuary.z);
  f64 best = 1e30;
  for (u32 i = 0; i < WC_MAX_HUTS; i++) {
    const WcHut *h = &t->huts[i];
    if (!h->active || !h->done) continue;
    f64 dx = h->x - f->pos.x, dz = h->z - f->pos.z;
    if (dx * dx + dz * dz < best) {
      best = dx * dx + dz * dz;
      *gx = h->x;
      *gz = h->z;
    }
  }
}

#define WC_WARRIOR_REACH 1.6f
#define WC_WARRIOR_LEASH 32.0

// a warrior goes for the nearest enemy near the village and strikes it once in reach
hz_internal void wc_warrior_update(WcGame *g, WcFollower *f, f32 dt, u32 *paths_left) {
  WcTribe *t = &g->tribe;
  WcMobs *m = &g->mobs;
  f->attack_t -= dt;
  i32 best = -1;
  f32 best_d = t->def.warrior_sight;
  for (u32 i = 0; i < m->count; i++) {
    const WcMob *mob = &m->items[i];
    f64 dx = mob->pos.x - f->pos.x, dz = mob->pos.z - f->pos.z, sx = mob->pos.x - t->sanctuary.x, sz = mob->pos.z - t->sanctuary.z;
    f32 d = (f32)m_sqrt(dx * dx + dz * dz);
    if (d < best_d && m_abs(mob->pos.y - f->pos.y) < 3 && sx * sx + sz * sz < WC_WARRIOR_LEASH * WC_WARRIOR_LEASH) {
      best_d = d;
      best = (i32)i;
    }
  }
  if (best < 0) {
    if (f->state == WC_FOL_FIGHT) {
      f->state = WC_FOL_IDLE;
      f->think_t = 1;
    }
    return;
  }
  f->state = WC_FOL_FIGHT;
  WcMob mob = m->items[best];
  f64 dx = mob.pos.x - f->pos.x, dz = mob.pos.z - f->pos.z;
  if (best_d < WC_WARRIOR_REACH) {
    f->path.len = 0;
    f->path.at = 0;
    f->yaw = m_atan2f((f32)-dx, (f32)-dz);
    if (f->attack_t > 0) return;
    f->attack_t = t->def.warrior_cooldown;
    f->swing = 1;
    f32 inv = 1.0f / m_maxf(best_d, 0.01f);
    if (wc_mobs_hit(m, (u32)best, t->def.warrior_damage, (v3){(f32)dx * inv * 3, 0, (f32)dz * inv * 3})) {
      wc_entities_spawn_break(&g->ents, B_BLACK_WOOL, wc_floor_i(mob.pos.x), wc_floor_i(mob.pos.y + 1), wc_floor_i(mob.pos.z));
      log_info("tribe: a warrior struck down an enemy, % left", fmt_u32(m->count));
    }
    return;
  }
  if (f->think_t <= 0 && *paths_left > 0) {
    (*paths_left)--;
    wc_fol_request_path(g, f, wc_floor_i(mob.pos.x), wc_floor_i(mob.pos.z));
    f->think_t = 0.7f;
  }
  wc_fol_walk(g, f, dt, 1.4f);
}

void wc_tribe_update(WcGame *g, f32 dt_real) {
  WcTribe *t = &g->tribe;
  wc_tribe_load(g);
  t->bolt_t = m_maxf(0, t->bolt_t - dt_real);
  for (u32 i = 0; i < WC_MAX_POWERS; i++) t->power_cd[i] = m_maxf(0, t->power_cd[i] - dt_real);
  for (u32 i = 0; i < WC_MAX_LIGHTS; i++) t->lights[i].left = m_maxf(0, t->lights[i].left - dt_real);
  if (!g->island || !g->started || g->mode != WC_MODE_PLAYING) {
    t->cast_flash = m_maxf(0, t->cast_flash - dt_real);
    return;
  }
  f32 dt = dt_real * t->time_scale;
  t->cast_flash = m_maxf(0, t->cast_flash - dt_real);
  if (!t->founded && !wc_found_sanctuary(g)) return;
  wc_temples_update(g);
  WcWorld *w = &g->world;
  u32 done = 0, building = 0;
  for (u32 i = 0; i < WC_MAX_HUTS; i++) {
    if (!t->huts[i].active) continue;
    if (t->huts[i].done) done++;
    else building++;
  }
  // mana: the tribe's worship; followers near the sanctuary pray twice as hard
  f32 income = t->def.mana_regen;
  u32 praying = 0;
  for (u32 i = 0; i < t->count; i++) {
    f64 dx = t->f[i].pos.x - t->sanctuary.x, dz = t->f[i].pos.z - t->sanctuary.z;
    b32 prays = dx * dx + dz * dz < WC_PRAY_RADIUS * WC_PRAY_RADIUS && !t->f[i].parched;
    income += t->def.mana_per_follower * (prays ? t->def.mana_pray_mult : 1.0f);
    praying += prays;
  }
  // the chant is heard from 30 blocks and swells with the number who pray
  t->pray_t -= dt_real;
  if (t->pray_t <= 0 && praying > 0) {
    t->pray_t = 4;
    f64 dx = g->player.pos.x - t->sanctuary.x, dz = g->player.pos.z - t->sanctuary.z;
    f32 dist = (f32)m_sqrt(dx * dx + dz * dz);
    if (dist < 30) wc_audio_pray(&g->audio, (0.35f + 0.1f * (f32)m_minf((f32)praying, 4)) * (1 - dist / 30));
  }
  // after the camp has fallen nothing grows: the cap stays where it was
  if (!t->victory) t->mana_max = t->def.mana_base_max + t->def.mana_per_hut * (f32)done;
  f32 mult = 1;
#ifdef DEBUG
  if (g->dev_mode) mult = WC_DEV_MANA_MULT;
#endif
  t->mana = m_minf(t->mana_max, t->mana + income * mult * dt);

  // housing: build another hut while the tribe is about to outgrow them
  t->plan_t -= dt;
  u32 want_huts = (t->count + t->def.hut_capacity) / t->def.hut_capacity;
  u32 paths_left = WC_PATHS_PER_FRAME;
  if (t->plan_t <= 0 && !t->victory) {
    t->plan_t = 2;
    // an unfinished hut whose builder is gone (killed, fled, or the game was loaded): send someone back to it
    for (u32 hi = 0; hi < WC_MAX_HUTS; hi++) {
      const WcHut *hut = &t->huts[hi];
      if (!hut->active || hut->done || wc_hut_has_builder(t, hi)) continue;
      i32 who = -1;
      f32 best = 1e30f;
      for (u32 i = 0; i < t->count; i++) {
        if (t->f[i].state != WC_FOL_IDLE || t->f[i].kind != WC_KIND_WORKER) continue;
        f64 dx = t->f[i].pos.x - hut->x, dz = t->f[i].pos.z - hut->z;
        if ((f32)(dx * dx + dz * dz) < best) {
          best = (f32)(dx * dx + dz * dz);
          who = (i32)i;
        }
      }
      if (who >= 0 && wc_fol_request_path(g, &t->f[who], hut->x, hut->z)) {
        t->f[who].state = WC_FOL_GO_SITE;
        t->f[who].hut = (i32)hi;
        break;
      }
    }
    if (done + building < want_huts && done + building < t->def.max_huts) {
      i32 sx, sz, sy;
      i32 builder = -1;
      f32 best = 1e30f;
      for (u32 i = 0; i < t->count; i++) {
        if (t->f[i].state != WC_FOL_IDLE || t->f[i].kind != WC_KIND_WORKER) continue;
        f64 dx = t->f[i].pos.x - t->sanctuary.x, dz = t->f[i].pos.z - t->sanctuary.z;
        f32 d = (f32)(dx * dx + dz * dz);
        if (d < best) {
          best = d;
          builder = (i32)i;
        }
      }
      if (builder >= 0 && wc_find_site(g, &sx, &sz, &sy)) {
        for (u32 hi = 0; hi < WC_MAX_HUTS; hi++) {
          if (t->huts[hi].active) continue;
          t->huts[hi] = (WcHut){.active = true, .x = sx, .z = sz, .y = sy};
          WcFollower *f = &t->f[builder];
          if (wc_fol_request_path(g, f, sx, sz)) {
            f->state = WC_FOL_GO_SITE;
            f->hut = (i32)hi;
            paths_left--;
          } else {
            t->huts[hi].active = false;
          }
          break;
        }
      }
    }
  }

  for (u32 i = 0; i < t->count; i++) {
    WcFollower *f = &t->f[i];
    f->think_t -= dt;
    f->swing = m_maxf(0, f->swing - dt * 3);
    wc_fol_climate(g, f, dt);
    if (!wc_world_is_ready(w, f->pos.x, f->pos.z)) continue;
    // an enemy close by sends a follower running for the huts; the work it was doing waits for someone else
    if (f->kind == WC_KIND_WARRIOR) {
      wc_warrior_update(g, f, dt, &paths_left);
      if (f->state == WC_FOL_FIGHT) continue;
    }
    f32 threat = wc_threat_dist(&g->mobs, f);
    if (f->kind == WC_KIND_WORKER && threat < t->def.flee_radius && f->state != WC_FOL_FLEE) {
      f->state = WC_FOL_FLEE;
      f->hut = -1;
      f->path.len = 0;
      f->path.at = 0;
    }
    switch (f->state) {
    case WC_FOL_IDLE:
      wc_fol_walk(g, f, dt, 1);
      wc_fol_idle(g, f, &paths_left);
      break;
    case WC_FOL_GO_SITE: {
      WcHut *hut = &t->huts[f->hut];
      wc_fol_walk(g, f, dt, 1);
      f64 dx = hut->x + 0.5 - f->pos.x, dz = hut->z + 0.5 - f->pos.z;
      if (wc_fol_arrived(f) && dx * dx + dz * dz < 4.0) {
        f->state = WC_FOL_BUILD;
        f->step_t = t->def.hut_step_seconds;
      } else if (wc_fol_arrived(f)) {
        // the route ran out short of the site (it was longer than a path holds): go on
        if (!wc_fol_request_path(g, f, hut->x, hut->z)) {
          hut->active = false;
          f->state = WC_FOL_IDLE;
          f->hut = -1;
        }
      }
      break;
    }
    case WC_FOL_FIGHT: break; // handled above
    case WC_FOL_FLEE: {
      wc_fol_walk(g, f, dt, 1.5f);
      if (wc_fol_arrived(f) && paths_left > 0) {
        i32 rx, rz;
        wc_refuge(t, f, &rx, &rz);
        f64 dx = rx + 0.5 - f->pos.x, dz = rz + 0.5 - f->pos.z;
        if (dx * dx + dz * dz > 4.0) {
          paths_left--;
          wc_fol_request_path(g, f, rx, rz);
        }
      }
      f->safe_t = threat > t->def.flee_radius * 1.3f ? f->safe_t + dt : 0;
      if (f->safe_t > 3) {
        f->state = WC_FOL_IDLE;
        f->think_t = 1;
        f->safe_t = 0;
      }
      break;
    }
    case WC_FOL_BUILD: {
      WcHut *hut = &t->huts[f->hut];
      f->step_t -= dt;
      f->swing = 1;
      if (f->step_t > 0) break;
      f->step_t = t->def.hut_step_seconds;
      // the door faces the sanctuary along the longer axis
      f64 ddx = t->sanctuary.x - hut->x, ddz = t->sanctuary.z - hut->z;
      b32 on_x = m_abs(ddx) >= m_abs(ddz);
      i32 sign = (on_x ? ddx : ddz) < 0 ? -1 : 1;
      wc_hut_build_cell(g, hut, hut->cell, on_x, sign);
      if (hut->cell % 4 == 0) wc_audio_place(&g->audio, B_OAK_PLANKS);
      if (++hut->cell >= WC_HUT_CELLS) {
        hut->done = true;
        hut->spawn_t = 0;
        f->state = WC_FOL_IDLE;
        f->hut = -1;
        f->think_t = 1;
      }
      break;
    }
    }
  }

  // the fallen are gone; a tribe with nobody left gathers new believers after ten seconds
  for (u32 i = 0; i < t->count;) {
    if (t->f[i].hp <= 0) {
      t->f[i] = t->f[--t->count];
      log_info("tribe: a follower was killed, % left", fmt_u32(t->count));
    } else {
      i++;
    }
  }
  if (t->count == 0) {
    if (t->defeat_t == 0) wc_game_toast(g, "Your tribe has fallen... new believers will gather");
    t->defeat_t += dt_real;
    if (t->defeat_t >= 10) {
      t->defeat_t = 0;
      t->mana = 0;
      for (u32 i = 0; i < t->def.start_followers && t->count < WC_MAX_FOLLOWERS; i++) {
        f32 ang = (f32)i / (f32)t->def.start_followers * PI * 2 + 0.5f;
        wc_fol_spawn(g, (WcV3d){t->sanctuary.x + m_cosf(ang) * 3, t->sanctuary.y, t->sanctuary.z + m_sinf(ang) * 3});
      }
    }
  } else {
    t->defeat_t = 0;
  }

  // each finished hut brings a new follower every spawn period while there is room
  for (u32 i = 0; i < WC_MAX_HUTS; i++) {
    WcHut *hut = &t->huts[i];
    if (!hut->active || !hut->done || t->victory) continue;
    hut->spawn_t += dt;
    if (hut->spawn_t < t->def.spawn_period) continue;
    hut->spawn_t = 0;
    if (t->count < done * t->def.hut_capacity) {
      i32 door = wc_ground_y(w, hut->x, hut->z, hut->y);
      wc_fol_spawn(g, (WcV3d){hut->x + 0.5, door >= 0 ? door : hut->y, hut->z + 0.5});
    }
  }
}

// ---- divine powers ----

void wc_power_cycle(WcGame *g) {
  WcTribe *t = &g->tribe;
  if (t->power_count == 0) return;
  for (u32 step = 1; step <= t->power_count; step++) {
    u32 next = (t->power_selected + step) % t->power_count;
    if (g->island && !(t->powers_unlocked & (1u << next))) continue; // the island's powers come from its temples
    t->power_selected = next;
    break;
  }
  wc_game_toast(g, t->power_name[t->power_selected]);
}

// the top solid block of a column near y_hint, -1 when there is none
hz_internal i32 wc_column_top(const WcWorld *w, i32 x, i32 z, i32 y_hint) {
  for (i32 y = y_hint + 4; y > y_hint - 8 && y > 0; y--)
    if (wc_solid[wc_world_block(w, x, y, z)] == 1) return y;
  return -1;
}

// a pillar of light at the target: for ten seconds enemies inside burn and keep out
hz_internal u32 wc_light_pillar(WcGame *g, WcRayHit hit) {
  WcTribe *t = &g->tribe;
  u32 slot = 0;
  for (u32 i = 0; i < WC_MAX_LIGHTS; i++) {
    if (t->lights[i].left <= 0) {
      slot = i;
      break;
    }
    if (t->lights[i].left < t->lights[slot].left) slot = i;
  }
  t->lights[slot] = (WcLightZone){.pos = {hit.x + 0.5, hit.y + 1.0, hit.z + 0.5}, .left = WC_LIGHT_SECONDS};
  return 1;
}

// a 5x5 patch of water on the ground round the target: a wall no enemy and no follower crosses
hz_internal u32 wc_flood(WcGame *g, WcRayHit hit) {
  WcWorld *w = &g->world;
  u32 changed = 0;
  for (i32 dz = -2; dz <= 2; dz++)
    for (i32 dx = -2; dx <= 2; dx++) {
      i32 x = hit.x + dx, z = hit.z + dz;
      i32 ty = wc_column_top(w, x, z, hit.y);
      if (ty < 1 || ty >= WC_HEIGHT - 3) continue;
      u8 above = wc_world_block(w, x, ty + 1, z);
      if (above != B_AIR && !wc_replaceable[above]) continue;
      if (wc_world_set_block(w, x, ty + 1, z, B_WATER, true)) {
        wc_water_source(g, x, ty + 1, z);
        changed++;
      }
    }
  return changed;
}

// dawn comes at once: the night ends and the enemy is scorched
hz_internal u32 wc_dawn(WcGame *g) {
  g->day_time = 0.0f;
  for (u32 i = 0; i < g->mobs.count; i++) {
    g->mobs.items[i].health -= 8;
    g->mobs.items[i].hurt_t = 0.5f;
  }
  g->flash = 1;
  wc_game_toast(g, "Dawn breaks");
  return 1;
}

// leaves, plants and tree trunks burn; planks and stone never do
hz_internal b32 wc_burns(u8 b) {
  switch (b) {
  case B_OAK_LOG: case B_BIRCH_LOG: case B_SPRUCE_LOG:
  case B_OAK_LEAVES: case B_BIRCH_LEAVES: case B_SPRUCE_LEAVES:
  case B_TALL_GRASS: case B_FERN: case B_DEAD_BUSH: case B_CACTUS: case B_SUGAR_CANE:
  case B_DANDELION: case B_POPPY: case B_CORNFLOWER: case B_DAISY:
  case B_RED_MUSHROOM: case B_BROWN_MUSHROOM: return true;
  default: return false;
  }
}

// a follower's hut is built of logs, so the fire keeps clear of it
hz_internal b32 wc_in_hut(const WcTribe *t, i32 x, i32 y, i32 z) {
  const i32 h = WC_HUT_SIZE / 2;
  for (u32 i = 0; i < WC_MAX_HUTS; i++) {
    const WcHut *hut = &t->huts[i];
    if (!hut->active) continue;
    if (x >= hut->x - h && x <= hut->x + h && z >= hut->z - h && z <= hut->z + h && y >= hut->y - 5 && y <= hut->y + 3) return true;
  }
  return false;
}

// burns what can burn round the strike and scorches the grass under it
hz_internal void wc_lightning_burn(WcGame *g, WcRayHit hit) {
  WcWorld *w = &g->world;
  for (i32 dz = -2; dz <= 2; dz++)
    for (i32 dx = -2; dx <= 2; dx++) {
      if (dx * dx + dz * dz > 5) continue;
      i32 x = hit.x + dx, z = hit.z + dz;
      for (i32 y = hit.y - 3; y <= hit.y + 4; y++) {
        u8 b = wc_world_block(w, x, y, z);
        if (!wc_burns(b) || wc_in_hut(&g->tribe, x, y, z)) continue;
        wc_world_set_block(w, x, y, z, B_AIR, true);
        wc_entities_spawn_break(&g->ents, b, x, y, z);
      }
      if (dx * dx + dz * dz > 2) continue;
      i32 ty = wc_column_top(w, x, z, hit.y);
      if (ty < 1) continue;
      u8 top = wc_world_block(w, x, ty, z);
      if (top == B_GRASS || top == B_PODZOL || top == B_MOSS_BLOCK) wc_world_set_block(w, x, ty, z, B_COARSE_DIRT, true);
    }
}

// a bolt at the target: hurts the guards close to it, and the totem if it is near
hz_internal u32 wc_lightning(WcGame *g, WcRayHit hit) {
  WcTribe *t = &g->tribe;
  f64 cx = hit.x + 0.5, cy = hit.y + 1.0, cz = hit.z + 0.5;
  for (i32 i = (i32)g->mobs.count - 1; i >= 0; i--) {
    const WcMob *mob = &g->mobs.items[i];
    f64 dx = mob->pos.x - cx, dz = mob->pos.z - cz, dy = mob->pos.y - cy;
    if (dx * dx + dz * dz > 2.5 * 2.5 || dy < -3 || dy > 3) continue;
    f64 len = m_sqrt(dx * dx + dz * dz);
    v3 knock = len > 1e-3 ? (v3){(f32)(dx / len) * 4, 0, (f32)(dz / len) * 4} : (v3){0, 0, 0};
    WcV3d at = mob->pos;
    if (wc_mobs_hit(&g->mobs, (u32)i, 12, knock))
      wc_entities_spawn_break(&g->ents, B_BLACK_WOOL, wc_floor_i(at.x), wc_floor_i(at.y + 1), wc_floor_i(at.z));
  }
  if (g->island && t->camp_founded && !t->victory) {
    f64 dx = cx - t->totem.x, dz = cz - t->totem.z;
    if (dx * dx + dz * dz < 3.5 * 3.5) wc_camp_hit(g, 12);
  }
  wc_lightning_burn(g, hit);
  t->bolt_pos = (WcV3d){cx, cy, cz};
  t->bolt_t = 0.35f;
  wc_audio_thunder(&g->audio, 0, 1.0f);
  g->flash = 0.8f;
  return 1;
}

// raises or lowers the 3x3 columns round the target by one block
hz_internal u32 wc_terraform(WcGame *g, WcRayHit hit, b32 raise) {
  WcWorld *w = &g->world;
  u32 changed = 0;
  for (i32 dz = -1; dz <= 1; dz++)
    for (i32 dx = -1; dx <= 1; dx++) {
      i32 x = hit.x + dx, z = hit.z + dz;
      i32 ty = wc_column_top(w, x, z, hit.y);
      if (ty < 1 || ty >= WC_HEIGHT - 4) continue;
      u8 top = wc_world_block(w, x, ty, z);
      if (raise) {
        if (wc_world_block(w, x, ty + 1, z) == B_WATER) continue;
        if (wc_world_set_block(w, x, ty + 1, z, top, true)) {
          if (top == B_GRASS) wc_world_set_block(w, x, ty, z, B_DIRT, true);
          // the land lifts whoever stands on it
          if (wc_player_intersects_block(&g->player, x, ty + 1, z)) g->player.pos.y += 1.0;
          changed++;
        }
      } else {
        if (top == B_BEDROCK || ty <= 2) continue;
        u8 above = wc_world_block(w, x, ty + 1, z);
        if (above != B_AIR && wc_replaceable[above]) wc_world_set_block(w, x, ty + 1, z, B_AIR, true);
        if (wc_world_set_block(w, x, ty, z, B_AIR, true)) {
          if (wc_world_block(w, x, ty - 1, z) == B_DIRT) wc_world_set_block(w, x, ty - 1, z, B_GRASS, true);
          changed++;
        }
      }
    }
  return changed;
}

b32 wc_power_cast(WcGame *g) {
  WcTribe *t = &g->tribe;
  if (t->power_count == 0 || g->mode != WC_MODE_PLAYING) return false;
  u32 sel = t->power_selected;
  const WcPowerDef *p = &t->powers[sel];
  if (g->island && !(t->powers_unlocked & (1u << sel))) {
    wc_game_toast(g, "Locked: open an ancient temple");
    return false;
  }
  if (t->power_cd[sel] > 0) return false;
  b32 free_cast = !g->survival;
  if (!free_cast && t->mana < p->cost) {
    wc_game_toast(g, "Not enough mana");
    return false;
  }
  WcRayHit hit = {0};
  if (sel != WC_POWER_DAWN) {
    hit = wc_raycast(&g->world, wc_player_eye(&g->player), wc_player_forward(&g->player), p->range);
    if (!hit.hit) return false;
  }
  u32 changed = 0;
  switch (sel) {
  case WC_POWER_RAISE: changed = wc_terraform(g, hit, true); break;
  case WC_POWER_LOWER: changed = wc_terraform(g, hit, false); break;
  case WC_POWER_LIGHTNING: changed = wc_lightning(g, hit); break;
  case WC_POWER_LIGHT: changed = wc_light_pillar(g, hit); break;
  case WC_POWER_FLOOD: changed = wc_flood(g, hit); break;
  default: changed = wc_dawn(g); break;
  }
  if (changed == 0) return false;
  wc_audio_power(&g->audio, sel);
  if (!free_cast) t->mana -= p->cost;
  t->power_cd[sel] = p->cooldown;
  t->cast_flash = 0.25f;
  if (hit.hit) {
    wc_entities_spawn_break(&g->ents, hit.id, hit.x, hit.y + 1, hit.z);
    wc_audio_place(&g->audio, hit.id);
  }
  return true;
}
