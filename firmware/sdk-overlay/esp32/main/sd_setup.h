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

/*
 * Boot-time SD setup import (group firmware): one temporary mount of the
 * microSD card imports token.txt (maker SDK token -> NVS), wifi.txt, and
 * /characters/ *.mchar SD-loaded characters (registry published
 * before the UI task is signalled; see muse_sd_character.h)
 * (SSID + password -> saved networks), then unmounts so the SD music
 * player can mount the card lazily later. Both files stay on the card;
 * imports are idempotent and a changed file overwrites. Safe with no
 * card. Call after config_store_init()/wifi_known_init() and before
 * identity_init().
 */
void sd_setup_import_from_sd(void);
