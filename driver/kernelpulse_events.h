#ifndef _KERNELPULSE_EVENTS_H
#define _KERNELPULSE_EVENTS_H

#include <linux/types.h>
#include <linux/spinlock.h>
#include <linux/wait.h>

#include "include/kernelpulse_uapi.h"

#define KP_EVENT_RING_CAPACITY 256

int kp_events_init(void);
void kp_events_cleanup(void);
void kp_events_push(uint32_t service_id, uint32_t event_type, uint32_t metric, const char *desc);
int kp_events_pop(struct kp_event *out_event);
bool kp_events_has_events(void);
wait_queue_head_t *kp_events_get_wait_queue(void);
int kp_events_get_buffer_info(struct kp_buffer_info *info);

#endif /* _KERNELPULSE_EVENTS_H */
