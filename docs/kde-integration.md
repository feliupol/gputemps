# KDE System Monitor integration

## Privilege boundary

- `gputempsd` is a root-owned system service. It is the only component that
  starts the raw PCI-memory collector.
- The Plasma plugin runs in the user session. It calls the daemon's read-only
  `GetLatest` D-Bus method and accepts only numeric temperature values.
- The D-Bus policy permits unprivileged users to introspect the service and
  call only `GetLatest`; it grants no hardware-control methods or properties.

## Build and install

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
sudo cmake --install build
sudo systemctl daemon-reload
sudo systemctl enable --now gputempsd.service
systemctl --user restart plasma-ksystemstats.service
```

The build uses `qtpaths6` to install the plugin into the active Qt 6 plugin
directory. Override `GPUTEMPS_KSYSTEMSTATS_PLUGIN_DIR` at configure time if
your Plasma installation uses a non-standard directory.

## Verify

```bash
busctl call org.feliupol.GpuTemps /org/feliupol/GpuTemps \
  org.feliupol.GpuTemps GetLatest
```

In Plasma System Monitor, add a sensor from **GPU Temperatures**. Each detected
GPU provides **Core temperature**, **Junction temperature**, and **VRAM
temperature** in Celsius.

## Troubleshooting

- `gputempsd` needs the same prerequisites as the CLI: Secure Boot disabled
  and, if required by the kernel, `iomem=relaxed`.
- Inspect failures with `journalctl -u gputempsd.service -b`.
- The plugin has a 200 ms D-Bus timeout. When the service is starting, System
  Monitor may show no value until its next refresh.
- Every `ksystemstats` restart logs one cluster of `"gpu0" ... already
  contains ...` warnings (`journalctl --user -u plasma-ksystemstats`).
  Confirmed via instrumentation this is not a race in this plugin: it fires
  on the very first-ever registration of a brand-new, empty `SensorObject`,
  on a single thread, before this plugin has ever registered anything
  before. It reflects state `ksystemstats` itself already holds (its
  own sensor-metadata cache, kept across restarts so `allSensors()` can
  answer instantly) colliding with this plugin's first registration.
  Cosmetic only -- reported temperatures are correct regardless (verify
  with the `busctl` command above).
