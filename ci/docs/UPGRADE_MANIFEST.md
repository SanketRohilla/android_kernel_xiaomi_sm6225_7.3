# `7.3.8-tapas` ACK Upgrade & Maintenance Manifest (`7.4` / `7.5`+)

This document records every in-tree commit (`k73/ws/common`) and every out-of-tree fix across `soc`, `oplus-modules`, `tapas-extra`, `adsprpc-515`, and `stm_nfc_i2c` (`topaz` NFC) so future AOSP ACK (`7.4`/`7.5`+) rebases or merges preserve 100% of `tapas` / `topaz` functionality.

---

## 1. In-Tree Custom Commits (`k73/ws/common`, branch `tapas-7.3.8`)

Exported cleanly as numbered `git format-patch` patches in `docs/ack_rebase_patches/`:

| Patch | Commit | Subject | Files Touched | Reason & ACK `7.4`/`7.5` Rebase Disposition |
| :--- | :--- | :--- | :--- | :--- |
| `0001` | `69a5366ca` | `tapas: port SM6225 core fixes, bengal/khaje drivers, and KernelSU to android18-7.3` | 23 files (`net/qrtr/af_qrtr.c`, `drivers/misc/fastrpc.c`, `drivers/usb/dwc3/gadget.c`, `drivers/remoteproc/qcom_q6v5_pas.c`, `drivers/mailbox/qcom-apcs-ipc-mailbox.c`, `drivers/of/property.c`, `drivers/thermal/thermal_of.c`, `drivers/clk/qcom/clk-smd-rpm.c`, `drivers/interconnect/qcom/*`, `include/dt-bindings/interconnect/qcom,bengal.h`, `kernel/power/wakelock.c`, `security/selinux/include/security.h`, `drivers/cpufreq/cpufreq.c`, `drivers/Kconfig`, `drivers/Makefile`, `drivers/kernelsu`) | Core SM6225/Khaje bring-up: QRTR `kernel_ns=true`, FastRPC `qcom,msm-fastrpc-compute-cb`/RPMSG, DWC3 gadget soft-reset skip, Khaje ADSP/CDSP/MPSS rproc, Bengal APCS/RPM clocks/interconnect, `io-channel` optional, `socd` thermal `count<=0`, `wakelock_untimed_ms`, SELinux netlink xperm bypass, `"walt"` governor alias. **KEEP** across ACK upgrades (check if `drivers/kernelsu` symlink needs re-pointing). |
| `0002` | `039cfbe4d` | `tapas: fix GENI serial suspend, ASoC dummy_dma_open, and ZRAM max_comp_streams` | `drivers/tty/serial/qcom_geni_serial.c`, `sound/soc/soc-utils.c`, `drivers/block/zram/zram_drv.{h,c}` | Deep sleep GENI serial resume guard (`uart_console_registered`), `dummy_dma_hardware` for Android ASoC `dummy_platform`, ZRAM `max_comp_streams` sysfs compat for `libfs_mgr`. **KEEP** unless Google upstream adds `max_comp_streams` or fixes GENI console resume. |
| `0003` | `20f7e257c` | `tapas: map GENI membase before reading proto in probe` | `drivers/tty/serial/qcom_geni_serial.c` | Maps `uport->membase` before `geni_se_read_proto` and skips non-UART GENI SE ports (`4a90000.qcom,qup_uart` `proto=3`) with `-ENODEV` so `s2idle` succeeds cleanly. **KEEP** (verify if merged upstream). |
| `0004` | `08c3076af` | `tapas: port schedutilmium and slim_walt to Linux 7.3` | `drivers/cpufreq/Kconfig`, `drivers/cpufreq/cpufreq.c`, `kernel/sched/{Makefile,cpufreq_schedutil.c,cpufreq_sugov_ext.c,slim_walt.*,sugov_ext*.h}` | Ports Xiaomi/WALT `schedutilmium` (`sugov_ext`) governor + `slim_walt` (`up_rate_limit_us=500`, `down_rate_limit_us=1000`). **KEEP** (note: check `cpufreq_driver_adjust_perf` / `map_util_freq` API changes on `7.4`/`7.5`). |
| `0005` | `126167333` | `tapas: port psci_idle_resched, sync_file_info, binder_debug_off, and erofs_worker_prio` | `drivers/cpuidle/cpuidle-psci.c`, `drivers/dma-buf/sync_file.c`, `drivers/android/binder{,_alloc}.c`, `fs/erofs/zdata.c` | Smoothness & UI latency: `need_resched()` bailouts in PSCI idle, `omit_names=Y` stack `sync_file_ioctl_fence_info()`, compiled-out `binder_debug` overhead, `z_erofs_worker_prio=3` (`SCHED_FIFO`). **KEEP**. |
| `0006` | `481f0a76b` | `tapas-7.3.8: integrate Baseband-Guard LSM and BakaSU` | `security/baseband-guard/*`, `security/Kconfig`, `security/Makefile`, `drivers/kernelsu` | Integrates `Baseband-Guard` (`160e14f2`) and switches `drivers/kernelsu` symlink to `BakaSU` (`v4.2.0-rc3-8b98ae91`). **KEEP** (note: update `BakaSU` / `baseband-guard` independently or re-apply cleanly; on `NoKSU` builds `CONFIG_KSU=n` disables BakaSU). |
| `0007` | `972a848ef` | `tapas-7.3.8: dedup idreg_feat_maps in arm64/kvm/config.c` | `arch/arm64/kvm/config.c` | `v7.3.8` merge conflict fixup (removes duplicate `idreg_feat_maps` block). **DROP** when rebasing cleanly onto a new ACK `7.4`/`7.5` branch. |
| `0008` | `b88eb665e` | `tapas-7.3.8: keep Android ufshcd.h definitions in ufshcd-priv.h` | `drivers/ufs/core/ufshcd-priv.h` | `v7.3.8` merge conflict fixup (removes redundant `ufshcd_rpm_resume_and_get` duplicate). **DROP** on fresh ACK `7.4`/`7.5` rebase. |
| `0009` | `d76b3cc10` | `tapas-7.3.8: align ext.c and core.c with v7.3.8 enum snt_e` | `kernel/sched/core.c`, `kernel/sched/ext/ext.c` | `v7.3.8` merge conflict fixup (`sched_ext` upstream sync). **DROP** on fresh ACK `7.4`/`7.5` rebase. |
| `0010` | `cce94ce2a` | `tapas-7.3.8: merge v7.3.8 ring_buffer.c cleanly onto Android ring_buffer_capacity` | `kernel/trace/ring_buffer.c` | `v7.3.8` merge conflict fixup. **DROP** on fresh ACK `7.4`/`7.5` rebase. |
| `0011` | `160e14f22` | `tapas: count BBG in MAX_LSM_COUNT and disable writable icc debugfs client` | `include/linux/lsm_count.h`, `drivers/interconnect/debugfs-client.c` | Adds `BBG_ENABLED` to `MAX_LSM_COUNT` so `baseband_guard` is not dropped by `lsm_init.c`, and disables `#define INTERCONNECT_ALLOW_WRITE_DEBUGFS` so `debugfs_create_str(..., 0600)` emits zero boot `WARNING:`s. **KEEP** (verify `include/linux/lsm_count.h` & `debugfs-client.c` on ACK `7.4`/`7.5`). |

---

## 2. Out-of-Tree (OOT) Module Fixes Inventory

### A. `k73/soc` (140 modules)
- **Clock / Syscore / IRQ / Thermal / KABI (`Linux 7.3` port):**
  - `drivers/clk/qcom/*` (`common.h`, `common.c`, `clk-dummy.c`, `clk-smd-rpm.c`, `clk-rpmh.c`, `clk-spmi-pmic-div.c`, `virtio_clk.c`, `clk-regmap-divider.c`, `clk-alpha-pll.c`): removed `.round_rate`, `CLK_DONT_HOLD_STATE`, `clk_sync_state`.
  - `drivers/pinctrl/qcom/pinctrl-msm.c`, `drivers/soc/qcom/qcom_cpu_vendor_hooks.c`: `register_syscore` + `struct syscore`.
  - `drivers/irqchip/qcom-mpm.c`, `drivers/firmware/qcom/qcom_scm.c`, `drivers/soc/qcom/smp2p.c`, `drivers/spmi/spmi-pmic-arb.c`: `of_fwnode_handle`, `irq_domain_create_linear`.
  - `drivers/ufs/host/{ufs-qcom-trace.h,ufs-qcom.c,ufs-qcom-mi.c}`, `drivers/soc/qcom/qcom_aoss.c`: `struct scsi_cmnd *cmd`, `devm_thermal_of_child_cooling_device_register`.
  - `drivers/rpmsg/{qcom_glink_native.c,qcom_smd.c}`, `drivers/usb/typec/tcpc/tcpci_timer.c`, `drivers/usb/typec/ucsi/ucsi_qti_glink.c`, `drivers/uio/msm_sharedmem/msm_sharedmem.c`, `drivers/dma-buf/heaps/qcom_{sg_ops,system_heap}.c`.
  - `drivers/power/supply/{nopmi_chg.c,sm5602_fg.c,bq2589x_charger.c}` + `pd_policy_manager`/`rt_pd_manager`: `strscpy`, `MODULE_IMPORT_NS("IIO_CONSUMER")`, dropped spurious `IRQF_ONESHOT` on hard-IRQ, demoted repetitive `pr_info` spam to `pr_debug`.
- **IOMMU / Memory / Warnings:**
  - `drivers/iommu/arm/arm-smmu/arm-smmu.c`: 3-arg `attach_dev`, `dev_can_match`, `k618_of_cells()` parent-walking helper for `/soc/qcom,cam_smmu` (`0` `of/base.c` `WARN_ONCE`).
  - `drivers/iommu/{dma-mapping-fast.c,io-pgtable-fast.c}`: fixed `__fast_smmu_alloc_iova()` `bit >= num_4k_pages` off-by-one and `av8l_fast_iova_valid()` bounds guard.
  - `drivers/soc/qcom/{minidump_memory.c,minidump_log.c,debug_symbol.c}`: RCU-safe `dma_fence_driver_name()`/`dma_fence_timeline_name()`.
  - `drivers/soc/qcom/smp2p.c`: demoted `sleepstate_see` `dev_err` to `SMP2P_INFO`.
- **Overnight Deep Sleep (`s2idle`) & `tnf_515` Stability Ports:**
  - `drivers/soc/qcom/qcom_wdt_core.c`: added `qcom_wdt_suspend_disables_wdt()` treating `PM_SUSPEND_TO_IDLE` alongside `PM_SUSPEND_MEM` + `hibernate` symmetrically in `qcom_wdt_pet_suspend()` / `qcom_wdt_pet_resume()` (prevents APSS HW watchdog bark after `pet_timer` stops in `s2idle`).
  - `drivers/slimbus/qcom-ngd-ctrl.c`: `SLIM_QMI_HANDLE_TOUT` 5s wait on `ctrl->qmi_up` completion instead of `-EHOSTUNREACH` in `qcom_slim_ngd_enable()`.
  - `drivers/usb/dwc3/dwc3-msm-core.c`: guard `uirq && uirq->irq` in `configure_usb_wakeup_interrupt()` + `FIELD_GET(HCS_MAX_PORTS, reg)`.
  - `drivers/soc/qcom/sps/sps_bam.c`: log pre-enabled crypto pipe sharing at `SPS_INFO` instead of erroring.

### B. `k73/src/oplus-modules` (13 techpacks, 55 `.ko`s)
- **`touch-drivers` (`ft3418_i2c` -> `focaltech_fts_i2c.ko`, plus `nt36xxx`, `goodix`, `synaptics`):**
  - Converted `.remove` -> `void`, single-arg `i2c_driver.probe`, `const struct bin_attribute *`.
  - DT2W (`ft3418_i2c`): wired `CONFIG_QCOM_PANEL_EVENT_NOTIFIER_MODULE=1` (`tp-autoconf.h`), `fts_drm_check_dt()`, `fts_ts_panel_notifier_callback()`, `bool irq_wake_enabled`, `xiaomi_touch` `Touch_Doubletap_Mode`, `/proc/tp_gesture` (`proc_ops`, `0666`), and `fts_gesture_vcc_release()` (`bool gesture_vcc_enabled`) balancing `vcc_i2c` regulator across `fts_ts_suspend()` / `fts_ts_resume()` / `fts_power_source_exit()`.
- **`display-drivers` (`msm_drm.ko`):**
  - Migrated `drm_bridge` (`dsi_drm.c`, `dp_drm.c`, `dp_mst_drm.c`, `msm_atomic.c`, `sde_encoder.c`) to `devm_drm_bridge_alloc()` + `drm_bridge_add()`/`drm_bridge_remove()` + `drm_bridge_put()` + 3-arg `drm_atomic_private_obj_init()`.
  - RCU-safe `dma_fence` helpers (`sde_fence.c`, `sde_crtc.c`).
  - **60/90/120 Hz `dispparam` sync (`mi_disp_k618.{h,c}`, `dsi_defs.h`, `dsi_panel.c`, `dsi_display.c`, `sde_connector.c`):** emits `qcom,mdss-dsi-dispparam-fps-{60,90,120}hz-command`, updates `dynamic_fps` & `smart_fps_value`, reports `panel_mode:dsi_video` in `hw_vsync_info`; demoted `sde_kms.c` deepsleep print to `SDE_DEBUG`.
- **`graphics-kernel` (`msm_kgsl.ko`):**
  - 5-arg `mm_get_unmapped_area`, `mk_vma_flags(VMA_NORESERVE_BIT)`, 4-arg `dma_fence_array_create`, RCU-safe `dma_fence->ops` checks (`kgsl_sync.c`, `kgsl_drawobj.c`, `kgsl_timeline.c`, `oplus_sync_file.c`).
- **`camera-kernel`, `video-driver`, `audio-kernel`, `datarmnet*`, `securemsm-kernel`, `wlan*`:**
  - Strict `-Werror=incompatible-function-pointer-types` parity (`void` `.remove`, `qdf_crypto.c` `aes_enckey`, `msm_vidc` `vb2q_lock`, `aw87xxx` `AW_DEV_LOGI` -> `pr_debug`, `cam_cdm_hw_core.c` NULL payload `CAM_DBG`, `qcacld-3.0` built with `MODNAME=wlan DEVNAME=wlan` -> renamed `qca_cld3_wlan.ko`).

### C. `k73/vendor` (`tapas-extra` 5 `.ko`s + `adsprpc-515` 1 `.ko`)
- **`tapas-extra`:** `rtc-pm8xxx.ko`, `leds-qpnp-vibrator-ldo-tz.ko`, `goodix_fp.ko`, `fpc1020_platform_tee.ko`, and **`stm_nfc_i2c.ko`** (AOSP `google-modules/nfc/st21nfc.c` adapted cleanly to QCOM SM6225 `topaz` `of:N*T*Cst,st21nfc` + Linux 7.3 `probe(struct i2c_client *)` + `noop_llseek`, keeping Exynos PMU glue removed and `st21nfc_clock_select()` active).
- **`xiaomi/adsprpc-515` (`frpc-adsprpc.ko`):** built with `-include tp-autoconf.h` so `CONFIG_QCOM_MEM_BUF_DEV_MODULE` is defined and `mem_buf_dma_buf_exclusive_owner` is imported (prevents `-87` `EUSERS` / ADSP SSR loops).

---

## 3. Step-by-Step ACK `7.4` / `7.5`+ Upgrade Checklist

1. **Fetch new Google ACK branch into `common/`:**
   ```bash
   cd common
   git fetch origin android18-7.4   # or target ACK branch
   git checkout -b tapas-7.4 origin/android18-7.4
   ```
2. **Apply only feature patches `0001..0006` and `0011` (skip `0007..0010` `v7.3.8`-only fixups):**
   ```bash
   git am --3way ../ci/docs/ack_rebase_patches/000{1,2,3,4,5,6}-*.patch \
                 ../ci/docs/ack_rebase_patches/0011-*.patch
   ```
   - Verify `drivers/kernelsu` symlink points to `BakaSU/kernel` and `security/baseband-guard` is wired cleanly in `security/{Kconfig,Makefile}` and `include/linux/lsm_count.h`.
   - Check if upstream ACK already fixed `drivers/interconnect/debugfs-client.c` or any of `0002`/`0003` (`qcom_geni_serial.c`).
3. **Regenerate `.config` from new ACK `gki_defconfig` + `assets/tapas_73_gki.fragment`:**
   ```bash
   ARCH=arm64 LLVM=1 LLVM_IAS=1 scripts/kconfig/merge_config.sh \
     -m -O ../out-gki arch/arm64/configs/gki_defconfig ../ci/assets/tapas_73_gki.fragment
   make -C . O=../out-gki ARCH=arm64 LLVM=1 LLVM_IAS=1 olddefconfig
   ```
4. **Rebuild `Image`, `soc`, `vendor`, and 13 techpacks with GNU Make 4.3 + `-Werror=incompatible-function-pointer-types`:**
   - Run Gate 2 (`0` pointer warnings, `0 brk #0x55`, exact `vermagic`) and Gate 3 (`check_modules.py` `0 errors, 0 warnings`, `fsck.erofs`).
   - Update `assets/gki_738.config` (or new `gki_740.config`) after live boot + sleep verification on device.
