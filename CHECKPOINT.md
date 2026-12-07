# Linux 7.3.8 (`tapas` / `topaz`) Frozen Checkpoint — `v1.0-universal-freeze`

## Checkpoint Metadata
- **Tag:** `v1.0-universal-freeze`
- **Verified Kernel/CI Commit:** `5231cdb179a86d4a88224e3bf53d318c58adf008`
- **GitHub Actions Run:** [`47850371102`](https://github.com/SanketRohilla/android_kernel_xiaomi_sm6225_7.3/actions/runs/47850371102) (`Build 7.3.8 tapas/topaz Kernel (Full Clang LTO)`)
- **Kernel Release:** `7.3.8-tapas-v1.0` (`#1 SMP PREEMPT Mon Dec 7 15:44:43 UTC 2026 aarch64`)
- **Toolchain:** AOSP Clang `r584948c` (Clang 22.0.1 + LLD 22.0.1), Full Clang LTO (`CONFIG_LTO_CLANG_FULL=y`), `-O2`
- **Target Devices:** Xiaomi Redmi Note 12 4G (`tapas`) & NFC (`topaz`), SM6225 / Khaje
- **Verified Artifact SHA-256:**
  - `AnyKernel3-7.3.8-tapas-topaz-v1.0-BakaSU-FullLTO.zip`: `9bec82516130569bfff7f392be7870e7984991b8cbd209a70d009b2cfadba0f4`
  - `AnyKernel3-7.3.8-tapas-topaz-v1.0-NoKSU-FullLTO.zip`: `b1f2b45935a426368a53bb7f3a9a8987621e17edb605c8bacd019374ebd24d59`

---

## Verified Features & Fixes Included
1. **Universal AnyKernel3 & CI Packaging (`143089aef`):**
   - `Image` placed at AK3 ZIP root (`$AKHOME/Image`), removed cleanly after Step A (`boot`) before Step B (`vendor_boot`).
   - Step C (`vendor_dlkm` EROFS `vdlkm_tapas.img`) auto-unmounts `/vendor_dlkm` / `/mnt/vendor/vendor_dlkm` / `/vendor/lib/modules`, auto-resizes via `lptools_static` if needed, attempts `blockdev --setrw`, and falls back to super extent `dd` + `lptools map` + SHA-256 readback verification.
2. **Recovery Touchscreen Support (`f2a0736bd`):**
   - `stage1_modules.load.recovery` loads `xiaomi_touch.ko`, `focaltech_fts_i2c.ko`, `goodix_ts.ko`, `nt36xxx-i2c.ko`, and `synaptics_tcm_ts.ko` with matching `7.3.8-tapas-v1.0` vermagic (`/dev/input/event5` `fts_ts` verified in OrangeFox/TWRP recovery).
3. **`qcacld-3.0` Stability (`8516eb64e`):**
   - `ce_main.c`: returns `-EIO` on CE ring `write_index != sw_index` mismatch during `ce_init()` instead of `QDF_BUG(0)` kernel panic.
   - `dbglog_host.c`: rate-limited log + `-EMSGSIZE` drop on oversized fwlog/diag netlink payloads instead of `WARN_ON`.
4. **Universal Smoothness & ZRAM Defaults (`5231cdb17`):**
   - `schedutilmium` (`cpufreq_sugov_ext.c`): `down_rate_limit_us = 10000`
   - `mm/vmscan.c`: `vm_swappiness = 100`
   - `mm/swap_state.c`: `page_cluster = 0`
5. **Security & Hardware Parity:**
   - **BakaSU** (`u:r:ksu:s0`) + **Baseband-Guard** LSM under `Enforcing` SELinux (`avc: denied = 0`).
   - Verified on crDroid (`2b0b8b93`, slot `_a`): `303` modules loaded, zero `BUG:`/`Call Trace`/`QDF_BUG`/`WARNING:`, Touch + DT2W (`/proc/tp_gesture=1`) + Raise to Wake (`pickup Wakeup`), Wi-Fi (`-60` dBm), Audio (`bengal-idp-snd-card`), 120 Hz Display, `bmi3x0` + `tmd2755` sensors, 7 camera devices + flash/torch + fingerprint (`HAL deaths: 0`), and `s2idle` hardware deep sleep (`mem_sleep=[s2idle]`, `suspend_stats/success = 8` after USB unplug).

---

## Flash Instructions
> **Important:** Flash via **Recovery GUI** (OrangeFox/TWRP) or **`adb sideload`** so installer runs under `u:r:recovery:s0`. Baseband-Guard blocks raw block writes to `super` if invoked directly from an Android root shell/app.

1. Reboot into OrangeFox / TWRP recovery.
2. Flash `AnyKernel3-7.3.8-tapas-topaz-v1.0-BakaSU-FullLTO.zip` (or `-NoKSU-FullLTO.zip` for unrooted/Magisk) via Recovery GUI or `adb sideload`.
3. Confirm AK3 prints:
   - `Step A: Flashing kernel Image to boot_<slot>...`
   - `Step B: Swapping Stage 1 modules in vendor_boot_<slot>...`
   - `Step C: Flashing vdlkm_tapas.img to vendor_dlkm_<slot>...` + matching `readback sha256`
4. Reboot to system (or reboot recovery to verify Stage 1 recovery touch).

## Notes
- In Android userspace, `dmesg` logs `modprobe: Failed to load module kernel/mm/zsmalloc.ko: No such file or directory` harmlessly because `zsmalloc` is built into the GKI `Image` (`CONFIG_ZSMALLOC=y`); `/dev/block/zram0` initializes normally.
- If `vendor_dlkm_<slot>` is ever updated via fastbootd manually, run `fastboot flash vendor_dlkm_<slot> vdlkm_tapas.img`.
