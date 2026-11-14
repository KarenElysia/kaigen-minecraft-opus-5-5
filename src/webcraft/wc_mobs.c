#include "webcraft/wc_game.h"

// night enemies (the Gloom): spawn in the dark, chase the player, burn at dawn; plus the player's health rules

#define WC_MOB_HALF 0.32
#define WC_MOB_GRAVITY 30.0f
#define WC_MOB_JUMP_V 8.5f
#define WC_MOB_DESPAWN_DIST 48.0
#define WC_MOB_EPS 1e-4
#define WC_MOB_WANDER_SPEED 0.4f
#define WC_REGEN_DELAY 6.0f
#define WC_REGEN_PER_SEC 0.5f

// per difficulty: how hard the Gloom hits, how tough and fast it is, how many come
hz_internal const f32 WC_DIFF_DAMAGE[3] = {0.6f, 1.0f, 1.5f};
hz_internal const f32 WC_DIFF_HEALTH[3] = {0.8f, 1.0f, 1.3f};
hz_internal const f32 WC_DIFF_SPEED[3] = {0.9f, 1.0f, 1.1f};
hz_internal const f32 WC_DIFF_COUNT[3] = {0.6f, 1.0f, 1.5f};

void wc_mobdef_defaults(WcMobDef *d) {
  *d = (WcMobDef){.health = 10, .speed = 2.6f, .damage = 3, .attack_cooldown = 1, .windup = 0.35f, .sight = 22,
                  .reach = 1.15f, .light_fear = 8, .burn_per_sec = 3, .spawn_period = 2.5f, .spawn_min = 18,
                  .spawn_max = 28, .max_count = 8, .scale = 1, .weight = 10};
}

hz_internal void wc_mobdef_kinds_defaults(WcMobDef *k) {
  wc_mobdef_defaults(&k[WC_MOB_GLOOM]);
  k[WC_MOB_SPITTER] = k[WC_MOB_GLOOM];
  k[WC_MOB_SPITTER].health = 6;
  k[WC_MOB_SPITTER].speed = 2;
  k[WC_MOB_SPITTER].damage = 2;
  k[WC_MOB_SPITTER].attack_cooldown = 2;
  k[WC_MOB_SPITTER].windup = 0.7f;
  k[WC_MOB_SPITTER].scale = 0.85f;
  k[WC_MOB_SPITTER].shoot_range = 14;
  k[WC_MOB_SPITTER].keep_dist = 8;
  k[WC_MOB_SPITTER].proj_speed = 11;
  k[WC_MOB_SPITTER].weight = 3;
  k[WC_MOB_BRUTE] = k[WC_MOB_GLOOM];
  k[WC_MOB_BRUTE].health = 24;
  k[WC_MOB_BRUTE].speed = 1.8f;
  k[WC_MOB_BRUTE].damage = 7;
  k[WC_MOB_BRUTE].attack_cooldown = 1.6f;
  k[WC_MOB_BRUTE].windup = 0.6f;
  k[WC_MOB_BRUTE].reach = 1.7f;
  k[WC_MOB_BRUTE].scale = 1.4f;
  k[WC_MOB_BRUTE].weight = 2;
}

void wc_mobs_init(WcMobs *m, Allocator *alloc, u64 seed) {
  memzero_struct(m);
  m->items = ALLOC_ARRAY(alloc, WcMob, WC_MAX_MOBS);
  m->rng = random_create(seed);
  wc_mobdef_kinds_defaults(m->kinds);
  m->def = m->kinds[WC_MOB_GLOOM];
  m->spawn_t = m->def.spawn_period;
}

void wc_mobs_clear(WcMobs *m) {
  m->count = 0;
  m->spit_count = 0;
}

hz_internal b32 wc_mob_solid(const WcWorld *w, i32 x, i32 y, i32 z) {
  if (y < 0) return true;
  if (y >= WC_HEIGHT) return false;
  return wc_solid[wc_world_block(w, x, y, z)] == 1;
}

hz_internal b32 wc_mob_collides(const WcWorld *w, f64 px, f64 py, f64 pz, f64 scale) {
  f64 half = WC_MOB_HALF * scale;
  i32 x0 = wc_floor_i(px - half + WC_MOB_EPS), x1 = wc_floor_i(px + half - WC_MOB_EPS);
  i32 y0 = wc_floor_i(py + WC_MOB_EPS), y1 = wc_floor_i(py + WC_MOB_HEIGHT * scale - WC_MOB_EPS);
  i32 z0 = wc_floor_i(pz - half + WC_MOB_EPS), z1 = wc_floor_i(pz + half - WC_MOB_EPS);
  for (i32 y = y0; y <= y1; y++)
    for (i32 z = z0; z <= z1; z++)
      for (i32 x = x0; x <= x1; x++)
        if (wc_mob_solid(w, x, y, z)) return true;
  return false;
}

// moves along one axis in short steps and settles against the first obstacle; true if blocked
hz_internal b32 wc_mob_move_axis(const WcWorld *w, WcV3d *p, u32 axis, f64 amount, f64 scale) {
  u32 steps = (u32)(m_abs(amount) / 0.25) + 1;
  f64 d = amount / steps;
  f64 *c = axis == 0 ? &p->x : axis == 1 ? &p->y : &p->z;
  for (u32 i = 0; i < steps; i++) {
    *c += d;
    if (!wc_mob_collides(w, p->x, p->y, p->z, scale)) continue;
    *c -= d;
    for (u32 k = 0; k < 4; k++) {
      d *= 0.5;
      *c += d;
      if (wc_mob_collides(w, p->x, p->y, p->z, scale)) *c -= d;
    }
    return true;
  }
  return false;
}

hz_internal f32 wc_mob_rand(WcMobs *m) { return random_f32(&m->rng); }

b32 wc_mobs_spawn_kind(WcMobs *m, WcV3d pos, WcMobKind kind, b32 camp) {
  if (m->count >= WC_MAX_MOBS || kind >= WC_MOB_KINDS) return false;
  const WcMobDef *d = &m->kinds[kind];
  m->items[m->count++] = (WcMob){.pos = pos, .kind = kind, .camp = camp, .health = d->health * m->health_scale,
                                 .attack_cd = d->attack_cooldown};
  return true;
}

b32 wc_mobs_spawn_at(WcMobs *m, WcV3d pos) { return wc_mobs_spawn_kind(m, pos, WC_MOB_GLOOM, false); }

b32 wc_mobs_spawn_camp(WcMobs *m, WcV3d pos) { return wc_mobs_spawn_kind(m, pos, WC_MOB_GLOOM, true); }

WcMobKind wc_mobs_pick_kind(WcMobs *m) {
  f32 total = 0;
  for (u32 k = 0; k < WC_MOB_KINDS; k++) total += m->kinds[k].weight;
  f32 r = wc_mob_rand(m) * total;
  for (u32 k = 0; k < WC_MOB_KINDS; k++) {
    if (r < m->kinds[k].weight) return (WcMobKind)k;
    r -= m->kinds[k].weight;
  }
  return WC_MOB_GLOOM;
}

u32 wc_mobs_camp_count(const WcMobs *m) {
  u32 n = 0;
  for (u32 i = 0; i < m->count; i++) n += m->items[i].camp ? 1 : 0;
  return n;
}

// a random ground spot at spawn distance from the player, in a loaded column
hz_internal void wc_mobs_try_spawn(WcMobs *m, const WcWorld *w, WcV3d player) {
  f32 a = wc_mob_rand(m) * PI * 2;
  f32 r = m->def.spawn_min + wc_mob_rand(m) * (m->def.spawn_max - m->def.spawn_min);
  f64 x = player.x + m_cosf(a) * r, z = player.z + m_sinf(a) * r;
  if (!wc_world_is_ready(w, x, z)) return;
  i32 bx = wc_floor_i(x), bz = wc_floor_i(z);
  i32 y = wc_floor_i(player.y) + 12;
  i32 floor_y = wc_floor_i(player.y) - 24;
  if (y >= WC_HEIGHT) y = WC_HEIGHT - 1;
  if (floor_y < 1) floor_y = 1;
  while (y > floor_y && !wc_mob_solid(w, bx, y - 1, bz)) y--;
  if (y <= floor_y) return;
  if (wc_mob_solid(w, bx, y, bz) || wc_mob_solid(w, bx, y + 1, bz) || wc_mob_solid(w, bx, y + 2, bz)) return;
  if (wc_world_block(w, bx, y - 1, bz) == B_WATER || wc_world_block(w, bx, y, bz) == B_WATER) return;
  wc_mobs_spawn_kind(m, (WcV3d){bx + 0.5, y + 0.001, bz + 0.5}, wc_mobs_pick_kind(m), false);
}

// true when the next step ahead is lit, wet or over a drop: the mob will not take it
hz_internal b32 wc_mob_blocked_ahead(const WcMobs *m, const WcWorld *w, const WcMob *mob, v3 dir) {
  f64 ax = mob->pos.x + dir.x * 0.8, az = mob->pos.z + dir.z * 0.8;
  i32 bx = wc_floor_i(ax), bz = wc_floor_i(az), by = wc_floor_i(mob->pos.y + 0.1);
  if (wc_world_block(w, bx, by, bz) == B_WATER) return true;
  if ((wc_world_light(w, bx, by, bz) & 15) >= (u32)m->def.light_fear) return true;
  for (u32 i = 0; i < WC_MAX_LIGHTS; i++) {
    if (m->lights[i].left <= 0) continue;
    f64 lx = ax - m->lights[i].pos.x, lz = az - m->lights[i].pos.z;
    if (lx * lx + lz * lz < (WC_LIGHT_RADIUS + 1.0) * (WC_LIGHT_RADIUS + 1.0)) return true;
  }
  for (i32 d = 1; d <= 3; d++)
    if (wc_mob_solid(w, bx, by - d, bz)) return false;
  return true;
}

typedef struct {
  b32 valid, is_player;
  i32 follower;
  f64 x, y, z;
  f32 dist;
} WcMobTarget;

// the nearest of the player and the tribe's followers inside sight
hz_internal WcMobTarget wc_mob_target(const WcMob *mob, WcV3d player, const WcTribe *tribe, f32 sight) {
  WcMobTarget best = {0};
  f64 dx = player.x - mob->pos.x, dz = player.z - mob->pos.z;
  f32 d = (f32)m_sqrt(dx * dx + dz * dz);
  if (d <= sight) best = (WcMobTarget){true, true, -1, player.x, player.y, player.z, d};
  if (!tribe) return best;
  for (u32 i = 0; i < tribe->count; i++) {
    const WcFollower *f = &tribe->f[i];
    if (f->hp <= 0) continue;
    f64 fx = f->pos.x - mob->pos.x, fz = f->pos.z - mob->pos.z;
    f32 fd = (f32)m_sqrt(fx * fx + fz * fz);
    if (fd <= sight && (!best.valid || fd < best.dist)) best = (WcMobTarget){true, false, (i32)i, f->pos.x, f->pos.y, f->pos.z, fd};
  }
  return best;
}

// walks the route to a goal cell, searching again when it runs out or every 3 s; false when there is no route
hz_internal b32 wc_mob_follow(WcMobs *m, WcMob *mob, const WcWorld *w, i32 gx, i32 gz, f32 dt, v3 *dir) {
  mob->repath_t -= dt;
  if ((mob->path.at >= mob->path.len || mob->repath_t <= 0) && m->paths_left > 0) {
    m->paths_left--;
    i32 sx = wc_floor_i(mob->pos.x), sz = wc_floor_i(mob->pos.z);
    i32 sy = wc_ground_y(w, sx, sz, (i32)mob->pos.y);
    if (sy < 0) sy = (i32)mob->pos.y;
    wc_path_find(w, sx, sy, sz, gx, gz, &mob->path);
    mob->repath_t = 3;
  }
  while (mob->path.at < mob->path.len) {
    f64 dx = mob->path.x[mob->path.at] + 0.5 - mob->pos.x, dz = mob->path.z[mob->path.at] + 0.5 - mob->pos.z;
    f32 d = (f32)m_sqrt(dx * dx + dz * dz);
    if (d < 0.6f) {
      mob->path.at++;
      continue;
    }
    *dir = (v3){(f32)dx / d, 0, (f32)dz / d};
    return true;
  }
  return false;
}

// true when no solid block lies on the straight line between two points
hz_internal b32 wc_mob_los(const WcWorld *w, v3 a, v3 b) {
  v3 d = {b.x - a.x, b.y - a.y, b.z - a.z};
  f32 len = m_sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
  u32 steps = (u32)(len / 0.5f) + 1;
  for (u32 i = 1; i < steps; i++) {
    f32 t = (f32)i / (f32)steps;
    if (wc_mob_solid(w, wc_floor_i(a.x + d.x * t), wc_floor_i(a.y + d.y * t), wc_floor_i(a.z + d.z * t))) return false;
  }
  return true;
}

hz_internal void wc_mob_step(WcMobs *m, WcMob *mob, f32 dt, const WcWorld *w, WcV3d player, f32 *damage, v3 *knock,
                             WcTribe *tribe) {
  const WcMobDef *def = &m->kinds[mob->kind];
  b32 shooter = def->shoot_range > 0;
  WcMobTarget tg = wc_mob_target(mob, player, tribe, def->sight);
  v3 dir = {0, 0, -1}, to_target = {0, 0, -1};
  f32 want = 0;
  if (tg.valid) {
    f64 dx = tg.x - mob->pos.x, dz = tg.z - mob->pos.z;
    if (tg.dist > 1e-4f) to_target = (v3){(f32)dx / tg.dist, 0, (f32)dz / tg.dist};
    dir = to_target;
    f32 stop = shooter ? def->keep_dist : def->reach * 0.78f;
    want = tg.dist > stop ? def->speed * m->speed_scale : 0.0f;
    // a shooter that is crowded backs away
    if (shooter && tg.dist < def->keep_dist * 0.6f) {
      dir = (v3){-to_target.x, 0, -to_target.z};
      want = def->speed * m->speed_scale * 0.7f;
    }
  } else {
    // the camp's guards march on the raid target, or walk back to the totem when they have strayed
    b32 goal = false;
    i32 gx = 0, gz = 0;
    f32 pace = 1;
    if (mob->camp) {
      if (m->raid_active) {
        goal = true;
        gx = wc_floor_i(m->raid_target.x);
        gz = wc_floor_i(m->raid_target.z);
      } else {
        f64 tx = m->totem.x - mob->pos.x, tz = m->totem.z - mob->pos.z;
        if (tx * tx + tz * tz > (f64)m->guard_radius * m->guard_radius) {
          goal = true;
          gx = wc_floor_i(m->totem.x);
          gz = wc_floor_i(m->totem.z);
          pace = 0.6f;
        }
      }
    }
    if (goal && wc_mob_follow(m, mob, w, gx, gz, dt, &dir)) {
      want = def->speed * m->speed_scale * pace;
    } else {
      mob->wander_t -= dt;
      if (mob->wander_t <= 0) {
        f32 a = wc_mob_rand(m) * PI * 2;
        mob->wander_dir = (v3){m_cosf(a), 0, m_sinf(a)};
        mob->wander_t = 2 + wc_mob_rand(m) * 2;
        mob->wander_idle = wc_mob_rand(m) < 0.4f;
      }
      dir = mob->wander_dir;
      want = mob->wander_idle ? 0.0f : def->speed * m->speed_scale * WC_MOB_WANDER_SPEED;
    }
  }
  if (want > 0 && wc_mob_blocked_ahead(m, w, mob, dir)) {
    // the straight way is shut (a drop, water, light): a target in sight is reached round the obstacle by a route
    v3 around = dir;
    if (tg.valid && wc_mob_follow(m, mob, w, wc_floor_i(tg.x), wc_floor_i(tg.z), dt, &around) &&
        !wc_mob_blocked_ahead(m, w, mob, around)) {
      dir = around;
    } else {
      want = 0;
      mob->wander_t = 0;
    }
  }
  // a shooter keeps facing its target, even as it backs away
  mob->yaw = shooter && tg.valid ? m_atan2f(-to_target.x, -to_target.z) : m_atan2f(-dir.x, -dir.z);
  f32 k = 1 - m_expf(-8 * dt);
  mob->vel.x += (dir.x * want - mob->vel.x) * k;
  mob->vel.z += (dir.z * want - mob->vel.z) * k;
  mob->vel.y -= WC_MOB_GRAVITY * dt;
  b32 blocked = wc_mob_move_axis(w, &mob->pos, 0, mob->vel.x * dt, def->scale);
  blocked |= wc_mob_move_axis(w, &mob->pos, 2, mob->vel.z * dt, def->scale);
  if (blocked && mob->on_ground) mob->vel.y = WC_MOB_JUMP_V;
  b32 hit_y = wc_mob_move_axis(w, &mob->pos, 1, mob->vel.y * dt, def->scale);
  mob->on_ground = hit_y && mob->vel.y < 0;
  if (hit_y) mob->vel.y = 0;
  mob->walk += m_sqrtf(mob->vel.x * mob->vel.x + mob->vel.z * mob->vel.z) * dt;
  mob->hurt_t = m_maxf(0, mob->hurt_t - dt);
  mob->attack_cd -= dt;
  f64 dy = tg.y - mob->pos.y;
  b32 in_reach = tg.valid && dy > -1.7 * def->scale && dy < 1.7 * def->scale &&
                 tg.dist < (shooter ? def->shoot_range : def->reach);
  if (shooter) {
    v3 from = {(f32)mob->pos.x, (f32)mob->pos.y + 1.3f * def->scale, (f32)mob->pos.z};
    v3 to = {(f32)tg.x, (f32)tg.y + (tg.is_player ? 1.0f : 0.6f), (f32)tg.z};
    in_reach = tg.valid && tg.dist < def->shoot_range && dy > -6 && dy < 6 && wc_mob_los(w, from, to);
  }
  // a swing starts in reach, lands after the windup if the target is still there
  if (mob->windup_t > 0) {
    mob->windup_t -= dt;
    if (mob->windup_t <= 0 && in_reach && shooter) {
      // the spit flies at the target's chest from the mob's head
      v3 from = {(f32)mob->pos.x, (f32)mob->pos.y + 1.3f * def->scale, (f32)mob->pos.z};
      v3 d = {(f32)tg.x - from.x, (f32)tg.y + (tg.is_player ? 1.0f : 0.6f) - from.y, (f32)tg.z - from.z};
      f32 len = m_sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
      if (len > 1e-3f && m->spit_count < WC_MAX_SPITS) {
        f32 inv = def->proj_speed / len;
        m->spits[m->spit_count++] = (WcSpit){.pos = {from.x, from.y, from.z}, .vel = {d.x * inv, d.y * inv, d.z * inv},
                                             .damage = def->damage * m->damage_scale, .life = 2.0f};
      }
    } else if (mob->windup_t <= 0 && in_reach) {
      if (tg.is_player) {
        *damage += def->damage * m->damage_scale;
        knock->x += to_target.x * 6;
        knock->z += to_target.z * 6;
      } else if (tribe && tg.follower >= 0) {
        tribe->f[tg.follower].hp -= def->damage * m->damage_scale;
      }
    }
  } else if (in_reach && mob->attack_cd <= 0) {
    mob->attack_cd = def->attack_cooldown;
    mob->windup_t = def->windup;
  }
}

// spits fly straight, vanish in a block, and hurt the player or a follower they touch
hz_internal void wc_spits_update(WcMobs *m, f32 dt, const WcWorld *w, WcV3d player, f32 *damage, v3 *knock,
                                 WcTribe *tribe) {
  u32 kept = 0;
  for (u32 i = 0; i < m->spit_count; i++) {
    WcSpit s = m->spits[i];
    s.life -= dt;
    s.pos.x += s.vel.x * dt;
    s.pos.y += s.vel.y * dt;
    s.pos.z += s.vel.z * dt;
    if (s.life <= 0 || wc_mob_solid(w, wc_floor_i(s.pos.x), wc_floor_i(s.pos.y), wc_floor_i(s.pos.z))) continue;
    f64 px = s.pos.x - player.x, py = s.pos.y - (player.y + 0.9), pz = s.pos.z - player.z;
    if (px * px + py * py + pz * pz < 0.6 * 0.6) {
      *damage += s.damage;
      f32 len = m_sqrtf(s.vel.x * s.vel.x + s.vel.z * s.vel.z);
      if (len > 1e-3f) {
        knock->x += s.vel.x / len * 3;
        knock->z += s.vel.z / len * 3;
      }
      continue;
    }
    b32 hit = false;
    for (u32 k = 0; tribe && k < tribe->count && !hit; k++) {
      WcFollower *f = &tribe->f[k];
      f64 fx = s.pos.x - f->pos.x, fy = s.pos.y - (f->pos.y + 0.6), fz = s.pos.z - f->pos.z;
      if (fx * fx + fy * fy + fz * fz < 0.5 * 0.5) {
        f->hp -= s.damage;
        hit = true;
      }
    }
    if (!hit) m->spits[kept++] = s;
  }
  m->spit_count = kept;
}

void wc_mobs_update(WcMobs *m, f32 dt, const WcWorld *w, WcV3d player, b32 night, f32 *damage, v3 *knock,
                    WcTribe *tribe) {
  m->spawn_t -= dt;
  m->paths_left = 2;
  if (night && !m->spawn_off && m->spawn_t <= 0 && m->count - wc_mobs_camp_count(m) < m->natural_cap) {
    m->spawn_t = m->def.spawn_period;
    wc_mobs_try_spawn(m, w, player);
  }
  u32 kept = 0;
  for (u32 i = 0; i < m->count; i++) {
    WcMob mob = m->items[i];
    f64 dx = mob.pos.x - player.x, dz = mob.pos.z - player.z;
    if (!mob.camp && dx * dx + dz * dz > WC_MOB_DESPAWN_DIST * WC_MOB_DESPAWN_DIST) continue;
    if (!night && !mob.camp) {
      mob.health -= m->def.burn_per_sec * dt;
      mob.hurt_t = 0.1f;
    }
    // a pillar of light scorches whatever stands in it
    for (u32 z = 0; z < WC_MAX_LIGHTS; z++) {
      if (m->lights[z].left <= 0) continue;
      f64 lx = mob.pos.x - m->lights[z].pos.x, lz = mob.pos.z - m->lights[z].pos.z;
      if (lx * lx + lz * lz < (f64)WC_LIGHT_RADIUS * WC_LIGHT_RADIUS) {
        mob.health -= 3.0f * dt;
        mob.hurt_t = 0.1f;
      }
    }
    if (mob.health <= 0) continue;
    if (wc_world_is_ready(w, mob.pos.x, mob.pos.z)) wc_mob_step(m, &mob, dt, w, player, damage, knock, tribe);
    m->items[kept++] = mob;
  }
  m->count = kept;
  wc_spits_update(m, dt, w, player, damage, knock, tribe);
}

i32 wc_mobs_raycast(const WcMobs *m, WcV3d o, v3 d, f32 max_dist, f32 *dist_out) {
  i32 best = -1;
  f64 best_t = max_dist;
  f64 dir[3] = {d.x, d.y, d.z};
  for (u32 i = 0; i < m->count; i++) {
    const WcMob *mob = &m->items[i];
    f64 sc = m->kinds[mob->kind].scale;
    f64 lo[3] = {mob->pos.x - WC_MOB_HALF * sc - o.x, mob->pos.y - o.y, mob->pos.z - WC_MOB_HALF * sc - o.z};
    f64 hi[3] = {lo[0] + 2 * WC_MOB_HALF * sc, lo[1] + WC_MOB_HEIGHT * sc, lo[2] + 2 * WC_MOB_HALF * sc};
    f64 t0 = 0, t1 = best_t;
    b32 ok = true;
    for (u32 a = 0; a < 3 && ok; a++) {
      if (m_abs(dir[a]) < 1e-9) {
        ok = lo[a] <= 0 && hi[a] >= 0;
        continue;
      }
      f64 inv = 1.0 / dir[a];
      f64 ta = lo[a] * inv, tb = hi[a] * inv;
      if (ta > tb) {
        f64 s = ta;
        ta = tb;
        tb = s;
      }
      t0 = m_max(t0, ta);
      t1 = m_min(t1, tb);
      ok = t0 <= t1;
    }
    if (!ok) continue;
    best = (i32)i;
    best_t = t0;
  }
  if (best >= 0 && dist_out) *dist_out = (f32)best_t;
  return best;
}

b32 wc_mobs_hit(WcMobs *m, u32 i, f32 damage, v3 knock) {
  WcMob *mob = &m->items[i];
  mob->health -= damage;
  mob->hurt_t = 0.3f;
  mob->vel.x += knock.x;
  mob->vel.z += knock.z;
  mob->vel.y = 5;
  if (mob->health > 0) return false;
  m->items[i] = m->items[--m->count];
  return true;
}

// ---- player survival rules ----

void wc_drops_add(WcDrops *d, WcV3d pos, const WcInventory *inv) {
  b32 any = false;
  for (u32 i = 0; i < WC_INV_SLOTS; i++) any |= inv->slots[i].item != 0 && inv->slots[i].count > 0;
  if (!any) return;
  u32 pick = 0;
  for (u32 i = 0; i < WC_MAX_DROPS; i++) {
    if (!d->items[i].active) {
      pick = i;
      break;
    }
    if (d->items[i].life < d->items[pick].life) pick = i;
  }
  WcDrop *drop = &d->items[pick];
  drop->active = true;
  drop->pos = pos;
  drop->life = WC_DROP_LIFE;
  mem_cpy(drop->slots, inv->slots, sizeof(drop->slots));
}

// near the player the drop empties into the bag; what does not fit stays; old drops expire
hz_internal void wc_drops_update(WcGame *g, f32 dt) {
  for (u32 i = 0; i < WC_MAX_DROPS; i++) {
    WcDrop *d = &g->drops.items[i];
    if (!d->active) continue;
    d->life -= dt;
    if (d->life <= 0) {
      d->active = false;
      continue;
    }
    f64 dx = d->pos.x - g->player.pos.x, dz = d->pos.z - g->player.pos.z, dy = d->pos.y - g->player.pos.y;
    if (dx * dx + dz * dz > WC_DROP_PICKUP * WC_DROP_PICKUP || dy < -2 || dy > 2) continue;
    b32 left = false;
    for (u32 s = 0; s < WC_INV_SLOTS; s++) {
      WcSlot *slot = &d->slots[s];
      if (slot->item == 0 || slot->count == 0) continue;
      u32 rest = wc_inv_add(&g->inv, slot->item, slot->count);
      if (rest == 0) *slot = (WcSlot){0};
      else {
        slot->count = (u16)rest;
        left = true;
      }
    }
    if (!left) {
      d->active = false;
      wc_game_toast(g, "Picked up your items");
    }
  }
}

void wc_game_die(WcGame *g) {
  WcPlayer *p = &g->player;
  v3 sp = wc_find_spawn(&g->world.terrain);
  p->vel = (v3){0, 0, 0};
  b32 dropped = false;
  if (g->survival) {
    wc_drops_add(&g->drops, p->pos, &g->inv);
    dropped = wc_inv_room(&g->inv, 1) != WC_INV_SLOTS * WC_STACK_MAX;
    wc_inv_clear(&g->inv);
  }
  p->pos = (WcV3d){sp.x, sp.y + 0.01, sp.z};
  g->health = WC_PLAYER_MAX_HEALTH;
  g->hurt_flash = 0;
  wc_mobs_clear(&g->mobs);
  wc_game_toast(g, dropped ? "You died. Your items are where you fell" : "You died. Back at the spawn point");
}

void wc_survival_update(WcGame *g, f32 dt) {
  g->hurt_flash = m_maxf(0, g->hurt_flash - dt * 2);
  if (!g->started || g->mode != WC_MODE_PLAYING) return;
  WcPlayer *p = &g->player;
  b32 night = g->day_time > 0.53f && g->day_time < 0.97f;
  f32 damage = 0;
  v3 knock = {0, 0, 0};
  // on the island the enemy comes from its camp; a few wanderers return once the camp has fallen
  for (u32 i = 0; i < WC_MAX_LIGHTS; i++) g->mobs.lights[i] = g->tribe.lights[i];
  g->mobs.natural_cap = g->island ? (g->tribe.victory ? 2 : 0) : g->mobs.max_count;
  wc_mobs_update(&g->mobs, dt, &g->world, p->pos, night, &damage, &knock, g->island ? &g->tribe : NULL);
  // the island has an edge: past 1.2 radii the sea turns the player back
  if (g->island) {
    f64 d = m_sqrt(p->pos.x * p->pos.x + p->pos.z * p->pos.z), lim = WC_ARENA_RADIUS * 1.2;
    if (d > lim) {
      p->pos.x *= lim / d;
      p->pos.z *= lim / d;
      p->vel.x = 0;
      p->vel.z = 0;
      wc_game_toast(g, "The sea is endless. Turn back");
    }
  }
  wc_drops_update(g, dt);
  g->regen_t += dt;
  if (damage > 0) {
    g->health -= damage;
    g->hurt_flash = 1;
    g->regen_t = 0;
    p->vel.x += knock.x;
    p->vel.z += knock.z;
    p->vel.y = m_maxf(p->vel.y, 4);
    wc_audio_break(&g->audio, B_BLACK_WOOL);
  } else if (g->regen_t > WC_REGEN_DELAY && g->health < WC_PLAYER_MAX_HEALTH) {
    g->health = m_minf(WC_PLAYER_MAX_HEALTH, g->health + WC_REGEN_PER_SEC * dt);
  }
  if (g->health <= 0) wc_game_die(g);
}

// left click on a mob in reach; returns true when the click was spent on one
b32 wc_player_attack(WcGame *g, WcV3d eye, v3 fwd) {
  f32 md = 0;
  i32 mi = wc_mobs_raycast(&g->mobs, eye, fwd, WC_ATTACK_REACH, &md);
  if (mi < 0 || (g->target.hit && g->target.dist < md)) return false;
  wc_entities_trigger_swing(&g->ents);
  if (g->attack_cd > 0) return true;
  g->attack_cd = WC_ATTACK_COOLDOWN;
  WcMob mob = g->mobs.items[mi];
  v3 knock = {fwd.x * 5, 0, fwd.z * 5};
  wc_audio_break(&g->audio, B_BLACK_WOOL);
  if (wc_mobs_hit(&g->mobs, (u32)mi, WC_ATTACK_DAMAGE, knock))
    wc_entities_spawn_break(&g->ents, B_BLACK_WOOL, wc_floor_i(mob.pos.x), wc_floor_i(mob.pos.y + 1), wc_floor_i(mob.pos.z));
  return true;
}

// difficulty multipliers and the loaded definition, applied once per frame
void wc_mobs_tune(WcGame *g) {
  WcMobs *m = &g->mobs;
  u32 d = (u32)g->settings.difficulty < 3 ? (u32)g->settings.difficulty : 1;
  m->damage_scale = WC_DIFF_DAMAGE[d];
  m->health_scale = WC_DIFF_HEALTH[d];
  m->speed_scale = WC_DIFF_SPEED[d];
  u32 cap = (u32)(m->def.max_count * WC_DIFF_COUNT[d] + 0.5f);
  m->max_count = cap < 1 ? 1 : cap > WC_MAX_MOBS ? WC_MAX_MOBS : cap;
  if (g->mob_def_loaded || !asset_is_ready(g->assets, g->mob_asset)) return;
  g->mob_def_loaded = true;
  WcMobAsset *asset = asset_get(g->assets, g->mob_asset, WcMobAsset);
  if (!asset) return;
  Array(WcMobDef) defs = blob_array_get(WcMobDef, &asset->defs);
  for (u32 k = 0; k < WC_MOB_KINDS && k < defs.len; k++) m->kinds[k] = defs.items[k];
  if (defs.len > 0) m->def = defs.items[0];
}
