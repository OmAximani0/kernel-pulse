#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/sched.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/version.h>
#include <linux/poll.h>

#include "include/kernelpulse_uapi.h"
#include "kernelpulse_service.h"
#include "kernelpulse_events.h"

#define DRIVER_NAME "kernelpulse"
#define CLASS_NAME  "kernelpulse"

static dev_t kp_dev_num;
static struct cdev kp_cdev;
static struct class *kp_class = NULL;
static struct device *kp_device = NULL;

static int kp_open(struct inode *inode, struct file *file)
{
    pr_debug("kernelpulse: opened by pid %d (%s)\n", current->pid, current->comm);
    return 0;
}

static int kp_release(struct inode *inode, struct file *file)
{
    pr_debug("kernelpulse: released by pid %d (%s)\n", current->pid, current->comm);
    return 0;
}

static ssize_t kp_read(struct file *file, char __user *buf, size_t count, loff_t *ppos)
{
    struct kp_event ev;
    int ret;

    if (count < sizeof(struct kp_event))
        return -EINVAL;

    while ((ret = kp_events_pop(&ev)) == -EAGAIN) {
        if (file->f_flags & O_NONBLOCK)
            return -EAGAIN;

        if (wait_event_interruptible(*kp_events_get_wait_queue(), kp_events_has_events()))
            return -ERESTARTSYS;
    }

    if (ret < 0)
        return ret;

    if (copy_to_user(buf, &ev, sizeof(ev)))
        return -EFAULT;

    return sizeof(ev);
}

static ssize_t kp_write(struct file *file, const char __user *buf, size_t count, loff_t *ppos)
{
    struct kp_heartbeat hb;
    int ret;

    if (count == sizeof(uint32_t)) {
        /* Backward-compatible heartbeat: 4-byte service_id */
        uint32_t sid;
        if (copy_from_user(&sid, buf, sizeof(sid)))
            return -EFAULT;

        hb.service_id = sid;
        hb.status_flags = KP_STATUS_HEALTHY;
        hb.reserved = 0;
        hb.current_metric = 0;
    } else if (count == sizeof(struct kp_heartbeat)) {
        /* Modular extended heartbeat */
        if (copy_from_user(&hb, buf, sizeof(hb)))
            return -EFAULT;
    } else {
        return -EINVAL;
    }

    ret = kp_service_heartbeat(&hb);
    if (ret < 0)
        return ret;

    return (ssize_t)count;
}

static long kp_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    switch (cmd) {
    case KP_IOC_REGISTER_SERVICE: {
        struct kp_register_req req;
        int ret;

        if (copy_from_user(&req, (void __user *)arg, sizeof(req)))
            return -EFAULT;

        ret = kp_service_register(&req);
        if (ret < 0)
            return ret;

        if (copy_to_user((void __user *)arg, &req, sizeof(req)))
            return -EFAULT;

        return 0;
    }

    case KP_IOC_UNREGISTER_SERVICE: {
        uint32_t service_id;
        if (copy_from_user(&service_id, (void __user *)arg, sizeof(service_id)))
            return -EFAULT;

        return kp_service_unregister(service_id);
    }

    case KP_IOC_GET_SERVICE: {
        struct kp_service_info info;
        int ret;

        if (copy_from_user(&info, (void __user *)arg, sizeof(info)))
            return -EFAULT;

        ret = kp_service_get_info(info.service_id, &info);
        if (ret < 0)
            return ret;

        if (copy_to_user((void __user *)arg, &info, sizeof(info)))
            return -EFAULT;

        return 0;
    }

    case KP_IOC_SET_TIMEOUT: {
        struct kp_timeout_req req;
        if (copy_from_user(&req, (void __user *)arg, sizeof(req)))
            return -EFAULT;

        return kp_service_set_timeout(req.service_id, req.timeout_ms);
    }

    case KP_IOC_HEARTBEAT: {
        struct kp_heartbeat hb;
        if (copy_from_user(&hb, (void __user *)arg, sizeof(hb)))
            return -EFAULT;

        return kp_service_heartbeat(&hb);
    }

    case KP_IOC_GET_STATS: {
        struct kp_stats stats;
        int ret = kp_service_get_stats(&stats);
        if (ret < 0)
            return ret;

        if (copy_to_user((void __user *)arg, &stats, sizeof(stats)))
            return -EFAULT;

        return 0;
    }

    case KP_IOC_GET_BUFFER_INFO: {
        struct kp_buffer_info binfo;
        int ret = kp_events_get_buffer_info(&binfo);
        if (ret < 0)
            return ret;

        if (copy_to_user((void __user *)arg, &binfo, sizeof(binfo)))
            return -EFAULT;

        return 0;
    }

    default:
        return -ENOTTY;
    }
}

static __poll_t kp_poll(struct file *file, poll_table *wait)
{
    __poll_t mask = 0;

    poll_wait(file, kp_events_get_wait_queue(), wait);

    if (kp_events_has_events())
        mask |= EPOLLIN | EPOLLRDNORM;

    mask |= EPOLLOUT | EPOLLWRNORM;

    return mask;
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

    /* Allocate chrdev region */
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

    /* Initialize event ring buffer subsystem */
    ret = kp_events_init();
    if (ret < 0) {
        pr_err("kernelpulse: failed to init event subsystem (ret=%d)\n", ret);
        goto fail_events;
    }

    /* Initialize service registry and timer workqueue engine */
    ret = kp_service_init();
    if (ret < 0) {
        pr_err("kernelpulse: failed to init service engine (ret=%d)\n", ret);
        goto fail_service;
    }

    pr_info("kernelpulse: device created successfully at /dev/%s (major %d, minor %d)\n",
            DRIVER_NAME, MAJOR(kp_dev_num), MINOR(kp_dev_num));

    return 0;

fail_service:
    kp_events_cleanup();
fail_events:
    device_destroy(kp_class, kp_dev_num);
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

    kp_service_cleanup();
    kp_events_cleanup();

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
