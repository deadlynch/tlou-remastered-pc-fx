// SPDX-License-Identifier: GPL-2.0-or-later
// gow3: helper thread sizing. Counts follow the hardware threads this process may run on
// (the affinity mask, so `taskset` can emulate a Steam Deck), and speculative helpers run as
// SCHED_IDLE: they use cores the game leaves idle and never take time from its threads.

#pragma once

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <bit>
#include <windows.h>
#else
#include <cerrno>
#include <fstream>
#include <pthread.h>
#include <map>
#include <string>
#include <sched.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace Gow3Threads {
#ifdef _WIN32
/// Hardware threads available to the process (its affinity mask).
inline unsigned Available() {
    DWORD_PTR process = 0, system = 0;
    if (GetProcessAffinityMask(GetCurrentProcess(), &process, &system) && process) {
        return std::max(1, std::popcount(static_cast<unsigned long long>(process)));
    }
    return std::max(1u, std::thread::hardware_concurrency());
}

/// The calling thread only runs when cores are otherwise idle (lowest Windows priority).
inline void MakeBackground() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_IDLE);
}

/// gow3 10 Dec 2026: logical processors for the GPU command, draw recording and Vulkan recording
/// threads (GOW3_GPU_THREAD_CORES). Unpinned, The Last of Us Remastered ran at ~36 or ~43 FPS
/// at random from one run to the next (i7-8750H + GTX 1050 Ti, university, 720p: 35.5, 36.0,
/// 41.8); pinned to three different physical cores, 46.8-48.3 in 8 runs of 8 (2,4,6 and
/// 6,8,10 alike). Two of them on hyperthread siblings was mostly as fast (46.4, 47.1, 39.6), so
/// what matters is that they stop moving between cores.
/// "auto": one logical processor on each of three physical cores of the fastest efficiency
/// class (P-cores on hybrid Intel CPUs), skipping the core of processor 0 (where interrupts
/// usually land), within the process affinity mask; none with fewer than 6 such cores (3 pinned
/// threads would leave a 4-core CPU one core for the game's job workers; not measured).
/// "<a,b,c>": these logical processors. "0" or "off": no pinning. Unset = "auto" (the default
/// since 10 Dec 2026: 47.5, 48.4, 46.9 FPS against 36.3, 36.6, 42.2 unpinned; launcher switch
/// "Fixar threads da GPU em núcleos").
inline const std::vector<int>& GpuThreadCores() {
    static const std::vector<int> cores = [] {
        std::vector<int> out;
        const char* env = std::getenv("GOW3_GPU_THREAD_CORES");
        if (!env || !*env) {
            env = "auto";
        }
        if (!std::strcmp(env, "0") || !std::strcmp(env, "off")) {
            return out;
        }
        if (std::strcmp(env, "auto") != 0) {
            for (const char* at = env; at && *at;) {
                out.push_back(std::atoi(at));
                at = std::strchr(at, ',');
                at = at ? at + 1 : nullptr;
            }
            return out;
        }
        DWORD_PTR process = 0, system = 0;
        if (!GetProcessAffinityMask(GetCurrentProcess(), &process, &system) || !process) {
            return out;
        }
        DWORD length = 0;
        GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &length);
        std::vector<char> buffer(length);
        auto* info = reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data());
        if (!length || !GetLogicalProcessorInformationEx(RelationProcessorCore, info, &length)) {
            return out;
        }
        struct Core {
            DWORD_PTR mask;
            int efficiency;
        };
        std::vector<Core> all;
        for (DWORD offset = 0; offset < length;) {
            const auto* entry =
                reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data() + offset);
            const auto& group = entry->Processor.GroupMask[0];
            const DWORD_PTR mask = group.Group == 0 ? (group.Mask & process) : 0;
            if (mask) {
                all.push_back({mask, entry->Processor.EfficiencyClass});
            }
            offset += entry->Size;
        }
        int best = 0;
        for (const auto& core : all) {
            best = std::max(best, core.efficiency);
        }
        std::vector<DWORD_PTR> fast;
        for (const auto& core : all) {
            if (core.efficiency == best) {
                fast.push_back(core.mask);
            }
        }
        if (fast.size() < 6) {
            return out;
        }
        for (size_t i = (fast.front() & 1) ? 1 : 0; i < fast.size() && out.size() < 3; ++i) {
            out.push_back(std::countr_zero(static_cast<unsigned long long>(fast[i])));
        }
        if (out.size() < 3) {
            out.clear();
        }
        return out;
    }();
    return cores;
}

/// GOW3_GPU_THREAD_PRIORITY=above|high for the GPU command thread and, since 21 Oct 2026, the
/// draw and Vulkan recording threads. At normal priority they shared cores with the guest's
/// busy job workers in some sessions for the whole session (The Last of Us Remastered: 33-34
/// instead of 46-47 FPS in 5 of 11 runs, these threads at ~49% of a core instead of ~67%;
/// "above": 47 FPS in 4 runs of 4). Also pins them (GpuThreadCores), in the order they start.
inline void ApplyGpuThreadPriority(const char* name) {
    if (const auto& cores = GpuThreadCores(); !cores.empty()) {
        static std::atomic<size_t> next{0};
        if (const size_t index = next.fetch_add(1); index < cores.size()) {
            const int cpu = cores[index];
            const bool ok = SetThreadAffinityMask(GetCurrentThread(), DWORD_PTR{1} << cpu) != 0;
            std::printf("%s: pinned to logical processor %d%s\n", name, cpu, ok ? "" : " (FAILED)");
        }
    }
    const char* env = std::getenv("GOW3_GPU_THREAD_PRIORITY");
    if (!env || !*env) {
        return;
    }
    const int priority = !std::strcmp(env, "high")    ? THREAD_PRIORITY_HIGHEST
                         : !std::strcmp(env, "above") ? THREAD_PRIORITY_ABOVE_NORMAL
                                                      : THREAD_PRIORITY_NORMAL;
    SetThreadPriority(GetCurrentThread(), priority);
    std::printf("%s: priority %s\n", name, env);
}
#else

/// Hardware threads available to the process.
inline unsigned Available() {
    cpu_set_t set;
    CPU_ZERO(&set);
    if (sched_getaffinity(0, sizeof(set), &set) == 0) {
        return std::max(1, CPU_COUNT(&set));
    }
    return std::max(1u, std::thread::hardware_concurrency());
}

/// The calling thread only runs on otherwise idle cores (falls back to the lowest nice level).
inline void MakeBackground() {
    sched_param param{};
    if (sched_setscheduler(0, SCHED_IDLE, &param) != 0) {
        setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), 19);
    }
}

/// True when this process may lower nice values below 0 (root, or RLIMIT_NICE allowing -10).
/// The same test as runtime_thread.c's, so the guest's and these threads' scales agree.
inline bool CanRaisePriority() {
    static const bool value = [] {
        if (geteuid() == 0) {
            return true;
        }
        rlimit limit{};
        return getrlimit(RLIMIT_NICE, &limit) == 0 &&
               (limit.rlim_cur == RLIM_INFINITY || limit.rlim_cur >= 30);
    }();
    return value;
}

/// fx fork 22 Dec 2026: Linux counterpart of the Windows GpuThreadCores above (GOW3_GPU_THREAD_CORES,
/// the same values). Upstream pins the GPU command, draw recording and Vulkan recording threads on
/// Windows only (measured there: 36-42 -> 46-48 FPS); on Linux they kept moving between cores.
/// "auto" reads /sys: logical processors of the fastest class (cpu_capacity, else
/// cpuinfo_max_freq), one per physical core (package, core_id), at least 6 such cores, skipping
/// the core of processor 0, and spread over clusters first (cluster_cpus_list: an AMD FX
/// "module" pairs two cores that share one FPU and front end, so 3 GPU threads go to 3 modules
/// where possible). An FX-6300 gets 1,2,4.
inline std::string ReadSys(int cpu, const char* leaf) {
    std::ifstream in("/sys/devices/system/cpu/cpu" + std::to_string(cpu) + "/" + leaf);
    std::string value;
    std::getline(in, value);
    return value;
}

inline const std::vector<int>& GpuThreadCores() {
    static const std::vector<int> cores = [] {
        std::vector<int> out;
        const char* env = std::getenv("GOW3_GPU_THREAD_CORES");
        if (!env || !*env) {
            env = "auto";
        }
        if (!std::strcmp(env, "0") || !std::strcmp(env, "off")) {
            return out;
        }
        if (std::strcmp(env, "auto") != 0) {
            for (const char* at = env; at && *at;) {
                out.push_back(std::atoi(at));
                at = std::strchr(at, ',');
                at = at ? at + 1 : nullptr;
            }
            return out;
        }
        cpu_set_t set;
        CPU_ZERO(&set);
        if (sched_getaffinity(0, sizeof(set), &set) != 0) {
            return out;
        }
        struct Cpu {
            int id;
            long long capacity;
            std::string core, cluster;
        };
        std::vector<Cpu> all;
        long long best = 0;
        for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
            if (!CPU_ISSET(cpu, &set)) {
                continue;
            }
            std::string capacity = ReadSys(cpu, "cpu_capacity");
            if (capacity.empty()) {
                capacity = ReadSys(cpu, "cpufreq/cpuinfo_max_freq");
            }
            const long long value = capacity.empty() ? 0 : std::atoll(capacity.c_str());
            all.push_back({cpu, value,
                           ReadSys(cpu, "topology/physical_package_id") + ":" +
                               ReadSys(cpu, "topology/core_id"),
                           ReadSys(cpu, "topology/cluster_cpus_list")});
            best = std::max(best, value);
        }
        // One logical processor (the lowest) per physical core of the fastest class.
        std::map<std::string, const Cpu*> by_core;
        std::string core_of_0;
        for (const auto& cpu : all) {
            if (cpu.id == 0) {
                core_of_0 = cpu.core;
            }
            if (cpu.capacity == best && !by_core.count(cpu.core)) {
                by_core[cpu.core] = &cpu;
            }
        }
        if (by_core.size() < 6) {
            return out;
        }
        std::vector<const Cpu*> fast;
        for (const auto& [core, cpu] : by_core) {
            if (core != core_of_0) {
                fast.push_back(cpu);
            }
        }
        std::sort(fast.begin(), fast.end(), [](const Cpu* a, const Cpu* b) { return a->id < b->id; });
        std::vector<std::string> used_clusters;
        for (const Cpu* cpu : fast) {   // first one per cluster (FX module, L2 group)...
            if (out.size() < 3 && (cpu->cluster.empty() ||
                                   std::find(used_clusters.begin(), used_clusters.end(),
                                             cpu->cluster) == used_clusters.end())) {
                out.push_back(cpu->id);
                used_clusters.push_back(cpu->cluster);
            }
        }
        for (const Cpu* cpu : fast) {   // ...then any core left
            if (out.size() < 3 && std::find(out.begin(), out.end(), cpu->id) == out.end()) {
                out.push_back(cpu->id);
            }
        }
        if (out.size() < 3) {
            out.clear();
        }
        std::sort(out.begin(), out.end());
        return out;
    }();
    return cores;
}

/// Linux counterpart of the Windows GOW3_GPU_THREAD_PRIORITY: setpriority() on a thread ID
/// changes that thread's nice value only. With permission to raise priority, "above" is nice -5
/// and "high" nice -10 (as GOW3_GUEST_PRIORITY maps the guest's above-normal and highest
/// threads). Without it these threads stay at nice 0 and GOW3_GUEST_PRIORITY moves the guest's
/// normal and low threads to nice 5 and 10 instead, which keeps the same order.
inline void ApplyGpuThreadPriority(const char* name) {
    if (const auto& cores = GpuThreadCores(); !cores.empty()) {
        static std::atomic<size_t> next{0};
        if (const size_t index = next.fetch_add(1); index < cores.size()) {
            const int cpu = cores[index];
            cpu_set_t one;
            CPU_ZERO(&one);
            CPU_SET(cpu, &one);
            const bool ok = cpu >= 0 && cpu < CPU_SETSIZE &&
                            pthread_setaffinity_np(pthread_self(), sizeof(one), &one) == 0;
            std::printf("%s: pinned to logical processor %d%s\n", name, cpu, ok ? "" : " (FAILED)");
        }
    }
    const char* env = std::getenv("GOW3_GPU_THREAD_PRIORITY");
    if (!env || !*env) {
        return;
    }
    const int nice_value = !std::strcmp(env, "high")    ? -10
                           : !std::strcmp(env, "above") ? -5
                                                        : 0;
    if (nice_value == 0) {
        return;
    }
    if (!CanRaisePriority()) {
        std::printf("%s: priority %s kept at nice 0 (no permission to raise; the guest's normal "
                    "threads go to nice 5 with GOW3_GUEST_PRIORITY=1)\n",
                    name, env);
        return;
    }
    if (setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), nice_value) == 0) {
        std::printf("%s: priority %s (nice %d)\n", name, env, nice_value);
    } else {
        std::printf("%s: priority %s not applied: %s\n", name, env, std::strerror(errno));
    }
}
#endif

} // namespace Gow3Threads
