/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * Hotspot join termination, as pure decisions so the host tests can
 * pin them without FreeRTOS/Wi-Fi.
 *
 * The join deadline is armed at submit time, not when some worker
 * gets around to the join: wizardfix2 armed its 30 s wait only after
 * the worker had torn the AP/HTTP services down and saved the
 * credentials, so a worker blocked in any of those steps (httpd_stop
 * waits unboundedly for the HTTP thread in ESP-IDF) left the screen
 * on "Joining ..." forever -- a tester waited 5 minutes (2026-12-09).
 * Now two independent pollers (a dedicated watchdog task and the
 * hotspot worker) ask hotspot_join_decide() every 250 ms; expiry
 * terminates the join whether or not any Wi-Fi event, HTTP client,
 * keeper attempt, or join task ever makes progress. A generation
 * counter invalidates a join task that returns after the watchdog
 * already terminated its attempt, so it cannot clobber the result
 * or the restarted hotspot.
 */

/* Submit -> forced termination. Covers AP teardown, the keeper's
 * first 20 s join attempt, and one keeper retry after its 5 s
 * backoff; the join task's own poll gives up a little earlier so
 * this is the backstop, not the normal path. */
#define HOTSPOT_JOIN_WAIT_US (40LL * 1000 * 1000)

typedef enum {
    HOTSPOT_JOIN_WAIT,     /* still joining, deadline not reached */
    HOTSPOT_JOIN_SUCCEED,  /* deadline reached and the STA is on the network */
    HOTSPOT_JOIN_FAIL,     /* deadline reached and it is not */
    HOTSPOT_JOIN_IDLE,     /* not joining: nothing to terminate */
} hotspot_join_decision_t;

static inline int64_t hotspot_join_deadline_us(int64_t submit_us) {
    return submit_us + HOTSPOT_JOIN_WAIT_US;
}

static inline hotspot_join_decision_t hotspot_join_decide(
    bool connecting, int64_t deadline_us, int64_t now_us, bool connected) {
    if (!connecting) return HOTSPOT_JOIN_IDLE;
    if (deadline_us == 0 || now_us < deadline_us) return HOTSPOT_JOIN_WAIT;
    return connected ? HOTSPOT_JOIN_SUCCEED : HOTSPOT_JOIN_FAIL;
}

/* A join task may only finish the attempt it was spawned for, and
 * only while that attempt is still the connecting one. */
static inline bool hotspot_join_is_current(uint32_t attempt_gen,
                                           uint32_t current_gen,
                                           bool connecting) {
    return connecting && attempt_gen != 0 && attempt_gen == current_gen;
}

static inline int hotspot_join_seconds_left(int64_t deadline_us,
                                            int64_t now_us) {
    if (deadline_us == 0 || now_us >= deadline_us) return 0;
    return (int)((deadline_us - now_us + 999999) / 1000000);
}
