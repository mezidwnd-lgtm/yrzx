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

static int read_oom(pid_t pid) {
    char p[64]; snprintf(p, sizeof p, "/proc/%d/oom_score_adj", pid);
    FILE *f = fopen(p, "r"); if (!f) return -9999;
    int v = -9999; if (fscanf(f, "%d", &v) != 1) v = -9999;
    fclose(f); return v;
}

int main(int argc, char **argv) {
    const char *pkg = (argc > 1) ? argv[1] : "com.tencent.uc";
    paradise_driver drv;
    pid_t pid = drv.get_pid(pkg);
    LOGI("pid=%d oom=%d", pid, pid > 0 ? read_oom(pid) : 0);
    if (pid <= 0) return 1;
    drv.initialize(pid);

    uintptr_t rb = map_first(pid, "libil2cpp.so", 0);
    uintptr_t xb = map_first(pid, "libil2cpp.so", 'x');
    LOGI("rb=%p xb=%p", (void*)rb, (void*)xb);

    paradise_bp_config cfg = {};
    drv.hwbp_get_config(&cfg);
    LOGI("num_brps=%llu num_wrps=%llu", (unsigned long long)cfg.num_brps, (unsigned long long)cfg.num_wrps);

    uintptr_t rva_cur = 0xb95bf84ULL;  /* KFEngine.get_Current */
    uintptr_t rva_pm  = 0xb873a88ULL;  /* PlayerActor.get_PlayerModel */

    paradise_bp_point_config pts[4] = {};
    pts[0].address = rb + rva_cur; pts[1].address = xb + rva_cur;
    pts[2].address = rb + rva_pm;  pts[3].address = xb + rva_pm;
    for (int i = 0; i < 4; i++) {
        pts[i].type = PARADISE_BP_EXECUTE;
        pts[i].length = 4;
        pts[i].scope = PARADISE_BP_ALL_THREADS;
        LOGI("cand[%d] = %p", i, (void*)pts[i].address);
    }

    int n = (cfg.num_brps >= 4) ? 4 : 2;
    errno = 0;
    bool ok = drv.hwbp_set(pts, n);
    LOGI("hwbp_set n=%d -> %d errno=%d", n, (int)ok, errno);
    if (!ok) { drv.hwbp_remove(); n = 2; ok = drv.hwbp_set(pts, 2); LOGI("retry2 -> %d", (int)ok); }
    if (!ok) return 2;

    paradise_bp_record rec = {};
    PARADISE_BP_SET_MASK(&rec, PARADISE_REG_X0, PARADISE_BP_OP_READ);
    PARADISE_BP_SET_MASK(&rec, PARADISE_REG_LR, PARADISE_BP_OP_READ);
    for (int i = 0; i < n; i++) drv.hwbp_set_record(i, 0, &rec);

    sleep(5);
    LOGI("after sleep oom=%d", read_oom(pid));

    for (int i = 0; i < n; i++) {
        paradise_bp_record recs[8] = {};
        uint32_t cnt = 0;
        bool g = drv.hwbp_get_records(i, 0, recs, 8, &cnt);
        LOGI("pt%d get_records -> %d cnt=%u", i, (int)g, cnt);
        for (uint32_t j = 0; j < cnt && j < 2; j++)
            LOGI("pt%d rec[%u] pc=%llx x0=%llx lr=%llx hits=%llu", i, j,
                 (unsigned long long)recs[j].pc, (unsigned long long)recs[j].x0,
                 (unsigned long long)recs[j].lr, (unsigned long long)recs[j].hit_count);
    }
    drv.hwbp_remove();
    return 0;
}
