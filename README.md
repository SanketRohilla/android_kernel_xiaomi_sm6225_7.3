# Android Kernel for Xiaomi SM6225 (`tapas` / `topaz`) — Linux 7.3.8 GKI

Unified **Linux 7.3.8** Android Common Kernel (GKI + out-of-tree SM6225/Khaje platform drivers & Qualcomm techpacks) for **Redmi Note 12 4G (`tapas`)** and **Redmi Note 12 4G NFC (`topaz`)**.

---

## Highlights

- **Kernel Base:** AOSP ACK Linux **7.3.8** (`arm64`), built with **AOSP Clang `r584948c` (Clang 22.0.1 + LLD 22.0.1)**, **Full Clang LTO (`CONFIG_LTO_CLANG_FULL=y`)**, and **`-O2` (`CONFIG_CC_OPTIMIZE_FOR_PERFORMANCE=y`)**.
- **Dual Build Variants (GitHub Actions Manual Matrix):**
  - **`BakaSU` (`CONFIG_KSU=y`):** Integrated **BakaSU** (`v4.2.0-rc3`) with Tracepoint Syscall Redirect hooks & Multi-Manager support.
  - **`NoKSU` (`CONFIG_KSU=n`):** Clean unrooted / Magisk-compatible GKI image.
  - Both variants default to stealth `LOCALVERSION=-tapas-v1.0` (`uname -r` = `7.3.8-tapas-v1.0`).
- **ROM & Android Support:** Universal **Android 13 – 18+** AnyKernel3 installer packing **Stage 1** (`vendor_boot` modules + `modules.load` / `modules.load.recovery`) and **Stage 2** (`vendor_dlkm` unpadded `lz4hc,9` EROFS image).
- **Security & Performance:**
  - **Baseband-Guard** LSM (`BBG_ENABLED` accounted in `MAX_LSM_COUNT`)
  - **TCP BBR** (`DEFAULT_BBR`) + **FQ-CAKE** (`NET_SCH_CAKE`)
  - **MGLRU** (`CONFIG_LRU_GEN=y`, `CONFIG_LRU_GEN_ENABLED=y`)
  - **`schedutilmium` (`sugov_ext`) + `slim_walt`** CPUFreq governor
  - **Deep Sleep (`s2idle`) & Hardware Parity:** `qcom_wdt_core` `s2idle` watchdog suspend symmetry, `qcom_geni_serial` console/membase guards, `qcom-ngd-ctrl` QMI wait, `60/90/120 Hz` `dispparam` sync (`mi_disp_k73`), `ft3418_i2c` DT2W, and `topaz` NFC (`stm_nfc_i2c.ko`).

---

## Repository Layout

| Directory | Contents |
| :--- | :--- |
| `common/` | Linux 7.3.8 AOSP ACK GKI kernel source (`drivers/kernelsu` -> `../../BakaSU/kernel`) |
| `soc/` | SM6225 / Khaje SoC & board out-of-tree kernel modules (`140` `.ko`s) |
| `qcom-modules/` | Qualcomm techpack drivers (`qcom-modules/vendor/qcom/opensource`, 13 techpacks) |
| `vendor/` | Device-specific extras (`tapas-extra` incl. `stm_nfc_i2c.ko`, `xiaomi/adsprpc-515`) |
| `BakaSU/` | Vendored BakaSU kernel & manager source (`v4.2.0-rc3`) |
| `ci/` | CI build scripts, Kconfig fragments, AK3 template, module verification, and rebase docs |
| `.github/workflows/` | Manual `workflow_dispatch` Full Clang LTO dual-variant GitHub Actions workflow |

---

## Building & Maintenance Docs

- **CI Pipeline & Snapshot Instructions:** [README_CI.md](README_CI.md)
- **ACK `7.4` / `7.5`+ Upgrade & Porting Manifest:** [ci/docs/UPGRADE_MANIFEST.md](ci/docs/UPGRADE_MANIFEST.md)
- **Workflow:** `.github/workflows/build-tapas-738-lto.yml` (manual `workflow_dispatch`, uploads AnyKernel3 zips + `SHA256SUMS` as workflow artifacts — no automatic releases).
