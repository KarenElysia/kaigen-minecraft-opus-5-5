#ifndef WC_CONTENT_H
#define WC_CONTENT_H

#include "lib/typedefs.h"
#include "lib/reflect.h"
#include "lib/blob_asset.h"

// one crafting recipe: block names as in the inventory ("-" for an unused ingredient)
HZ_STRUCT_TYPEDEF(WcRecipe) {
  StringBlob out;
  u32 out_count;
  StringBlob a;
  u32 a_count;
  StringBlob b;
  u32 b_count;
  StringBlob c;
  u32 c_count;
};

HZ_STRUCT_TYPEDEF(WcRecipeAsset) {
  BlobAssetHeader header;
  BlobArray(WcRecipe) recipes;
};

// one enemy type's tuning; assets/mobs.hzt holds it, wc_mobdef_defaults is the fallback
HZ_STRUCT_TYPEDEF(WcMobDef) {
  f32 health;
  f32 speed;
  f32 damage;
  f32 attack_cooldown;
  f32 windup;       // seconds between starting a swing and the hit landing
  f32 sight;        // blocks; beyond it the mob wanders
  f32 reach;
  f32 light_fear;   // block light level at or above which it will not step
  f32 burn_per_sec; // daylight damage
  f32 spawn_period;
  f32 spawn_min;
  f32 spawn_max;
  u32 max_count;
};

HZ_STRUCT_TYPEDEF(WcMobAsset) {
  BlobAssetHeader header;
  BlobArray(WcMobDef) defs;
};

// ---- the saved world: seed, edits per chunk, the player, the bag and the drops ----

HZ_STRUCT_TYPEDEF(WcSaveSlot) {
  u32 item;
  u32 count;
};

HZ_STRUCT_TYPEDEF(WcSaveEdit) {
  u32 index; // block index inside the chunk
  u32 id;
};

// the chunk's edits are edits[first .. first + count)
HZ_STRUCT_TYPEDEF(WcSaveChunk) {
  i32 cx;
  i32 cz;
  u32 first;
  u32 count;
};

// the drop's stacks are drop_slots[first_slot .. first_slot + WC_INV_SLOTS)
HZ_STRUCT_TYPEDEF(WcSaveDrop) {
  f32 x, y, z;
  f32 life;
  u32 first_slot;
};

HZ_STRUCT_TYPEDEF(WcSaveData) {
  BlobAssetHeader header;
  u32 save_version;
  u32 checksum; // fnv1a over the whole blob with this field zero
  u32 seed;
  u32 survival;
  u32 selected;
  u32 weather;
  u32 difficulty;
  f32 px, py, pz;
  f32 yaw, pitch;
  f32 health;
  f32 day_time;
  f32 cloud_coverage;
  BlobArray(WcSaveSlot) slots;
  BlobArray(WcSaveChunk) chunks;
  BlobArray(WcSaveEdit) edits;
  BlobArray(WcSaveDrop) drops;
  BlobArray(WcSaveSlot) drop_slots;
};

#endif
