#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/version.h>
#include <linux/poll.h>

#include "include/kernelpulse_uapi.h"

#define DRIVER_NAME "kernelpulse"
#define CLASS_NAME  "kernelpulse"

static dev_t kp_dev_num;
static struct cdev kp_cdev;
static struct class *kp_class = NULL;
static struct device *kp_device = NULL;

static int kp_open(struct inode *inode, struct file *file)
{
    pr_info("kernelpulse: device opened by process %d (%s)\n",
            current->pid, current->comm);
    return 0;
}

static int kp_release(struct inode *inode, struct file *file)
{
    pr_info("kernelpulse: device released by process %d (%s)\n",
            current->pid, current->comm);
    return 0;
}

static ssize_t kp_read(struct file *file, char __user *buf, size_t count, loff_t *ppos)
{
    /* Skeleton stub for Stage 2: 0 bytes (EOF/no events yet) */
    return 0;
}

static ssize_t kp_write(struct file *file, const char __user *buf, size_t count, loff_t *ppos)
{
    /* Skeleton stub for Stage 2: acknowledges heartbeat write */
    if (count == sizeof(uint32_t) || count == sizeof(struct kp_heartbeat)) {
        return (ssize_t)count;
    }
    return -EINVAL;
}

static long kp_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    switch (cmd) {
    case KP_IOC_REGISTER_SERVICE: {
        struct kp_register_req req;
        if (copy_from_user(&req, (void __user *)arg, sizeof(req)))
            return -EFAULT;

        /* Skeleton response */
        req.assigned_service_id = 1;
        if (copy_to_user((void __user *)arg, &req, sizeof(req)))
            return -EFAULT;

        pr_info("kernelpulse: [stub] register requested for '%s'\n", req.name);
        return 0;
    }

    case KP_IOC_UNREGISTER_SERVICE: {
        uint32_t service_id;
        if (copy_from_user(&service_id, (void __user *)arg, sizeof(service_id)))
            return -EFAULT;

        pr_info("kernelpulse: [stub] unregister requested for id %u\n", service_id);
        return 0;
    }

    case KP_IOC_GET_SERVICE: {
        struct kp_service_info info;
        if (copy_from_user(&info, (void __user *)arg, sizeof(info)))
            return -EFAULT;

        /* Skeleton stub */
        info.state = KP_STATE_HEALTHY;
        info.timeout_ms = 7000;
        info.monitor_mask = KP_MON_HEARTBEAT;
        if (copy_to_user((void __user *)arg, &info, sizeof(info)))
            return -EFAULT;

        return 0;
    }

    case KP_IOC_SET_TIMEOUT: {
        struct kp_timeout_req req;
        if (copy_from_user(&req, (void __user *)arg, sizeof(req)))
            return -EFAULT;

        pr_info("kernelpulse: [stub] set timeout %u ms for service %u\n",
                req.timeout_ms, req.service_id);
        return 0;
    }

    case KP_IOC_HEARTBEAT: {
        struct kp_heartbeat hb;
        if (copy_from_user(&hb, (void __user *)arg, sizeof(hb)))
            return -EFAULT;

        return 0;
    }

    case KP_IOC_GET_STATS: {
        struct kp_stats stats;
        memset(&stats, 0, sizeof(stats));
        if (copy_to_user((void __user *)arg, &stats, sizeof(stats)))
            return -EFAULT;
        return 0;
    }

    case KP_IOC_GET_BUFFER_INFO: {
        struct kp_buffer_info binfo;
        memset(&binfo, 0, sizeof(binfo));
        binfo.capacity = 256;
        if (copy_to_user((void __user *)arg, &binfo, sizeof(binfo)))
            return -EFAULT;
        return 0;
    }

    default:
        pr_warn("kernelpulse: unrecognized ioctl command 0x%x\n", cmd);
        return -ENOTTY;
    }
}

static __poll_t kp_poll(struct file *file, poll_table *wait)
{
    /* Skeleton stub for Stage 2 */
    return 0;
}

static const struct file_operations kp_fops = {
    .owner          = THIS_MODULE,
    .open           = kp_open,
    .release        = kp_release,
    .read           = kp_read,
    .write          = kp_write,
    .unlocked_ioctl = kp_ioctl,
    .poll           = kp_poll,
};

static int __init kernelpulse_init(void)
{
    int ret;

    pr_info("kernelpulse: initializing character device module\n");

    /* Dynamically allocate character device numbers */
    ret = alloc_chrdev_region(&kp_dev_num, 0, 1, DRIVER_NAME);
    if (ret < 0) {
        pr_err("kernelpulse: failed to allocate chrdev region (ret=%d)\n", ret);
        return ret;
    }

    /* Initialize and add character device */
    cdev_init(&kp_cdev, &kp_fops);
    kp_cdev.owner = THIS_MODULE;

    ret = cdev_add(&kp_cdev, kp_dev_num, 1);
    if (ret < 0) {
        pr_err("kernelpulse: failed to add cdev (ret=%d)\n", ret);
        goto fail_cdev;
    }

    /* Create sysfs device class */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
    kp_class = class_create(CLASS_NAME);
#else
    kp_class = class_create(THIS_MODULE, CLASS_NAME);
#endif
    if (IS_ERR(kp_class)) {
        ret = PTR_ERR(kp_class);
        pr_err("kernelpulse: failed to create device class (ret=%d)\n", ret);
        goto fail_class;
    }

    /* Create device node /dev/kernelpulse */
    kp_device = device_create(kp_class, NULL, kp_dev_num, NULL, DRIVER_NAME);
    if (IS_ERR(kp_device)) {
        ret = PTR_ERR(kp_device);
        pr_err("kernelpulse: failed to create device node (ret=%d)\n", ret);
        goto fail_device;
    }

    pr_info("kernelpulse: device created successfully at /dev/%s (major %d, minor %d)\n",
            DRIVER_NAME, MAJOR(kp_dev_num), MINOR(kp_dev_num));

    return 0;

fail_device:
    class_destroy(kp_class);
fail_class:
    cdev_del(&kp_cdev);
fail_cdev:
    unregister_chrdev_region(kp_dev_num, 1);
    return ret;
}

static void __exit kernelpulse_exit(void)
{
    pr_info("kernelpulse: cleaning up and unloading module\n");

    if (kp_device)
        device_destroy(kp_class, kp_dev_num);

    if (kp_class)
        class_destroy(kp_class);

    cdev_del(&kp_cdev);
    unregister_chrdev_region(kp_dev_num, 1);

    pr_info("kernelpulse: unloaded successfully\n");
}

module_init(kernelpulse_init);
module_exit(kernelpulse_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("KernelPulse Team");
MODULE_DESCRIPTION("KernelPulse Linux Kernel Service Health Monitor Driver");
MODULE_VERSION("0.1.0");
