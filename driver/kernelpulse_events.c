#include <linux/kernel.h>
#include <linux/sched.h>
#include <linux/string.h>
#include <linux/timekeeping.h>
#include <linux/errno.h>
#include <linux/spinlock.h>
#include <linux/wait.h>

#include "kernelpulse_events.h"
#include "kernelpulse_service.h"

static struct kp_event event_ring[KP_EVENT_RING_CAPACITY];
static uint32_t ring_head = 0;
static uint32_t ring_tail = 0;
static uint32_t ring_count = 0;
static uint64_t ring_overflow_count = 0;
static uint64_t next_event_id = 1;

static DEFINE_SPINLOCK(buffer_lock);
static DECLARE_WAIT_QUEUE_HEAD(event_wait_queue);

int kp_events_init(void)
{
    unsigned long flags;

    spin_lock_irqsave(&buffer_lock, flags);
    memset(event_ring, 0, sizeof(event_ring));
    ring_head = 0;
    ring_tail = 0;
    ring_count = 0;
    ring_overflow_count = 0;
    next_event_id = 1;
    spin_unlock_irqrestore(&buffer_lock, flags);

    pr_info("kernelpulse: event ring buffer initialized (capacity %d)\n",
            KP_EVENT_RING_CAPACITY);
    return 0;
}

void kp_events_cleanup(void)
{
    unsigned long flags;

    spin_lock_irqsave(&buffer_lock, flags);
    memset(event_ring, 0, sizeof(event_ring));
    ring_head = 0;
    ring_tail = 0;
    ring_count = 0;
    spin_unlock_irqrestore(&buffer_lock, flags);

    /* Wake up any pending readers before unloading */
    wake_up_interruptible_all(&event_wait_queue);
    pr_info("kernelpulse: event ring buffer cleaned up\n");
}

void kp_events_push(uint32_t service_id, uint32_t event_type, uint32_t metric, const char *desc)
{
    unsigned long flags;
    struct kp_event *ev;

    spin_lock_irqsave(&buffer_lock, flags);

    if (ring_count == KP_EVENT_RING_CAPACITY) {
        /* Buffer is full: overwrite oldest event and increment overflow counter */
        ring_overflow_count++;
        ring_tail = (ring_tail + 1) % KP_EVENT_RING_CAPACITY;
    } else {
        ring_count++;
    }

    ev = &event_ring[ring_head];
    ev->event_id = next_event_id++;
    ev->service_id = service_id;
    ev->event_type = event_type;
    ev->timestamp_ns = ktime_get_real_ns();
    ev->metric_val = metric;

    if (desc) {
        strncpy(ev->description, desc, KP_EVENT_DESC_LEN - 1);
        ev->description[KP_EVENT_DESC_LEN - 1] = '\0';
    } else {
        ev->description[0] = '\0';
    }

    ring_head = (ring_head + 1) % KP_EVENT_RING_CAPACITY;

    spin_unlock_irqrestore(&buffer_lock, flags);

    /* Wake up waiting readers outside the spinlock */
    wake_up_interruptible(&event_wait_queue);
}

/* Concrete implementation of kp_emit_event called by kernelpulse_service.c */
void kp_emit_event(uint32_t service_id, uint32_t event_type, uint32_t metric, const char *desc)
{
    kp_events_push(service_id, event_type, metric, desc);
}

int kp_events_pop(struct kp_event *out_event)
{
    unsigned long flags;

    if (!out_event)
        return -EINVAL;

    spin_lock_irqsave(&buffer_lock, flags);

    if (ring_count == 0) {
        spin_unlock_irqrestore(&buffer_lock, flags);
        return -EAGAIN;
    }

    *out_event = event_ring[ring_tail];
    ring_tail = (ring_tail + 1) % KP_EVENT_RING_CAPACITY;
    ring_count--;

    spin_unlock_irqrestore(&buffer_lock, flags);
    return 0;
}

bool kp_events_has_events(void)
{
    unsigned long flags;
    bool has_data;

    spin_lock_irqsave(&buffer_lock, flags);
    has_data = (ring_count > 0);
    spin_unlock_irqrestore(&buffer_lock, flags);

    return has_data;
}

wait_queue_head_t *kp_events_get_wait_queue(void)
{
    return &event_wait_queue;
}

int kp_events_get_buffer_info(struct kp_buffer_info *info)
{
    unsigned long flags;

    if (!info)
        return -EINVAL;

    spin_lock_irqsave(&buffer_lock, flags);
    info->capacity = KP_EVENT_RING_CAPACITY;
    info->count = ring_count;
    info->head = ring_head;
    info->tail = ring_tail;
    info->overflow_count = ring_overflow_count;
    spin_unlock_irqrestore(&buffer_lock, flags);

    return 0;
}
