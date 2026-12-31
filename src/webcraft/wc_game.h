#ifndef WC_GAME_H
#define WC_GAME_H

#include "webcraft/wc_render.h"
#include "webcraft/wc_settings.h"
#include "webcraft/wc_theme.h"
#include "webcraft/wc_content.h"
#include "lib/random.h"
#include "audio.h"
#include "assets/assets.h"
#include "ui/ui.h"
#include "webcraft/window_front.h"

// ---- player ----

typedef struct {
  b32 forward, back, left, right;
  b32 jump, sneak, sprint_key;
  b32 jump_pressed, forward_pressed, fly_pressed;
  b32 no_fly; // survival: the player cannot fly
  f32 look_dx, look_dy;
  // analog move from the touch stick, strafe right / back positive, length <= 1
  f32 stick_x, stick_z;
} WcPlayerInput;

typedef struct {
  WcV3d pos;
  v3 vel;
  f32 yaw, pitch;
  b32 on_ground, flying, in_water, head_in_water, sprinting, sneaking;
  f32 sensitivity;
  f32 last_space, last_w;
  f32 eye_offset;
  f32 bob, bob_amount, fov_boost;
} WcPlayer;

void wc_player_init(WcPlayer *p);
WcV3d wc_player_eye(const WcPlayer *p);
// eye position including subtle view bobbing
WcV3d wc_player_camera(const WcPlayer *p, b32 bobbing);
v3 wc_player_forward(const WcPlayer *p);
void wc_player_look(WcPlayer *p, f32 dx, f32 dy);
void wc_player_update(WcPlayer *p, f32 dt, const WcPlayerInput *in, const WcWorld *w, f32 now);
b32 wc_player_intersects_block(const WcPlayer *p, i32 x, i32 y, i32 z);

typedef struct {
  b32 hit;
  i32 x, y, z;
  i32 nx, ny, nz;
  f32 dist;
  u8 id;
} WcRayHit;

// voxel dda (Amanatides & Woo); liquids are transparent to it
WcRayHit wc_raycast(const WcWorld *w, WcV3d o, v3 d, f32 max_dist);

// ---- touch controls ----

typedef enum {
  WC_TOUCH_FREE,
  WC_TOUCH_STICK,  // left thumb: the movement stick, centred where it landed
  WC_TOUCH_WORLD,  // undecided: a tap places, a hold breaks, a drag looks
  WC_TOUCH_LOOK,
  WC_TOUCH_BREAK,
  WC_TOUCH_BUTTON,
  WC_TOUCH_IGNORED, // began outside play, or on nothing
} WcTouchRole;

typedef enum {
  WC_TBTN_JUMP,
  WC_TBTN_SNEAK,
  WC_TBTN_INVENTORY,
  WC_TBTN_PAUSE,
  WC_TBTN_HOTBAR, // + slot index
} WcTouchButton;

typedef struct {
  u32 id;
  WcTouchRole role;
  u32 button;
} WcTouchTrack;

typedef struct {
  WcTouchTrack tracks[MAX_TOUCHES];
  v2 stick_center, stick_knob; // ui px
  f32 stick_x, stick_z;
  b32 jump_held, jump_pressed;
  b32 sneak_held, sneak_on;
  WcRayHit target; // the block under the breaking finger
} WcTouch;

// ---- inventory: 9 hotbar + 27 backpack slots, stacks of up to 64 ----

#define WC_INV_SLOTS 36
#define WC_STACK_MAX 64

// item is a block id for now; 0 is empty
typedef struct {
  u16 item, count;
} WcSlot;

typedef struct {
  WcSlot slots[WC_INV_SLOTS]; // 0..8 the hotbar
  WcSlot held;                // the stack on the cursor while the inventory is open
} WcInventory;

void wc_inv_clear(WcInventory *inv);
// creative: the default blocks in the hotbar, count 1 (never spent)
void wc_inv_creative_hotbar(WcInventory *inv);
// how many more of item fit
u32 wc_inv_room(const WcInventory *inv, u16 item);
// adds count of item; returns what did not fit
u32 wc_inv_add(WcInventory *inv, u16 item, u32 count);
u32 wc_inv_count(const WcInventory *inv, u16 item);
// removes count of item over the slots; false when short
b32 wc_inv_take(WcInventory *inv, u16 item, u32 count);
b32 wc_inv_take_one(WcInventory *inv, u32 slot);
// minecraft's slot click: pick up, place, merge, swap; right takes half / places one; shift moves hotbar <-> backpack
void wc_inv_click(WcInventory *inv, u32 slot, b32 right, b32 shift);
void wc_inv_return_held(WcInventory *inv);
// items past the blocks: tools (ids 200..205), drawn as generated icons
#define WC_ITEM_FIRST 200
typedef enum {
  WC_ITEM_WOOD_PICKAXE = WC_ITEM_FIRST,
  WC_ITEM_STONE_PICKAXE,
  WC_ITEM_IRON_PICKAXE,
  WC_ITEM_WOOD_AXE,
  WC_ITEM_STONE_AXE,
  WC_ITEM_IRON_AXE,
  WC_ITEM_END,
} WcItem;
// name of a block or a tool; "?" for an id that is neither
const char *wc_item_label(u32 id);
b32 wc_item_valid(u32 id);
// how many times faster the tool breaks that block (1 for the wrong tool or no tool)
f32 wc_tool_speed(u16 item, u8 block);

// what breaking a block puts in the bag: 0 for nothing
u16 wc_block_drop(u8 id);
// seconds to break a block by hand in survival (0 = at once)
f32 wc_block_hardness(u8 id);

// ---- the saved world (os_store, parts of 15 KB) ----

#define WC_SAVE_BUF (4u * 1024u * 1024u)
#define WC_SAVE_PART 15360u
#define WC_SAVE_INFLIGHT 4

typedef enum {
  WC_SAVE_IDLE,
  WC_SAVE_WRITING,
  WC_SAVE_READING_HEAD,
  WC_SAVE_READING_PARTS,
} WcSaveState;

typedef struct {
  u8 *buf;
  WcSaveState state;
  u32 size, parts, next, done;
  OsStoreOp *ops[WC_SAVE_INFLIGHT];
  u32 op_part[WC_SAVE_INFLIGHT];
  b32 exists;           // a valid save is on disk
  b32 loaded;           // buf holds a verified save not yet applied
  b32 probe_started;
  b32 apply_when_ready; // the test command wc_loadsave
  b32 from_save;        // the running world came from the save
  u32 rev_saved;        // edit revision at the last save
  WcSlot snap[WC_INV_SLOTS];
  WcV3d pos_saved;
  f32 timer;
  b32 was_playing;
  f32 f4_confirm_t;     // a second F4 inside this window replaces the saved world
} WcSave;

// ---- crafting ----

#define WC_MAX_RECIPES 32
#define WC_RECIPE_INPUTS 3

typedef struct {
  u16 out, out_count;
  WcSlot in[WC_RECIPE_INPUTS]; // item 0: unused
} WcRecipeRt;

typedef struct {
  HzHandleT(WcRecipeAsset) asset;
  WcRecipeRt items[WC_MAX_RECIPES];
  u32 count;
  b32 resolved;
} WcCraft;

// ---- survival: night enemies (the Gloom) and the player's health ----

#define WC_MAX_MOBS 16
#define WC_MOB_HEIGHT 1.8
#define WC_PLAYER_MAX_HEALTH 20.0f
#define WC_ATTACK_REACH 3.5f
#define WC_ATTACK_DAMAGE 4.0f
#define WC_ATTACK_COOLDOWN 0.4f
#define WC_DEV_MANA_MULT 30.0f // debug builds: the mana income in dev mode

#define WC_PATH_MAX 64

typedef struct {
  i32 x[WC_PATH_MAX], z[WC_PATH_MAX];
  u32 len, at;
} WcPath;

typedef struct WcTribe WcTribe;

#define WC_MAX_LIGHTS 4
#define WC_TEMPLES 3
#define WC_LIGHT_RADIUS 6.0f
#define WC_LIGHT_SECONDS 10.0f

typedef struct {
  WcV3d pos;
  f32 left; // seconds the pillar of light still burns
} WcLightZone;

// an ancient temple: a ruin with a sealed relic that unlocks a divine power when opened
typedef struct {
  i32 x, z, y; // centre column and the standing level of the floor
  u32 cell;    // the next block cell of the structure to place
  b32 placed;
} WcTemple;

typedef enum {
  WC_MOB_GLOOM,   // the common melee enemy
  WC_MOB_SPITTER, // keeps its distance and spits at a target
  WC_MOB_BRUTE,   // large, slow, tough and hits hard
  WC_MOB_KINDS,
} WcMobKind;

#define WC_MAX_SPITS 16

typedef struct {
  WcV3d pos;
  v3 vel;
  f32 damage, life;
} WcSpit;

typedef struct {
  WcV3d pos;
  v3 vel;
  WcMobKind kind;
  f32 yaw, health, hurt_t, attack_cd, walk, windup_t, wander_t, repath_t;
  v3 wander_dir;
  b32 on_ground, wander_idle;
  b32 camp; // belongs to the enemy camp: stays near the totem, raids at night, does not burn by day
  WcPath path;
} WcMob;

typedef struct {
  WcMob *items;
  u32 count;
  f32 spawn_t;
  Random rng;
  WcMobDef def;                         // the Gloom's tuning, also the shared spawn and light numbers
  WcMobDef kinds[WC_MOB_KINDS];         // per kind; kinds[0] is def
  WcSpit spits[WC_MAX_SPITS];
  u32 spit_count;
  f32 damage_scale, health_scale, speed_scale; // difficulty
  u32 max_count;
  u32 natural_cap;   // night spawns round the player (0 on the island until the camp falls)
  b32 spawn_off;     // test tool: no natural spawns
  b32 raid_active;   // the camp's guards march on raid_target
  WcV3d raid_target;
  WcV3d totem;
  f32 guard_radius;
  u32 paths_left;    // route searches this frame
  WcLightZone lights[WC_MAX_LIGHTS]; // copied from the tribe each frame: enemies burn and keep out
} WcMobs;

void wc_mobs_init(WcMobs *m, Allocator *alloc, u64 seed);
void wc_mobs_clear(WcMobs *m);
void wc_mobdef_defaults(WcMobDef *d);
b32 wc_mobs_spawn_at(WcMobs *m, WcV3d pos);
b32 wc_mobs_spawn_camp(WcMobs *m, WcV3d pos);
b32 wc_mobs_spawn_kind(WcMobs *m, WcV3d pos, WcMobKind kind, b32 camp);
// a kind drawn by the spawn weights
WcMobKind wc_mobs_pick_kind(WcMobs *m);
u32 wc_mobs_camp_count(const WcMobs *m);
// night spawns, chase and melee; daylight burns them. damage and knock accumulate what hit the player
void wc_mobs_update(WcMobs *m, f32 dt, const WcWorld *w, WcV3d player, b32 night, f32 *damage, v3 *knock, WcTribe *tribe);
// nearest mob along the ray within max_dist, -1 for none
i32 wc_mobs_raycast(const WcMobs *m, WcV3d o, v3 d, f32 max_dist, f32 *dist_out);
// true when the hit killed it
b32 wc_mobs_hit(WcMobs *m, u32 i, f32 damage, v3 knock);

// ---- drops: the bag left where the player died ----

#define WC_MAX_DROPS 8
#define WC_DROP_LIFE 300.0f   // seconds before a drop disappears
#define WC_DROP_PICKUP 1.6    // blocks

typedef struct {
  b32 active;
  WcV3d pos;
  f32 life;
  WcSlot slots[WC_INV_SLOTS];
} WcDrop;

typedef struct {
  WcDrop items[WC_MAX_DROPS];
} WcDrops;

// drops the bag's stacks at pos (the oldest drop makes room); the bag itself is left to the caller
void wc_drops_add(WcDrops *d, WcV3d pos, const WcInventory *inv);

// ---- the tribe: followers, huts, mana and the divine powers ----

#define WC_MAX_FOLLOWERS 24
#define WC_MAX_HUTS 8
#define WC_HUT_SIZE 5          // footprint in blocks, an odd number
#define WC_MAX_POWERS 8

// the order of assets/powers.hzt
typedef enum {
  WC_POWER_RAISE,
  WC_POWER_LOWER,
  WC_POWER_LIGHTNING,
  WC_POWER_LIGHT,
  WC_POWER_FLOOD,
  WC_POWER_DAWN,
} WcPowerId;

typedef enum {
  WC_FOL_IDLE,
  WC_FOL_GO_SITE,
  WC_FOL_BUILD,
  WC_FOL_FLEE,
  WC_FOL_FIGHT, // a warrior closing on or striking an enemy
} WcFollowerState;

typedef enum {
  WC_KIND_WORKER, // builds huts, runs from enemies
  WC_KIND_WARRIOR, // hunts enemies near the village, builds nothing
} WcFollowerKind;

typedef struct {
  WcV3d pos;
  f32 yaw, walk, think_t, step_t, swing, hp, safe_t;
  WcFollowerState state;
  WcFollowerKind kind;
  f32 attack_t; // seconds until the next blow
  i32 hut; // the hut it is going to or building, -1 for none
  f32 climate_t, thirst_lost; // next climate check; hp the desert has taken, given back in safe country
  b32 parched, cold;       // dry (cannot pray) / slowed by the snow
  WcPath path;
} WcFollower;

typedef struct {
  b32 active, done;
  i32 x, z, y; // centre column and the standing level
  u32 cell;    // the next block cell the builder places
  f32 spawn_t;
} WcHut;

struct WcTribe {
  WcFollower f[WC_MAX_FOLLOWERS];
  u32 count;
  u32 spawned; // followers that have appeared, so every Nth is a warrior
  WcHut huts[WC_MAX_HUTS];
  WcV3d sanctuary;
  b32 founded;
  f32 mana, mana_max;
  f32 plan_t;
  f32 time_scale; // test tool: runs the tribe faster
  WcTribeDef def;
  WcPowerDef powers[WC_MAX_POWERS];
  char power_name[WC_MAX_POWERS][24];
  u32 power_count, power_selected;
  f32 power_cd[WC_MAX_POWERS], cast_flash;
  u32 powers_unlocked;  // bit per power; the first three from the start
  u32 temples_opened;   // bit per temple
  WcTemple temples[WC_TEMPLES];
  WcLightZone lights[WC_MAX_LIGHTS];
  // the enemy camp and the end of the game
  WcV3d totem;
  b32 camp_founded, restored; // restored: loaded from a save, so no starting followers
  f32 camp_hp, camp_spawn_t;
  u32 camp_nights;
  b32 night_prev, victory, raided;
  f32 pray_t, drum_t, groan_t; // timers of the ambient sounds
  f32 defeat_t;
  f32 bolt_t;       // a lightning bolt on screen
  WcV3d bolt_pos;
  Random rng;
};

// the standing level (feet) of column x, z near y_hint: the first solid block with two free blocks above it, -1 when
// the column is blocked, wet or not loaded
i32 wc_ground_y(const WcWorld *w, i32 x, i32 z, i32 y_hint);
// a walkable route over the heightmap (steps up to 1, drops up to 3, no water); false when the goal cannot be reached
// even partly. out holds up to WC_PATH_MAX cells
b32 wc_path_find(const WcWorld *w, i32 sx, i32 sy, i32 sz, i32 gx, i32 gz, WcPath *out);

// ---- dynamic entities: held item, block-break particles, fireflies ----

#define WC_MAX_PARTICLES 600
#define WC_MAX_FIREFLIES 42

typedef struct {
  WcV3d p;
  v3 v;
  f32 life, max_life, size;
  u32 layer;
  f32 u, vv;
  v3 tint;
  u32 cut;
} WcParticle;

typedef struct {
  WcV3d p;
  v3 v;
  f32 phase, life;
} WcFirefly;

typedef struct {
  WcParticle *particles;
  u32 particle_count;
  WcFirefly *fireflies;
  u32 firefly_count;
  f32 *verts;
  u32 vert_count;
  u32 hand_start;
  f32 time;
  f32 swing, swing_t, equip;
  i32 crack_x, crack_y, crack_z;
  i32 crack_stage; // 0..WC_CRACK_STAGES-1 on the block being mined, -1 for none
  i32 last_item;
  Random rng;
  const WcMobs *mobs; // drawn with the particles
  const WcDrops *drops;
  const WcTribe *tribe;
  f32 time_drops;
} WcEntities;

void wc_entities_init(WcEntities *e, Allocator *alloc, u64 seed);
void wc_entities_trigger_swing(WcEntities *e);
void wc_entities_spawn_break(WcEntities *e, u8 id, i32 x, i32 y, i32 z);
void wc_entities_update_fireflies(WcEntities *e, f32 dt, const WcWorld *w, WcV3d cam, b32 active);
void wc_entities_update(WcEntities *e, f32 dt, const WcWorld *w);
WcEntityGeometry wc_entities_build(WcEntities *e, const WcWorld *w, WcV3d cam, f32 yaw, f32 pitch, u8 item, f32 bob,
                                   f32 bob_amount, b32 show_hand);

// ---- procedural sound ----

typedef enum {
  WC_MAT_STONE,
  WC_MAT_DIRT,
  WC_MAT_GRASS,
  WC_MAT_WOOD,
  WC_MAT_SAND,
  WC_MAT_GLASS,
  WC_MAT_PLANT,
  WC_MAT_WATER,
  WC_MAT_WOOL,
  WC_MAT_SNOW,
  WC_MAT_COUNT,
} WcMaterial;

#define WC_THUNDER_VARIANTS 3
#define WC_MAX_PENDING_THUNDER 8

typedef struct {
  f32 delay;
  f32 strength;
  u32 variant;
} WcPendingThunder;

typedef struct {
  AudioSystem sys;
  Allocator alloc;
  HzHandleT(AudioSource) *brk;   // per material
  HzHandleT(AudioSource) *place; // per material
  HzHandleT(AudioSource) *step;  // per material
  HzHandleT(AudioSource) *hit;   // per material: one tap while mining
  HzHandleT(AudioSource) splash;
  HzHandleT(AudioSource) pray, drum, groan;
  HzHandleT(AudioSource) power[WC_MAX_POWERS]; // by WcPowerId; lightning has its own thunder
  HzHandleT(AudioSource) rain;
  HzHandleT(AudioSource) *thunder; // WC_THUNDER_VARIANTS
  HzHandleT(AudioVoice) rain_voice;
  f32 rain_gain;
  WcPendingThunder *pending;
  u32 pending_count;
  Random rng;
} WcAudio;

// main lane
void wc_audio_init(WcAudio *a, Allocator *alloc);
void wc_audio_update(WcAudio *a, f32 dt, f32 volume, f32 rain, f32 outdoors);
WcMaterial wc_material_of(u8 id);
void wc_audio_break(WcAudio *a, u8 id);
void wc_audio_place(WcAudio *a, u8 id);
void wc_audio_step(WcAudio *a, u8 id);
void wc_audio_hit(WcAudio *a, u8 id);
void wc_audio_splash(WcAudio *a);
void wc_audio_power(WcAudio *a, u32 power);
void wc_audio_pray(WcAudio *a, f32 volume);
void wc_audio_drum(WcAudio *a, f32 volume, f32 pitch);
void wc_audio_groan(WcAudio *a, f32 volume, f32 pitch);
void wc_audio_thunder(WcAudio *a, f32 delay, f32 strength);

// ---- block icons for the hud and inventory ----

// every lane: its share of the isometric block icons, into pixels (B_COUNT icons of size^2 srgb rgba8)
void wc_icons_raster(u8 *pixels, const WcTextureData *tex, u32 size);
// main lane: one icon texture per block id from the rasterised pixels (invalid for air)
void wc_icons_upload(GpuTexture *out, u8 *pixels, u32 size);
// main lane: generated icons for the tools (out[WC_ITEM_FIRST ..])
void wc_tool_icons_upload(GpuTexture *out, u32 size);

// ---- settings ----

void wc_settings_defaults(WcSettings *s);
void wc_settings_apply_preset(WcSettings *s, WcPreset preset);
WcRenderSettings wc_settings_render(const WcSettings *s);

// ---- ui theme ----

void wc_theme_defaults(WcUiProfile *p, WcDeviceClass d);
WcDeviceClass wc_device_detect(f32 w, f32 h, b32 touch);

// ---- game ----

typedef enum {
  WC_MODE_LOADING,
  WC_MODE_MENU,
  WC_MODE_PLAYING,
  WC_MODE_PAUSED,
  WC_MODE_INVENTORY,
  WC_MODE_SKY,
  WC_MODE_SETTINGS,
  WC_MODE_ERROR,
} WcMode;

typedef enum {
  WC_BOOT_START,
  WC_BOOT_GENERATING,
  WC_BOOT_DONE,
} WcBoot;

typedef struct {
  i32 x, y, z, d;
} WcWaterCell;

#define WC_WATER_QUEUE_MAX 400
#define WC_PERF_SAMPLES 150
#define WC_TOAST_MAX 96
#define WC_SETTINGS_SLIDERS 9
#define WC_SETTINGS_DROPDOWNS 5
#define WC_UI_BUTTONS 24

typedef enum {
  WC_SLIDER_RENDER_DISTANCE,
  WC_SLIDER_RENDER_SCALE,
  WC_SLIDER_SHADOW_DISTANCE,
  WC_SLIDER_FOV,
  WC_SLIDER_SENSITIVITY,
  WC_SLIDER_VOLUME,
  WC_SLIDER_DAY_LENGTH,
  WC_SLIDER_CLOUD_COVERAGE,
  WC_SLIDER_TIME_OF_DAY,
} WcSliderId;

typedef enum {
  WC_DROPDOWN_PRESET,
  WC_DROPDOWN_SHADOW_RES,
  WC_DROPDOWN_CLOUDS,
  WC_DROPDOWN_WEATHER,
  WC_DROPDOWN_DIFFICULTY,
} WcDropdownId;

typedef struct {
  ArenaAllocator *arena;
  Allocator alloc;
  AssetSystem *assets;
  UISystem *ui;
  WindowFront front; // the window may open without being told that it is in front
  InputSystem input;

  WcTextureData tex;
  WcEditStore edits;
  WcMeshStore meshes;
  WcWorld world;
  WcRenderer renderer;
  WcEntities ents;
  WcMobs mobs;
  WcDrops drops;
  WcTribe tribe;
  HzHandleT(WcTribeAsset) tribe_asset;
  HzHandleT(WcPowerAsset) power_asset;
  b32 tribe_loaded;
  WcAudio audio;
  GpuTexture *icons; // per block id
  u8 *icon_pixels;   // app_init only: rasterised icons awaiting upload, on main's temp arena
  GpuTexture scrim;  // screen backdrop vignette
  b32 world_created;

  u32 seed;

  // game
  WcSettings settings;
  WcPlayer player;
  WcMode mode;
  WcBoot boot;
  WcMode settings_return;
  f32 day_time, time_scale, elapsed;
  WcInventory inv;
  WcCraft craft;
  WcSave save;
  HzHandleT(WcMobAsset) mob_asset;
  b32 mob_def_loaded;
  u32 selected;
  WcRayHit target;
  f32 break_cd, place_cd, attack_cd;
  i32 mine_x, mine_y, mine_z;
  f32 mine_progress; // seconds of mining on the targeted block
  f32 mine_frac;     // 0..1 of its hardness: the crosshair bar
  f32 mine_cd;       // seconds until the next tap (swing + sound) while mining
  f32 inv_click_cd;  // the inventory's right click and the crafting list cannot repeat faster than this
  f32 health, hurt_flash, regen_t;
  b32 dev_mode; // debug builds only (F6): fast mana, never saved
  b32 island;   // the trial island with a tribe (survival); creative is the endless sandbox
  b32 survival; // placing spends the bag's blocks; off is the creative mode
  // ui theme: the active device class's profile, from assets/ui_theme.hzt once loaded
  WcUiProfile theme;
  HzHandleT(WcUiThemeAsset) theme_asset;
  WcDeviceClass device, device_applied;
  b32 device_forced, theme_applied, theme_ready;
  b32 time_hold, sky_drag; // the sky panel: time stopped, the clock hand being dragged
  b32 show_debug, hide_hud, screenshot_requested;
  f32 eye_sky;
  f32 fps, fps_time;
  u32 fps_frames;
  f32 debug_timer;
  char *toast;
  f32 toast_t;
  b32 started;
  b32 spawn_ready; // the player's column and the start radius are meshed
  u32 ready_frames;
  // streaming budget inputs (main lane)
  u64 frame_t0;         // start of this frame's update
  f32 frame_period_ms;  // frame interval while not cpu-bound: the cadence of vsync, the browser or the gpu
  f32 frame_cpu_ms;     // last frame: update start to the end of its job phase
  f32 main_ms;          // main lane's update + render time
  f32 gpu_group_ms[WC_GPU_GROUP_COUNT]; // per stage, smoothed
  f32 gpu_ms;           // whole-frame gpu time, smoothed; 0 where gpu timers are unavailable
  WcWaterCell *water_q;
  u32 water_count;
  f32 water_timer;
  f32 step_dist;
  b32 was_in_water;
  f32 rain, wetness, snow, snow_cover, flash;
  f32 flash_timer, climate_timer, coldness, rain_target, weather_timer;
  u32 flash_pulses;
  b32 weather_frozen;
  Random rng;
  b32 auto_quality;
  f32 *perf_samples;
  u32 perf_count;
  f32 cpu_ms, cpu_max, cpu_accum, cpu_peak;
  u32 cpu_frames;
  b32 has_pending_above;
  f32 pending_above;
  char *error_text;
  char *debug_text;

  // retained ui state
  UIInteract_Slider *sliders;
  UIInteract_Dropdown *dropdowns;
  UIInteractAnim *button_anims;
  UIInteract_Modal new_world_modal;
  u32 inv_hover;
  OsCursor cursor;
  b32 test_play; // scripted runs play without grabbing the mouse
  WcTouch touch;
  f32 input_now; // the clock touch start times are on; a still finger sends no events to advance its own
  b32 touch_mode; // the last input was a touch: touch hud, no mouse lock
  b32 scripted;  // scripted runs keep the quality they were given
  b32 has_forced_seed;
  u32 forced_seed;
} WcGame;

// difficulty scales and the mobs.hzt definition, once per frame
void wc_mobs_tune(WcGame *g);
void wc_save_init(WcGame *g);
void wc_save_poll(WcGame *g);
void wc_save_update(WcGame *g, f32 dt);
void wc_save_begin_load(WcGame *g, b32 apply);
b32 wc_save_now(WcGame *g);
// sets the world, the player, the bag and the drops from a verified save and starts the world
void wc_game_apply_save(WcGame *g, WcSaveData *sd);
// the tribe and the powers: load the data, found the sanctuary, simulate; main lane
void wc_tribe_init(WcGame *g);
void wc_tribe_reset(WcGame *g);
void wc_tribe_update(WcGame *g, f32 dt);
void wc_power_cycle(WcGame *g);
// casts the selected power where the crosshair points; false when it cannot (mana, cooldown, no target)
b32 wc_power_cast(WcGame *g);
// the enemy camp: totem, guards, raids and the end of the game; main lane
void wc_camp_update(WcGame *g, f32 dt);
// block of the totem: hitting it hurts the camp instead of breaking it
b32 wc_camp_is_totem(const WcGame *g, i32 x, i32 y, i32 z);
void wc_camp_hit(WcGame *g, f32 damage);
// the ancient temples: built over a few frames, a right click on the relic opens one
void wc_temples_update(WcGame *g);
b32 wc_temple_interact(WcGame *g, i32 x, i32 y, i32 z);
// a water source that spreads like a placed one
void wc_water_source(WcGame *g, i32 x, i32 y, i32 z);
void wc_craft_init(WcGame *g);
void wc_craft_update(WcGame *g);
// ingredients in the bag and room for the result
b32 wc_craft_can(const WcGame *g, u32 i);
b32 wc_craft_make(WcGame *g, u32 i);
void wc_theme_init(WcGame *g);
void wc_theme_update(WcGame *g);
void wc_game_toast(WcGame *g, const char *text);
void wc_game_apply_settings(WcGame *g);
void wc_game_new_world(WcGame *g);
void wc_game_reset_inventory(WcGame *g);
// switches survival / creative and starts a fresh world on the title screen
void wc_game_set_survival(WcGame *g, b32 survival);
void wc_break_block(WcGame *g, WcRayHit h);
void wc_place_block(WcGame *g, WcRayHit h);
// one frame of health, regeneration, enemy simulation and damage taken
void wc_survival_update(WcGame *g, f32 dt);
// back to the spawn point with full health
void wc_game_die(WcGame *g);
// left click spent on an enemy in reach
b32 wc_player_attack(WcGame *g, WcV3d eye, v3 fwd);

// one playing frame of touch input: finger roles, stick, look, taps and buttons
void wc_touch_update(WcGame *g, f32 dt);
// drops every finger and toggle, for leaving play
void wc_touch_reset(WcTouch *t);
// touch devices are played in landscape; portrait shows a rotate prompt
b32 wc_touch_portrait(const WcGame *g);
b32 wc_touch_stick_active(const WcTouch *t);
// pushed to the rim while mostly forward, like minecraft's "sprint using the joystick"
b32 wc_touch_sprinting(const WcTouch *t);
// the sky panel and the time keys: creative mode, or the F3 debug view
b32 wc_sky_allowed(const WcGame *g);
void wc_game_set_hour(WcGame *g, f32 hour);
void wc_game_lock(WcGame *g);
void wc_game_set_mode(WcGame *g, WcMode m);
void wc_game_select(WcGame *g, u32 slot);
// clock text for a 0..1 day time (0 = 06:00)
String wc_clock_string(f32 day_time, Allocator *alloc);

// ui for every screen plus the hud; main lane, between ui_begin_frame and ui_end_frame
void wc_ui_frame(WcGame *g, f32 dt);

#endif
