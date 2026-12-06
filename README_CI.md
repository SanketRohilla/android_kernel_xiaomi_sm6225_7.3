# `7.3.8-tapas` — Full Clang LTO (`-O2`) Dual-Variant CI & Snapshot Guide

Target GitHub repository: **`https://github.com/SanketRohilla/android_kernel_xiaomi_sm6225_7.3`** (Public repo -> 16 GB RAM free GitHub-hosted `ubuntu-24.04` runners + 24 GB swapfile = 40 GB virtual memory for Full Clang LTO + `pahole` BTF).

## 1. Exact Verified Toolchain Versions
- **Compiler / Linker:** Android Clang `r584948c` (`clang 22.0.1` + `LLD 22.0.1`, commit `2d65e4108033380e6fe8e08b1f1826cd2bfb0c99`)
- **BTF / DWARF:** `pahole v1.27` (`kernel/prebuilts/build-tools`)
- **Make:** `GNU Make 4.3` (first in `PATH` for OOT module builds)
- **EROFS / AVB:** `mkfs.erofs 1.8.3` (`lz4hc,9` unpadded), `fsck.erofs`, `avbtool 1.4.0`
- **Root / LSM:** `BakaSU` (`v4.2.0-rc3-8b98ae91`) + `Baseband-Guard` (`160e14f2`, `BBG_ENABLED` in `MAX_LSM_COUNT`)
- **Topaz NFC:** `stm_nfc_i2c.ko` (`of:N*T*Cst,st21nfc`) compiled out-of-tree in `vendor/tapas-extra/`

---

## 2. CI Behavior (Manual `workflow_dispatch` + Artifacts Only)
- **No automatic tag triggers & No GitHub Releases:** Pushing a branch or snapshot tag (`v7.3.8-tapas-snapshot`) **only** snapshots source code on GitHub without triggering CI or creating a public release.
- **Dual Parallel Matrix (`variant: both` [default]):**
  1. **`bakasu` job:** `CONFIG_KSU=y` -> uploads artifact `tapas-topaz-7.3.8-bakasu-fulllto` containing `AnyKernel3-7.3.8-tapas-topaz-v1.0-BakaSU-FullLTO.zip` + `SHA256SUMS`.
  2. **`noksu` job:** `CONFIG_KSU=n` (unrooted / Magisk users) -> uploads artifact `tapas-topaz-7.3.8-noksu-fulllto` containing `AnyKernel3-7.3.8-tapas-topaz-v1.0-NoKSU-FullLTO.zip` + `SHA256SUMS`.
- **Default `localversion`:** `-tapas-v1.0` (`uname -r` = `7.3.8-tapas-v1.0`, clean `-ksu` omission for stealth on both variants).
- Both variants compile with `CONFIG_LTO_CLANG_FULL=y` (or `thin`), `CONFIG_CC_OPTIMIZE_FOR_PERFORMANCE=y` (`-O2`), `CONFIG_BBG=y`, `CONFIG_TCP_CONG_BBR=y` (`DEFAULT_BBR`), `CONFIG_NET_SCH_CAKE=y`, and `CONFIG_LRU_GEN=y` (`MGLRU`).

---

## 3. Unified Push & Snapshot Tag Commands (Copy-Paste When Ready)

Assemble a clean, build-artifact-free staging clone of `SanketRohilla/android_kernel_xiaomi_sm6225_7.3` (without altering your working `$K73` local git repos), commit branch `tapas-7.3.8`, create annotated snapshot tag `v7.3.8-tapas-snapshot`, and push cleanly:

```bash
export K73=/path/to/local/k73
export CI_DIR=/path/to/local/github_ci_tapas_738
export STAGE=/tmp/push_sm6225_738

rm -rf "$STAGE" && mkdir -p "$STAGE"
cd "$STAGE"
git init -b tapas-7.3.8

# Copy workflow, gitignore, README, and ci/ helpers cleanly
cp -a "$CI_DIR/.github" "$STAGE/"
cp -a "$CI_DIR/.gitignore" "$CI_DIR/README_CI.md" "$STAGE/"
mkdir -p "$STAGE/ci"
cp -a "$CI_DIR"/{scripts,assets,ak3_template,docs} "$STAGE/ci/"

# Rsync clean source trees (no nested .git or build artifacts)
rsync -a --exclude='.git' "$K73/ws/common/" "$STAGE/common/"
rsync -a --exclude='.git' --exclude='*.o' --exclude='*.ko' --exclude='*.mod' \
  --exclude='*.mod.c' --exclude='.*.cmd' --exclude='modules.order' \
  --exclude='Module.symvers' --exclude='.tmp*' --exclude='gen/autoconf*' \
  "$K73/soc/" "$STAGE/soc/"
rsync -a --exclude='.git' --exclude='*.o' --exclude='*.ko' --exclude='*.mod' \
  --exclude='*.mod.c' --exclude='.*.cmd' --exclude='modules.order' \
  --exclude='Module.symvers' --exclude='.module-common.o' \
  "$K73/vendor/" "$STAGE/vendor/"
mkdir -p "$STAGE/qcom-modules/vendor/qcom"
rsync -a --exclude='.git' --exclude='*.o' --exclude='*.ko' --exclude='*.mod' \
  --exclude='*.mod.c' --exclude='.*.cmd' --exclude='modules.order' \
  --exclude='Module.symvers' \
  "$K73/qcom-modules/vendor/qcom/opensource/" "$STAGE/qcom-modules/vendor/qcom/opensource/"
rsync -a --exclude='.git' "$K73/BakaSU/" "$STAGE/BakaSU/"

# Commit & tag rollback snapshot
git add -A
git commit -m "tapas/topaz: Linux 7.3.8 GKI + OOT (BakaSU, BBG, BBR, MGLRU, topaz NFC) + FullLTO CI"
git tag -a v7.3.8-tapas-snapshot -m "Verified 7.3.8-tapas-ksu-v1.0 (#13) local baseline + AK3 + FullLTO CI"

# Push branch + snapshot tag to SanketRohilla/android_kernel_xiaomi_sm6225_7.3 (NO release created)
git remote add origin https://github.com/SanketRohilla/android_kernel_xiaomi_sm6225_7.3.git
git push -u origin tapas-7.3.8
git push origin tapas-7.3.8:main
git push origin refs/tags/v7.3.8-tapas-snapshot
```

### Trigger Full Clang LTO Dual-Zip Build
1. Open `https://github.com/SanketRohilla/android_kernel_xiaomi_sm6225_7.3/actions`
2. Select **`Build 7.3.8 tapas/topaz Kernel (Full Clang LTO)`** -> **`Run workflow`**
3. Keep `variant: both`, `lto_mode: full`, `localversion: -tapas-v1.0` -> **`Run workflow`**.
4. Download both zips from the run's **Artifacts** section (`tapas-topaz-7.3.8-bakasu-fulllto` and `tapas-topaz-7.3.8-noksu-fulllto`).
