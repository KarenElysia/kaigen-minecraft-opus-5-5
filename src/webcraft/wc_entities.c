#include "webcraft/wc_game.h"

// dynamic geometry drawn into the g-buffer: particles, fireflies, the held block

#define WC_EFACES 6
#define WC_ECORNERS 4
#define WC_XYZ 3
#define WC_UV 2
#define WC_XYUV 4
#define WC_SPRITE_SIDES 2

hz_internal const u8 WC_ENT_CORNERS[WC_EFACES][WC_ECORNERS][WC_XYZ] = {
    {{1, 0, 1}, {1, 0, 0}, {1, 1, 0}, {1, 1, 1}}, {{0, 0, 0}, {0, 0, 1}, {0, 1, 1}, {0, 1, 0}},
    {{0, 1, 1}, {1, 1, 1}, {1, 1, 0}, {0, 1, 0}}, {{1, 0, 1}, {0, 0, 1}, {0, 0, 0}, {1, 0, 0}},
    {{0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}}, {{1, 0, 0}, {0, 0, 0}, {0, 1, 0}, {1, 1, 0}},
};
hz_internal const u8 WC_ENT_UV[WC_ECORNERS][WC_UV] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
// sprite quad corners (x, y, u, v), drawn front and back
hz_internal const u8 WC_SPRITE_QUAD[WC_ECORNERS][WC_XYUV] = {{0, 0, 0, 1}, {1, 0, 1, 1}, {1, 1, 1, 0}, {0, 1, 0, 0}};
hz_internal const u8 WC_SPRITE_ORDER[WC_SPRITE_SIDES][WC_ECORNERS] = {{0, 1, 2, 3}, {1, 0, 3, 2}};

hz_internal v3 wc_entity_tint(u8 id) {
  switch (wc_tint[id]) {
  case WC_TINT_GRASS: return (v3){0.52f, 0.74f, 0.36f};
  case WC_TINT_FOLIAGE: return (v3){0.4f, 0.64f, 0.24f};
  case WC_TINT_WATER: return (v3){0.25f, 0.45f, 0.9f};
  case WC_TINT_BIRCH: return (v3){0.5f, 0.66f, 0.34f};
  case WC_TINT_SPRUCE: return (v3){0.36f, 0.56f, 0.38f};
  default: return (v3){1, 1, 1};
  }
}

void wc_entities_init(WcEntities *e, Allocator *alloc, u64 seed) {
  memzero_struct(e);
  e->particles = ALLOC_ARRAY(alloc, WcParticle, WC_MAX_PARTICLES);
  e->fireflies = ALLOC_ARRAY(alloc, WcFirefly, WC_MAX_FIREFLIES);
  e->verts = ALLOC_ARRAY(alloc, f32, WC_ENTITY_MAX_VERTS * WC_ENTITY_STRIDE);
  e->swing_t = 1;
  e->crack_stage = -1;
  e->equip = 1;
  e->last_item = -1;
  e->rng = random_create(seed);
}

void wc_entities_trigger_swing(WcEntities *e) { e->swing_t = 0; }

hz_internal f32 wc_rand(WcEntities *e) { return random_f32(&e->rng); }

void wc_entities_spawn_break(WcEntities *e, u8 id, i32 x, i32 y, i32 z) {
  if (id == B_AIR || wc_shape[id] == WC_SHAPE_AIR) return;
  u32 layer = wc_face_tex[id][4];
  v3 tint = wc_entity_tint(id);
  u32 cut = wc_layer[id] == WC_LAYER_CUTOUT ? 1 : 0;
  u32 n = (wc_shape[id] == WC_SHAPE_CROSS || wc_shape[id] == WC_SHAPE_TORCH) ? 10 : 26;
  for (u32 i = 0; i < n; i++) {
    // keep the newest particles when the pool is full
    if (e->particle_count == WC_MAX_PARTICLES) {
      mem_move(e->particles, e->particles + 1, sizeof(WcParticle) * (WC_MAX_PARTICLES - 1));
      e->particle_count--;
    }
    f64 px = x + 0.15 + wc_rand(e) * 0.7, py = y + 0.15 + wc_rand(e) * 0.7, pz = z + 0.15 + wc_rand(e) * 0.7;
    f32 life = 0.6f + wc_rand(e) * 0.7f;
    WcParticle *q = &e->particles[e->particle_count++];
    q->p = (WcV3d){px, py, pz};
    q->v = (v3){(f32)(px - x - 0.5) * 4 + (wc_rand(e) - 0.5f), 1.5f + wc_rand(e) * 2.5f,
                (f32)(pz - z - 0.5) * 4 + (wc_rand(e) - 0.5f)};
    q->life = life;
    q->max_life = life;
    q->layer = layer;
    q->u = m_floorf(wc_rand(e) * 12);
    q->vv = m_floorf(wc_rand(e) * 12);
    q->size = 0.07f + wc_rand(e) * 0.06f;
    q->tint = tint;
    q->cut = cut;
  }
}

force_inline b32 wc_solid_block(const WcWorld *w, f64 x, f64 y, f64 z) {
  return wc_solid[wc_world_block(w, wc_floor_i(x), wc_floor_i(y), wc_floor_i(z))] != 0;
}

void wc_entities_update_fireflies(WcEntities *e, f32 dt, const WcWorld *w, WcV3d cam, b32 active) {
  e->time += dt;
  u32 want = active ? WC_MAX_FIREFLIES : 0;
  // spawn near the ground around the camera
  for (u32 tries = 0; e->firefly_count < want && tries < 4; tries++) {
    f32 a = wc_rand(e) * PI * 2;
    f32 r = 3 + wc_rand(e) * 13;
    f64 x = cam.x + m_cosf(a) * r, z = cam.z + m_sinf(a) * r;
    i32 bx = wc_floor_i(x), bz = wc_floor_i(z);
    i32 y = wc_floor_i(cam.y) + 6;
    while (y > cam.y - 12 && !wc_solid[wc_world_block(w, bx, y, bz)]) y--;
    if (!wc_solid[wc_world_block(w, bx, y, bz)]) continue;
    if (wc_world_block(w, bx, y + 1, bz) == B_WATER) continue;
    WcFirefly *f = &e->fireflies[e->firefly_count++];
    *f = (WcFirefly){.p = {x, y + 1.2 + wc_rand(e) * 2, z}, .phase = wc_rand(e) * 10};
  }
  for (i32 i = (i32)e->firefly_count - 1; i >= 0; i--) {
    WcFirefly *f = &e->fireflies[i];
    f->life = m_minf(1, f->life + dt * (active ? 0.5f : -0.5f));
    f64 dx = f->p.x - cam.x, dz = f->p.z - cam.z;
    if ((!active && f->life <= 0) || dx * dx + dz * dz > 20 * 20) {
      e->fireflies[i] = e->fireflies[--e->firefly_count];
      continue;
    }
    // gentle wandering
    f32 t = e->time + f->phase;
    f->v.x += (m_sinf(t * 0.9f) * 0.6f - f->v.x) * dt;
    f->v.y += (m_sinf(t * 1.3f + 1.7f) * 0.25f - f->v.y) * dt;
    f->v.z += (m_cosf(t * 0.7f + 0.5f) * 0.6f - f->v.z) * dt;
    f->p.x += f->v.x * dt;
    f->p.y += f->v.y * dt;
    f->p.z += f->v.z * dt;
    if (wc_solid_block(w, f->p.x, f->p.y, f->p.z)) f->p.y += 1;
  }
}

void wc_entities_update(WcEntities *e, f32 dt, const WcWorld *w) {
  if (e->swing_t < 1) e->swing_t = m_minf(1, e->swing_t + dt / 0.28f);
  e->swing = e->swing_t < 1 ? m_sinf(e->swing_t * PI) : 0;
  e->equip = m_minf(1, e->equip + dt / 0.18f);
  u32 kept = 0;
  for (u32 i = 0; i < e->particle_count; i++) {
    WcParticle q = e->particles[i];
    q.life -= dt;
    if (q.life <= 0) continue;
    q.v.y -= 16 * dt;
    f32 drag = m_expf(-1.5f * dt);
    q.v.x *= drag;
    q.v.z *= drag;
    f64 nx = q.p.x + q.v.x * dt, ny = q.p.y + q.v.y * dt, nz = q.p.z + q.v.z * dt;
    if (wc_solid_block(w, nx, ny - q.size, nz)) {
      q.v.y = 0;
      q.v.x *= 0.6f;
      q.v.z *= 0.6f;
      q.p.y = m_floor(ny - q.size) + 1 + q.size;
    } else {
      q.p.y = ny;
    }
    if (!wc_solid_block(w, nx, q.p.y, q.p.z)) q.p.x = nx;
    if (!wc_solid_block(w, q.p.x, q.p.y, nz)) q.p.z = nz;
    e->particles[kept++] = q;
  }
  e->particle_count = kept;
}

force_inline void wc_evtx(WcEntities *e, v3 p, f32 u, f32 v, u32 layer, u32 face, f32 sky, f32 blk, u32 flags, v3 t) {
  if (e->vert_count >= WC_ENTITY_MAX_VERTS) return;
  f32 *d = e->verts + e->vert_count * WC_ENTITY_STRIDE;
  d[0] = p.x;
  d[1] = p.y;
  d[2] = p.z;
  d[3] = u;
  d[4] = v;
  d[5] = (f32)layer;
  d[6] = (f32)face;
  d[7] = sky;
  d[8] = blk;
  d[9] = (f32)flags;
  d[10] = t.x;
  d[11] = t.y;
  d[12] = t.z;
  e->vert_count++;
}

hz_internal void wc_light_at(const WcWorld *w, WcV3d p, f32 *sky, f32 *blk) {
  u8 l = wc_world_light(w, wc_floor_i(p.x), wc_floor_i(p.y), wc_floor_i(p.z));
  *sky = (f32)(l >> 4) / 15.0f;
  *blk = (f32)(l & 15) / 15.0f;
}

// one yawed box of a mob: local offset c from the feet, size sz, drawn with a block's face textures
hz_internal void wc_ebox(WcEntities *e, v3 base, f32 yaw, v3 c, v3 sz, u8 block, f32 sky, f32 blk, v3 tint) {
  f32 cs = m_cosf(yaw), sn = m_sinf(yaw);
  for (u32 f = 0; f < WC_EFACES; f++) {
    u32 layer = wc_face_tex[block][f];
    for (u32 k = 0; k < WC_ECORNERS; k++) {
      const u8 *q = WC_ENT_CORNERS[f][k];
      f32 lx = c.x + (q[0] - 0.5f) * sz.x, ly = c.y + (q[1] - 0.5f) * sz.y, lz = c.z + (q[2] - 0.5f) * sz.z;
      v3 p = {base.x + lx * cs + lz * sn, base.y + ly, base.z - lx * sn + lz * cs};
      wc_evtx(e, p, WC_ENT_UV[k][0], WC_ENT_UV[k][1], layer, f, sky, blk, 0, tint);
    }
  }
}

// the crack overlay: a box a hair larger than the block being mined, only on faces that are open to air
hz_internal void wc_build_crack(WcEntities *e, const WcWorld *w, WcV3d cam) {
  if (e->crack_stage < 0) return;
  i32 bx = e->crack_x, by = e->crack_y, bz = e->crack_z;
  if (wc_shape[wc_world_block(w, bx, by, bz)] != WC_SHAPE_CUBE) return;
  static const i32 N[WC_EFACES][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  const f32 grow = 0.003f;
  u32 layer = T_CRACK0 + (u32)MIN(e->crack_stage, WC_CRACK_STAGES - 1);
  for (u32 f = 0; f < WC_EFACES; f++) {
    i32 nx = bx + N[f][0], ny = by + N[f][1], nz = bz + N[f][2];
    if (wc_occludes[wc_world_block(w, nx, ny, nz)]) continue;
    f32 sky, blk;
    wc_light_at(w, (WcV3d){nx + 0.5, ny + 0.5, nz + 0.5}, &sky, &blk);
    for (u32 k = 0; k < WC_ECORNERS; k++) {
      const u8 *c = WC_ENT_CORNERS[f][k];
      v3 p = {(f32)(bx - cam.x) + (c[0] ? 1 + grow : -grow), (f32)(by - cam.y) + (c[1] ? 1 + grow : -grow),
              (f32)(bz - cam.z) + (c[2] ? 1 + grow : -grow)};
      wc_evtx(e, p, WC_ENT_UV[k][0], WC_ENT_UV[k][1], layer, f, sky, blk, 1, (v3){1, 1, 1});
    }
  }
}

// a follower: a small voxel person in the tribe's blue; a builder swings an arm
hz_internal void wc_build_followers(WcEntities *e, const WcWorld *w, WcV3d cam) {
  const WcTribe *t = e->tribe;
  for (u32 i = 0; i < t->count; i++) {
    const WcFollower *f = &t->f[i];
    f32 sky, blk;
    wc_light_at(w, (WcV3d){f->pos.x, f->pos.y + 0.6, f->pos.z}, &sky, &blk);
    v3 base = {(f32)(f->pos.x - cam.x), (f32)(f->pos.y - cam.y), (f32)(f->pos.z - cam.z)};
    f32 sw = m_sinf(f->walk * 5.0f) * 0.18f;
    v3 white = {1, 1, 1};
    wc_ebox(e, base, f->yaw, (v3){-0.08f, 0.2f, sw}, (v3){0.14f, 0.4f, 0.14f}, B_BLUE_WOOL, sky, blk, white);
    wc_ebox(e, base, f->yaw, (v3){0.08f, 0.2f, -sw}, (v3){0.14f, 0.4f, 0.14f}, B_BLUE_WOOL, sky, blk, white);
    b32 war = f->kind == WC_KIND_WARRIOR;
    wc_ebox(e, base, f->yaw, (v3){0, 0.62f, 0}, (v3){0.32f, 0.44f, 0.2f}, war ? B_BLUE_WOOL : B_WHITE_WOOL, sky, blk, white);
    f32 raise = f->swing > 0 ? -0.9f * m_absf(m_sinf(e->time * 10.0f)) : 0.0f;
    wc_ebox(e, base, f->yaw, (v3){-0.22f, 0.62f, raise * 0.25f}, (v3){0.1f, 0.4f, 0.1f}, B_ORANGE_WOOL, sky, blk, white);
    wc_ebox(e, base, f->yaw, (v3){0.22f, 0.62f, -raise * 0.25f}, (v3){0.1f, 0.4f, 0.1f}, B_ORANGE_WOOL, sky, blk, white);
    wc_ebox(e, base, f->yaw, (v3){0, 1.0f, 0}, (v3){0.3f, 0.3f, 0.3f}, B_ORANGE_WOOL, sky, blk, white);
    wc_ebox(e, base, f->yaw, (v3){0, 1.13f, 0.02f}, (v3){0.32f, 0.1f, 0.32f}, war ? B_IRON_BLOCK : B_BLACK_WOOL, sky, blk, white);
    if (war) wc_ebox(e, base, f->yaw, (v3){0.22f, 0.88f, -raise * 0.25f - 0.12f}, (v3){0.06f, 0.06f, 0.55f}, B_IRON_BLOCK, sky, blk, white);
  }
}

// a lightning bolt: a thin glowing column from the sky to the strike
hz_internal void wc_build_bolt(WcEntities *e, WcV3d cam) {
  const WcTribe *t = e->tribe;
  if (t->bolt_t <= 0) return;
  v3 base = {(f32)(t->bolt_pos.x - cam.x), (f32)(t->bolt_pos.y - cam.y), (f32)(t->bolt_pos.z - cam.z)};
  f32 w = 0.25f + 0.35f * (t->bolt_t / 0.35f);
  wc_ebox(e, base, e->time * 7.0f, (v3){0, 40.0f, 0}, (v3){w, 80.0f, w}, B_GLOWSTONE, 1, 1, (v3){0.85f, 0.92f, 1.0f});
}

// a pillar of light: a pale column from the ground to the sky while the power burns
hz_internal void wc_build_lights(WcEntities *e, WcV3d cam) {
  const WcTribe *t = e->tribe;
  for (u32 i = 0; i < WC_MAX_LIGHTS; i++) {
    const WcLightZone *z = &t->lights[i];
    if (z->left <= 0) continue;
    f32 fade = m_minf(1.0f, z->left / 1.5f);
    v3 base = {(f32)(z->pos.x - cam.x), (f32)(z->pos.y - cam.y), (f32)(z->pos.z - cam.z)};
    wc_ebox(e, base, e->time * 0.8f, (v3){0, 20.0f, 0}, (v3){0.5f * fade, 40.0f, 0.5f * fade}, B_GLOWSTONE, 1, 1,
            (v3){1.0f, 0.95f, 0.7f});
  }
}

// a dropped bag: a spinning, bobbing crate where the player fell
hz_internal void wc_build_drops(WcEntities *e, const WcWorld *w, WcV3d cam) {
  for (u32 i = 0; i < WC_MAX_DROPS; i++) {
    const WcDrop *d = &e->drops->items[i];
    if (!d->active) continue;
    f32 sky, blk;
    wc_light_at(w, (WcV3d){d->pos.x, d->pos.y + 0.5, d->pos.z}, &sky, &blk);
    f32 bob = 0.35f + m_sinf(e->time * 2.0f + (f32)i) * 0.08f;
    v3 base = {(f32)(d->pos.x - cam.x), (f32)(d->pos.y - cam.y), (f32)(d->pos.z - cam.z)};
    wc_ebox(e, base, e->time * 1.2f, (v3){0, bob, 0}, (v3){0.45f, 0.45f, 0.45f}, B_OAK_PLANKS, sky, m_maxf(blk, 0.4f),
            (v3){1.0f, 0.85f, 0.5f});
  }
}

// a box of a mob model: the offsets and sizes grow with the kind's scale
hz_internal void wc_mbox(WcEntities *e, v3 base, f32 yaw, f32 s, v3 c, v3 sz, u8 block, f32 sky, f32 blk, v3 tint) {
  wc_ebox(e, base, yaw, (v3){c.x * s, c.y * s, c.z * s}, (v3){sz.x * s, sz.y * s, sz.z * s}, block, sky, blk, tint);
}

// the enemies: a dark humanoid with glowing eyes (the Gloom), a small violet Spitter with a glowing orb, a large red
// Brute with broad shoulders; limbs swing with the walk distance. Spits are small glowing cubes
hz_internal void wc_build_mobs(WcEntities *e, const WcWorld *w, WcV3d cam) {
  for (u32 i = 0; i < e->mobs->count; i++) {
    const WcMob *m = &e->mobs->items[i];
    f32 s = e->mobs->kinds[m->kind].scale;
    f32 sky, blk;
    wc_light_at(w, (WcV3d){m->pos.x, m->pos.y + 1, m->pos.z}, &sky, &blk);
    v3 base = {(f32)(m->pos.x - cam.x), (f32)(m->pos.y - cam.y), (f32)(m->pos.z - cam.z)};
    b32 hurt = m->hurt_t > 0;
    b32 spitter = m->kind == WC_MOB_SPITTER, brute = m->kind == WC_MOB_BRUTE;
    v3 dark = spitter ? (v3){0.75f, 0.5f, 1.0f} : brute ? (v3){0.95f, 0.55f, 0.5f} : (v3){0.55f, 0.6f, 0.75f};
    v3 skin = spitter ? (v3){0.8f, 0.6f, 1.0f} : brute ? (v3){1.0f, 0.65f, 0.55f} : (v3){0.7f, 0.85f, 0.7f};
    if (hurt) dark = skin = (v3){1.0f, 0.3f, 0.3f};
    f32 sw = m_sinf(m->walk * 4.0f) * 0.25f;
    wc_mbox(e, base, m->yaw, s, (v3){-0.14f, 0.35f + sw * 0.2f, sw}, (v3){0.25f, 0.7f, 0.25f}, B_BLACK_WOOL, sky, blk, dark);
    wc_mbox(e, base, m->yaw, s, (v3){0.14f, 0.35f - sw * 0.2f, -sw}, (v3){0.25f, 0.7f, 0.25f}, B_BLACK_WOOL, sky, blk, dark);
    wc_mbox(e, base, m->yaw, s, (v3){0, 1.05f, 0}, (v3){brute ? 0.8f : 0.6f, 0.7f, 0.32f}, B_BLACK_WOOL, sky, blk, dark);
    f32 arm = brute ? 0.52f : 0.4f;
    wc_mbox(e, base, m->yaw, s, (v3){-arm, 1.28f, -0.32f}, (v3){0.2f, 0.2f, 0.7f}, B_MOSS_BLOCK, sky, blk, skin);
    wc_mbox(e, base, m->yaw, s, (v3){arm, 1.28f, -0.32f}, (v3){0.2f, 0.2f, 0.7f}, B_MOSS_BLOCK, sky, blk, skin);
    wc_mbox(e, base, m->yaw, s, (v3){0, 1.6f, 0}, (v3){0.45f, 0.4f, 0.45f}, B_MOSS_BLOCK, sky, blk, skin);
    v3 eye = spitter ? (v3){0.4f, 1.0f, 0.4f} : (v3){1.0f, 0.15f, 0.1f};
    wc_mbox(e, base, m->yaw, s, (v3){-0.11f, 1.63f, -0.23f}, (v3){0.1f, 0.06f, 0.04f}, B_GLOWSTONE, 0, 0, eye);
    wc_mbox(e, base, m->yaw, s, (v3){0.11f, 1.63f, -0.23f}, (v3){0.1f, 0.06f, 0.04f}, B_GLOWSTONE, 0, 0, eye);
    // the orb a spitter charges grows during the windup
    if (spitter && m->windup_t > 0) {
      f32 r = 0.12f + 0.2f * (1 - m->windup_t / 0.7f);
      wc_mbox(e, base, m->yaw, s, (v3){0, 1.28f, -0.85f}, (v3){r, r, r}, B_GLOWSTONE, 0, 0, eye);
    }
  }
  for (u32 i = 0; i < e->mobs->spit_count; i++) {
    const WcSpit *sp = &e->mobs->spits[i];
    v3 base = {(f32)(sp->pos.x - cam.x), (f32)(sp->pos.y - cam.y), (f32)(sp->pos.z - cam.z)};
    wc_ebox(e, base, e->time * 6.0f, (v3){0, 0, 0}, (v3){0.24f, 0.24f, 0.24f}, B_GLOWSTONE, 0, 0, (v3){0.4f, 1.0f, 0.4f});
  }
}

// a box in the held-item frame, drawn with a block's textures (the hand flag keeps it on the camera)
hz_internal void wc_hand_box(WcEntities *e, m4 rot, v3 c, v3 sz, u8 block, f32 sky, f32 blk) {
  v3 white = {1, 1, 1};
  for (u32 f = 0; f < WC_EFACES; f++) {
    u32 layer = wc_face_tex[block][f];
    for (u32 k = 0; k < WC_ECORNERS; k++) {
      const u8 *q = WC_ENT_CORNERS[f][k];
      v3 p = m4_mulv3(rot, (v3){c.x + (q[0] - 0.5f) * sz.x, c.y + (q[1] - 0.5f) * sz.y, c.z + (q[2] - 0.5f) * sz.z}, 1.0f);
      wc_evtx(e, p, WC_ENT_UV[k][0], WC_ENT_UV[k][1], layer, f, sky, blk, 128, white);
    }
  }
}

WcEntityGeometry wc_entities_build(WcEntities *e, const WcWorld *w, WcV3d cam, f32 yaw, f32 pitch, u8 item, f32 bob,
                                   f32 bob_amount, b32 show_hand) {
  e->vert_count = 0;
  // mobs first: the vertex budget runs out on particles, never on enemies
  if (e->mobs) wc_build_mobs(e, w, cam);
  if (e->drops) wc_build_drops(e, w, cam);
  if (e->tribe) {
    wc_build_followers(e, w, cam);
    wc_build_bolt(e, cam);
    wc_build_lights(e, cam);
  }
  wc_build_crack(e, w, cam);
  // particles: small axis-aligned cubes
  for (u32 i = 0; i < e->particle_count; i++) {
    const WcParticle *q = &e->particles[i];
    f32 sky, blk;
    wc_light_at(w, q->p, &sky, &blk);
    f32 s = q->size * m_minf(1, q->life / (q->max_life * 0.3f));
    v3 b = {(f32)(q->p.x - cam.x) - s / 2, (f32)(q->p.y - cam.y) - s / 2, (f32)(q->p.z - cam.z) - s / 2};
    for (u32 f = 0; f < WC_EFACES; f++) {
      for (u32 k = 0; k < WC_ECORNERS; k++) {
        const u8 *c = WC_ENT_CORNERS[f][k];
        wc_evtx(e, (v3){b.x + c[0] * s, b.y + c[1] * s, b.z + c[2] * s}, (q->u + WC_ENT_UV[k][0] * 3) / 16.0f,
                (q->vv + WC_ENT_UV[k][1] * 3) / 16.0f, q->layer, f, sky, blk, q->cut, q->tint);
      }
    }
  }
  // fireflies: tiny blinking emissive cubes
  u32 firefly_layer = wc_face_tex[B_GLOWSTONE][0];
  for (u32 i = 0; i < e->firefly_count; i++) {
    const WcFirefly *f = &e->fireflies[i];
    f32 blink = m_maxf(0, m_sinf(e->time * 1.7f + f->phase * 3.1f));
    f32 s = 0.07f * m_powf(blink, 0.6f) * f->life;
    if (s < 0.01f) continue;
    v3 b = {(f32)(f->p.x - cam.x) - s / 2, (f32)(f->p.y - cam.y) - s / 2, (f32)(f->p.z - cam.z) - s / 2};
    for (u32 fc = 0; fc < WC_EFACES; fc++) {
      for (u32 k = 0; k < WC_ECORNERS; k++) {
        const u8 *c = WC_ENT_CORNERS[fc][k];
        wc_evtx(e, (v3){b.x + c[0] * s, b.y + c[1] * s, b.z + c[2] * s}, 0.4f + WC_ENT_UV[k][0] * 0.1f,
                0.4f + WC_ENT_UV[k][1] * 0.1f, firefly_layer, fc, 0, 0, 0, (v3){0.75f, 1.0f, 0.35f});
      }
    }
  }
  // held item, in camera orientation
  WcEntityGeometry out = {.hand_start = e->vert_count, .hand_rot = m4_identity()};
  m4 rot = m4_identity();
  if (show_hand) {
    if ((i32)item != e->last_item) {
      e->equip = 0;
      e->last_item = item;
    }
    f32 sky, blk;
    wc_light_at(w, cam, &sky, &blk);
    // an empty hand is an arm: a long wool box tinted skin colour, through the same block path
    b32 arm = item == 0;
    u8 shown = arm ? B_WHITE_WOOL : item;
    v3 tint = arm ? (v3){1.0f, 0.66f, 0.48f} : wc_entity_tint(shown);
    rot = m4_rotate_y(rot, yaw);
    rot = m4_rotate_x(rot, pitch);
    f32 sw = e->swing, eq = 1 - e->equip;
    f32 bx = m_cosf(bob) * 0.018f * bob_amount;
    f32 by = -m_absf(m_sinf(bob)) * 0.022f * bob_amount;
    rot = m4_translated(rot, (v3){0.5f + bx - sw * 0.12f, -0.48f + by - eq * 0.4f + sw * 0.08f - sw * sw * 0.12f,
                                  -0.82f - sw * 0.18f});
    rot = m4_rotate_x(rot, -sw * 0.9f);
    rot = m4_rotate_y(rot, sw * 0.35f);
    b32 sprite = wc_shape[shown] == WC_SHAPE_CROSS || wc_shape[shown] == WC_SHAPE_TORCH;
    if (item >= WC_ITEM_FIRST) {
      // a tool: a log handle and a head of wood, cobblestone or quartz
      u32 tk = item - WC_ITEM_FIRST;
      u8 head_block = tk % 3 == 0 ? B_OAK_PLANKS : tk % 3 == 1 ? B_COBBLESTONE : B_QUARTZ_BLOCK;
      rot = m4_rotate_x(rot, -0.5f);
      rot = m4_rotate_z(rot, 0.25f);
      wc_hand_box(e, rot, (v3){0, -0.02f, 0}, (v3){0.07f, 0.55f, 0.07f}, B_OAK_LOG, sky, blk);
      if (tk < 3) wc_hand_box(e, rot, (v3){0, 0.27f, 0}, (v3){0.36f, 0.08f, 0.09f}, head_block, sky, blk);
      else wc_hand_box(e, rot, (v3){0.1f, 0.24f, 0}, (v3){0.22f, 0.24f, 0.07f}, head_block, sky, blk);
    } else if (sprite) {
      rot = m4_rotate_y(rot, -0.35f);
      rot = m4_rotate_z(rot, 0.25f);
      rot = m4_scaled(rot, (v3){0.5f, 0.5f, 0.5f});
      rot = m4_translated(rot, (v3){-0.5f, -0.3f, 0});
      u32 layer = wc_face_tex[shown][0];
      for (u32 o = 0; o < WC_SPRITE_SIDES; o++) {
        for (u32 k = 0; k < WC_ECORNERS; k++) {
          const u8 *q = WC_SPRITE_QUAD[WC_SPRITE_ORDER[o][k]];
          v3 p = m4_mulv3(rot, (v3){q[0], q[1], 0}, 1.0f);
          wc_evtx(e, p, q[2], q[3], layer, WC_FACE_PZ, sky, blk, 1 | 128, tint);
        }
      }
    } else {
      rot = m4_rotate_y(rot, arm ? 0.0f : 0.78f);
      rot = m4_rotate_x(rot, 0.08f);
      rot = m4_scaled(rot, arm ? (v3){0.2f, 0.2f, 0.7f} : (v3){0.36f, 0.36f, 0.36f});
      rot = m4_translated(rot, (v3){-0.5f, -0.5f, -0.5f});
      u32 cut = wc_layer[shown] == WC_LAYER_CUTOUT ? 1 : 0;
      b32 liquid = wc_shape[shown] == WC_SHAPE_LIQUID;
      for (u32 f = 0; f < WC_EFACES; f++) {
        u32 layer = wc_face_tex[shown][f];
        for (u32 k = 0; k < WC_ECORNERS; k++) {
          const u8 *c = WC_ENT_CORNERS[f][k];
          v3 p = m4_mulv3(rot, (v3){c[0], (liquid && c[1]) ? 0.875f : c[1], c[2]}, 1.0f);
          wc_evtx(e, p, WC_ENT_UV[k][0], WC_ENT_UV[k][1], layer, f, sky, blk, cut | 128, tint);
        }
      }
    }
  }
  // normal rotation: the item transform's upper 3x3, orthonormalised
  for (u32 c = 0; c < 3; c++) {
    v3 col = {rot.m[c][0], rot.m[c][1], rot.m[c][2]};
    f32 l = v3_length(col);
    if (l == 0) l = 1;
    out.hand_rot.m[c][0] = col.x / l;
    out.hand_rot.m[c][1] = col.y / l;
    out.hand_rot.m[c][2] = col.z / l;
  }
  out.verts = e->verts;
  out.vert_count = e->vert_count;
  e->hand_start = out.hand_start;
  return out;
}

#undef WC_EFACES
#undef WC_ECORNERS
#undef WC_XYZ
#undef WC_UV
#undef WC_XYUV
#undef WC_SPRITE_SIDES
