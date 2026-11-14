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
  f32 scale;        // body size factor: the hitbox and the model grow with it
  f32 shoot_range;  // 0 for a melee enemy; else it spits at a target this close
  f32 keep_dist;    // a shooter steps in to this distance and backs off when closer than 60% of it
  f32 proj_speed;   // blocks per second of the spit
  f32 weight;       // share of the natural and camp spawns
};

HZ_STRUCT_TYPEDEF(WcMobAsset) {
  BlobAssetHeader header;
  BlobArray(WcMobDef) defs;
};

// the tribe's numbers: followers, huts and mana (assets/tribe.hzt)
HZ_STRUCT_TYPEDEF(WcTribeDef) {
  u32 start_followers;
  u32 max_followers;
  u32 max_huts;
  u32 hut_capacity;       // followers one hut houses
  f32 hut_step_seconds;   // one block cell of a hut every this long
  f32 follower_speed;     // blocks per second
  f32 spawn_period;       // a new follower per finished hut this often
  f32 mana_start;
  f32 mana_base_max;
  f32 mana_per_hut;       // raises the cap per finished hut
  f32 mana_per_follower;  // per second
  f32 mana_pray_mult;     // followers near the sanctuary
  f32 mana_regen;         // per second, whatever the tribe
  f32 site_min;           // blocks from the sanctuary: where huts may stand
  f32 site_max;
  f32 follower_hp;
  f32 flee_radius;        // a follower runs from an enemy this close
  f32 camp_hp;            // the enemy totem
  f32 camp_spawn_period;  // a new guard this often while the camp is below its cap
  f32 camp_guard_radius;  // guards stay this close to the totem when not raiding
  f32 totem_hit;          // damage of one hit by the player
  u32 camp_cap_start;     // guards at the first night; one more every night
  u32 camp_cap_max;
  u32 camp_raid_min;      // guards needed before a raid sets out
  f32 thirst_rate;        // hp a follower loses per second in a desert away from water
  f32 thirst_floor;       // thirst never takes a follower below this hp
  f32 water_radius;       // water this close keeps a follower from thirst
  f32 cold_slow;          // speed factor of a follower on snow away from light
  f32 warm_light;         // block light that keeps the cold off
  u32 warrior_every;      // every Nth follower to appear is a warrior (0: none)
  f32 warrior_hp;
  f32 warrior_damage;     // per blow
  f32 warrior_cooldown;   // seconds between blows
  f32 warrior_sight;      // blocks: an enemy this close is attacked
};

HZ_STRUCT_TYPEDEF(WcTribeAsset) {
  BlobAssetHeader header;
  BlobArray(WcTribeDef) defs;
};

// one divine power; assets/powers.hzt lists them in the order the Q key cycles
HZ_STRUCT_TYPEDEF(WcPowerDef) {
  StringBlob name;
  f32 cost;
  f32 range;     // blocks from the eye
  f32 cooldown;
};

HZ_STRUCT_TYPEDEF(WcPowerAsset) {
  BlobAssetHeader header;
  BlobArray(WcPowerDef) defs;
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

HZ_STRUCT_TYPEDEF(WcSaveFollower) {
  f32 x, y, z;
  u32 kind; // version 4: 0 worker, 1 warrior
};

HZ_STRUCT_TYPEDEF(WcSaveHut) {
  i32 x, z, y;
  u32 cell;
  u32 done;
  f32 spawn_t;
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
  // version 2: the trial island and its tribe
  u32 arena;
  u32 victory;
  u32 camp_nights;
  f32 mana;
  f32 mana_max;
  f32 camp_hp;
  BlobArray(WcSaveFollower) followers;
  BlobArray(WcSaveHut) huts;
  // version 3: the temples
  u32 powers_unlocked;
  u32 temples_opened;
};

#endif
