# bettercpu (v1.0.2)
Adaptive real-time tuning of CPU frequency scaling, thermal limits, I/O schedulers, and memory pressure on Linux systems. Written by Christian (@pusheandoando)





## What it does
bettercpu runs as a background daemon that samples system state on a short interval and adjusts kernel-level tunables in response, then restores the original values on stop. It does not implement new algorithms; instead it applies well-documented Linux kernel mechanisms and operational practices, each described below alongside the source that documents the technique.





## How to use it
bettercpu is controlled entirely through a single command with subcommands. Some subcommands change system-level settings and require root privileges, so they must be run with `sudo`.


### General options
- `bettercpu -h` or `bettercpu --help`: Prints the list of available commands and a short description of each one.
- `bettercpu -v` or `bettercpu --version`: Prints the installed version of bettercpu.


### Starting the daemon
```bash
sudo bettercpu start
```

This starts the adaptive tuning daemon in the background. Before starting, bettercpu shows a confirmation prompt explaining that it is about to apply changes to your CPU, thermal, I/O, and memory settings, and that these changes take effect immediately. Type `y` and press Enter to continue, or `n` to cancel.

The first time it starts, bettercpu also registers itself as a systemd service with `Restart=always` so the daemon comes back automatically after a reboot or after any unexpected termination. The original values of every setting it touches are saved beforehand, so nothing is lost. Because the service is set to always restart, the daemon can only be stopped through `sudo bettercpu stop`, which disables the service before signaling the daemon so it does not get revived; killing the process directly through any other means will simply cause systemd to restart it.


### Stopping the daemon
```bash
sudo bettercpu stop
```

This stops the running daemon and restores every setting it changed back to its original value. It also removes the automatic startup registration created by `start`.


### Checking status
Run `sudo bettercpu status` to show whether the daemon is currently running. Like every other command that inspects or changes system state, it requires root privileges; only `--help` and `--version` can be run without `sudo`.


### Removing all generated files
```bash
sudo bettercpu clean
```

Deletes every file that bettercpu created on the system, such as saved state and its systemd service registration. The daemon must be stopped first with `sudo bettercpu stop`, otherwise this command will refuse to run.


### Managing running programs and processes
The `p` command lists the programs and processes currently running on the system, grouped by program name and sorted by CPU usage from highest to lowest.

```
sudo bettercpu p
```

Each program is shown with a temporary id in brackets, such as `[0]` or `[1]`, followed by its combined CPU usage. Underneath it, every process belonging to that program is listed with its own kill token, its pid, and its own CPU usage. Programs and their processes share a single column layout, so the whole listing stays aligned and readable in one pass.

The kill token printed next to a process is exactly what `-k` expects: `0p1` refers to the process shown as `0p1` under program `[0]`. A plain program id such as `0` targets the whole program and every process in it.

Additional options for `p`:

- `bettercpu p -h` or `bettercpu p --help`: Shows help specific to the `p` command. This is the only `p` invocation that does not require root.
- `sudo bettercpu p -l` or `sudo bettercpu p --list`: Lists all running programs and processes. This is the same as running `sudo bettercpu p` with no options.
- `sudo bettercpu p -k <id>` or `sudo bettercpu p --kill <id>`: Terminates a program or process. Use a plain number like `0` to terminate an entire program and all of its processes, use the `NpM` format like `0p1` to terminate only that specific process, or pass the exact program or process name (such as `"kworker/11:0-mm_percpu_wq"`) as shown by `sudo bettercpu p -l`.
- `sudo bettercpu p -r <a:b>` or `sudo bettercpu p --range <a:b>`: Limits the listing to only the programs whose id falls between `a` and `b`, inclusive. For example, `sudo bettercpu p -r 0:4` shows only programs `[0]` through `[4]`. The ids shown always match the ids from the full `sudo bettercpu p -l` listing.
- `sudo bettercpu p -s <text>` or `sudo bettercpu p --search <text>`: Filters the listing to only the programs whose name contains `<text>`, case-insensitive. For example, `sudo bettercpu p -s "minecraft"` shows only programs whose name matches "minecraft". The ids shown always match the ids from the full `sudo bettercpu p -l` listing.


### Live CPU monitor
Run `sudo bettercpu monitor` to show a live-updating dashboard with the CPU model, architecture, core count, minimum and maximum frequency, cache size, and a health panel covering temperature, voltage, current frequency, thermal throttling activity, hardware error counts (via EDAC), frequency stability, and temperature trend, plus a composite health score. Below that, a per-core usage table with bars and the overall usage, frequency, and temperature are shown.

Usage is measured over an explicit sampling window: the counters in `/proc/stat` are read, the refresh interval elapses, and the counters are read again, so the reported percentages always cover exactly the interval that was waited rather than an unknown span between two frames. Per-core rows are ordered by CPU id and drawn as bars, so a single-threaded load is immediately visible as one saturated core rather than a small change in an averaged number.

Every temperature shown is read from CPU package sensors only; discrete GPU, NVMe and chipset sensors are excluded, so an idle CPU next to a warm GPU never reports as hot. A metric that is not exposed by the current hardware or kernel is shown as `N/A` rather than a guessed value. Press Ctrl+C to exit. This command works whether or not the bettercpu daemon is active, and always reflects real system state.





## What it does (technical details)
### CPU frequency governor selection
On start, bettercpu reads `scaling_available_governors` for each online core and selects the governor that the running scaling driver actually supports. On hardware-managed P-state systems it selects `powersave`, which despite its name is the full-range governor on those drivers and the only one under which the energy performance preference has any effect; elsewhere it selects `schedutil`, which integrates directly with the CFS scheduler's Per-Entity Load Tracking data instead of polling utilization on a fixed timer like `ondemand`, letting it react to load changes with less lag. An earlier revision wrote `schedutil` unconditionally, which on `intel_pstate` in active mode is not an available governor, so the write failed and was retried on every tick forever.

- Linux Kernel Documentation, "CPU frequency and voltage scaling code in the Linux kernel": https://www.kernel.org/doc/Documentation/cpu-freq/governors.txt
- Linux Kernel Documentation, "Schedutil": https://docs.kernel.org/scheduler/schedutil.html
- Linux Kernel Documentation, "intel_pstate CPU Performance Scaling Driver": https://docs.kernel.org/admin-guide/pm/intel_pstate.html
- Linux kernel commit introducing schedutil: https://github.com/torvalds/linux/commit/9bdcb44e391da5c41b98573bf0305a0e0b1c9569


### Idle state and responsiveness handling
Per core, bettercpu constrains `pm_qos_resume_latency_us` so that busy cores stay in shallow C-states while idle cores are free to enter the deepest ones. Whenever the system leaves an idle period, every core is held at a responsive preference with shallow idle states for a short window before any ramp-down is permitted, and the deepest power-saving preference is only reached after the system has been continuously idle for several consecutive ticks. The polling interval stays short even while idle, because a long interval delays the reaction to a returning user by exactly as long as the interval itself. This is why unlocking the screen after a long idle period no longer costs a visible stall: the constraint is released from kernel state alone, with no dependency on the desktop environment, display server or session manager, so the behavior is identical under i3, GNOME or a bare TTY.

- Linux Kernel Documentation, "CPU Idle Time Management": https://docs.kernel.org/admin-guide/pm/cpuidle.html
- Linux Kernel Documentation, "Power Management Quality of Service for CPUs": https://docs.kernel.org/admin-guide/pm/cpuidle.html


### Energy Performance Preference (EPP) hints
Per core, bettercpu writes `energy_performance_preference` in the core's cpufreq directory, shifting the hardware's internal P-state selection between performance-favoring and power-saving values according to that core's measured utilization and its measured instruction throughput. This is the standard sysfs interface exposed by the `intel_pstate` driver, and mirrored by `amd_pstate`, when Hardware-Managed P-States (HWP) is enabled.

The value written is a driver-defined token such as `balance_performance`, resolved against the list the driver itself publishes in `energy_performance_available_preferences`, not a raw integer. `amd_pstate` accepts only the string form, and reading the attribute always returns a string, so an earlier revision that parsed it as an integer failed on every system, which meant the preference was never captured in the state backup and therefore never restored on stop. On processors without HWP the driver exposes no preference list, and bettercpu falls back to the `energy_perf_bias` attribute in the core's `power` directory instead.

Expressing the power decision through the preference rather than through a frequency ceiling matters for responsiveness: a preference is a hint the hardware can abandon within microseconds when work arrives, whereas a lowered `scaling_max_freq` is a hard limit that blocks the boost needed to service a sudden burst.

- Linux Kernel Documentation, "intel_pstate CPU Performance Scaling Driver": https://docs.kernel.org/admin-guide/pm/intel_pstate.html
- Linux Kernel Documentation, "amd-pstate CPU Performance Scaling Driver": https://docs.kernel.org/admin-guide/pm/amd-pstate.html
- Linux Kernel Documentation, "CPU Performance Scaling": https://docs.kernel.org/admin-guide/pm/cpufreq.html
- ArchWiki, "CPU frequency scaling": https://wiki.archlinux.org/title/CPU_frequency_scaling


### Thermal-aware frequency capping from CPU-only sensors
bettercpu reduces `scaling_max_freq` incrementally when the CPU package crosses a passive trip threshold, restoring the ceiling once temperatures recover below a hysteresis point, and disables turbo entirely while the package stays critically hot. This mirrors the passive-cooling behavior of the kernel's built-in `step_wise` thermal governor, which throttles cooling devices such as cpufreq incrementally rather than in a single step, and reflects that turbo voltage dominates the thermal and electromigration aging of the part.

The temperature is read only from sensors that belong to the CPU package: hwmon devices named `coretemp`, `k10temp`, `zenpower` or `cpu_thermal`, preferring the `Package id 0`, `Tctl` or `Tdie` label, and falling back to thermal zones typed `x86_pkg_temp` or `cpu-thermal`. This is an allowlist rather than a denylist, so a driver loaded later cannot widen it. An earlier revision read every `/sys/class/thermal/thermal_zone*` and took the maximum, which on any machine with a discrete GPU meant the GPU temperature could cap the CPU frequency and could be reported as the CPU temperature in the monitor. Frequency capping is now owned exclusively by the thermal policy: no other signal writes `scaling_max_freq`, because two policies tracking separate ceilings for the same sysfs attribute overwrite each other on every tick.

- Linux Kernel Documentation, "Generic Thermal Sysfs driver How To": https://docs.kernel.org/driver-api/thermal/sysfs-api.html
- Linux Kernel Documentation, "Power allocator governor tunables": https://docs.kernel.org/driver-api/thermal/power_allocator.html
- Linux Kernel Documentation, "Hardware Monitoring kernel drivers": https://docs.kernel.org/hwmon/index.html


### Saturation monitoring via PSI
bettercpu reads both `/proc/pressure/memory` and `/proc/pressure/cpu`, following the Pressure Stall Information (PSI) interface introduced by Johannes Weiner and merged into Linux 4.20. PSI reports lost wall-clock time due to resource contention, which is a more direct saturation signal than the traditional load average, and the CPU resource in particular distinguishes a machine that is merely busy from one where runnable tasks are actually waiting for a core.

- Linux Kernel Documentation, "PSI - Pressure Stall Information": https://docs.kernel.org/accounting/psi.html
- Meta Engineering, "Open-sourcing oomd, a new approach to handling OOMs": https://engineering.fb.com/2018/07/19/production-engineering/oomd/


### Userspace-triggered graceful termination under severe memory pressure
When memory pressure stays severe across several consecutive ticks, bettercpu identifies the largest resident consumer via `/proc/[pid]/status` and sends it `SIGTERM` before the kernel's own OOM killer would engage. This follows the same rationale as Facebook's `oomd`: acting in userspace, ahead of the kernel OOM killer, avoids the extended livelock that can occur while the kernel is still reclaiming pages. Because pressure stall averages spike transiently during any large file copy, a single elevated sample is never enough: the reading must be severe on both the ten second and sixty second averages, sustained across consecutive ticks, and outside a cooldown window since the last action. The init process, kernel threads, anything the administrator biased away from the OOM killer through a negative `oom_score_adj`, and the processes that own the graphical or remote session are never eligible.

- facebookincubator/oomd README: https://github.com/facebookincubator/oomd/blob/main/README.md
- Meta Engineering, "Open-sourcing oomd, a new approach to handling OOMs": https://engineering.fb.com/2018/07/19/production-engineering/oomd/


### VFS cache pressure and dirty page ratio tuning
Under non-healthy memory pressure, bettercpu raises `vm.vfs_cache_pressure` and lowers `vm.dirty_ratio` and `vm.dirty_background_ratio` to fixed target values, causing the kernel to reclaim inode and dentry caches more aggressively and to start writeback sooner. The values are absolute targets applied once, and the baseline captured at start is restored as soon as pressure returns to healthy. An earlier revision incremented these sysctls on every tick while pressure stayed elevated, so cache pressure drifted upward without bound and the dentry and inode caches were discarded far more aggressively than intended, which made every subsequent application launch re-read metadata from disk.

- Linux Kernel Documentation, "Documentation for /proc/sys/vm/": https://docs.kernel.org/admin-guide/sysctl/vm.html


### I/O scheduler selection by device class
On start, bettercpu inspects each block device's rotational flag and sets `none` for NVMe devices and `mq-deadline` for HDDs and SATA SSDs. This matches Red Hat's documented defaults: NVMe devices already reorder and queue requests internally, so an additional software scheduler mostly adds overhead, while rotational and SATA-attached devices benefit from the request merging and read-priority behavior that `mq-deadline` provides. The scheduler is a property of the device class rather than of the current load, so it is chosen once and left alone; switching it at runtime quiesces and drains the request queue on every change, which costs more than any scheduler choice gains.

- Red Hat Enterprise Linux 9 Documentation, "Setting the disk scheduler": https://docs.redhat.com/en/documentation/red_hat_enterprise_linux/9/html/monitoring_and_managing_system_status_and_performance/setting-the-disk-scheduler_monitoring-and-managing-system-status-and-performance
- Red Hat Customer Portal, "Suggested I/O scheduler": https://access.redhat.com/solutions/5427


### Kyber latency target tuning
The `read_lat_nsec` and `write_lat_nsec` queue attributes belong to the kyber scheduler and only exist while kyber owns the queue, so bettercpu writes them only after confirming that the device is actually running kyber. Writing them under the `none` scheduler, as an earlier revision did, targeted a directory that does not exist and silently did nothing.

- Linux Kernel Documentation, "Kyber I/O scheduler tunables": https://docs.kernel.org/block/kyber-iosched.html


### CPU topology and hybrid core detection
bettercpu reads `/sys/devices/system/cpu/cpu*/topology/` to determine core and package IDs, SMT sibling relationships, and per-core capacity, which lets it distinguish physical cores from SMT siblings and detect hybrid (performance/efficiency) core layouts before applying per-core policy. This follows the standard CPU topology sysfs layout exposed by the Linux kernel for all multi-core and hybrid systems.

- Linux Kernel Documentation, "CPU Performance Scaling": https://docs.kernel.org/admin-guide/pm/cpufreq.html


### State backup and restoration
Before applying any tuning, bettercpu snapshots the pre-existing governor, frequency limits, energy performance preference, energy performance bias, idle resume latency, turbo state, swappiness, cache pressure, dirty ratios, and I/O scheduler for every core and device, and writes that snapshot to `/var/lib/bettercpu/state_backup.dat`. The snapshot is only written when no snapshot already exists, because the systemd unit restarts the daemon automatically and a second snapshot would record the already tuned values as if they were the originals. On stop, the daemon reads the snapshot back, restores every value, and only then deletes it, so the system is never left modified after the daemon exits.