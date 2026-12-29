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

/* QEMU smoke boot (CONFIG_MUSE_QEMU_SMOKE): run the persisted-state
 * boot path -- NVS config and the wizard RAM cache --
 * without the radio/UI hardware QEMU does not model, poll wizard
 * state from a PSRAM-stack task (the beta.38 crash shape), log
 * QEMU_SMOKE markers for tools/qemu-smoke/run_qemu_smoke.py, then
 * idle. Never returns. CI only; never ship this build. */
void qemu_smoke_run(void);
