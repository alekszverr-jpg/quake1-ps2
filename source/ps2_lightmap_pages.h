#ifndef PS2_LIGHTMAP_PAGES_H
#define PS2_LIGHTMAP_PAGES_H
#include <string.h>
#define PS2_LM_PAGE_SIZE 128
#define PS2_LM_PAGE_MAX 800
typedef struct {
    const unsigned int *pixels;
    int page, x, y, width, height;
} ps2_lm_page_rect_t;
typedef struct {
    ps2_lm_page_rect_t rect[PS2_LM_PAGE_MAX];
    int count, pages, cursor_x, cursor_y, row_height, failed;
} ps2_lm_page_plan_t;
static int PS2_LMPagesBegin(ps2_lm_page_plan_t *p, int count)
{
    if (count < 0 || count > PS2_LM_PAGE_MAX) { p->failed = 1; return 0; }
    p->count = count; p->pages = 0; p->failed = 0;
    p->cursor_x = p->cursor_y = p->row_height = 0;
    memset(p->rect, 0, count * sizeof(p->rect[0]));
    return 1;
}
static int PS2_LMPagesAdd(ps2_lm_page_plan_t *p, int index, int w, int h,
    const unsigned int *pixels)
{
    ps2_lm_page_rect_t *r;
    int pw, ph;
    if (p->failed || index < 0 || index >= p->count || !pixels ||
        w < 1 || w > 32 || h < 1 || h > 32 || p->rect[index].pixels) {
        p->failed = 1; return 0;
    }
    pw = w + 2; ph = h + 2;
    if (!p->pages) p->pages = 1;
    if (p->cursor_x + pw > PS2_LM_PAGE_SIZE) {
        p->cursor_y += p->row_height; p->cursor_x = p->row_height = 0;
    }
    if (p->cursor_y + ph > PS2_LM_PAGE_SIZE) {
        p->pages++; p->cursor_x = p->cursor_y = p->row_height = 0;
    }
    r = &p->rect[index]; r->pixels = pixels; r->width = w; r->height = h;
    r->page = p->pages - 1; r->x = p->cursor_x + 1; r->y = p->cursor_y + 1;
    p->cursor_x += pw; if (ph > p->row_height) p->row_height = ph;
    return 1;
}
static int PS2_LMPagesFill(const ps2_lm_page_plan_t *p, int page,
    unsigned int *destination)
{
    int i, x, y;
    if (p->failed || page < 0 || page >= p->pages || !destination) return 0;
    memset(destination, 0, PS2_LM_PAGE_SIZE * PS2_LM_PAGE_SIZE * sizeof(*destination));
    for (i = 0; i < p->count; ++i) {
        const ps2_lm_page_rect_t *r = &p->rect[i];
        if (!r->pixels || r->page != page) continue;
        #ifdef PS2_GS_LIGHTMAP_PAGES_FAST
        /* Preserve identical page bytes, copying rows instead of branching per texel. */
        for (y = 0; y < r->height; ++y) {
            unsigned int *row = destination + (r->y + y) * PS2_LM_PAGE_SIZE + r->x;
            const unsigned int *source = r->pixels + y * r->width;
            memcpy(row, source, r->width * sizeof(*row));
            row[-1] = source[0]; row[r->width] = source[r->width - 1];
        }
        memcpy(destination + (r->y - 1) * PS2_LM_PAGE_SIZE + r->x - 1,
            destination + r->y * PS2_LM_PAGE_SIZE + r->x - 1,
            (r->width + 2) * sizeof(*destination));
        memcpy(destination + (r->y + r->height) * PS2_LM_PAGE_SIZE + r->x - 1,
            destination + (r->y + r->height - 1) * PS2_LM_PAGE_SIZE + r->x - 1,
            (r->width + 2) * sizeof(*destination));
        #else
        for (y = -1; y <= r->height; ++y) {
            int sy = y < 0 ? 0 : (y >= r->height ? r->height - 1 : y);
            for (x = -1; x <= r->width; ++x) {
                int sx = x < 0 ? 0 : (x >= r->width ? r->width - 1 : x);
                destination[(r->y + y) * PS2_LM_PAGE_SIZE + r->x + x] =
                    r->pixels[sy * r->width + sx];
            }
        }
        #endif
    }
    return 1;
}
#endif
