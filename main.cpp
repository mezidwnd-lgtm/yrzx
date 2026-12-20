#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cerrno>
#include <cstdlib>
#include <unistd.h>
#include <dlfcn.h>
#include <android/log.h>
#include "paradise_api.h"

static FILE *g_log = nullptr;
#define LOGI(...) do { \
    __android_log_print(ANDROID_LOG_INFO, "yrzx_kt", __VA_ARGS__); \
    if (!g_log) g_log = fopen("/data/local/tmp/yrzx_kt.log", "a"); \
    if (g_log) { fprintf(g_log, __VA_ARGS__); fputc('\n', g_log); fflush(g_log); } \
} while (0)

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

int main(int argc, char **argv) {
    const char *pkg = (argc > 1) ? argv[1] : "com.tencent.uc";
    paradise_driver drv;
    pid_t pid = drv.get_pid(pkg);
    LOGI("pid=%d", pid);
    if (pid <= 0) return 1;
    drv.initialize(pid);

    uintptr_t rb = map_first(pid, "libil2cpp.so", 0);
    uintptr_t xb = map_first(pid, "libil2cpp.so", 'x');
    LOGI("rb=%p xb=%p", (void*)rb, (void*)xb);

    Dl_info di;
    dladdr((void*)memcpy, &di);
    uint64_t off = (uint64_t)(uintptr_t)memcpy - (uint64_t)(uintptr_t)di.dli_fbase;
    uintptr_t tlb = map_first(pid, "libc.so", 0);
    uintptr_t target = tlb + off;
    LOGI("memcpy off=0x%llx libc_base=%p target=%p",
         (unsigned long long)off, (void*)tlb, (void*)target);

    paradise_bp_point_config pt = {};
    pt.address = target;
    pt.type = PARADISE_BP_EXECUTE;
    pt.length = 4;
    pt.scope = PARADISE_BP_ALL_THREADS;

    bool ok = drv.hwbp_set(&pt, 1);
    LOGI("hwbp_set -> %d errno=%d", (int)ok, errno);
    if (!ok) return 2;

    paradise_bp_record rec = {};
    PARADISE_BP_SET_MASK(&rec, PARADISE_REG_LR, PARADISE_BP_OP_READ);
    drv.hwbp_set_record(0, 0, &rec);

    usleep(800000);

    paradise_bp_record recs[32] = {};
    uint32_t cnt = 0;
    bool g = drv.hwbp_get_records(0, 0, recs, 32, &cnt);
    LOGI("cnt=%u", cnt);
    for (uint32_t j = 0; j < cnt && j < 16; j++) {
        uint64_t lr = recs[j].lr;
        int in_rb = (lr >= rb && lr < rb + 0x13F4B000ULL);
        int in_xb = (lr >= xb && lr < xb + 0x12915000ULL);
        LOGI("rec[%u] hits=%llu lr=%llx in_rb=%d in_xb=%d",
             j, (unsigned long long)recs[j].hit_count,
             (unsigned long long)lr, in_rb, in_xb);
    }
    drv.hwbp_remove();
    return 0;
}
