// SPDX-License-Identifier: GPL-2.0
/*
 * KProfiles kernel performance profile manager for Linux 7.3+ (SM6225).
 *
 * Exposes standard module parameters:
 *   /sys/module/kprofiles/parameters/kp_mode        (0..3)
 *   /sys/module/kprofiles/parameters/auto_kprofiles (Y/N, 0/1)
 * and compatibility nodes under /sys/kernel/kprofiles/.
 */
#define pr_fmt(fmt) "kprofiles: " fmt

#include <linux/atomic.h>
#include <linux/cpu.h>
#include <linux/cpufreq.h>
#include <linux/init.h>
#include <linux/kobject.h>
#include <linux/kprofiles.h>
#include <linux/kstrtox.h>
#include <linux/minmax.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/mutex.h>
#include <linux/notifier.h>
#include <linux/pm_qos.h>
#include <linux/sysfs.h>
#include <linux/workqueue.h>

#define KPROFILES_VERSION "6.0.0-cronoxremix"

struct kp_policy_qos {
	struct freq_qos_request min_req;
	struct freq_qos_request max_req;
	unsigned int cpuinfo_min;
	unsigned int cpuinfo_max;
	bool active;
};

static DEFINE_PER_CPU(struct kp_policy_qos, kp_qos_data);
static DEFINE_MUTEX(kp_state_lock);
static DEFINE_MUTEX(kp_qos_lock);
static BLOCKING_NOTIFIER_HEAD(kp_notifier_list);

static unsigned int kp_mode = KP_MODE_DISABLED;
static bool auto_kprofiles;
static bool kp_screen_on = true;
static unsigned int kp_rollback_saved_mode = KP_MODE_DISABLED;
static bool kp_rollback_pending;
static atomic_t kp_eff_mode_cache = ATOMIC_INIT(KP_MODE_DISABLED);

static struct kobject *kp_kobj;

static void kp_apply_workfn(struct work_struct *work);
static void kp_rollback_workfn(struct work_struct *work);

static DECLARE_WORK(kp_apply_work, kp_apply_workfn);
static DECLARE_DELAYED_WORK(kp_rollback_work, kp_rollback_workfn);

static unsigned int kp_compute_effective_locked(void)
{
	if (kp_mode == KP_MODE_DISABLED)
		return KP_MODE_DISABLED;

	if (auto_kprofiles && !kp_screen_on)
		return KP_MODE_BATTERY;

	return kp_mode;
}

static void kp_refresh_effective_locked(void)
{
	unsigned int eff = kp_compute_effective_locked();

	if ((unsigned int)atomic_read(&kp_eff_mode_cache) != eff) {
		atomic_set(&kp_eff_mode_cache, (int)eff);
		schedule_work(&kp_apply_work);
	}
}

int kp_active_mode(void)
{
	return atomic_read(&kp_eff_mode_cache);
}
EXPORT_SYMBOL_GPL(kp_active_mode);

int kp_register_notifier(struct notifier_block *nb)
{
	return blocking_notifier_chain_register(&kp_notifier_list, nb);
}
EXPORT_SYMBOL_GPL(kp_register_notifier);

int kp_unregister_notifier(struct notifier_block *nb)
{
	return blocking_notifier_chain_unregister(&kp_notifier_list, nb);
}
EXPORT_SYMBOL_GPL(kp_unregister_notifier);

static void kp_compute_qos_targets(unsigned int mode, unsigned int cmin,
				   unsigned int cmax, s32 *min_out,
				   s32 *max_out)
{
	*min_out = FREQ_QOS_MIN_DEFAULT_VALUE;
	*max_out = FREQ_QOS_MAX_DEFAULT_VALUE;

	if (!cmax || cmax < cmin)
		return;

	switch (mode) {
	case KP_MODE_BATTERY:
		/* Cap peak clock at ~75% of hardware OPP max in Battery mode. */
		*max_out = (s32)clamp_t(unsigned int, (cmax * 75U) / 100U,
					cmin, cmax);
		break;
	case KP_MODE_PERFORMANCE:
		/* Hold a responsive ~45% baseline floor in Performance mode. */
		*min_out = (s32)clamp_t(unsigned int, (cmax * 45U) / 100U,
					cmin, cmax);
		break;
	case KP_MODE_DISABLED:
	case KP_MODE_BALANCED:
	default:
		break;
	}
}

static void kp_apply_qos_all(unsigned int eff_mode)
{
	int cpu;

	mutex_lock(&kp_qos_lock);
	cpus_read_lock();
	for_each_possible_cpu(cpu) {
		struct cpufreq_policy *policy;
		struct kp_policy_qos *q;
		s32 min_target, max_target;

		policy = cpufreq_cpu_get(cpu);
		if (!policy)
			continue;

		if (policy->cpu != (unsigned int)cpu) {
			cpufreq_cpu_put(policy);
			continue;
		}

		q = &per_cpu(kp_qos_data, cpu);
		if (!q->active) {
			if (freq_qos_add_request(&policy->constraints,
						 &q->min_req, FREQ_QOS_MIN,
						 FREQ_QOS_MIN_DEFAULT_VALUE) < 0) {
				cpufreq_cpu_put(policy);
				continue;
			}
			if (freq_qos_add_request(&policy->constraints,
						 &q->max_req, FREQ_QOS_MAX,
						 FREQ_QOS_MAX_DEFAULT_VALUE) < 0) {
				freq_qos_remove_request(&q->min_req);
				cpufreq_cpu_put(policy);
				continue;
			}
			q->cpuinfo_min = policy->cpuinfo.min_freq;
			q->cpuinfo_max = policy->cpuinfo.max_freq;
			q->active = true;
		} else {
			q->cpuinfo_min = policy->cpuinfo.min_freq;
			q->cpuinfo_max = policy->cpuinfo.max_freq;
		}

		kp_compute_qos_targets(eff_mode, q->cpuinfo_min, q->cpuinfo_max,
				       &min_target, &max_target);
		freq_qos_update_request(&q->min_req, min_target);
		freq_qos_update_request(&q->max_req, max_target);
		cpufreq_cpu_put(policy);
	}
	cpus_read_unlock();
	mutex_unlock(&kp_qos_lock);
}

static void kp_apply_workfn(struct work_struct *work)
{
	unsigned int eff_mode = (unsigned int)kp_active_mode();

	kp_apply_qos_all(eff_mode);
	blocking_notifier_call_chain(&kp_notifier_list, eff_mode, NULL);
}

static int kp_cpufreq_policy_cb(struct notifier_block *nb, unsigned long val,
				void *data)
{
	struct cpufreq_policy *policy = data;
	struct kp_policy_qos *q;

	if (!policy || policy->cpu >= nr_cpu_ids)
		return NOTIFY_OK;

	switch (val) {
	case CPUFREQ_CREATE_POLICY:
		schedule_work(&kp_apply_work);
		break;
	case CPUFREQ_REMOVE_POLICY:
		mutex_lock(&kp_qos_lock);
		q = &per_cpu(kp_qos_data, policy->cpu);
		if (q->active) {
			freq_qos_remove_request(&q->min_req);
			freq_qos_remove_request(&q->max_req);
			q->active = false;
		}
		mutex_unlock(&kp_qos_lock);
		break;
	default:
		break;
	}

	return NOTIFY_OK;
}

static struct notifier_block kp_cpufreq_policy_nb = {
	.notifier_call = kp_cpufreq_policy_cb,
};

static void kp_rollback_workfn(struct work_struct *work)
{
	mutex_lock(&kp_state_lock);
	if (kp_rollback_pending) {
		kp_mode = kp_rollback_saved_mode;
		kp_rollback_pending = false;
		kp_refresh_effective_locked();
	}
	mutex_unlock(&kp_state_lock);
}

void kp_set_mode(unsigned int level)
{
	if (level > KP_MODE_MAX)
		return;

	cancel_delayed_work_sync(&kp_rollback_work);
	mutex_lock(&kp_state_lock);
	kp_rollback_pending = false;
	kp_mode = level;
	kp_refresh_effective_locked();
	mutex_unlock(&kp_state_lock);
}
EXPORT_SYMBOL_GPL(kp_set_mode);

void kp_set_mode_rollback(unsigned int level, unsigned int duration_ms)
{
	if (level > KP_MODE_MAX)
		return;

	if (!duration_ms) {
		kp_set_mode(level);
		return;
	}

	cancel_delayed_work_sync(&kp_rollback_work);
	mutex_lock(&kp_state_lock);
	if (!kp_rollback_pending)
		kp_rollback_saved_mode = kp_mode;
	kp_rollback_pending = true;
	kp_mode = level;
	kp_refresh_effective_locked();
	mutex_unlock(&kp_state_lock);

	schedule_delayed_work(&kp_rollback_work, msecs_to_jiffies(duration_ms));
}
EXPORT_SYMBOL_GPL(kp_set_mode_rollback);

void kp_notify_screen_state(bool screen_on)
{
	mutex_lock(&kp_state_lock);
	if (kp_screen_on != screen_on) {
		kp_screen_on = screen_on;
		kp_refresh_effective_locked();
	}
	mutex_unlock(&kp_state_lock);
}
EXPORT_SYMBOL_GPL(kp_notify_screen_state);

static int kp_parse_mode(const char *val, unsigned int *out)
{
	unsigned int v;

	if (kstrtouint(val, 10, &v) || v > KP_MODE_MAX)
		return -EINVAL;

	*out = v;
	return 0;
}

static int kp_mode_param_set(const char *val, const struct kernel_param *kp)
{
	unsigned int v;
	int ret;

	ret = kp_parse_mode(val, &v);
	if (ret)
		return ret;

	kp_set_mode(v);
	return 0;
}

static int kp_mode_param_get(char *buf, const struct kernel_param *kp)
{
	unsigned int v;

	mutex_lock(&kp_state_lock);
	v = kp_mode;
	mutex_unlock(&kp_state_lock);

	return sysfs_emit(buf, "%u\n", v);
}

static const struct kernel_param_ops kp_mode_param_ops = {
	.set = kp_mode_param_set,
	.get = kp_mode_param_get,
};
module_param_cb(kp_mode, &kp_mode_param_ops, &kp_mode, 0644);
MODULE_PARM_DESC(kp_mode, "Active KProfiles mode (0=Disabled, 1=Battery, 2=Balanced, 3=Performance)");

static int kp_auto_param_set(const char *val, const struct kernel_param *kp)
{
	bool enabled;

	if (kstrtobool(val, &enabled))
		return -EINVAL;

	mutex_lock(&kp_state_lock);
	auto_kprofiles = enabled;
	kp_refresh_effective_locked();
	mutex_unlock(&kp_state_lock);

	return 0;
}

static int kp_auto_param_get(char *buf, const struct kernel_param *kp)
{
	bool enabled;

	mutex_lock(&kp_state_lock);
	enabled = auto_kprofiles;
	mutex_unlock(&kp_state_lock);

	return sysfs_emit(buf, "%c\n", enabled ? 'Y' : 'N');
}

static const struct kernel_param_ops kp_auto_param_ops = {
	.set = kp_auto_param_set,
	.get = kp_auto_param_get,
};
module_param_cb(auto_kprofiles, &kp_auto_param_ops, &auto_kprofiles, 0644);
MODULE_PARM_DESC(auto_kprofiles, "Automatically drop to Battery mode (1) while display is off");

static ssize_t kp_mode_show(struct kobject *kobj, struct kobj_attribute *attr,
			    char *buf)
{
	return kp_mode_param_get(buf, NULL);
}

static ssize_t kp_mode_store(struct kobject *kobj, struct kobj_attribute *attr,
			     const char *buf, size_t count)
{
	unsigned int v;

	if (kp_parse_mode(buf, &v))
		return -EINVAL;

	kp_set_mode(v);
	return count;
}

static ssize_t auto_kprofiles_show(struct kobject *kobj,
				   struct kobj_attribute *attr, char *buf)
{
	bool enabled;

	mutex_lock(&kp_state_lock);
	enabled = auto_kprofiles;
	mutex_unlock(&kp_state_lock);

	return sysfs_emit(buf, "%u\n", enabled ? 1U : 0U);
}

static ssize_t auto_kprofiles_store(struct kobject *kobj,
				    struct kobj_attribute *attr,
				    const char *buf, size_t count)
{
	int ret = kp_auto_param_set(buf, NULL);

	return ret ? ret : count;
}

static ssize_t active_mode_show(struct kobject *kobj,
				struct kobj_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%d\n", kp_active_mode());
}

static ssize_t version_show(struct kobject *kobj, struct kobj_attribute *attr,
			    char *buf)
{
	return sysfs_emit(buf, "%s\n", KPROFILES_VERSION);
}

static struct kobj_attribute kp_mode_attr = __ATTR_RW(kp_mode);
static struct kobj_attribute auto_kprofiles_attr = __ATTR_RW(auto_kprofiles);
static struct kobj_attribute active_mode_attr = __ATTR_RO(active_mode);
static struct kobj_attribute version_attr = __ATTR_RO(version);

static struct attribute *kp_attrs[] = {
	&kp_mode_attr.attr,
	&auto_kprofiles_attr.attr,
	&active_mode_attr.attr,
	&version_attr.attr,
	NULL,
};

static const struct attribute_group kp_attr_group = {
	.attrs = kp_attrs,
};

static int __init kprofiles_init(void)
{
	int ret;

	cpufreq_register_notifier(&kp_cpufreq_policy_nb,
				  CPUFREQ_POLICY_NOTIFIER);

	kp_kobj = kobject_create_and_add("kprofiles", kernel_kobj);
	if (kp_kobj) {
		ret = sysfs_create_group(kp_kobj, &kp_attr_group);
		if (ret)
			pr_warn("failed creating /sys/kernel/kprofiles (%d)\n",
				ret);
	}

	schedule_work(&kp_apply_work);
	pr_info("initialized (version %s)\n", KPROFILES_VERSION);
	return 0;
}
late_initcall(kprofiles_init);
