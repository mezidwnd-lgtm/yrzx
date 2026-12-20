#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cerrno>
#include <cstdlib>
#include <unistd.h>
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

    uintptr_t xb = map_first(pid, "libil2cpp.so", 'x');
    LOGI("xb(bias)=%p", (void*)xb);

    uintptr_t rvas[4] = { 0xdc7a634ULL, 0xdc7be5cULL, 0xdc7d910ULL, 0xb931554ULL };
    const char *nm[4]  = { "Update1", "Update2", "Update3", "get_Transform" };

    paradise_bp_point_config pts[4] = {};
    for (int i = 0; i < 4; i++) {
        pts[i].address = xb + rvas[i];
        pts[i].type = PARADISE_BP_EXECUTE;
        pts[i].length = 4;
        pts[i].scope = PARADISE_BP_ALL_THREADS;
        LOGI("pt%d %s = %p", i, nm[i], (void*)pts[i].address);
    }

    bool ok = drv.hwbp_set(pts, 4);
    LOGI("hwbp_set -> %d errno=%d", (int)ok, errno);
    if (!ok) return 2;

    paradise_bp_record rec = {};
    PARADISE_BP_SET_MASK(&rec, PARADISE_REG_X0, PARADISE_BP_OP_READ);
    PARADISE_BP_SET_MASK(&rec, PARADISE_REG_LR, PARADISE_BP_OP_READ);
    for (int i = 0; i < 4; i++) drv.hwbp_set_record(i, 0, &rec);

    sleep(4);

    for (int i = 0; i < 4; i++) {
        paradise_bp_record recs[8] = {};
        uint32_t cnt = 0;
        drv.hwbp_get_records(i, 0, recs, 8, &cnt);
        LOGI("pt%d(%s) cnt=%u", i, nm[i], cnt);
        for (uint32_t j = 0; j < cnt && j < 2; j++)
            LOGI("  rec[%u] pc=%llx x0=%llx lr=%llx hits=%llu", j,
                 (unsigned long long)recs[j].pc, (unsigned long long)recs[j].x0,
                 (unsigned long long)recs[j].lr, (unsigned long long)recs[j].hit_count);
    }
    drv.hwbp_remove();
    return 0;
}
