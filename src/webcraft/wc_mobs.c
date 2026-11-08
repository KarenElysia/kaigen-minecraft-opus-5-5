#include "webcraft/wc_game.h"

// night enemies (the Gloom): spawn in the dark, chase the player, burn at dawn; plus the player's health rules

#define WC_MOB_HALF 0.32
#define WC_MOB_SPEED 2.6f
#define WC_MOB_GRAVITY 30.0f
#define WC_MOB_JUMP_V 8.5f
#define WC_MOB_REACH 1.15
#define WC_MOB_ATTACK_COOLDOWN 1.0f
#define WC_MOB_SPAWN_MIN 18.0f
#define WC_MOB_SPAWN_MAX 28.0f
#define WC_MOB_SPAWN_PERIOD 2.5f
#define WC_MOB_DESPAWN_DIST 48.0
#define WC_MOB_BURN_PER_SEC 3.0f
#define WC_MOB_EPS 1e-4
#define WC_REGEN_DELAY 6.0f
#define WC_REGEN_PER_SEC 0.5f

void wc_mobs_init(WcMobs *m, Allocator *alloc, u64 seed) {
  memzero_struct(m);
  m->items = ALLOC_ARRAY(alloc, WcMob, WC_MAX_MOBS);
  m->rng = random_create(seed);
  m->spawn_t = WC_MOB_SPAWN_PERIOD;
}

void wc_mobs_clear(WcMobs *m) { m->count = 0; }

hz_internal b32 wc_mob_solid(const WcWorld *w, i32 x, i32 y, i32 z) {
  if (y < 0) return true;
  if (y >= WC_HEIGHT) return false;
  return wc_solid[wc_world_block(w, x, y, z)] == 1;
}

hz_internal b32 wc_mob_collides(const WcWorld *w, f64 px, f64 py, f64 pz) {
  i32 x0 = wc_floor_i(px - WC_MOB_HALF + WC_MOB_EPS), x1 = wc_floor_i(px + WC_MOB_HALF - WC_MOB_EPS);
  i32 y0 = wc_floor_i(py + WC_MOB_EPS), y1 = wc_floor_i(py + WC_MOB_HEIGHT - WC_MOB_EPS);
  i32 z0 = wc_floor_i(pz - WC_MOB_HALF + WC_MOB_EPS), z1 = wc_floor_i(pz + WC_MOB_HALF - WC_MOB_EPS);
  for (i32 y = y0; y <= y1; y++)
    for (i32 z = z0; z <= z1; z++)
      for (i32 x = x0; x <= x1; x++)
        if (wc_mob_solid(w, x, y, z)) return true;
  return false;
}

// moves along one axis in short steps and settles against the first obstacle; true if blocked
hz_internal b32 wc_mob_move_axis(const WcWorld *w, WcV3d *p, u32 axis, f64 amount) {
  u32 steps = (u32)(m_abs(amount) / 0.25) + 1;
  f64 d = amount / steps;
  f64 *c = axis == 0 ? &p->x : axis == 1 ? &p->y : &p->z;
  for (u32 i = 0; i < steps; i++) {
    *c += d;
    if (!wc_mob_collides(w, p->x, p->y, p->z)) continue;
    *c -= d;
    for (u32 k = 0; k < 4; k++) {
      d *= 0.5;
      *c += d;
      if (wc_mob_collides(w, p->x, p->y, p->z)) *c -= d;
    }
    return true;
  }
  return false;
}

hz_internal f32 wc_mob_rand(WcMobs *m) { return random_f32(&m->rng); }

b32 wc_mobs_spawn_at(WcMobs *m, WcV3d pos) {
  if (m->count >= WC_MAX_MOBS) return false;
  m->items[m->count++] = (WcMob){.pos = pos, .health = WC_MOB_HEALTH, .attack_cd = WC_MOB_ATTACK_COOLDOWN};
  return true;
}

// a random ground spot at spawn distance from the player, in a loaded column
hz_internal void wc_mobs_try_spawn(WcMobs *m, const WcWorld *w, WcV3d player) {
  f32 a = wc_mob_rand(m) * PI * 2;
  f32 r = WC_MOB_SPAWN_MIN + wc_mob_rand(m) * (WC_MOB_SPAWN_MAX - WC_MOB_SPAWN_MIN);
  f64 x = player.x + m_cosf(a) * r, z = player.z + m_sinf(a) * r;
  if (!wc_world_is_ready(w, x, z)) return;
  i32 bx = wc_floor_i(x), bz = wc_floor_i(z);
  i32 y = wc_floor_i(player.y) + 12;
  i32 floor_y = wc_floor_i(player.y) - 24;
  if (y >= WC_HEIGHT) y = WC_HEIGHT - 1;
  if (floor_y < 1) floor_y = 1;
  while (y > floor_y && !wc_mob_solid(w, bx, y - 1, bz)) y--;
  if (y <= floor_y) return;
  if (wc_mob_solid(w, bx, y, bz) || wc_mob_solid(w, bx, y + 1, bz)) return;
  if (wc_world_block(w, bx, y - 1, bz) == B_WATER || wc_world_block(w, bx, y, bz) == B_WATER) return;
  wc_mobs_spawn_at(m, (WcV3d){bx + 0.5, y + 0.001, bz + 0.5});
}

hz_internal void wc_mob_step(WcMob *m, f32 dt, const WcWorld *w, WcV3d player, f32 *damage, v3 *knock) {
  f64 dx = player.x - m->pos.x, dz = player.z - m->pos.z;
  f32 dist = (f32)m_sqrt(dx * dx + dz * dz);
  v3 dir = dist > 1e-4f ? (v3){(f32)dx / dist, 0, (f32)dz / dist} : (v3){0, 0, -1};
  m->yaw = m_atan2f(-dir.x, -dir.z);
  f32 want = dist > 0.9f ? WC_MOB_SPEED : 0.0f;
  f32 k = 1 - m_expf(-8 * dt);
  m->vel.x += (dir.x * want - m->vel.x) * k;
  m->vel.z += (dir.z * want - m->vel.z) * k;
  m->vel.y -= WC_MOB_GRAVITY * dt;
  b32 blocked = wc_mob_move_axis(w, &m->pos, 0, m->vel.x * dt);
  blocked |= wc_mob_move_axis(w, &m->pos, 2, m->vel.z * dt);
  if (blocked && m->on_ground) m->vel.y = WC_MOB_JUMP_V;
  b32 hit_y = wc_mob_move_axis(w, &m->pos, 1, m->vel.y * dt);
  m->on_ground = hit_y && m->vel.y < 0;
  if (hit_y) m->vel.y = 0;
  m->walk += m_sqrtf(m->vel.x * m->vel.x + m->vel.z * m->vel.z) * dt;
  m->hurt_t = m_maxf(0, m->hurt_t - dt);
  m->attack_cd -= dt;
  f64 dy = player.y - m->pos.y;
  if (dist < WC_MOB_REACH && dy > -1.7 && dy < 1.7 && m->attack_cd <= 0) {
    m->attack_cd = WC_MOB_ATTACK_COOLDOWN;
    *damage += WC_MOB_DAMAGE;
    knock->x += dir.x * 6;
    knock->z += dir.z * 6;
  }
}

void wc_mobs_update(WcMobs *m, f32 dt, const WcWorld *w, WcV3d player, b32 night, f32 *damage, v3 *knock) {
  m->spawn_t -= dt;
  if (night && m->spawn_t <= 0) {
    m->spawn_t = WC_MOB_SPAWN_PERIOD;
    wc_mobs_try_spawn(m, w, player);
  }
  u32 kept = 0;
  for (u32 i = 0; i < m->count; i++) {
    WcMob mob = m->items[i];
    f64 dx = mob.pos.x - player.x, dz = mob.pos.z - player.z;
    if (dx * dx + dz * dz > WC_MOB_DESPAWN_DIST * WC_MOB_DESPAWN_DIST) continue;
    if (!night) {
      mob.health -= WC_MOB_BURN_PER_SEC * dt;
      mob.hurt_t = 0.1f;
    }
    if (mob.health <= 0) continue;
    if (wc_world_is_ready(w, mob.pos.x, mob.pos.z)) wc_mob_step(&mob, dt, w, player, damage, knock);
    m->items[kept++] = mob;
  }
  m->count = kept;
}

i32 wc_mobs_raycast(const WcMobs *m, WcV3d o, v3 d, f32 max_dist, f32 *dist_out) {
  i32 best = -1;
  f64 best_t = max_dist;
  f64 dir[3] = {d.x, d.y, d.z};
  for (u32 i = 0; i < m->count; i++) {
    const WcMob *mob = &m->items[i];
    f64 lo[3] = {mob->pos.x - WC_MOB_HALF - o.x, mob->pos.y - o.y, mob->pos.z - WC_MOB_HALF - o.z};
    f64 hi[3] = {lo[0] + 2 * WC_MOB_HALF, lo[1] + WC_MOB_HEIGHT, lo[2] + 2 * WC_MOB_HALF};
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

void wc_game_die(WcGame *g) {
  WcPlayer *p = &g->player;
  v3 sp = wc_find_spawn(&g->world.terrain);
  p->pos = (WcV3d){sp.x, sp.y + 0.01, sp.z};
  p->vel = (v3){0, 0, 0};
  g->health = WC_PLAYER_MAX_HEALTH;
  g->hurt_flash = 0;
  wc_mobs_clear(&g->mobs);
  wc_game_toast(g, "You died. Back at the spawn point");
}

void wc_survival_update(WcGame *g, f32 dt) {
  g->hurt_flash = m_maxf(0, g->hurt_flash - dt * 2);
  if (!g->started || g->mode != WC_MODE_PLAYING) return;
  WcPlayer *p = &g->player;
  b32 night = g->day_time > 0.53f && g->day_time < 0.97f;
  f32 damage = 0;
  v3 knock = {0, 0, 0};
  wc_mobs_update(&g->mobs, dt, &g->world, p->pos, night, &damage, &knock);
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
