# QEMU smoke

Boots the ES3C28P firmware's persisted-state path under Espressif
QEMU against fixture flash images carrying old data, and asserts on
the serial log. Runs in CI as the `qemu-smoke` job
(`.github/workflows/qemu-smoke.yml` in marketplace-muse-house,
which checks out the SDK at the overlay base commit, applies
`firmware/sdk-overlay/`, then builds and runs this).

## Why

The beta.30-38 reboot loops and the beta.36 pairing heap failure
were all found on a real board first. Two of them only trigger with
persisted state a fresh board does not have (beta.38: NVS
`intro_seen` present + PSRAM-stack wizard poll reading flash).
QEMU models the CPU, SPI flash, PSRAM and the cache-disable assert
(`esp_task_stack_is_sane_cache_disabled` is a software stack-address
check), so this class reproduces in CI with a pre-seeded flash
image. It does not model Wi-Fi, BLE, display, touch, audio or SD;
those stay board/HIL territory.

## What runs

`CONFIG_MUSE_QEMU_SMOKE` (overlay `devices/sdkconfig.muse-qemu-smoke`,
loaded after the ES3C28P overlay) swaps `app_run()` for
`qemu_smoke_run()` (`main/qemu_smoke.c`):

1. `config_store_init()` (the early persisted-state read).
2. Identity + glue start; the UI boot task refreshes the wizard RAM
   cache and skips the display build. Keeper stays blocked, so no
   radio is touched.
3. A PSRAM-stack task polls `muse_link_setup_wizard_state()` at
   4 Hz for 5 s -- the beta.38 crash shape -- then logs wizard
   markers, OTA image state, and the internal-heap
   snapshot, and `QEMU_SMOKE PASS`.

The runner asserts: PASS reached, no assert/panic, exactly one app
boot (a second boot is a reboot loop), internal heap >= 16 KiB free
/ >= 8 KiB largest (the heap_gate budget), and the fixture's
markers read back as written.

## Fixtures

`make_fixtures.py` builds NVS images with IDF's
`nvs_partition_gen.py` and otadata images directly:

| Fixture | Persisted state |
|---|---|
| `fresh` | erased NVS + otadata |
| `old-data` | paired older-firmware unit: `intro_seen`, `onboard_done`, `setup_complete`, saved Wi-Fi, fake device tokens |
| `incomplete-boot` | `intro_seen` + `wifi_setup_done` + incomplete-boot counter |
| `ota-pending` | otadata names ota_0 `PENDING_VERIFY` |

## Run locally

```sh
. "$IDF_PATH/export.sh"
python "$IDF_PATH/tools/idf_tools.py" install qemu-xtensa   # once
cd esp32
idf.py -B build-qemu-smoke -DIDF_TARGET=esp32s3 \
  -DSDKCONFIG=build-qemu-smoke/sdkconfig \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;devices/sdkconfig.muse;devices/sdkconfig.muse-lcdwiki-es3c28p;devices/sdkconfig.muse-qemu-smoke" \
  build
python tools/qemu-smoke/make_fixtures.py --out build-qemu-smoke/fixtures
python tools/qemu-smoke/run_qemu_smoke.py --build-dir build-qemu-smoke \
  --fixture-dir build-qemu-smoke/fixtures --fixture old-data
```

QEMU needs `libslirp.so.0` on the host (`apt install libslirp0`).

## Limits

- Heap is measured without Wi-Fi/BLE/UI running (261K free /
  168K largest at the smoke point on the beta.41 tree), so the 16K/8K
  budget catches gross internal-RAM bloat, not the pairing-time
  peak (beta.36). That peak still needs a board or HIL.
- OTA coverage is state read-back (pending-verify survives boot),
  not a full download/install cycle.
  Bootloader rollback is disabled in the smoke overlay: with it
  on, the bootloader rewrites otadata for NEW/PENDING images and
  Espressif QEMU (esp_develop_9.2.2) segfaults on that write.
- The battery/board ADC path is stubbed: esp_adc's calibration
  constructor polls the ADC done bit before app_main and QEMU's
  ADC never sets it.
- Never flash the smoke build on a real board: it never starts
  Wi-Fi, BLE or the UI.
