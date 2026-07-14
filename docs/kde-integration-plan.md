# KDE System Monitor integration plan

## Goal

Expose the existing core, junction, and VRAM temperature readings as native
Plasma System Monitor sensors without granting KDE raw PCI memory access.

```mermaid
graph LR
    GPU["NVIDIA GPU BAR0"] --> D["gputempsd\nroot service"]
    D -->|"read-only D-Bus API"| K["KSystemStats plugin\nuser session"]
    K --> P["Plasma System Monitor"]
```

## Files

- `gputemps.c` — refactor the reusable, read-only temperature collection code
  out of CLI rendering.
- `daemon/gputempsd.c` — root daemon that owns the hardware collector and
  serves cached readings over the system D-Bus.
- `daemon/org.feliupol.GpuTemps.service` — D-Bus activation definition.
- `systemd/gputempsd.service` — hardened system service for the daemon.
- `kde/ksystemstats/` — optional user-session plugin that maps the D-Bus
  readings to Plasma sensors.
- `CMakeLists.txt` — build the CLI, daemon, and optional KDE plugin.
- `docs/kde-integration.md` — installation, privilege boundary, and testing.

## Incremental work

1. Extract collection from `gputemps.c` into an API that returns a complete
   temperature snapshot and verify the CLI output is unchanged.
2. Add `gputempsd` with a read-only D-Bus method that returns the latest
   snapshot; run it only as root through systemd.
3. Add a KDE plugin that reads the D-Bus method and publishes Celsius sensors
   for each GPU temperature.
4. Add service hardening, install instructions, and an integration test using
   a fake snapshot provider.

## Security decision

CLAIM: KDE must not receive `/dev/mem`, `CAP_SYS_RAWIO`, or passwordless
`sudo`; the daemon is the sole privileged component.

DOUBT: A system D-Bus daemon could expose more than telemetry or let an
unprivileged caller control hardware.

RECONCILIATION: the initial service exposes one read-only snapshot method,
does not accept GPU selectors or write operations, and uses fixed polling in
the root process. The KDE plugin runs unprivileged and has no access to the
GPU device files.
