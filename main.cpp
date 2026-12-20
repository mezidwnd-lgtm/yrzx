#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cerrno>
#include <cstdlib>
#include <unistd.h>
#include <android/log.h>
#include "paradise_api.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "yrzx_kt", __VA_ARGS__)

static uintptr_t map_first(pid_t pid, const char *needle, char want) {
    char path[64]; snprintf(path, sizeof path, "/proc/%d/maps", pid);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[512]; uintptr_t ret = 0;
    while (fgets(line, sizeof line, f)) {
        if (!strstr(line, needle)) continue;
        if (want && !strchr(line, want)) continue;
        ret = (uintptr_t)strtoul(line, nullptr, 16); break;
    }
    fclose(f); return ret;
}

static uintptr_t map_anon(pid_t pid, char want) {
    char path[64]; snprintf(path, sizeof path, "/proc/%d/maps", pid);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[512]; uintptr_t ret = 0;
    while (fgets(line, sizeof line, f)) {
        if (!strchr(line, want)) continue;
        unsigned long s, e, off, ino; char perms[8], dev[16], p[256] = {0};
        if (sscanf(line, "%lx-%lx %7s %lx %15s %lu %255[^\n]",
                   &s, &e, perms, &off, dev, &ino, p) < 6) continue;
        char *q = p; while (*q == ' ') q++;
        if (*q == 0 && (e - s) >= 0x10000) { ret = s; break; }
    }
    fclose(f); return ret;
}

static void tryread(paradise_driver &drv, uintptr_t a, const char *tag) {
    uint32_t v = 0; errno = 0;
    bool ok = drv.read(a, &v, 4);
    LOGI("%s %p -> %d errno=%d v=0x%08x", tag, (void*)a, (int)ok, errno, v);
}

int main(int argc, char **argv) {
    const char *pkg = (argc > 1) ? argv[1] : "com.tencent.uc";
    paradise_driver drv;
    pid_t pid = drv.get_pid(pkg);
    LOGI("pid=%d", pid);
    if (pid <= 0) return 1;
    drv.initialize(pid);

    uintptr_t lb = map_first(pid, "libc.so", 0);
    tryread(drv, lb, "libc_r");
    tryread(drv, lb + 0x1000, "libc+1k");
    tryread(drv, map_first(pid, "libart.so", 0), "libart_r");
    tryread(drv, map_first(pid, "libandroid_runtime.so", 0), "andrun");
    tryread(drv, map_first(pid, "libunity.so", 0), "unity_r");
    tryread(drv, map_first(pid, "libunity.so", 'x'), "unity_x");
    tryread(drv, map_first(pid, "base.apk", 0), "apk");
    tryread(drv, map_first(pid, "[stack]", 0), "stack");
    tryread(drv, map_anon(pid, 'w'), "anon_w");
    tryread(drv, map_first(pid, "libil2cpp.so", 0), "il2cpp_r");
    return 0;
}
