#ifndef PS2_LIGHTMAP_AUDIT_H
#define PS2_LIGHTMAP_AUDIT_H
#ifdef PS2_GS_LIGHTMAP_CONTENT_AUDIT
#include <stddef.h>
_Static_assert(sizeof(unsigned int) == 4, "32-bit staged lightmap pixels required");
#include <string.h>
typedef struct {
    unsigned total, unique, duplicates, consecutive, ideal8_hits;
    unsigned bytes, unique_bytes, padded_bytes, pages, batches, invalid;
} ps2_lightmap_audit_t;
void PS2_LMAuditBeginBatch(void);
void PS2_LMAuditEndBatch(void);
void PS2_LMAuditObserve(int width, int height, const unsigned int *pixels);
void PS2_LMAuditFinishFrame(void);
const ps2_lightmap_audit_t *PS2_LMAuditGet(void);
#ifdef PS2_LIGHTMAP_AUDIT_IMPLEMENTATION
/* Identity is local to a synchronous batch of immutable staged pixels. */
#define PS2_LM_AUDIT_MAX 800
static struct {
    const unsigned int *pixels;
    unsigned int hash;
    int width, height;
} lm_audit_entries[PS2_LM_AUDIT_MAX];
static ps2_lightmap_audit_t lm_audit_current, lm_audit_last;
static int lm_audit_count, lm_audit_active, lm_audit_previous;
static int lm_audit_lru[8], lm_audit_lru_count;
static int lm_audit_x, lm_audit_y, lm_audit_row;
void PS2_LMAuditBeginBatch(void)
{
    if (lm_audit_active) lm_audit_current.invalid++;
    lm_audit_active = 1;
    lm_audit_count = lm_audit_lru_count = 0;
    lm_audit_previous = -1;
    lm_audit_x = lm_audit_y = lm_audit_row = 0;
    lm_audit_current.batches++;
}
void PS2_LMAuditEndBatch(void)
{
    lm_audit_active = 0;
    /* No staged pointer may be used after this batch. */
    lm_audit_count = lm_audit_lru_count = 0;
    lm_audit_previous = -1;
}
void PS2_LMAuditObserve(int width, int height, const unsigned int *pixels)
{
    unsigned int hash = 2166136261u;
    int i, id, texels, found = -1;
    if (!lm_audit_active || !pixels || width < 1 || width > 32 ||
        height < 1 || height > 32) {
        lm_audit_current.invalid++;
        return;
    }
    texels = width * height;
    lm_audit_current.total++;
    lm_audit_current.bytes += texels * 4;
    for (i = 0; i < texels; ++i) hash = (hash ^ pixels[i]) * 16777619u;
    for (id = 0; id < lm_audit_count; ++id)
        if (lm_audit_entries[id].hash == hash &&
            lm_audit_entries[id].width == width &&
            lm_audit_entries[id].height == height &&
            !memcmp(lm_audit_entries[id].pixels, pixels, texels * 4)) break;
    if (id == lm_audit_count) {
        int w = width + 2, h = height + 2;
        if (lm_audit_count == PS2_LM_AUDIT_MAX) {
            lm_audit_current.invalid++;
            return;
        }
        lm_audit_entries[id].pixels = pixels;
        lm_audit_entries[id].hash = hash;
        lm_audit_entries[id].width = width;
        lm_audit_entries[id].height = height;
        lm_audit_count++;
        lm_audit_current.unique++;
        lm_audit_current.unique_bytes += texels * 4;
        lm_audit_current.padded_bytes += w * h * 4;
        /* Deterministic next-fit shelves, unique maps in draw order, 1px gutter. */
        if (lm_audit_count == 1) lm_audit_current.pages++;
        if (lm_audit_x + w > 128) {
            lm_audit_y += lm_audit_row;
            lm_audit_x = lm_audit_row = 0;
        }
        if (lm_audit_y + h > 128) {
            lm_audit_current.pages++;
            lm_audit_x = lm_audit_y = lm_audit_row = 0;
        }
        lm_audit_x += w;
        if (h > lm_audit_row) lm_audit_row = h;
    } else {
        lm_audit_current.duplicates++;
        if (id == lm_audit_previous) lm_audit_current.consecutive++;
    }
    lm_audit_previous = id;
    /* Ideal content LRU: unrelated base uploads do not evict these 8 slots. */
    for (i = 0; i < lm_audit_lru_count; ++i)
        if (lm_audit_lru[i] == id) { found = i; break; }
    if (found >= 0) lm_audit_current.ideal8_hits++;
    else {
        if (lm_audit_lru_count < 8) lm_audit_lru_count++;
        found = lm_audit_lru_count - 1;
    }
    for (i = found; i > 0; --i) lm_audit_lru[i] = lm_audit_lru[i - 1];
    lm_audit_lru[0] = id;
}
void PS2_LMAuditFinishFrame(void)
{
    if (lm_audit_active) lm_audit_current.invalid++;
    lm_audit_last = lm_audit_current;
    memset(&lm_audit_current, 0, sizeof(lm_audit_current));
    PS2_LMAuditEndBatch();
}
const ps2_lightmap_audit_t *PS2_LMAuditGet(void) { return &lm_audit_last; }
#endif
#endif
#endif
