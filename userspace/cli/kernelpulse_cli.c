#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <inttypes.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <time.h>

#include "../../driver/include/kernelpulse_uapi.h"

static volatile sig_atomic_t g_running = 1;

static void sig_handler(int sig)
{
    (void)sig;
    g_running = 0;
}

static const char *state_to_str(uint32_t state)
{
    switch (state) {
    case KP_STATE_HEALTHY:  return "HEALTHY";
    case KP_STATE_FAILED:   return "FAILED";
    case KP_STATE_DEGRADED: return "DEGRADED";
    default:                return "UNKNOWN";
    }
}

static const char *event_type_to_str(uint32_t event_type)
{
    switch (event_type) {
    case KP_EVENT_SERVICE_REGISTERED:   return "SERVICE_REGISTERED";
    case KP_EVENT_SERVICE_UNREGISTERED: return "SERVICE_UNREGISTERED";
    case KP_EVENT_HEARTBEAT_MISSED:     return "HEARTBEAT_MISSED";
    case KP_EVENT_METRIC_EXCEEDED:      return "METRIC_EXCEEDED";
    case KP_EVENT_SERVICE_DEGRADED:     return "SERVICE_DEGRADED";
    case KP_EVENT_SERVICE_FAILED:       return "SERVICE_FAILED";
    case KP_EVENT_SERVICE_RECOVERED:    return "SERVICE_RECOVERED";
    default:                            return "UNKNOWN_EVENT";
    }
}

static void print_usage(const char *prog)
{
    fprintf(stderr,
        "KernelPulse Diagnostic CLI Utility (kp-cli)\n"
        "Usage: %s <command> [arguments]\n\n"
        "Commands:\n"
        "  register <name> <timeout_ms> [policy_mask] [metric_threshold]\n"
        "      Register a new service. Policy bitmask: 1=Heartbeat (default), 2=Threshold, 4=Status\n"
        "  unregister <service_id>\n"
        "      Unregister an existing service\n"
        "  heartbeat <service_id> [metric_val] [status_code]\n"
        "      Send a heartbeat ping with optional metric and status\n"
        "  get <service_id>\n"
        "      Query current health status and metrics of a service\n"
        "  set-timeout <service_id> <timeout_ms>\n"
        "      Update the timeout threshold for a service\n"
        "  stats\n"
        "      Show driver global telemetry and counters\n"
        "  buffer\n"
        "      Show ring buffer capacity, count, and overflow statistics\n"
        "  listen [max_events]\n"
        "      Stream real-time kernel incident events using poll() and read()\n",
        prog);
}

static int open_device(void)
{
    int fd = open(KP_DEV_PATH, O_RDWR);
    if (fd < 0) {
        perror("Error opening " KP_DEV_PATH);
        fprintf(stderr, "Ensure the kernelpulse module is loaded ('make load' or 'sudo insmod ...')\n");
    }
    return fd;
}

static int cmd_register(int argc, char **argv)
{
    struct kp_register_req req;
    int fd;

    if (argc < 4) {
        fprintf(stderr, "Usage: %s register <name> <timeout_ms> [policy_mask] [threshold]\n", argv[0]);
        return 1;
    }

    memset(&req, 0, sizeof(req));
    strncpy(req.name, argv[2], sizeof(req.name) - 1);
    req.timeout_ms = (uint32_t)strtoul(argv[3], NULL, 10);
    req.monitor_mask = (argc >= 5) ? (uint32_t)strtoul(argv[4], NULL, 0) : KP_MON_HEARTBEAT;
    req.metric_threshold = (argc >= 6) ? (uint32_t)strtoul(argv[5], NULL, 10) : 0;

    fd = open_device();
    if (fd < 0) return 1;

    if (ioctl(fd, KP_IOC_REGISTER_SERVICE, &req) < 0) {
        perror("ioctl(KP_IOC_REGISTER_SERVICE) failed");
        close(fd);
        return 1;
    }

    close(fd);
    printf("Successfully registered service:\n");
    printf("  ID:               %u\n", req.assigned_service_id);
    printf("  Name:             %s\n", req.name);
    printf("  Timeout:          %u ms\n", req.timeout_ms);
    printf("  Policy Mask:      0x%02x\n", req.monitor_mask);
    printf("  Metric Threshold: %u\n", req.metric_threshold);
    return 0;
}

static int cmd_unregister(int argc, char **argv)
{
    uint32_t sid;
    int fd;

    if (argc < 3) {
        fprintf(stderr, "Usage: %s unregister <service_id>\n", argv[0]);
        return 1;
    }

    sid = (uint32_t)strtoul(argv[2], NULL, 10);
    fd = open_device();
    if (fd < 0) return 1;

    if (ioctl(fd, KP_IOC_UNREGISTER_SERVICE, sid) < 0) {
        perror("ioctl(KP_IOC_UNREGISTER_SERVICE) failed");
        close(fd);
        return 1;
    }

    close(fd);
    printf("Successfully unregistered service ID %u\n", sid);
    return 0;
}

static int cmd_heartbeat(int argc, char **argv)
{
    struct kp_heartbeat hb;
    int fd;
    ssize_t bytes_written;

    if (argc < 3) {
        fprintf(stderr, "Usage: %s heartbeat <service_id> [metric_val] [status_code]\n", argv[0]);
        return 1;
    }

    memset(&hb, 0, sizeof(hb));
    hb.service_id = (uint32_t)strtoul(argv[2], NULL, 10);
    hb.current_metric = (argc >= 4) ? (uint32_t)strtoul(argv[3], NULL, 10) : 0;
    hb.status_flags = (argc >= 5) ? (uint16_t)strtoul(argv[4], NULL, 10) : KP_STATUS_HEALTHY;

    fd = open_device();
    if (fd < 0) return 1;

    bytes_written = write(fd, &hb, sizeof(hb));
    if (bytes_written < 0) {
        perror("write(heartbeat) failed");
        close(fd);
        return 1;
    }

    close(fd);
    printf("Heartbeat sent for service ID %u (metric=%u, status=%u)\n",
           hb.service_id, hb.current_metric, hb.status_flags);
    return 0;
}

static int cmd_get(int argc, char **argv)
{
    struct kp_service_info info;
    int fd;

    if (argc < 3) {
        fprintf(stderr, "Usage: %s get <service_id>\n", argv[0]);
        return 1;
    }

    memset(&info, 0, sizeof(info));
    info.service_id = (uint32_t)strtoul(argv[2], NULL, 10);

    fd = open_device();
    if (fd < 0) return 1;

    if (ioctl(fd, KP_IOC_GET_SERVICE, &info) < 0) {
        perror("ioctl(KP_IOC_GET_SERVICE) failed");
        close(fd);
        return 1;
    }

    close(fd);
    printf("Service Status (ID: %u):\n", info.service_id);
    printf("  Name:             %s\n", info.name);
    printf("  State:            %s (%u)\n", state_to_str(info.state), info.state);
    printf("  Timeout:          %u ms\n", info.timeout_ms);
    printf("  Policy Mask:      0x%02x\n", info.monitor_mask);
    printf("  Metric Threshold: %u\n", info.metric_threshold);
    printf("  Last Metric:      %u\n", info.last_metric);
    printf("  Last Heartbeat:   %" PRIu64 " ms ago\n", info.last_heartbeat_ms);
    printf("  Total Heartbeats: %u\n", info.heartbeat_count);
    printf("  Total Incidents:  %u\n", info.incident_count);
    return 0;
}

static int cmd_set_timeout(int argc, char **argv)
{
    struct kp_timeout_req req;
    int fd;

    if (argc < 4) {
        fprintf(stderr, "Usage: %s set-timeout <service_id> <timeout_ms>\n", argv[0]);
        return 1;
    }

    req.service_id = (uint32_t)strtoul(argv[2], NULL, 10);
    req.timeout_ms = (uint32_t)strtoul(argv[3], NULL, 10);

    fd = open_device();
    if (fd < 0) return 1;

    if (ioctl(fd, KP_IOC_SET_TIMEOUT, &req) < 0) {
        perror("ioctl(KP_IOC_SET_TIMEOUT) failed");
        close(fd);
        return 1;
    }

    close(fd);
    printf("Updated service ID %u timeout to %u ms\n", req.service_id, req.timeout_ms);
    return 0;
}

static int cmd_stats(void)
{
    struct kp_stats stats;
    int fd = open_device();
    if (fd < 0) return 1;

    if (ioctl(fd, KP_IOC_GET_STATS, &stats) < 0) {
        perror("ioctl(KP_IOC_GET_STATS) failed");
        close(fd);
        return 1;
    }

    close(fd);
    printf("KernelPulse Driver Statistics:\n");
    printf("  Registered Services:    %u\n", stats.registered_services);
    printf("  Healthy Services:       %u\n", stats.healthy_services);
    printf("  Failed Services:        %u\n", stats.failed_services);
    printf("  Degraded Services:      %u\n", stats.degraded_services);
    printf("  Total Heartbeats:       %" PRIu64 "\n", stats.total_heartbeats);
    printf("  Total Incidents:        %" PRIu64 "\n", stats.total_incidents);
    printf("  Total Events Emitted:   %" PRIu64 "\n", stats.total_events_emitted);
    printf("  Ring Buffer Overflows:  %" PRIu64 "\n", stats.ring_buffer_overflows);
    return 0;
}

static int cmd_buffer(void)
{
    struct kp_buffer_info binfo;
    int fd = open_device();
    if (fd < 0) return 1;

    if (ioctl(fd, KP_IOC_GET_BUFFER_INFO, &binfo) < 0) {
        perror("ioctl(KP_IOC_GET_BUFFER_INFO) failed");
        close(fd);
        return 1;
    }

    close(fd);
    printf("Ring Buffer Status:\n");
    printf("  Capacity:       %u\n", binfo.capacity);
    printf("  Current Count:  %u\n", binfo.count);
    printf("  Head Index:     %u\n", binfo.head);
    printf("  Tail Index:     %u\n", binfo.tail);
    printf("  Overflow Count: %" PRIu64 "\n", binfo.overflow_count);
    return 0;
}

static int cmd_listen(int argc, char **argv)
{
    int max_events = (argc >= 3) ? atoi(argv[2]) : 0;
    int event_count = 0;
    int fd = open_device();
    struct pollfd pfd;

    if (fd < 0) return 1;

    signal(SIGINT, sig_handler);
    signal(SIGTERM, sig_handler);

    printf("Listening for KernelPulse events (Ctrl+C to stop)...\n");
    printf("%-8s | %-12s | %-6s | %-22s | %-8s | %s\n",
           "EVENT_ID", "TIMESTAMP_MS", "SVC_ID", "EVENT_TYPE", "METRIC", "DESCRIPTION");
    printf("----------------------------------------------------------------------------------------\n");

    pfd.fd = fd;
    pfd.events = POLLIN | POLLRDNORM;

    while (g_running) {
        int poll_ret = poll(&pfd, 1, 1000);
        if (poll_ret < 0) {
            if (errno == EINTR) break;
            perror("poll() error");
            break;
        }

        if (poll_ret == 0) continue; /* Timeout, loop to check g_running */

        if (pfd.revents & (POLLIN | POLLRDNORM)) {
            struct kp_event ev;
            ssize_t bytes_read = read(fd, &ev, sizeof(ev));

            if (bytes_read == sizeof(ev)) {
                uint64_t ms = ev.timestamp_ns / 1000000ULL;
                printf("%-8" PRIu64 " | %-12" PRIu64 " | %-6u | %-22s | %-8u | %s\n",
                       ev.event_id, ms, ev.service_id, event_type_to_str(ev.event_type),
                       ev.metric_val, ev.description);
                fflush(stdout);

                event_count++;
                if (max_events > 0 && event_count >= max_events)
                    break;
            } else if (bytes_read < 0 && errno != EAGAIN && errno != EINTR) {
                perror("read(event) error");
                break;
            }
        }
    }

    close(fd);
    printf("Listener stopped. Received %d events.\n", event_count);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    if (strcmp(argv[1], "register") == 0)
        return cmd_register(argc, argv);
    else if (strcmp(argv[1], "unregister") == 0)
        return cmd_unregister(argc, argv);
    else if (strcmp(argv[1], "heartbeat") == 0)
        return cmd_heartbeat(argc, argv);
    else if (strcmp(argv[1], "get") == 0)
        return cmd_get(argc, argv);
    else if (strcmp(argv[1], "set-timeout") == 0)
        return cmd_set_timeout(argc, argv);
    else if (strcmp(argv[1], "stats") == 0)
        return cmd_stats();
    else if (strcmp(argv[1], "buffer") == 0)
        return cmd_buffer();
    else if (strcmp(argv[1], "listen") == 0)
        return cmd_listen(argc, argv);
    else if (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "help") == 0) {
        print_usage(argv[0]);
        return 0;
    } else {
        fprintf(stderr, "Unknown command '%s'\n\n", argv[1]);
        print_usage(argv[0]);
        return 1;
    }
}
