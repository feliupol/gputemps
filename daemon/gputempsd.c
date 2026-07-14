#define _GNU_SOURCE

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <systemd/sd-bus.h>

#define SNAPSHOT_MAX_BYTES 16384u
#define COLLECTOR_TIMEOUT_MS 5000
#define DEFAULT_REFRESH_MS 1000u

#define BUS_NAME "org.feliupol.GpuTemps"
#define OBJECT_PATH "/org/feliupol/GpuTemps"
#define INTERFACE_NAME "org.feliupol.GpuTemps"

typedef struct {
    const char *collector_path;
    unsigned int refresh_ms;
    char snapshot[SNAPSHOT_MAX_BYTES];
} Daemon;

static volatile sig_atomic_t running = 1;

static void signal_handler(int signal_number)
{
    (void)signal_number;
    running = 0;
}

static uint64_t monotonic_usec(void)
{
    struct timespec time;

    if (clock_gettime(CLOCK_MONOTONIC, &time) < 0)
        return 0;

    return (uint64_t)time.tv_sec * UINT64_C(1000000) + (uint64_t)time.tv_nsec / 1000u;
}

static int parse_positive_uint(const char *text, unsigned int *value)
{
    char *end = NULL;
    unsigned long parsed;

    if (!text || !*text || !value)
        return -1;

    errno = 0;
    parsed = strtoul(text, &end, 10);
    if (errno != 0 || !end || *end != '\0' || parsed == 0 || parsed > UINT32_MAX)
        return -1;

    *value = (unsigned int)parsed;
    return 0;
}

static int read_collector_output(const char *collector_path, char *output, size_t output_size)
{
    int pipe_fds[2];
    pid_t child;
    size_t length = 0;
    int status = 0;
    bool timed_out = false;

    if (!collector_path || !output || output_size < 2)
        return -1;

    if (pipe2(pipe_fds, O_CLOEXEC) < 0)
        return -1;

    child = fork();
    if (child < 0) {
        close(pipe_fds[0]);
        close(pipe_fds[1]);
        return -1;
    }

    if (child == 0) {
        if (dup2(pipe_fds[1], STDOUT_FILENO) < 0)
            _exit(127);

        close(pipe_fds[0]);
        close(pipe_fds[1]);
        execl(collector_path, collector_path, "--json", "--once", (char *)NULL);
        _exit(127);
    }

    close(pipe_fds[1]);

    while (length < output_size - 1) {
        struct pollfd poll_fd = {.fd = pipe_fds[0], .events = POLLIN};
        int poll_result = poll(&poll_fd, 1, COLLECTOR_TIMEOUT_MS);

        if (poll_result == 0) {
            timed_out = true;
            break;
        }

        if (poll_result < 0) {
            if (errno == EINTR)
                continue;
            break;
        }

        if (poll_fd.revents & POLLIN) {
            ssize_t bytes_read = read(pipe_fds[0], output + length, output_size - 1 - length);

            if (bytes_read > 0) {
                length += (size_t)bytes_read;
                continue;
            }

            if (bytes_read < 0 && errno == EINTR)
                continue;
        }

        if (poll_fd.revents & (POLLERR | POLLHUP | POLLNVAL))
            break;
    }

    close(pipe_fds[0]);

    if (timed_out)
        kill(child, SIGTERM);

    while (waitpid(child, &status, 0) < 0) {
        if (errno != EINTR)
            return -1;
    }

    output[length] = '\0';

    if (timed_out || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
        return -1;

    return length == 0 ? -1 : 0;
}

static bool normalize_snapshot(char *snapshot)
{
    char *line_end;
    char *end;

    if (!snapshot || snapshot[0] != '{')
        return false;

    line_end = strchr(snapshot, '\n');
    if (line_end)
        *line_end = '\0';

    end = snapshot + strlen(snapshot);
    while (end > snapshot && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r'))
        *--end = '\0';

    return end > snapshot && end[-1] == '}';
}

static void refresh_snapshot(Daemon *daemon)
{
    char candidate[SNAPSHOT_MAX_BYTES];

    if (read_collector_output(daemon->collector_path, candidate, sizeof(candidate)) < 0) {
        fprintf(stderr, "warning: collector failed; retaining the previous snapshot\n");
        return;
    }

    if (!normalize_snapshot(candidate)) {
        fprintf(stderr, "warning: collector returned invalid JSON; retaining the previous snapshot\n");
        return;
    }

    snprintf(daemon->snapshot, sizeof(daemon->snapshot), "%s", candidate);
}

static int get_latest(sd_bus_message *message, void *userdata, sd_bus_error *error)
{
    Daemon *daemon = userdata;

    (void)error;
    return sd_bus_reply_method_return(message, "s", daemon->snapshot);
}

static const sd_bus_vtable daemon_vtable[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("GetLatest", "", "s", get_latest, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_VTABLE_END,
};

static void print_usage(const char *program)
{
    fprintf(
        stderr,
        "Usage: %s [--collector PATH] [--refresh-ms MILLISECONDS]\n",
        program
    );
}

static int parse_arguments(int argc, char *argv[], Daemon *daemon)
{
    for (int index = 1; index < argc; index++) {
        if (strcmp(argv[index], "--collector") == 0 && index + 1 < argc) {
            daemon->collector_path = argv[++index];
        } else if (strcmp(argv[index], "--refresh-ms") == 0 && index + 1 < argc) {
            if (parse_positive_uint(argv[++index], &daemon->refresh_ms) < 0)
                return -1;
        } else if (strcmp(argv[index], "--help") == 0) {
            print_usage(argv[0]);
            exit(0);
        } else {
            return -1;
        }
    }

    return 0;
}

int main(int argc, char *argv[])
{
    Daemon daemon = {
        .collector_path = GPUTEMPS_DEFAULT_COLLECTOR,
        .refresh_ms = DEFAULT_REFRESH_MS,
        .snapshot = "{\"timestamp\":0,\"gpus\":[]}",
    };
    sd_bus *bus = NULL;
    uint64_t next_refresh_usec;
    int result;

    if (parse_arguments(argc, argv, &daemon) < 0) {
        print_usage(argv[0]);
        return 2;
    }

    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    result = sd_bus_default_system(&bus);
    if (result < 0) {
        fprintf(stderr, "error: unable to connect to the system bus: %s\n", strerror(-result));
        return 1;
    }

    result = sd_bus_add_object_vtable(bus, NULL, OBJECT_PATH, INTERFACE_NAME, daemon_vtable, &daemon);
    if (result < 0) {
        fprintf(stderr, "error: unable to register D-Bus object: %s\n", strerror(-result));
        sd_bus_unref(bus);
        return 1;
    }

    result = sd_bus_request_name(bus, BUS_NAME, 0);
    if (result < 0) {
        fprintf(stderr, "error: unable to acquire D-Bus name: %s\n", strerror(-result));
        sd_bus_unref(bus);
        return 1;
    }

    refresh_snapshot(&daemon);
    next_refresh_usec = monotonic_usec() + (uint64_t)daemon.refresh_ms * 1000u;

    while (running) {
        uint64_t now_usec = monotonic_usec();
        uint64_t wait_usec;

        if (now_usec >= next_refresh_usec) {
            refresh_snapshot(&daemon);
            next_refresh_usec = now_usec + (uint64_t)daemon.refresh_ms * 1000u;
        }

        while ((result = sd_bus_process(bus, NULL)) > 0) {
        }

        if (result < 0) {
            fprintf(stderr, "error: D-Bus processing failed: %s\n", strerror(-result));
            break;
        }

        now_usec = monotonic_usec();
        wait_usec = now_usec >= next_refresh_usec ? 0 : next_refresh_usec - now_usec;
        result = sd_bus_wait(bus, wait_usec);
        if (result < 0 && result != -EINTR) {
            fprintf(stderr, "error: D-Bus wait failed: %s\n", strerror(-result));
            break;
        }
    }

    sd_bus_unref(bus);
    return result < 0 && result != -EINTR ? 1 : 0;
}
