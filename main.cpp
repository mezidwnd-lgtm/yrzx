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

static void tryread(paradise_driver &drv, uintptr_t a, const char *tag, int idx) {
    uint32_t v = 0; errno = 0;
    bool ok = drv.read(a, &v, 4);
    LOGI("%s[%d] %p -> %d errno=%d v=0x%08x", tag, idx, (void*)a, (int)ok, errno, v);
}

int main(int argc, char **argv) {
    const char *pkg = (argc > 1) ? argv[1] : "com.tencent.uc";
    paradise_driver drv;
    pid_t pid = drv.get_pid(pkg);
    LOGI("pid=%d", pid);
    if (pid <= 0) return 1;
    drv.initialize(pid);

    uintptr_t xb = map_first(pid, "libil2cpp.so", 'x');
    LOGI("il2cpp x base=%p", (void*)xb);

    /* A. 同一地址连读 8 次，间隔 200ms */
    for (int i = 0; i < 8; i++) { tryread(drv, xb, "same", i); usleep(200000); }

    /* B. 16 个不同地址，间隔 300ms，步长 1MB */
    for (int i = 0; i < 16; i++) { tryread(drv, xb + (uintptr_t)i * 0x100000, "spaced", i); usleep(300000); }

    return 0;
}
