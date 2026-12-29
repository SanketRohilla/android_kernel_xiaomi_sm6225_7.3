// SPDX-License-Identifier: GPL-2.0
/*
 * Legacy /dev/ion compatibility bridge backed by Linux DMA-BUF Heaps.
 * Allows Android 11 (QCOM sm6225) userspace (libion, gralloc, QSEECom, KGSL)
 * to allocate DMA-BUF file descriptors via /dev/ion on Linux 7.3+.
 */

#include <linux/dma-heap.h>
#include <linux/fcntl.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/ioctl.h>
#include <linux/kernel.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/string.h>
#include <linux/types.h>
#include <linux/uaccess.h>

#define ION_IOC_MAGIC		'I'
#define ION_MAX_HEAP_NAME	32
#define ION_FLAG_CACHED		1

/* Mainline 4.12+ modular ION UAPI structs & ioctls */
struct ion_allocation_data {
	__u64 len;
	__u32 heap_id_mask;
	__u32 flags;
	__u32 fd;
	__u32 unused;
};

struct ion_heap_data {
	char name[ION_MAX_HEAP_NAME];
	__u32 type;
	__u32 heap_id;
	__u32 reserved0;
	__u32 reserved1;
	__u32 reserved2;
};

struct ion_heap_query {
	__u32 cnt;
	__u32 reserved0;
	__u64 heaps;
	__u32 reserved1;
	__u32 reserved2;
};

#define ION_IOC_ALLOC		_IOWR(ION_IOC_MAGIC, 0, struct ion_allocation_data)
#define ION_IOC_HEAP_QUERY	_IOWR(ION_IOC_MAGIC, 8, struct ion_heap_query)
#define ION_IOC_ABI_VERSION	_IOR(ION_IOC_MAGIC, 9, __u32)

enum ion_heap_type {
	ION_HEAP_TYPE_SYSTEM = 0,
	ION_HEAP_TYPE_DMA = 2,
};

/* QCOM MSM 4.19 heap IDs */
#define ION_SECURE_DISPLAY_HEAP_ID	9
#define ION_SECURE_HEAP_ID		10
#define ION_AUDIO_HEAP_ID		14
#define ION_QSECOM_TA_HEAP_ID		19
#define ION_DISPLAY_HEAP_ID		22
#define ION_SYSTEM_HEAP_ID		25
#define ION_QSECOM_HEAP_ID		27
#define ION_ADSP_HEAP_ID		29
#define ION_SECURE_CDSP_HEAP_ID		31

struct ion_dma_heap_map {
	__u32 heap_id;
	const char *ion_name;
	__u32 type;
	const char *dma_heap_primary;
	const char *dma_heap_fallback;
};

static const struct ion_dma_heap_map ion_heap_map[] = {
	{ ION_QSECOM_TA_HEAP_ID,	"qsecom_ta",		ION_HEAP_TYPE_DMA,	"qcom,qseecom-ta",	"qcom,qseecom" },
	{ ION_QSECOM_HEAP_ID,		"qsecom",		ION_HEAP_TYPE_DMA,	"qcom,qseecom",		"qcom,system" },
	{ ION_SECURE_DISPLAY_HEAP_ID,	"secure_display",	ION_HEAP_TYPE_DMA,	"qcom,secure-display",	"qcom,display" },
	{ ION_SECURE_HEAP_ID,		"secure_sf",		ION_HEAP_TYPE_DMA,	"qcom,secure-pixel",	"qcom,system" },
	{ ION_DISPLAY_HEAP_ID,		"display",		ION_HEAP_TYPE_DMA,	"qcom,display",		"qcom,system" },
	{ ION_AUDIO_HEAP_ID,		"audio_heap",		ION_HEAP_TYPE_DMA,	"qcom,system",		"system" },
	{ ION_ADSP_HEAP_ID,		"adsp",			ION_HEAP_TYPE_DMA,	"qcom,system",		"system" },
	{ ION_SECURE_CDSP_HEAP_ID,	"secure_cdsp",		ION_HEAP_TYPE_DMA,	"qcom,secure-cdsp",	"qcom,system" },
	{ ION_SYSTEM_HEAP_ID,		"ion_system_heap",	ION_HEAP_TYPE_SYSTEM,	"qcom,system",		"system" },
};

static struct dma_heap *ion_find_dma_heap(__u32 heap_id_mask, __u32 flags)
{
	struct dma_heap *heap = NULL;
	size_t i;

	for (i = 0; i < ARRAY_SIZE(ion_heap_map); i++) {
		if (!(heap_id_mask & BIT(ion_heap_map[i].heap_id)))
			continue;
		if (ion_heap_map[i].heap_id == ION_SYSTEM_HEAP_ID &&
		    !(flags & ION_FLAG_CACHED)) {
			heap = dma_heap_find("qcom,system-uncached");
			if (heap)
				return heap;
			heap = dma_heap_find("system-uncached");
			if (heap)
				return heap;
		}
		heap = dma_heap_find(ion_heap_map[i].dma_heap_primary);
		if (heap)
			return heap;
		if (ion_heap_map[i].dma_heap_fallback) {
			heap = dma_heap_find(ion_heap_map[i].dma_heap_fallback);
			if (heap)
				return heap;
		}
	}

	/* Fallback for any unknown bit */
	if (!(flags & ION_FLAG_CACHED)) {
		heap = dma_heap_find("qcom,system-uncached");
		if (heap)
			return heap;
	}
	heap = dma_heap_find("qcom,system");
	if (heap)
		return heap;
	return dma_heap_find("system");
}

static int ion_legacy_alloc(struct ion_allocation_data *data)
{
	struct dma_heap *heap;
	int fd;

	if (!data->len)
		return -EINVAL;

	heap = ion_find_dma_heap(data->heap_id_mask, data->flags);
	if (!heap) {
		pr_err_ratelimited("ion_legacy: no dma_heap for mask=0x%x flags=0x%x\n",
				   data->heap_id_mask, data->flags);
		return -ENODEV;
	}

	fd = dma_heap_bufferfd_alloc(heap, data->len, O_RDWR | O_CLOEXEC, 0);
	dma_heap_put(heap);
	if (fd < 0)
		return fd;

	data->fd = (__u32)fd;
	data->unused = 0;
	return 0;
}

static int ion_legacy_query_heaps(struct ion_heap_query *query)
{
	struct ion_heap_data __user *buffer;
	struct ion_heap_data info;
	__u32 max_cnt;
	size_t i;

	if (query->reserved0 || query->reserved1 || query->reserved2)
		return -EINVAL;

	if (!query->heaps) {
		query->cnt = ARRAY_SIZE(ion_heap_map);
		return 0;
	}

	max_cnt = min_t(__u32, query->cnt, ARRAY_SIZE(ion_heap_map));
	buffer = u64_to_user_ptr(query->heaps);

	for (i = 0; i < max_cnt; i++) {
		memset(&info, 0, sizeof(info));
		strscpy(info.name, ion_heap_map[i].ion_name, sizeof(info.name));
		info.type = ion_heap_map[i].type;
		info.heap_id = ion_heap_map[i].heap_id;
		if (copy_to_user(&buffer[i], &info, sizeof(info)))
			return -EFAULT;
	}

	query->cnt = max_cnt;
	return 0;
}

static long ion_legacy_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	switch (cmd) {
	case ION_IOC_ALLOC: {
		struct ion_allocation_data data;
		int ret;

		if (copy_from_user(&data, (void __user *)arg, sizeof(data)))
			return -EFAULT;
		ret = ion_legacy_alloc(&data);
		if (ret)
			return ret;
		if (copy_to_user((void __user *)arg, &data, sizeof(data)))
			return -EFAULT;
		return 0;
	}
	case ION_IOC_HEAP_QUERY: {
		struct ion_heap_query query;
		int ret;

		if (copy_from_user(&query, (void __user *)arg, sizeof(query)))
			return -EFAULT;
		ret = ion_legacy_query_heaps(&query);
		if (ret)
			return ret;
		if (copy_to_user((void __user *)arg, &query, sizeof(query)))
			return -EFAULT;
		return 0;
	}
	case ION_IOC_ABI_VERSION: {
		__u32 ver = 2;

		if (copy_to_user((void __user *)arg, &ver, sizeof(ver)))
			return -EFAULT;
		return 0;
	}
	default:
		/*
		 * libion probes legacy ION_IOC_FREE (0xc0044901) and expects
		 * -ENOTTY to switch to mainline modular ION ABI.
		 */
		return -ENOTTY;
	}
}

static const struct file_operations ion_legacy_fops = {
	.owner		= THIS_MODULE,
	.unlocked_ioctl	= ion_legacy_ioctl,
	.compat_ioctl	= compat_ptr_ioctl,
};

static struct miscdevice ion_legacy_miscdev = {
	.minor	= MISC_DYNAMIC_MINOR,
	.name	= "ion",
	.fops	= &ion_legacy_fops,
	.mode	= 0666,
};

static int __init ion_legacy_init(void)
{
	int ret = misc_register(&ion_legacy_miscdev);

	if (ret)
		pr_err("ion_legacy: failed to register /dev/ion: %d\n", ret);
	else
		pr_info("ion_legacy: registered /dev/ion dma-heap bridge\n");
	return ret;
}
device_initcall(ion_legacy_init);

MODULE_DESCRIPTION("Legacy /dev/ion to DMA-BUF Heap compatibility bridge");
MODULE_LICENSE("GPL");
