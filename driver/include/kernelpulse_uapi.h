#ifndef _KERNELPULSE_UAPI_H
#define _KERNELPULSE_UAPI_H

#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/ioctl.h>
#else
#include <stdint.h>
#include <sys/ioctl.h>
#endif

/* Maximum length limits */
#define KP_SERVICE_NAME_LEN 32
#define KP_EVENT_DESC_LEN   64

/* Device path */
#define KP_DEV_NAME "kernelpulse"
#define KP_DEV_PATH "/dev/kernelpulse"

/* Service Health States */
#define KP_STATE_HEALTHY   0
#define KP_STATE_FAILED    1
#define KP_STATE_DEGRADED  2

/* Modular Monitoring Policy Masks (bitmask configurable per service) */
#define KP_MON_HEARTBEAT        (1U << 0) /* Check periodic heartbeat arrival within timeout */
#define KP_MON_METRIC_THRESHOLD (1U << 1) /* Alert if reported metric exceeds threshold */
#define KP_MON_STATUS_FLAGS     (1U << 2) /* Monitor explicit service status payload */

/* Service Reported Status Flags */
#define KP_STATUS_HEALTHY       0
#define KP_STATUS_DEGRADED      1
#define KP_STATUS_CRITICAL      2

/* Incident / Event Types */
#define KP_EVENT_NONE                 0
#define KP_EVENT_SERVICE_REGISTERED   1
#define KP_EVENT_SERVICE_UNREGISTERED 2
#define KP_EVENT_HEARTBEAT_MISSED     3
#define KP_EVENT_METRIC_EXCEEDED      4
#define KP_EVENT_SERVICE_DEGRADED     5
#define KP_EVENT_SERVICE_FAILED       6
#define KP_EVENT_SERVICE_RECOVERED    7

/* Structures for User/Kernel Communication */

/* Registration request payload */
struct kp_register_req {
    char name[KP_SERVICE_NAME_LEN];
    uint32_t timeout_ms;
    uint32_t monitor_mask;
    uint32_t metric_threshold;
    uint32_t assigned_service_id; /* Output from driver */
};

/* Timeout modification request */
struct kp_timeout_req {
    uint32_t service_id;
    uint32_t timeout_ms;
};

/* Heartbeat payload (passed via IOCTL or write()) */
struct kp_heartbeat {
    uint32_t service_id;
    uint16_t status_flags;   /* e.g., KP_STATUS_HEALTHY */
    uint16_t reserved;
    uint32_t current_metric; /* e.g., queue size, error count */
};

/* Query service details */
struct kp_service_info {
    uint32_t service_id;
    char name[KP_SERVICE_NAME_LEN];
    uint32_t timeout_ms;
    uint32_t monitor_mask;
    uint32_t metric_threshold;
    uint32_t state;
    uint64_t last_heartbeat_ms;
    uint64_t reg_time_ms;
    uint32_t heartbeat_count;
    uint32_t incident_count;
    uint32_t last_metric;
    uint16_t status_flags;
    uint16_t reserved;
};

/* Kernel incident event structure read from ring buffer */
struct kp_event {
    uint64_t event_id;
    uint32_t service_id;
    uint32_t event_type;
    uint64_t timestamp_ns;
    uint32_t metric_val;
    char description[KP_EVENT_DESC_LEN];
};

/* Driver global statistics */
struct kp_stats {
    uint32_t registered_services;
    uint32_t healthy_services;
    uint32_t failed_services;
    uint32_t degraded_services;
    uint64_t total_heartbeats;
    uint64_t total_incidents;
    uint64_t total_events_emitted;
    uint64_t ring_buffer_overflows;
};

/* Ring buffer telemetry */
struct kp_buffer_info {
    uint32_t capacity;
    uint32_t count;
    uint32_t head;
    uint32_t tail;
    uint64_t overflow_count;
};

/* IOCTL Definitions */
#define KP_IOC_MAGIC 'k'

#define KP_IOC_REGISTER_SERVICE   _IOWR(KP_IOC_MAGIC, 0x01, struct kp_register_req)
#define KP_IOC_UNREGISTER_SERVICE _IOW(KP_IOC_MAGIC, 0x02, uint32_t)
#define KP_IOC_GET_SERVICE        _IOWR(KP_IOC_MAGIC, 0x03, struct kp_service_info)
#define KP_IOC_SET_TIMEOUT        _IOW(KP_IOC_MAGIC, 0x04, struct kp_timeout_req)
#define KP_IOC_HEARTBEAT          _IOW(KP_IOC_MAGIC, 0x05, struct kp_heartbeat)
#define KP_IOC_GET_STATS          _IOR(KP_IOC_MAGIC, 0x06, struct kp_stats)
#define KP_IOC_GET_BUFFER_INFO    _IOR(KP_IOC_MAGIC, 0x07, struct kp_buffer_info)

#endif /* _KERNELPULSE_UAPI_H */
