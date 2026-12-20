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

static uintptr_t stack_end(pid_t pid) {
    char path[64]; snprintf(path, sizeof path, "/proc/%d/maps", pid);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[512]; uintptr_t e = 0;
    while (fgets(line, sizeof line, f)) {
        if (!strstr(line, "[stack]")) continue;
        unsigned long s, en;
        if (sscanf(line, "%lx-%lx", &s, &en) == 2) { e = (uintptr_t)en; break; }
    }
    fclose(f); return e;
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

    uintptr_t xb = map_first(pid, "libil2cpp.so", 'x');
    LOGI("il2cpp .text base=%p", (void*)xb);

    int oks = 0, first = 1;
    for (int i = 0; i < 512; i++) {
        uintptr_t a = xb + (uintptr_t)i * 0x10000;   /* 每 64KB 取一个点 */
        uint32_t v; errno = 0;
        if (drv.read(a, &v, 4)) {
            oks++;
            if (first) { LOGI("first readable: %p v=0x%08x", (void*)a, v); first = 0; }
        }
    }
    LOGI("il2cpp .text sweep: %d/512 可读", oks);

    uintptr_t se = stack_end(pid);
    tryread(drv, se - 0x1000, "stack_top");

    return 0;
}
