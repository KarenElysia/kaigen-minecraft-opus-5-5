#include "webcraft/wc_game.h"

// one saved world in the engine's os_store: a reflected blob split into 15 KB parts, part 0 written last

#define WC_SAVE_VERSION 4
#define WC_SAVE_AUTOSAVE_SECONDS 30.0f
#define WC_SAVE_MOVED_BLOCKS 4.0

hz_internal u32 wc_fnv32(const u8 *p, u32 n) {
  u32 h = 2166136261u;
  for (u32 i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
  return h;
}

// the key of one part, on the temp allocator: "<prefix>.<part>"; tests save under their own prefix
hz_internal String wc_save_key(const WcGame *g, u32 part, Allocator *a) {
  return str_format(a, "%.%", fmt_cstr(g->scripted ? "wt" : "wc"), fmt_u32(part));
}

void wc_save_init(WcGame *g) {
  WcSave *s = &g->save;
  s->buf = ALLOC_ARRAY(&g->alloc, u8, WC_SAVE_BUF);
  s->rev_saved = 0xffffffffu;
}

// a blob's head is enough to know how many parts to expect
hz_internal b32 wc_save_head_valid(const u8 *p, u32 len, u32 *size_out) {
  if (len < sizeof(WcSaveData)) return false;
  const BlobAssetHeader *h = (const BlobAssetHeader *)p;
  if (h->magic != ASSET_MAGIC || h->version != ASSET_VERSION) return false;
  if (h->asset_type_hash != fnv1a_hash(WcSaveData_typeinfo.name)) return false;
  if (h->asset_size < sizeof(WcSaveData) || h->asset_size > WC_SAVE_BUF) return false;
  *size_out = (u32)h->asset_size;
  return true;
}

hz_internal void wc_save_idle(WcSave *s) {
  s->state = WC_SAVE_IDLE;
  for (u32 i = 0; i < WC_SAVE_INFLIGHT; i++) s->ops[i] = NULL;
}

// the buffer holds a whole blob: version and checksum decide whether it is a usable save
hz_internal void wc_save_finish_read(WcGame *g) {
  WcSave *s = &g->save;
  WcSaveData *root = (WcSaveData *)s->buf;
  u32 want = root->checksum;
  root->checksum = 0;
  b32 ok = wc_fnv32(s->buf, s->size) == want;
  root->checksum = want;
  if (!ok) log_warn("save: checksum mismatch, the saved world is ignored");
  else if (root->save_version != WC_SAVE_VERSION) {
    log_warn("save: version % is not readable by this build", fmt_u32(root->save_version));
    ok = false;
  }
  s->loaded = ok;
  s->exists = ok;
  wc_save_idle(s);
}

void wc_save_begin_load(WcGame *g, b32 apply) {
  WcSave *s = &g->save;
  if (s->state != WC_SAVE_IDLE) return;
  Allocator ta = tctx_temp_allocator(NULL);
  String key = wc_save_key(g, 0, &ta);
  s->loaded = false;
  s->apply_when_ready = apply;
  s->ops[0] = os_store_read(key.value);
  s->op_part[0] = 0;
  s->state = s->ops[0] ? WC_SAVE_READING_HEAD : WC_SAVE_IDLE;
}

hz_internal void wc_save_poll_read(WcGame *g) {
  WcSave *s = &g->save;
  for (u32 i = 0; i < WC_SAVE_INFLIGHT; i++) {
    if (!s->ops[i]) continue;
    OsStoreState st = os_store_check(s->ops[i]);
    if (st == OS_STORE_PENDING) continue;
    const u8 *v = NULL;
    u32 n = st == OS_STORE_DONE ? os_store_value(s->ops[i], &v) : 0;
    u32 part = s->op_part[i];
    if (st == OS_STORE_ERROR) log_warn("save: reading part % failed", fmt_u32(part));
    if (st != OS_STORE_DONE || n == 0 || n > WC_SAVE_PART) {
      os_store_release(s->ops[i]);
      wc_save_idle(s);
      return;
    }
    if (s->state == WC_SAVE_READING_HEAD) {
      mem_cpy(s->buf, v, n);
      b32 ok = wc_save_head_valid(s->buf, n, &s->size);
      os_store_release(s->ops[i]);
      s->ops[i] = NULL;
      if (!ok) {
        wc_save_idle(s);
        return;
      }
      s->parts = (s->size + WC_SAVE_PART - 1) / WC_SAVE_PART;
      s->next = 1;
      s->done = 0;
      if (s->parts == 1) {
        wc_save_finish_read(g);
        return;
      }
      s->state = WC_SAVE_READING_PARTS;
      continue;
    }
    u32 expect = part + 1 == s->parts ? s->size - part * WC_SAVE_PART : WC_SAVE_PART;
    if (n != expect) {
      os_store_release(s->ops[i]);
      wc_save_idle(s);
      return;
    }
    mem_cpy(s->buf + part * WC_SAVE_PART, v, n);
    os_store_release(s->ops[i]);
    s->ops[i] = NULL;
    s->done++;
  }
  if (s->state != WC_SAVE_READING_PARTS) return;
  if (s->done == s->parts - 1) {
    wc_save_finish_read(g);
    return;
  }
  for (u32 i = 0; i < WC_SAVE_INFLIGHT && s->next < s->parts; i++) {
    if (s->ops[i]) continue;
    Allocator ta = tctx_temp_allocator(NULL);
    String key = wc_save_key(g, s->next, &ta);
    s->ops[i] = os_store_read(key.value);
    s->op_part[i] = s->next++;
    if (!s->ops[i]) {
      wc_save_idle(s);
      return;
    }
  }
}

hz_internal void wc_save_poll_write(WcGame *g) {
  WcSave *s = &g->save;
  for (u32 i = 0; i < WC_SAVE_INFLIGHT; i++) {
    if (!s->ops[i]) continue;
    OsStoreState st = os_store_check(s->ops[i]);
    if (st == OS_STORE_PENDING) continue;
    os_store_release(s->ops[i]);
    s->ops[i] = NULL;
    if (st != OS_STORE_DONE) {
      log_error("save: writing part % failed", fmt_u32(s->op_part[i]));
      wc_game_toast(g, "Saving failed");
      wc_save_idle(s);
      return;
    }
    s->done++;
  }
  if (s->done == s->parts) {
    s->exists = true;
    wc_save_idle(s);
    return;
  }
  // part 0 commits the save: only once every other part is on disk
  for (u32 i = 0; i < WC_SAVE_INFLIGHT && s->next < s->parts; i++) {
    if (s->ops[i]) continue;
    u32 part = s->next + 1 < s->parts ? s->next + 1 : 0;
    if (part == 0) {
      b32 others_pending = false;
      for (u32 k = 0; k < WC_SAVE_INFLIGHT; k++) others_pending |= s->ops[k] != NULL;
      if (others_pending) return;
    }
    Allocator ta = tctx_temp_allocator(NULL);
    String key = wc_save_key(g, part, &ta);
    u32 len = part + 1 == s->parts ? s->size - part * WC_SAVE_PART : WC_SAVE_PART;
    s->ops[i] = os_store_write(key.value, s->buf + part * WC_SAVE_PART, len);
    s->op_part[i] = part;
    s->next++;
    if (!s->ops[i]) {
      wc_save_idle(s);
      return;
    }
  }
}

void wc_save_poll(WcGame *g) {
  WcSave *s = &g->save;
  if (s->state == WC_SAVE_READING_HEAD || s->state == WC_SAVE_READING_PARTS) wc_save_poll_read(g);
  else if (s->state == WC_SAVE_WRITING) wc_save_poll_write(g);
}

// builds the blob of the current world into the buffer
hz_internal b32 wc_save_build(WcGame *g) {
  WcSave *s = &g->save;
  BlobAssetBuilder b = blob_builder_begin();
  WcSaveData *root = blob_builder_alloc(&b, WcSaveData);
  u32 chunk_n = 0, edit_n = 0, drop_n = 0;
  for (u32 i = 0; i < g->edits.chunk_count; i++) {
    if (g->edits.chunks[i].count == 0) continue;
    chunk_n++;
    edit_n += g->edits.chunks[i].count;
  }
  for (u32 i = 0; i < WC_MAX_DROPS; i++) drop_n += g->drops.items[i].active ? 1 : 0;
  WcSaveSlot *slots = blob_builder_array(&b, &root->slots, WcSaveSlot, WC_INV_SLOTS);
  WcSaveChunk *chunks = chunk_n ? blob_builder_array(&b, &root->chunks, WcSaveChunk, chunk_n) : NULL;
  WcSaveEdit *edits = edit_n ? blob_builder_array(&b, &root->edits, WcSaveEdit, edit_n) : NULL;
  WcSaveDrop *drops = drop_n ? blob_builder_array(&b, &root->drops, WcSaveDrop, drop_n) : NULL;
  WcSaveSlot *drop_slots = drop_n ? blob_builder_array(&b, &root->drop_slots, WcSaveSlot, drop_n * WC_INV_SLOTS) : NULL;
  const WcTribe *tr = &g->tribe;
  u32 hut_n = 0;
  for (u32 i = 0; i < WC_MAX_HUTS; i++) hut_n += tr->huts[i].active ? 1 : 0;
  WcSaveFollower *fols = tr->count ? blob_builder_array(&b, &root->followers, WcSaveFollower, tr->count) : NULL;
  WcSaveHut *huts = hut_n ? blob_builder_array(&b, &root->huts, WcSaveHut, hut_n) : NULL;
  root->arena = g->island;
  root->victory = tr->victory;
  root->camp_nights = tr->camp_nights;
  root->mana = tr->mana;
  root->mana_max = tr->mana_max;
  root->camp_hp = tr->camp_hp;
  root->powers_unlocked = tr->powers_unlocked;
  root->temples_opened = tr->temples_opened;
  for (u32 i = 0; i < tr->count; i++)
    fols[i] = (WcSaveFollower){(f32)tr->f[i].pos.x, (f32)tr->f[i].pos.y, (f32)tr->f[i].pos.z, (u32)tr->f[i].kind};
  u32 hi = 0;
  for (u32 i = 0; i < WC_MAX_HUTS; i++) {
    const WcHut *h = &tr->huts[i];
    if (!h->active) continue;
    huts[hi++] = (WcSaveHut){.x = h->x, .z = h->z, .y = h->y, .cell = h->cell, .done = h->done, .spawn_t = h->spawn_t};
  }
  root->save_version = WC_SAVE_VERSION;
  root->seed = g->seed;
  root->survival = g->survival;
  root->selected = g->selected;
  root->weather = (u32)g->settings.weather;
  root->difficulty = (u32)g->settings.difficulty;
  root->px = (f32)g->player.pos.x;
  root->py = (f32)g->player.pos.y;
  root->pz = (f32)g->player.pos.z;
  root->yaw = g->player.yaw;
  root->pitch = g->player.pitch;
  root->health = g->health;
  root->day_time = g->day_time;
  root->cloud_coverage = g->settings.cloud_coverage;
  for (u32 i = 0; i < WC_INV_SLOTS; i++) slots[i] = (WcSaveSlot){g->inv.slots[i].item, g->inv.slots[i].count};
  u32 ci = 0, ei = 0;
  for (u32 i = 0; i < g->edits.chunk_count; i++) {
    const WcChunkEdits *c = &g->edits.chunks[i];
    if (c->count == 0) continue;
    chunks[ci++] = (WcSaveChunk){.cx = c->cx, .cz = c->cz, .first = ei, .count = c->count};
    for (u32 k = 0; k < c->count; k++) edits[ei++] = (WcSaveEdit){c->items[k].index, c->items[k].id};
  }
  u32 di = 0;
  for (u32 i = 0; i < WC_MAX_DROPS; i++) {
    const WcDrop *d = &g->drops.items[i];
    if (!d->active) continue;
    drops[di] = (WcSaveDrop){(f32)d->pos.x, (f32)d->pos.y, (f32)d->pos.z, d->life, di * WC_INV_SLOTS};
    for (u32 k = 0; k < WC_INV_SLOTS; k++) drop_slots[di * WC_INV_SLOTS + k] = (WcSaveSlot){d->slots[k].item, d->slots[k].count};
    di++;
  }
  blob_builder_fill_header(&b, &root->header, &WcSaveData_typeinfo);
  BlobBuilderResult(WcSaveData) res;
  blob_builder_get_temp_data(&b, WcSaveData, &res);
  b32 fits = res.size <= WC_SAVE_BUF;
  if (fits) {
    mem_cpy(s->buf, res.data, res.size);
    s->size = res.size;
    WcSaveData *out = (WcSaveData *)s->buf;
    out->checksum = 0;
    out->checksum = wc_fnv32(s->buf, s->size);
  } else {
    log_error("save: the world needs % bytes, over the % limit", fmt_u32(res.size), fmt_u32(WC_SAVE_BUF));
  }
  blob_builder_end(&b);
  return fits;
}

// starts writing the world; false when a save is running or the world does not fit
b32 wc_save_now(WcGame *g) {
  WcSave *s = &g->save;
  if (s->state != WC_SAVE_IDLE || !g->started) return false;
  if (!wc_save_build(g)) return false;
  s->parts = (s->size + WC_SAVE_PART - 1) / WC_SAVE_PART;
  s->next = 0;
  s->done = 0;
  s->state = WC_SAVE_WRITING;
  s->rev_saved = g->edits.revision;
  mem_cpy(s->snap, g->inv.slots, sizeof(s->snap));
  s->pos_saved = g->player.pos;
  s->timer = 0;
  return true;
}

hz_internal b32 wc_save_changed(const WcGame *g) {
  const WcSave *s = &g->save;
  if (s->rev_saved != g->edits.revision) return true;
  if (mem_cmp(s->snap, g->inv.slots, sizeof(s->snap)) != 0) return true;
  f64 dx = g->player.pos.x - s->pos_saved.x, dz = g->player.pos.z - s->pos_saved.z;
  return dx * dx + dz * dz > WC_SAVE_MOVED_BLOCKS * WC_SAVE_MOVED_BLOCKS;
}

// every frame: poll the running read or write, then autosave every 30 s of play and when play stops
void wc_save_update(WcGame *g, f32 dt) {
  WcSave *s = &g->save;
  wc_save_poll(g);
  if (s->f4_confirm_t > 0) s->f4_confirm_t -= dt;
  if (s->state == WC_SAVE_IDLE && s->loaded && s->apply_when_ready) {
    s->apply_when_ready = false;
    wc_game_apply_save(g, (WcSaveData *)s->buf);
    return;
  }
  b32 playing = g->mode == WC_MODE_PLAYING;
  b32 enabled = !(g->scripted || g->test_play);
  b32 left_play = s->was_playing && !playing;
  s->was_playing = playing;
  if (!enabled || !g->started) return;
  s->timer += dt;
  if (s->state != WC_SAVE_IDLE || !wc_save_changed(g)) return;
  if (left_play || (playing && s->timer >= WC_SAVE_AUTOSAVE_SECONDS)) wc_save_now(g);
}
