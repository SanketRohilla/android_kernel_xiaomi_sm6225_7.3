/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _LINUX_KPROFILES_H
#define _LINUX_KPROFILES_H

#include <linux/notifier.h>
#include <linux/types.h>

enum kp_mode_type {
	KP_MODE_DISABLED = 0,
	KP_MODE_BATTERY = 1,
	KP_MODE_BALANCED = 2,
	KP_MODE_PERFORMANCE = 3,
	KP_MODE_MAX = KP_MODE_PERFORMANCE,
};

#ifdef CONFIG_KPROFILES
int kp_active_mode(void);
void kp_set_mode(unsigned int level);
void kp_set_mode_rollback(unsigned int level, unsigned int duration_ms);
int kp_register_notifier(struct notifier_block *nb);
int kp_unregister_notifier(struct notifier_block *nb);
void kp_notify_screen_state(bool screen_on);
#else
static inline int kp_active_mode(void)
{
	return 0;
}

static inline void kp_set_mode(unsigned int level)
{
}

static inline void kp_set_mode_rollback(unsigned int level,
					  unsigned int duration_ms)
{
}

static inline int kp_register_notifier(struct notifier_block *nb)
{
	return 0;
}

static inline int kp_unregister_notifier(struct notifier_block *nb)
{
	return 0;
}

static inline void kp_notify_screen_state(bool screen_on)
{
}
#endif

#endif /* _LINUX_KPROFILES_H */
