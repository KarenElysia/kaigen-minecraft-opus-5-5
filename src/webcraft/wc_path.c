#include "webcraft/wc_game.h"

// walking routes over the heightmap: A* on a grid of columns, steps up to 1, drops up to 3, no water

#define WC_PATH_NODES 700
#define WC_PATH_HASH 2048
#define WC_PATH_MAX_DROP 3

_Static_assert(WC_PATH_NODES < 65535, "node index fits u16");
hz_internal const i32 DX[8] = {1, -1, 0, 0, 1, 1, -1, -1};
hz_internal const i32 DZ[8] = {0, 0, 1, -1, 1, -1, 1, -1};

force_inline b32 wc_path_solid(const WcWorld *w, i32 x, i32 y, i32 z) {
  if (y < 0) return true;
  if (y >= WC_HEIGHT) return false;
  return wc_solid[wc_world_block(w, x, y, z)] == 1;
}

i32 wc_ground_y(const WcWorld *w, i32 x, i32 z, i32 y_hint) {
  i32 top = y_hint + 4;
  if (top > WC_HEIGHT - 4) top = WC_HEIGHT - 4;
  for (i32 y = top; y > y_hint - 8 && y > 0; y--) {
    if (!wc_path_solid(w, x, y, z)) continue;
    if (wc_path_solid(w, x, y + 1, z) || wc_path_solid(w, x, y + 2, z)) return -1;
    if (wc_world_block(w, x, y + 1, z) == B_WATER) return -1;
    return y + 1;
  }
  return -1;
}

typedef struct {
  i32 x, z, y;
  i32 parent;
  f32 g, f;
  b32 open;
} WcPathNode;

force_inline u32 wc_path_hash(i32 x, i32 z) {
  u32 h = (u32)x * 73856093u ^ (u32)z * 19349663u;
  return (h ^ (h >> 15)) & (WC_PATH_HASH - 1);
}

hz_internal i32 wc_path_lookup(const WcPathNode *nodes, const u16 *table, i32 x, i32 z) {
  for (u32 h = wc_path_hash(x, z);; h = (h + 1) & (WC_PATH_HASH - 1)) {
    u16 v = table[h];
    if (v == 0) return -1;
    if (nodes[v - 1].x == x && nodes[v - 1].z == z) return (i32)v - 1;
  }
}

hz_internal f32 wc_path_heuristic(i32 x, i32 z, i32 gx, i32 gz) {
  f32 dx = (f32)(x > gx ? x - gx : gx - x), dz = (f32)(z > gz ? z - gz : gz - z);
  return dx + dz - 0.586f * (dx < dz ? dx : dz); // octile distance
}

b32 wc_path_find(const WcWorld *w, i32 sx, i32 sy, i32 sz, i32 gx, i32 gz, WcPath *out) {
  out->len = 0;
  out->at = 0;
  TempAllocator tmp = tctx_temp_allocator_begin(NULL);
  WcPathNode *nodes = ALLOC_ARRAY(&tmp.allocator, WcPathNode, WC_PATH_NODES);
  u16 *table = ALLOC_ARRAY(&tmp.allocator, u16, WC_PATH_HASH);
  u32 count = 0;
  nodes[count++] = (WcPathNode){.x = sx, .z = sz, .y = sy, .parent = -1, .g = 0,
                                .f = wc_path_heuristic(sx, sz, gx, gz), .open = true};
  table[wc_path_hash(sx, sz)] = 1;
  i32 best = 0;
  f32 best_h = nodes[0].f;
  i32 goal = -1;
  while (goal < 0) {
    i32 cur = -1;
    f32 cf = 1e30f;
    for (u32 i = 0; i < count; i++)
      if (nodes[i].open && nodes[i].f < cf) {
        cf = nodes[i].f;
        cur = (i32)i;
      }
    if (cur < 0) break;
    nodes[cur].open = false;
    WcPathNode n = nodes[cur];
    f32 hn = wc_path_heuristic(n.x, n.z, gx, gz);
    if (hn < best_h) {
      best_h = hn;
      best = cur;
    }
    if (n.x == gx && n.z == gz) {
      goal = cur;
      break;
    }
    for (i32 k = 0; k < 8; k++) {
      i32 nx = n.x + DX[k], nz = n.z + DZ[k];
      i32 gy = wc_ground_y(w, nx, nz, n.y);
      if (gy < 0 || gy - n.y > 1 || n.y - gy > WC_PATH_MAX_DROP) continue;
      if (k >= 4) {
        // a diagonal needs both orthogonal neighbours walkable, so corners are not cut through walls
        i32 ay = wc_ground_y(w, n.x + DX[k], n.z, n.y), by = wc_ground_y(w, n.x, n.z + DZ[k], n.y);
        if (ay < 0 || by < 0 || ay - n.y > 1 || by - n.y > 1) continue;
      }
      f32 step = k >= 4 ? 1.414f : 1.0f;
      f32 g = n.g + step + (gy != n.y ? 0.3f : 0.0f);
      i32 found = wc_path_lookup(nodes, table, nx, nz);
      if (found >= 0) {
        if (g < nodes[found].g) {
          nodes[found].g = g;
          nodes[found].f = g + wc_path_heuristic(nx, nz, gx, gz);
          nodes[found].parent = cur;
          nodes[found].y = gy;
        }
        continue;
      }
      if (count >= WC_PATH_NODES) continue;
      nodes[count] = (WcPathNode){.x = nx, .z = nz, .y = gy, .parent = cur, .g = g,
                                  .f = g + wc_path_heuristic(nx, nz, gx, gz), .open = true};
      u32 h = wc_path_hash(nx, nz);
      while (table[h] != 0) h = (h + 1) & (WC_PATH_HASH - 1);
      table[h] = (u16)(count + 1);
      count++;
    }
  }
  i32 end = goal >= 0 ? goal : best;
  b32 ok = end > 0;
  if (ok) {
    // walk back to the start, then keep the first WC_PATH_MAX cells of the route
    u32 n = 0;
    for (i32 i = end; i > 0; i = nodes[i].parent) n++;
    u32 write = n;
    for (i32 i = end; i > 0; i = nodes[i].parent) {
      write--;
      if (write < WC_PATH_MAX) {
        out->x[write] = nodes[i].x;
        out->z[write] = nodes[i].z;
      }
    }
    out->len = n < WC_PATH_MAX ? n : WC_PATH_MAX;
  }
  tctx_temp_allocator_end(tmp);
  return ok;
}
