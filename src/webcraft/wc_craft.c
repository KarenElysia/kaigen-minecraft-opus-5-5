#include "webcraft/wc_game.h"

// crafting: recipes come from assets/recipes.hzt, resolved to block ids once the asset has loaded

hz_internal u16 wc_block_by_label(StringBlob *name) {
  String s = cstr_to_str(string_blob_get(name));
  for (u32 id = 1; id < B_COUNT; id++)
    if (str_equal(s, cstr_to_str(wc_block_label[id]))) return (u16)id;
  for (u32 id = WC_ITEM_FIRST; id < WC_ITEM_END; id++)
    if (str_equal(s, cstr_to_str(wc_item_label(id)))) return (u16)id;
  return 0;
}

void wc_craft_init(WcGame *g) { g->craft.asset = asset_load(WcRecipeAsset, g->assets, .path = "recipes.hzt"); }

void wc_craft_update(WcGame *g) {
  WcCraft *c = &g->craft;
  if (c->resolved || !asset_is_ready(g->assets, c->asset)) return;
  c->resolved = true;
  WcRecipeAsset *asset = asset_get(g->assets, c->asset, WcRecipeAsset);
  if (!asset) return;
  Array(WcRecipe) in = blob_array_get(WcRecipe, &asset->recipes);
  for (u32 i = 0; i < in.len && c->count < WC_MAX_RECIPES; i++) {
    WcRecipe *r = &in.items[i];
    WcRecipeRt rt = {.out = wc_block_by_label(&r->out), .out_count = (u16)r->out_count};
    StringBlob *names[WC_RECIPE_INPUTS] = {&r->a, &r->b, &r->c};
    u32 counts[WC_RECIPE_INPUTS] = {r->a_count, r->b_count, r->c_count};
    b32 ok = rt.out != 0;
    for (u32 k = 0; k < WC_RECIPE_INPUTS; k++) {
      String n = cstr_to_str(string_blob_get(names[k]));
      if (str_equal(n, STR_FROM_CSTR("-"))) continue;
      rt.in[k] = (WcSlot){wc_block_by_label(names[k]), (u16)counts[k]};
      if (rt.in[k].item == 0) ok = false;
    }
    if (ok) c->items[c->count++] = rt;
    else log_warn("recipes: recipe % names an unknown block", fmt_u32(i));
  }
}

// ingredients in the bag and room for the result
b32 wc_craft_can(const WcGame *g, u32 i) {
  if (i >= g->craft.count) return false;
  WcInventory tmp = g->inv;
  const WcRecipeRt *r = &g->craft.items[i];
  for (u32 k = 0; k < WC_RECIPE_INPUTS; k++)
    if (r->in[k].item && !wc_inv_take(&tmp, r->in[k].item, r->in[k].count)) return false;
  return wc_inv_add(&tmp, r->out, r->out_count) == 0;
}

b32 wc_craft_make(WcGame *g, u32 i) {
  if (!wc_craft_can(g, i)) return false;
  const WcRecipeRt *r = &g->craft.items[i];
  for (u32 k = 0; k < WC_RECIPE_INPUTS; k++)
    if (r->in[k].item) wc_inv_take(&g->inv, r->in[k].item, r->in[k].count);
  wc_inv_add(&g->inv, r->out, r->out_count);
  return true;
}
