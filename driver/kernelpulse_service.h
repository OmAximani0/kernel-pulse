#ifndef _KERNELPULSE_SERVICE_H
#define _KERNELPULSE_SERVICE_H

#include <linux/types.h>
#include <linux/timer.h>
#include <linux/workqueue.h>
#include <linux/mutex.h>

#include "include/kernelpulse_uapi.h"

#define KP_MAX_SERVICES 64
#define KP_TIMER_INTERVAL_MS 500

struct kp_service_entry {
    uint32_t service_id;
    char name[KP_SERVICE_NAME_LEN];
    uint32_t timeout_ms;
    uint32_t monitor_mask;
    uint32_t metric_threshold;
    uint32_t state;
    uint64_t last_heartbeat_jiffies;
    uint64_t reg_time_ns;
    uint32_t heartbeat_count;
    uint32_t incident_count;
    uint32_t last_metric;
    uint16_t status_flags;
    bool active;
    bool metric_alert_active;
};

int kp_service_init(void);
void kp_service_cleanup(void);
int kp_service_register(struct kp_register_req *req);
int kp_service_unregister(uint32_t service_id);
int kp_service_get_info(uint32_t service_id, struct kp_service_info *info);
int kp_service_set_timeout(uint32_t service_id, uint32_t timeout_ms);
int kp_service_heartbeat(const struct kp_heartbeat *hb);
int kp_service_get_stats(struct kp_stats *stats);

/* Hook for event emission (implemented in kernelpulse_events.c in Stage 4) */
void kp_emit_event(uint32_t service_id, uint32_t event_type, uint32_t metric, const char *desc);

#endif /* _KERNELPULSE_SERVICE_H */
