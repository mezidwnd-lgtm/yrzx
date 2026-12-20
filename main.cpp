#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cerrno>
#include <cstdlib>
#include <unistd.h>
#include <time.h>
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

    Dl_info di;
    dladdr((void*)clock_gettime, &di);
    uint64_t off = (uint64_t)(uintptr_t)clock_gettime - (uint64_t)(uintptr_t)di.dli_fbase;
    uintptr_t tlb = map_first(pid, "libc.so", 0);
    uintptr_t target = tlb + off;
    LOGI("libc_base=%p off=0x%llx target=%p local=%p",
         (void*)tlb, (unsigned long long)off, (void*)target, (void*)clock_gettime);

    paradise_bp_point_config pt = {};
    pt.address = target;
    pt.type = PARADISE_BP_EXECUTE;
    pt.length = 4;
    pt.scope = PARADISE_BP_ALL_THREADS;

    errno = 0;
    bool ok = drv.hwbp_set(&pt, 1);
    LOGI("hwbp_set -> %d errno=%d", (int)ok, errno);
    if (!ok) return 2;

    paradise_bp_record rec = {};
    PARADISE_BP_SET_MASK(&rec, PARADISE_REG_X0, PARADISE_BP_OP_READ);
    PARADISE_BP_SET_MASK(&rec, PARADISE_REG_LR, PARADISE_BP_OP_READ);
    drv.hwbp_set_record(0, 0, &rec);

    usleep(1500000);

    paradise_bp_record recs[8] = {};
    uint32_t cnt = 0;
    bool g = drv.hwbp_get_records(0, 0, recs, 8, &cnt);
    LOGI("get_records -> %d cnt=%u", (int)g, cnt);
    for (uint32_t j = 0; j < cnt && j < 4; j++)
        LOGI("rec[%u] pc=%llx x0=%llx lr=%llx hits=%llu", j,
             (unsigned long long)recs[j].pc, (unsigned long long)recs[j].x0,
             (unsigned long long)recs[j].lr, (unsigned long long)recs[j].hit_count);

    drv.hwbp_remove();
    return 0;
}
