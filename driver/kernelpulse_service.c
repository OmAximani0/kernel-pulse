#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/jiffies.h>
#include <linux/timekeeping.h>
#include <linux/string.h>
#include <linux/errno.h>
#include <linux/version.h>

#include "kernelpulse_service.h"

static DEFINE_MUTEX(registry_lock);
static struct kp_service_entry service_table[KP_MAX_SERVICES];
static uint32_t next_service_id = 1;

static uint64_t total_heartbeats = 0;
static uint64_t total_incidents = 0;
static uint64_t total_events_emitted = 0;

static struct timer_list kp_timer;
static struct work_struct kp_eval_work;
static bool timer_running = false;

/* Fallback stub for Stage 3; Stage 4 replaces this with ring buffer insertion */
void __attribute__((weak)) kp_emit_event(uint32_t service_id, uint32_t event_type, uint32_t metric, const char *desc)
{
    total_events_emitted++;
    pr_info("kernelpulse: [EVENT] svc=%u type=%u metric=%u desc='%s'\n",
            service_id, event_type, metric, desc ? desc : "");
}

static void kp_eval_work_fn(struct work_struct *work)
{
    int i;
    uint64_t now_jiffies = get_jiffies_64();

    mutex_lock(&registry_lock);

    for (i = 0; i < KP_MAX_SERVICES; i++) {
        struct kp_service_entry *svc = &service_table[i];
        uint64_t elapsed_ms;

        if (!svc->active)
            continue;

        /* Check 1: Periodic Heartbeat Deadline */
        if (svc->monitor_mask & KP_MON_HEARTBEAT) {
            elapsed_ms = jiffies_to_msecs(now_jiffies - svc->last_heartbeat_jiffies);

            if (elapsed_ms > svc->timeout_ms) {
                if (svc->state == KP_STATE_HEALTHY) {
                    char desc[KP_EVENT_DESC_LEN];
                    svc->state = KP_STATE_FAILED;
                    svc->incident_count++;
                    total_incidents++;

                    snprintf(desc, sizeof(desc), "Heartbeat missed: elapsed %llums > %ums",
                             elapsed_ms, svc->timeout_ms);

                    pr_warn("kernelpulse: service '%s' (ID %u) transitioned to FAILED: %s\n",
                            svc->name, svc->service_id, desc);

                    kp_emit_event(svc->service_id, KP_EVENT_SERVICE_FAILED, 0, desc);
                }
            }
        }

        /* Check 2: Metric Threshold Check */
        if (svc->monitor_mask & KP_MON_METRIC_THRESHOLD) {
            if (svc->last_metric > svc->metric_threshold) {
                if (!svc->metric_alert_active) {
                    char desc[KP_EVENT_DESC_LEN];
                    svc->metric_alert_active = true;
                    svc->incident_count++;
                    total_incidents++;

                    snprintf(desc, sizeof(desc), "Metric exceeded: val=%u > thresh=%u",
                             svc->last_metric, svc->metric_threshold);

                    pr_warn("kernelpulse: service '%s' (ID %u) threshold alert: %s\n",
                            svc->name, svc->service_id, desc);

                    kp_emit_event(svc->service_id, KP_EVENT_METRIC_EXCEEDED, svc->last_metric, desc);
                }
            } else {
                svc->metric_alert_active = false;
            }
        }

        /* Check 3: Explicit Health Status Flags */
        if (svc->monitor_mask & KP_MON_STATUS_FLAGS) {
            if (svc->status_flags == KP_STATUS_DEGRADED && svc->state == KP_STATE_HEALTHY) {
                svc->state = KP_STATE_DEGRADED;
                kp_emit_event(svc->service_id, KP_EVENT_SERVICE_DEGRADED, 0, "Reported degraded status");
            }
        }
    }

    mutex_unlock(&registry_lock);
}

static void kp_timer_callback(struct timer_list *t)
{
    /* Timer context is atomic: never sleep here, delegate to workqueue */
    schedule_work(&kp_eval_work);

    /* Reschedule timer */
    mod_timer(&kp_timer, jiffies + msecs_to_jiffies(KP_TIMER_INTERVAL_MS));
}

int kp_service_init(void)
{
    memset(service_table, 0, sizeof(service_table));
    next_service_id = 1;
    total_heartbeats = 0;
    total_incidents = 0;
    total_events_emitted = 0;

    INIT_WORK(&kp_eval_work, kp_eval_work_fn);
    timer_setup(&kp_timer, kp_timer_callback, 0);

    /* Start periodic evaluation timer */
    mod_timer(&kp_timer, jiffies + msecs_to_jiffies(KP_TIMER_INTERVAL_MS));
    timer_running = true;

    pr_info("kernelpulse: service registry and timer engine initialized (interval %dms)\n",
            KP_TIMER_INTERVAL_MS);
    return 0;
}

void kp_service_cleanup(void)
{
    if (timer_running) {
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 1, 0)
        timer_delete_sync(&kp_timer);
#else
        del_timer_sync(&kp_timer);
#endif
        timer_running = false;
    }
    cancel_work_sync(&kp_eval_work);

    mutex_lock(&registry_lock);
    memset(service_table, 0, sizeof(service_table));
    mutex_unlock(&registry_lock);

    pr_info("kernelpulse: service registry and timer engine cleaned up\n");
}

int kp_service_register(struct kp_register_req *req)
{
    int i, free_slot = -1;
    struct kp_service_entry *svc = NULL;
    char desc[KP_EVENT_DESC_LEN];

    if (!req)
        return -EINVAL;

    /* Ensure name is non-empty and properly terminated */
    req->name[KP_SERVICE_NAME_LEN - 1] = '\0';
    if (strlen(req->name) == 0)
        return -EINVAL;

    /* Default timeout fallback if invalid */
    if (req->timeout_ms < 100)
        req->timeout_ms = 7000;

    /* Default monitor mask fallback if not specified */
    if (req->monitor_mask == 0)
        req->monitor_mask = KP_MON_HEARTBEAT;

    mutex_lock(&registry_lock);

    /* Find free slot and ensure service name is unique */
    for (i = 0; i < KP_MAX_SERVICES; i++) {
        if (service_table[i].active) {
            if (strncmp(service_table[i].name, req->name, KP_SERVICE_NAME_LEN) == 0) {
                mutex_unlock(&registry_lock);
                pr_warn("kernelpulse: registration rejected: service '%s' already exists\n", req->name);
                return -EEXIST;
            }
        } else if (free_slot == -1) {
            free_slot = i;
        }
    }

    if (free_slot == -1) {
        mutex_unlock(&registry_lock);
        pr_warn("kernelpulse: registration rejected: registry full (max %d)\n", KP_MAX_SERVICES);
        return -ENOSPC;
    }

    svc = &service_table[free_slot];
    svc->service_id = next_service_id++;
    strncpy(svc->name, req->name, KP_SERVICE_NAME_LEN - 1);
    svc->name[KP_SERVICE_NAME_LEN - 1] = '\0';
    svc->timeout_ms = req->timeout_ms;
    svc->monitor_mask = req->monitor_mask;
    svc->metric_threshold = req->metric_threshold;
    svc->state = KP_STATE_HEALTHY;
    svc->last_heartbeat_jiffies = get_jiffies_64();
    svc->reg_time_ns = ktime_get_real_ns();
    svc->heartbeat_count = 0;
    svc->incident_count = 0;
    svc->last_metric = 0;
    svc->status_flags = KP_STATUS_HEALTHY;
    svc->active = true;
    svc->metric_alert_active = false;

    req->assigned_service_id = svc->service_id;

    snprintf(desc, sizeof(desc), "Service '%s' registered with timeout %ums",
             svc->name, svc->timeout_ms);

    mutex_unlock(&registry_lock);

    pr_info("kernelpulse: service registered: ID=%u name='%s' timeout=%ums mask=0x%x\n",
            svc->service_id, svc->name, svc->timeout_ms, svc->monitor_mask);

    kp_emit_event(svc->service_id, KP_EVENT_SERVICE_REGISTERED, 0, desc);
    return 0;
}

int kp_service_unregister(uint32_t service_id)
{
    int i;
    char desc[KP_EVENT_DESC_LEN];
    char name[KP_SERVICE_NAME_LEN] = {0};

    if (service_id == 0)
        return -EINVAL;

    mutex_lock(&registry_lock);

    for (i = 0; i < KP_MAX_SERVICES; i++) {
        struct kp_service_entry *svc = &service_table[i];
        if (svc->active && svc->service_id == service_id) {
            strncpy(name, svc->name, sizeof(name) - 1);
            svc->active = false;
            memset(svc, 0, sizeof(*svc));

            snprintf(desc, sizeof(desc), "Service '%s' (ID %u) unregistered", name, service_id);
            mutex_unlock(&registry_lock);

            pr_info("kernelpulse: service unregistered: ID=%u name='%s'\n", service_id, name);
            kp_emit_event(service_id, KP_EVENT_SERVICE_UNREGISTERED, 0, desc);
            return 0;
        }
    }

    mutex_unlock(&registry_lock);
    return -ESRCH;
}

int kp_service_get_info(uint32_t service_id, struct kp_service_info *info)
{
    int i;

    if (!info)
        return -EINVAL;

    mutex_lock(&registry_lock);

    for (i = 0; i < KP_MAX_SERVICES; i++) {
        struct kp_service_entry *svc = &service_table[i];
        if (svc->active && svc->service_id == service_id) {
            info->service_id = svc->service_id;
            strncpy(info->name, svc->name, KP_SERVICE_NAME_LEN);
            info->timeout_ms = svc->timeout_ms;
            info->monitor_mask = svc->monitor_mask;
            info->metric_threshold = svc->metric_threshold;
            info->state = svc->state;
            info->last_heartbeat_ms = jiffies_to_msecs(get_jiffies_64() - svc->last_heartbeat_jiffies);
            info->reg_time_ms = svc->reg_time_ns / 1000000ULL;
            info->heartbeat_count = svc->heartbeat_count;
            info->incident_count = svc->incident_count;
            info->last_metric = svc->last_metric;
            info->status_flags = svc->status_flags;
            info->reserved = 0;

            mutex_unlock(&registry_lock);
            return 0;
        }
    }

    mutex_unlock(&registry_lock);
    return -ESRCH;
}

int kp_service_set_timeout(uint32_t service_id, uint32_t timeout_ms)
{
    int i;

    if (service_id == 0 || timeout_ms < 100)
        return -EINVAL;

    mutex_lock(&registry_lock);

    for (i = 0; i < KP_MAX_SERVICES; i++) {
        struct kp_service_entry *svc = &service_table[i];
        if (svc->active && svc->service_id == service_id) {
            svc->timeout_ms = timeout_ms;
            mutex_unlock(&registry_lock);
            pr_info("kernelpulse: updated timeout for svc %u to %ums\n", service_id, timeout_ms);
            return 0;
        }
    }

    mutex_unlock(&registry_lock);
    return -ESRCH;
}

int kp_service_heartbeat(const struct kp_heartbeat *hb)
{
    int i;
    bool recovered = false;
    char svc_name[KP_SERVICE_NAME_LEN] = {0};

    if (!hb || hb->service_id == 0)
        return -EINVAL;

    mutex_lock(&registry_lock);

    for (i = 0; i < KP_MAX_SERVICES; i++) {
        struct kp_service_entry *svc = &service_table[i];
        if (svc->active && svc->service_id == hb->service_id) {
            svc->last_heartbeat_jiffies = get_jiffies_64();
            svc->heartbeat_count++;
            svc->last_metric = hb->current_metric;
            svc->status_flags = hb->status_flags;
            total_heartbeats++;

            /* Recovery detection: if service was FAILED, recover upon heartbeat */
            if (svc->state == KP_STATE_FAILED) {
                svc->state = KP_STATE_HEALTHY;
                recovered = true;
                strncpy(svc_name, svc->name, sizeof(svc_name) - 1);
            }

            mutex_unlock(&registry_lock);

            if (recovered) {
                char desc[KP_EVENT_DESC_LEN];
                snprintf(desc, sizeof(desc), "Service '%s' recovered upon valid heartbeat", svc_name);
                pr_info("kernelpulse: service '%s' (ID %u) RECOVERED\n", svc_name, hb->service_id);
                kp_emit_event(hb->service_id, KP_EVENT_SERVICE_RECOVERED, hb->current_metric, desc);
            }

            return 0;
        }
    }

    mutex_unlock(&registry_lock);
    return -ESRCH;
}

int kp_service_get_stats(struct kp_stats *stats)
{
    int i;

    if (!stats)
        return -EINVAL;

    memset(stats, 0, sizeof(*stats));

    mutex_lock(&registry_lock);

    for (i = 0; i < KP_MAX_SERVICES; i++) {
        struct kp_service_entry *svc = &service_table[i];
        if (!svc->active)
            continue;

        stats->registered_services++;
        if (svc->state == KP_STATE_HEALTHY)
            stats->healthy_services++;
        else if (svc->state == KP_STATE_FAILED)
            stats->failed_services++;
        else if (svc->state == KP_STATE_DEGRADED)
            stats->degraded_services++;
    }

    stats->total_heartbeats = total_heartbeats;
    stats->total_incidents = total_incidents;
    stats->total_events_emitted = total_events_emitted;

    mutex_unlock(&registry_lock);
    return 0;
}
