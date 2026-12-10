/* character_tap.h — double-tap-to-select gesture for character cards.
 *
 * Pure state machine, no UI/ESP-IDF dependencies. The caller feeds
 * tap / move / scroll / tick events with a monotonic millisecond
 * clock and card ids of its choosing (>= 0; -1 means "no card").
 *
 * Timing is RELEASE-to-RELEASE, precisely: tap_on_tap() is called
 * when a tap completes (touch released), and its timestamp
 * argument is that release time. A double tap selects iff
 *     second_release_ms - first_release_ms <= 400   (inclusive)
 * on the same card, with the second release point within 12 px
 * (Euclidean) of the first release point, and no scroll/drag
 * cancel in between. Press times and press durations never enter
 * the calculation; the caller must not pass press or
 * click-dispatch times.
 *
 * Behaviour:
 *   - First tap (release) on a card: highlight only
 *     (TAP_EVENT_HIGHLIGHT), and arm a pending tap stamped with
 *     that release time/point.
 *   - Second release on the SAME card within the window above:
 *     select. The event is distinct per caller context —
 *     TAP_EVENT_SELECT_RETURN_FACE in Settings (go back to the
 *     face), TAP_EVENT_SELECT_ADVANCE in the setup wizard (move
 *     to the next step).
 *   - Tap on a different card: highlight that card and re-arm the
 *     pending tap on it (the old pending tap is discarded).
 *   - Pending tap expires once now - first_release_ms > 400
 *     (tap_tick / next event); the highlight stays.
 *   - Explicit cancel: tap_on_scroll() (grid scrolled / scroll
 *     gesture started) or tap_on_move() dragging more than 12 px
 *     from the pending release point cancels the pending tap
 *     (TAP_EVENT_CANCELLED; highlight stays). The caller must
 *     feed these from its scroll/drag events — a scroll drag
 *     produces no tap event to cancel with — and must not deliver
 *     a tap event for a touch that scrolled/dragged.
 *   - Scroll/drag cancels the pending tap only; the highlight
 *     PERSISTS across scrolling, so Done can still complete the
 *     highlighted choice after scrolling to it (deliberate).
 *   - tap_reset() clears highlight + pending; call it on page
 *     entry/exit and grid rebuild (not on scroll).
 *   - After a selection the pending tap is cleared, so a rapid
 *     third tap is a fresh highlight, not another selection.
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TAP_DOUBLE_MS   400  /* release-to-release, inclusive */
#define TAP_SLOP_PX     12

typedef enum {
    TAP_CTX_SETTINGS = 0,  /* selection returns to the face */
    TAP_CTX_WIZARD   = 1   /* selection advances the wizard */
} tap_context_t;

typedef enum {
    TAP_EVENT_NONE = 0,
    TAP_EVENT_HIGHLIGHT,
    TAP_EVENT_SELECT_RETURN_FACE,  /* Settings context */
    TAP_EVENT_SELECT_ADVANCE,      /* wizard context */
    TAP_EVENT_CANCELLED            /* pending tap cancelled by drag/scroll */
} tap_event_t;

typedef struct {
    int     highlighted_card;  /* -1 = none */
    int     pending_card;      /* -1 = no pending tap */
    int64_t pending_release_ms; /* release time of the pending tap */
    int     pending_x, pending_y;
} character_tap_t;

void tap_init(character_tap_t *s);
/* Clear highlight + pending. Call on page entry/exit and grid
 * rebuild. Scroll does NOT reset: it cancels the pending tap
 * and leaves the highlight for the Done fallback. */
void tap_reset(character_tap_t *s);

/* A completed tap on card_id released at (x,y); release_ms is
 * the touch-RELEASE time (monotonic ms), not the press time.
 * Selects iff this is the second release on the same card with
 * release_ms - first_release_ms <= TAP_DOUBLE_MS. */
tap_event_t tap_on_tap(character_tap_t *s, tap_context_t ctx,
                       int card_id, int x, int y, int64_t release_ms);

/* Explicit drag cancel: pointer moved to (x,y) while touching.
 * Cancels the pending tap if it moved more than TAP_SLOP_PX
 * from the pending release point. */
tap_event_t tap_on_move(character_tap_t *s, int x, int y);

/* Explicit scroll cancel: the card grid scrolled (or a scroll
 * gesture / scroll momentum started). */
tap_event_t tap_on_scroll(character_tap_t *s);

/* Periodic tick: expires a stale pending tap. Returns
 * TAP_EVENT_CANCELLED if one expired, else TAP_EVENT_NONE.
 * Expiry is not required for correctness — tap_on_tap checks the
 * window itself — it just lets the UI drop pending affordances. */
tap_event_t tap_tick(character_tap_t *s, int64_t now_ms);

/* Done / Keep-current button decision. TAP_DONE_SELECT (with
 * *card_out set) iff a card is highlighted: select that card.
 * Otherwise TAP_DONE_KEEP: the caller must write NOTHING (no
 * selection save at all) and just leave the page — re-applying
 * the effective character would erase a retained saved SD
 * selection whose card is missing. */
typedef enum {
    TAP_DONE_KEEP = 0,  /* no highlight: write nothing, just leave */
    TAP_DONE_SELECT     /* highlighted card: select *card_out */
} tap_done_t;
tap_done_t tap_done_action(const character_tap_t *s, int *card_out);

#ifdef __cplusplus
}
#endif
