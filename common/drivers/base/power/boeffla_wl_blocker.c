// SPDX-License-Identifier: GPL-2.0
/*
 * Boeffla generic kernel wakelock blocker (RCU + fast prefix bloom check).
 *
 * Exposes /sys/class/misc/boeffla_wakelock_blocker/{wakelock_blocker,
 * wakelock_blocker_default,debug,version} with an empty default blocklist.
 */
#define pr_fmt(fmt) "Boeffla WL blocker: " fmt

#include <linux/bits.h>
#include <linux/device.h>
#include <linux/init.h>
#include <linux/kstrtox.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>
#include <linux/overflow.h>
#include <linux/rcupdate.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/sysfs.h>

#include "boeffla_wl_blocker.h"

#define BOEFFLA_WL_BLOCKER_VERSION	"1.1.0"
#define WL_BLOCKER_LEN			1024
#define WL_BLOCKER_NAME			61

struct wl_blocker_list {
	struct rcu_head rcu;
	u64 starts;
	unsigned int nr;
	const char *name[];
};

static char wl_blocker_default[WL_BLOCKER_LEN] = "";
static char wl_blocker_user[WL_BLOCKER_LEN] = "";
static struct wl_blocker_list __rcu *wl_blocker_search;
static DEFINE_MUTEX(wl_blocker_mutex);
static bool wl_blocker_debug;

/* @name must be non-empty (if length is 1, name[1] is the terminating NUL). */
static inline u64 wl_blocker_start(const char *name)
{
	return BIT_ULL(((u8)name[0] * 31 + (u8)name[1]) & 63);
}

bool boeffla_wl_blocker_check(const char *name)
{
	struct wl_blocker_list *l;
	bool blocked = false;
	unsigned int i;

	if (!name || !name[0])
		return false;

	if (unlikely(READ_ONCE(wl_blocker_debug)))
		pr_info("%s requested\n", name);

	rcu_read_lock();
	l = rcu_dereference(wl_blocker_search);
	if (l && (l->starts & wl_blocker_start(name))) {
		for (i = 0; i < l->nr && !blocked; i++)
			blocked = !strcmp(l->name[i], name);
	}
	rcu_read_unlock();

	if (blocked && unlikely(READ_ONCE(wl_blocker_debug)))
		pr_info("%s blocked\n", name);

	return blocked;
}

static const char *wl_blocker_next(const char **p, size_t *len)
{
	const char *s = *p;
	const char *end;

	while (*s == ';')
		s++;
	if (!*s)
		return NULL;
	end = strchrnul(s, ';');
	*len = end - s;
	*p = end;
	return s;
}

/* Caller must hold wl_blocker_mutex. */
static int wl_blocker_rebuild_lists(const char *def_list, const char *usr_list)
{
	const char *const lists[] = { def_list, usr_list };
	struct wl_blocker_list *l = NULL;
	struct wl_blocker_list *old;
	unsigned int nr = 0;
	unsigned int i;
	size_t bytes = 0;
	size_t len;
	const char *p;
	const char *s;
	char *names;

	for (i = 0; i < ARRAY_SIZE(lists); i++) {
		for (p = lists[i]; (s = wl_blocker_next(&p, &len));) {
			if (len <= WL_BLOCKER_NAME) {
				nr++;
				bytes += len + 1;
			}
		}
	}

	if (nr) {
		l = kzalloc(struct_size(l, name, nr) + bytes, GFP_KERNEL);
		if (!l)
			return -ENOMEM;

		names = (char *)l + struct_size(l, name, nr);
		for (i = 0; i < ARRAY_SIZE(lists); i++) {
			for (p = lists[i]; (s = wl_blocker_next(&p, &len));) {
				if (len <= WL_BLOCKER_NAME) {
					memcpy(names, s, len);
					l->starts |= wl_blocker_start(names);
					l->name[l->nr++] = names;
					names += len + 1;
				}
			}
		}
	}

	old = rcu_replace_pointer(wl_blocker_search, l,
				  lockdep_is_held(&wl_blocker_mutex));
	if (old)
		kfree_rcu(old, rcu);

	return 0;
}

static ssize_t wl_blocker_store_list(char *list, const char *buf, size_t count)
{
	size_t len = count;
	char *cand;
	int ret;

	if (len && buf[len - 1] == '\n')
		len--;
	if (len >= WL_BLOCKER_LEN)
		return -EINVAL;

	cand = kmalloc(WL_BLOCKER_LEN, GFP_KERNEL);
	if (!cand)
		return -ENOMEM;

	memcpy(cand, buf, len);
	cand[len] = '\0';

	mutex_lock(&wl_blocker_mutex);
	ret = wl_blocker_rebuild_lists(
		list == wl_blocker_default ? cand : wl_blocker_default,
		list == wl_blocker_user ? cand : wl_blocker_user);
	if (!ret)
		memcpy(list, cand, len + 1);
	mutex_unlock(&wl_blocker_mutex);

	kfree(cand);
	return ret ? ret : count;
}

static ssize_t wakelock_blocker_show(struct device *dev,
				     struct device_attribute *attr, char *buf)
{
	ssize_t ret;

	mutex_lock(&wl_blocker_mutex);
	ret = sysfs_emit(buf, "%s\n", wl_blocker_user);
	mutex_unlock(&wl_blocker_mutex);
	return ret;
}

static ssize_t wakelock_blocker_store(struct device *dev,
				      struct device_attribute *attr,
				      const char *buf, size_t count)
{
	return wl_blocker_store_list(wl_blocker_user, buf, count);
}

static ssize_t wakelock_blocker_default_show(struct device *dev,
					     struct device_attribute *attr,
					     char *buf)
{
	ssize_t ret;

	mutex_lock(&wl_blocker_mutex);
	ret = sysfs_emit(buf, "%s\n", wl_blocker_default);
	mutex_unlock(&wl_blocker_mutex);
	return ret;
}

static ssize_t wakelock_blocker_default_store(struct device *dev,
					      struct device_attribute *attr,
					      const char *buf, size_t count)
{
	return wl_blocker_store_list(wl_blocker_default, buf, count);
}

static ssize_t debug_show(struct device *dev, struct device_attribute *attr,
			  char *buf)
{
	return sysfs_emit(buf, "%d\n", READ_ONCE(wl_blocker_debug));
}

static ssize_t debug_store(struct device *dev, struct device_attribute *attr,
			   const char *buf, size_t count)
{
	bool v;

	if (kstrtobool(buf, &v))
		return -EINVAL;
	WRITE_ONCE(wl_blocker_debug, v);
	return count;
}

static ssize_t version_show(struct device *dev, struct device_attribute *attr,
			    char *buf)
{
	return sysfs_emit(buf, "%s\n", BOEFFLA_WL_BLOCKER_VERSION);
}

static DEVICE_ATTR_RW(wakelock_blocker);
static DEVICE_ATTR_RW(wakelock_blocker_default);
static DEVICE_ATTR_RW(debug);
static DEVICE_ATTR_RO(version);

static struct attribute *boeffla_wl_blocker_attrs[] = {
	&dev_attr_wakelock_blocker.attr,
	&dev_attr_wakelock_blocker_default.attr,
	&dev_attr_debug.attr,
	&dev_attr_version.attr,
	NULL,
};
ATTRIBUTE_GROUPS(boeffla_wl_blocker);

static struct miscdevice boeffla_wl_blocker_device = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "boeffla_wakelock_blocker",
	.groups = boeffla_wl_blocker_groups,
};

static int __init boeffla_wl_blocker_init(void)
{
	int ret;

	mutex_lock(&wl_blocker_mutex);
	ret = wl_blocker_rebuild_lists(wl_blocker_default, wl_blocker_user);
	mutex_unlock(&wl_blocker_mutex);
	if (!ret)
		ret = misc_register(&boeffla_wl_blocker_device);
	if (ret)
		pr_err("not started (%d)\n", ret);
	else
		pr_info("driver version %s started\n", BOEFFLA_WL_BLOCKER_VERSION);

	return 0;
}
late_initcall(boeffla_wl_blocker_init);
