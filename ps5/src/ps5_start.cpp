// Runs before main(): finds the title's data folder, sends stdout/stderr to a
// log there, and names the launch profile the game reads. No game data is read.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <atomic>
#include <cstdint>
#include <pthread.h>
#include <ps5platform/kernel.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <fcntl.h>
#include <iostream>
#include <ps5platform/libc.h>
#include <signal.h>
#include <stdexcept>
#include <streambuf>
#include <string>
#include <chrono>
#include <ps5platform/heap.h>
#include <sys/stat.h>
#include <ucontext.h>
#include <unistd.h>

#include "triaevum_build_tag.h"
#include "triaevum_flight_recorder.h"

extern "C" int sceKernelDebugOutText(int channel, const char* text);

#ifndef TRIAEVUM_PS5_TITLE
#error "TRIAEVUM_PS5_TITLE names the data folder: oot3d or mm3d"
#endif

extern "C" int sceSystemServiceLoadExec(const char* path, const char* const* arguments);
// Counted by the renderer (gfx_vulkan_frame.cpp).
extern "C" { volatile unsigned gPs5FramesBegun = 0; }
// The last minute of play (triaevum_flight_recorder.h).
extern "C" {
char gTriaevumRecorder[kTriaevumRecorderLines][kTriaevumRecorderLine] = {};
volatile unsigned gTriaevumRecorderCount = 0;
const char gTriaevumBuildTag[] = TRIAEVUM_PS5_BUILD;
}

namespace {

void Klog(const std::string& text) { sceKernelDebugOutText(0, (text + "\n").c_str()); }

int gLog = -1;

// Written with write() only: usable from a signal handler.
void RawLine(const char* text, int length) {
    if (length <= 0)
        return;
    if (gLog >= 0)
        (void)!write(gLog, text, size_t(length));
    sceKernelDebugOutText(0, text);
}

// The recorder's last seconds, with write() only.
void LogRecorder(unsigned lines) {
    const unsigned count = gTriaevumRecorderCount;
    if (lines > count) lines = count;
    for (unsigned i = count - lines; i != count; ++i) {
        const char* line = gTriaevumRecorder[i % kTriaevumRecorderLines];
        if (gLog >= 0) (void)!write(gLog, line, strnlen(line, kTriaevumRecorderLine));
    }
}

void LogFrames(void* const* frames, int count) {
    // Offsets from this function; scripts/symbolize.py turns them into names.
    char line[128];
    for (int i = 0; i < count; ++i)
        RawLine(line, std::snprintf(line, sizeof line, "PS5_CRASH frame %d anchor%+lld\n", i,
                                    (long long)(reinterpret_cast<intptr_t>(frames[i]) -
                                                reinterpret_cast<intptr_t>(&RawLine))));
}

// The console refuses _exit() from a title (SIGSYS), so a normal end asks the
// system to close it, as the kit's own titles do. Registered with atexit().
void LeaveTitle() {
    std::fflush(nullptr);
    Klog("[triaevum] leaving through the system");
    usleep(200000); // the log mirror's last lines
    if (gLog >= 0) fsync(gLog);
    sceSystemServiceLoadExec("exit", nullptr);
    for (int i = 0; i < 100; ++i) usleep(100000);
}

// After the report, hand the fault to the system: it ends the title.
void PassToSystem(int signal) {
    struct sigaction action {};
    action.sa_handler = SIG_DFL;
    sigemptyset(&action.sa_mask);
    sigaction(signal, &action, nullptr);
    sigaction(SIGSYS, &action, nullptr);
}

void OnFault(int signal, siginfo_t* info, void* context) {
    static volatile sig_atomic_t entered = 0;
    if (entered++) {
        PassToSystem(signal);
        return;
    }
    const auto& machine = static_cast<const ucontext_t*>(context)->uc_mcontext;
    char line[192];
    RawLine(line, std::snprintf(line, sizeof line, "PS5_CRASH signal=%d address=%p error=%llx\n", signal,
                                info != nullptr ? info->si_addr : nullptr, (unsigned long long)machine.mc_err));
    void* pc = reinterpret_cast<void*>(machine.mc_rip);
    LogFrames(&pc, 1);
    void* frames[48];
    LogFrames(frames, ps5_backtrace(frames, 48));
    LogRecorder(150);
    PassToSystem(signal); // returning repeats the fault, now with the system's handling
}

// Freeze reporter (TRIAEVUM_PS5_WATCHDOG=0 turns it off): every thread's stack goes to the
// log once the renderer has begun no frame for eight seconds.
struct ThreadEntry {
    pthread_t Id{};
    const char* Name = "main";
    std::uintptr_t StackTop = 0;
    std::atomic<int> State{0}; // 0 free, 1 claimed, 2 running (these threads live as long as the title)
};
ThreadEntry gThreads[64];
thread_local ThreadEntry* gThisThread = nullptr;
std::atomic<int> gStallDumps{0};

void OnStallSignal(int, siginfo_t*, void* context) {
    const int error = errno;
    const auto& machine = static_cast<const ucontext_t*>(context)->uc_mcontext;
    const ThreadEntry* self = gThisThread;
    char line[128];
    const auto print = [&](const char* kind, std::uintptr_t address) {
        RawLine(line, std::snprintf(line, sizeof line, "PS5_STALL %s anchor%+lld\n", kind,
                                    (long long)(address - reinterpret_cast<std::uintptr_t>(&RawLine))));
    };
    RawLine(line, std::snprintf(line, sizeof line, "PS5_STALL thread=%d %s\n", self != nullptr ? int(self - gThreads) : -1,
                                self != nullptr ? self->Name : "?"));
    print("pc", std::uintptr_t(machine.mc_rip));
    if (self != nullptr) {
        // Every word on the stack that points into this executable: the callers,
        // newest first, with some stale ones between them.
        int found = 0;
        for (auto at = std::uintptr_t(machine.mc_rsp) & ~std::uintptr_t(7); at + 8 <= self->StackTop && found < 70; at += 8) {
            const auto word = *reinterpret_cast<const std::uintptr_t*>(at);
            const auto offset = (long long)(word - reinterpret_cast<std::uintptr_t>(&RawLine));
            if (offset > -(300LL << 20) && offset < (300LL << 20)) {
                print("stack", word);
                ++found;
            }
        }
    }
    gStallDumps.fetch_add(1);
    errno = error;
}

void* WatchFrames(void*) {
    unsigned last = 0;
    int still = 0;
    for (;;) {
        sleep(1);
        const unsigned frames = gPs5FramesBegun;
        still = frames == last ? still + 1 : 0;
        last = frames;
        if (frames == 0 || still != 8)
            continue;
        char line[96];
        RawLine(line, std::snprintf(line, sizeof line, "PS5_STALL no frame for 8 s after frame %u\n", frames));
        for (auto& thread : gThreads) {
            if (thread.State.load() != 2 || pthread_equal(thread.Id, pthread_self()))
                continue;
            const int before = gStallDumps.load();
            if (pthread_kill(thread.Id, SIGUSR2) != 0)
                continue;
            for (int wait = 0; wait < 100 && gStallDumps.load() == before; ++wait)
                usleep(10000);
            if (gStallDumps.load() == before)
                RawLine(line, std::snprintf(line, sizeof line, "PS5_STALL thread=%d did not answer\n", int(&thread - gThreads)));
        }
        RawLine(line, std::snprintf(line, sizeof line, "PS5_STALL end\n"));
        LogRecorder(150);
    }
    return nullptr;
}

void StartWatchdog() {
    const char* value = std::getenv("TRIAEVUM_PS5_WATCHDOG");
    if (value != nullptr && value[0] == '0')
        return;
    struct sigaction action {};
    action.sa_sigaction = OnStallSignal;
    action.sa_flags = SA_SIGINFO | SA_RESTART;
    sigemptyset(&action.sa_mask);
    sigaction(SIGUSR2, &action, nullptr);
    pthread_t watchdog;
    if (pthread_create(&watchdog, nullptr, WatchFrames, nullptr) == 0) pthread_detach(watchdog);
    std::fprintf(stderr, "PS5_WATCHDOG on\n");
}

void OnTerminate() {
    const char* reason = "no exception";
    try {
        if (const auto current = std::current_exception())
            std::rethrow_exception(current);
    } catch (const std::exception& error) {
        reason = error.what();
    } catch (...) {
        reason = "unknown exception";
    }
    std::fprintf(stderr, "PS5_CRASH std::terminate: %s\n", reason);
    void* frames[48];
    LogFrames(frames, ps5_backtrace(frames, 48));
    LogRecorder(150);
    PassToSystem(SIGABRT);
    std::abort();
}

void CatchFaults() {
    static char stack[128 * 1024];
    stack_t alternate{};
    alternate.ss_sp = stack;
    alternate.ss_size = sizeof stack;
    sigaltstack(&alternate, nullptr);
    struct sigaction action {};
    action.sa_sigaction = OnFault;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
    sigemptyset(&action.sa_mask);
    for (const int signal : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGSYS})
        sigaction(signal, &action, nullptr);
    std::set_terminate(OnTerminate);
}

// std::cout and std::cerr hold libc's original streams, so they need their own way to the log.
struct LogBuffer : std::streambuf {
    int overflow(int character) override {
        return character == traits_type::eof() ? 0 : std::fputc(character, stderr);
    }
    std::streamsize xsputn(const char* text, std::streamsize count) override {
        return std::streamsize(std::fwrite(text, 1, size_t(count), stderr));
    }
    int sync() override { return std::fflush(stderr); }
};

// The translated game leaves guest code by throwing, so check it before use.
__attribute__((noinline)) void Throw(int value) {
    if (value != 0)
        throw std::runtime_error("probe");
}

bool ExceptionsWork() {
    try {
        Throw(errno | 1);
    } catch (const std::exception& error) {
        return std::strcmp(error.what(), "probe") == 0;
    }
    return false;
}

// Every 10 seconds: with TRIAEVUM_PS5_HEAP_TRIM=1 give freed heap memory back to
// the console (the kit asks a title to do this), then one line when something moved by 32 MiB or more.
void* LogMemory(void*) {
    // Off unless asked for: not yet proven safe on the console.
    const char* wanted = std::getenv("TRIAEVUM_PS5_HEAP_TRIM");
    const bool trim = wanted != nullptr && wanted[0] == '1';
    long lastHeld = -1000, lastDirect = -1000;
    for (int second = 0;; second += 10) {
        struct ps5_heap_stats before{}, heap{};
        ::ps5_heap_stats(&before);
        const auto start = std::chrono::steady_clock::now();
        if (trim) ps5_heap_trim();
        const double trimMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        ::ps5_heap_stats(&heap);
        std::int64_t address = 0;
        std::size_t direct = 0, flexible = 0;
        sceKernelAvailableDirectMemorySize(0, sceKernelGetDirectMemorySize(), 0x4000, &address, &direct);
        sceKernelAvailableFlexibleMemorySize(&flexible);
        const long held = long(heap.mapped_bytes >> 20), free = long(direct >> 20);
        if (std::labs(held - lastHeld) >= 32 || std::labs(free - lastDirect) >= 32) {
            std::fprintf(stderr, "PS5_MEMORY s=%d heap_held=%ld heap_used=%ld heap_peak=%ld trimmed=%ld trim_ms=%.2f libc_fallbacks=%llu direct_largest_free=%ld flexible_free=%ld (MiB)\n",
                         second, held, long(heap.in_use_bytes >> 20), long(heap.peak_bytes >> 20),
                         long(before.mapped_bytes >> 20) - held, trimMs, heap.libc_fallbacks, free, long(flexible >> 20));
            lastHeld = held;
            lastDirect = free;
        }
        sleep(10);
    }
    return nullptr;
}

// TRIAEVUM_PS5_KLOG=1: every log line goes to the disk (synced) and to the
// system log at once, so the last ones survive the console going down.
int gMirror = -1;
void* MirrorLog(void*) {
    std::string line;
    char block[4096];
    for (;;) {
        const auto got = read(gMirror, block, sizeof block);
        if (got <= 0) return nullptr;
        (void)!write(gLog, block, std::size_t(got));
        for (long i = 0; i < got; ++i) {
            if (block[i] != '\n' && line.size() < 400) { line += block[i]; continue; }
            Klog("[triaevum] " + line);
            line.clear();
            if (block[i] != '\n') line += block[i];
        }
        fsync(gLog);
    }
}
void StartMirror() {
    const char* wanted = std::getenv("TRIAEVUM_PS5_KLOG");
    int ends[2];
    if (gLog < 0 || wanted == nullptr || wanted[0] != '1' || pipe(ends) != 0) return;
    FILE* stream = fdopen(ends[1], "a");
    if (stream == nullptr) return;
    gMirror = ends[0];
    pthread_t reader;
    if (pthread_create(&reader, nullptr, MirrorLog, nullptr) != 0) return;
    pthread_detach(reader);
    std::fflush(stderr);
    setvbuf(stream, nullptr, _IOLBF, 4096);
    stdout = stream;
    stderr = stream;
}

// A log that ends in a crash or a freeze is kept for the player to send: the
// next two starts would overwrite it.
void KeepFailedLog(const std::string& root, const std::string& log) {
    FILE* in = std::fopen(log.c_str(), "rb");
    if (in == nullptr) return;
    std::fseek(in, 0, SEEK_END);
    const long size = std::ftell(in), tail = 256L << 10;
    std::fseek(in, size > tail ? size - tail : 0, SEEK_SET);
    std::string text(std::size_t(size > tail ? tail : size), '\0');
    text.resize(std::fread(text.data(), 1, text.size(), in));
    struct stat status {};
    const bool failed = text.find("PS5_CRASH") != std::string::npos || text.find("PS5_STALL no frame") != std::string::npos;
    if (failed && fstat(fileno(in), &status) == 0) {
        std::tm local{};
        const std::time_t when = status.st_mtime;
        localtime_r(&when, &local);
        char name[64];
        std::strftime(name, sizeof name, "/reports/crash-%Y%m%d-%H%M%S.txt", &local);
        mkdir((root + "/reports").c_str(), 0777);
        if (FILE* out = std::fopen((root + name).c_str(), "wb"); out != nullptr) {
            std::string head(8192, '\0');
            std::fseek(in, 0, SEEK_SET);
            head.resize(std::fread(head.data(), 1, head.size(), in));
            std::fprintf(out, "TRIAEVUM PROBLEM REPORT 1\ntitle=%s\n\n== LOG START\n", TRIAEVUM_PS5_TITLE);
            std::fwrite(head.data(), 1, head.size(), out);
            std::fprintf(out, "\n== LOG END\n");
            std::fwrite(text.data(), 1, text.size(), out);
            std::fclose(out);
        }
    }
    std::fclose(in);
}

__attribute__((constructor(65535))) void StartTriAevum() {
    const std::string name = std::string("/triaevum/") + TRIAEVUM_PS5_TITLE;
    std::string root = "/data" + name;
    for (const char* drive : {"/data", "/mnt/ext1", "/mnt/ext0", "/mnt/usb0"}) {
        struct stat status {};
        if (stat((drive + name + "/launch_profile.json").c_str(), &status) == 0) {
            root = drive + name;
            break;
        }
    }
    const auto parent = root.substr(0, root.rfind('/'));
    mkdir(parent.c_str(), 0777);
    mkdir(root.c_str(), 0777);
    mkdir((root + "/logs").c_str(), 0777);

    const std::string log = root + "/logs/console.log";
    KeepFailedLog(root, log);
    rename(log.c_str(), (root + "/logs/console.previous.log").c_str());
    const int file = open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0666);
    gLog = file;
    CatchFaults();
    std::atexit(LeaveTitle);
    // The console refuses dup2 onto 1 and 2 (EPERM), so the streams move instead.
    if (FILE* stream = file >= 0 ? fdopen(file, "a") : nullptr; stream != nullptr) {
        setvbuf(stream, nullptr, _IOLBF, 4096);
        stdout = stream;
        stderr = stream;
        static LogBuffer buffer;
        std::cout.rdbuf(&buffer);
        std::cerr.rdbuf(&buffer);
        std::clog.rdbuf(&buffer);
    } else {
        Klog("[triaevum] cannot open " + log + ": " + std::strerror(errno));
    }

    // Measurement switches for a test run: NAME=VALUE lines, TRIAEVUM_ names only.
    if (FILE* test = std::fopen((root + "/test-env.txt").c_str(), "r"); test != nullptr) {
        char line[256];
        while (std::fgets(line, sizeof line, test) != nullptr) {
            line[std::strcspn(line, "\r\n")] = 0;
            char* equals = std::strchr(line, '=');
            if (equals == nullptr || std::strncmp(line, "TRIAEVUM_", 9) != 0) continue;
            *equals = 0;
            setenv(line, equals + 1, 1);
            std::fprintf(stderr, "PS5_TEST_ENV %s=%s\n", line, equals + 1);
        }
        std::fclose(test);
    }
    StartMirror();
    setenv("HOME", root.c_str(), 1);
    setenv("SHIP_HOME", root.c_str(), 1);
    setenv("TMPDIR", root.c_str(), 1);
    setenv("MESA_SHADER_CACHE_DIR", (root + "/mesa-cache").c_str(), 0);
    // As in the working Xenoblade port: NGG geometry in wave32 hangs this GPU.
    setenv("RADV_DEBUG", "nonggc,zerovram", 0);
    setenv("RADV_PERFTEST", "cswave32,pswave32", 0);
    setenv("TRIAEVUM_PS5_PROFILE", (root + "/launch_profile.json").c_str(), 1);
    // No interactive grass on the PS5, in either game (too slow there).
    setenv("TRIAEVUM_PS5_NO_GRASS", "1", 1);
    const int moved = chdir(root.c_str());
    std::fprintf(stderr, "PS5_BUILD %s\n", gTriaevumBuildTag);
    std::fprintf(stderr, "PS5_START title=%s root=%s chdir=%s\n", TRIAEVUM_PS5_TITLE, root.c_str(),
                 moved == 0 ? "ok" : std::strerror(errno));
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    if (localtime_r(&now, &local) != nullptr) {
        const long reported = long(local.tm_gmtoff);
        std::fprintf(stderr, "PS5_CLOCK utc=%lld local=%04d-%02d-%02d %02d:%02d gmtoff=%ld\n",
                     (long long)now, local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour,
                     local.tm_min, reported);
    }
    Klog("[triaevum] start " + root);
    pthread_t memory;
    if (pthread_create(&memory, nullptr, LogMemory, nullptr) == 0) pthread_detach(memory);
    char top = 0;
    gThreads[0].Id = pthread_self();
    gThreads[0].StackTop = reinterpret_cast<std::uintptr_t>(&top);
    gThreads[0].State = 2;
    gThisThread = &gThreads[0];
    StartWatchdog();
    std::fprintf(stderr, "PS5_EXCEPTIONS begin\n");
    std::fprintf(stderr, "PS5_EXCEPTIONS %s\n", ExceptionsWork() ? "ok" : "FAILED");
}

} // namespace

// Long-lived threads name themselves here (ps5_thread_watch.h).
extern "C" void Ps5WatchThread(const char* name) {
    for (auto& entry : gThreads) {
        int expected = 0;
        if (!entry.State.compare_exchange_strong(expected, 1))
            continue;
        entry.Id = pthread_self();
        entry.StackTop = reinterpret_cast<std::uintptr_t>(__builtin_frame_address(0));
        entry.Name = name;
        gThisThread = &entry;
        entry.State = 2;
        return;
    }
}
