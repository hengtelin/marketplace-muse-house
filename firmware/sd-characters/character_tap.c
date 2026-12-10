/* character_tap.c — see character_tap.h. */
#include "character_tap.h"

#include <stddef.h>

void tap_init(character_tap_t *s)
{
    if (!s) return;
    s->highlighted_card = -1;
    s->pending_card = -1;
    s->pending_release_ms = 0;
    s->pending_x = 0;
    s->pending_y = 0;
}

void tap_reset(character_tap_t *s)
{
    tap_init(s);
}

static int beyond_slop(const character_tap_t *s, int x, int y)
{
    int64_t dx = (int64_t)x - s->pending_x;
    int64_t dy = (int64_t)y - s->pending_y;
    return dx * dx + dy * dy > (int64_t)TAP_SLOP_PX * TAP_SLOP_PX;
}

tap_event_t tap_on_tap(character_tap_t *s, tap_context_t ctx,
                       int card_id, int x, int y, int64_t release_ms)
{
    int64_t dt;
    if (!s || card_id < 0) return TAP_EVENT_NONE;

    dt = release_ms - s->pending_release_ms; /* release-to-release */
    if (s->pending_card == card_id && dt >= 0 && dt <= TAP_DOUBLE_MS &&
        !beyond_slop(s, x, y)) {
        s->highlighted_card = card_id;
        s->pending_card = -1;
        return ctx == TAP_CTX_WIZARD ? TAP_EVENT_SELECT_ADVANCE
                                     : TAP_EVENT_SELECT_RETURN_FACE;
    }
    /* First tap, different card, expired window, or moved too far:
     * highlight this card and (re-)arm the pending tap on it. */
    s->highlighted_card = card_id;
    s->pending_card = card_id;
    s->pending_release_ms = release_ms;
    s->pending_x = x;
    s->pending_y = y;
    return TAP_EVENT_HIGHLIGHT;
}

tap_event_t tap_on_move(character_tap_t *s, int x, int y)
{
    if (!s || s->pending_card < 0) return TAP_EVENT_NONE;
    if (!beyond_slop(s, x, y)) return TAP_EVENT_NONE;
    s->pending_card = -1;
    return TAP_EVENT_CANCELLED;
}

tap_event_t tap_on_scroll(character_tap_t *s)
{
    if (!s || s->pending_card < 0) return TAP_EVENT_NONE;
    s->pending_card = -1;
    return TAP_EVENT_CANCELLED;
}

tap_event_t tap_tick(character_tap_t *s, int64_t now_ms)
{
    if (!s || s->pending_card < 0) return TAP_EVENT_NONE;
    if (now_ms - s->pending_release_ms > TAP_DOUBLE_MS) {
        s->pending_card = -1;
        return TAP_EVENT_CANCELLED;
    }
    return TAP_EVENT_NONE;
}

tap_done_t tap_done_action(const character_tap_t *s, int *card_out)
{
    if (!s || s->highlighted_card < 0) return TAP_DONE_KEEP;
    if (card_out) *card_out = s->highlighted_card;
    return TAP_DONE_SELECT;
}
