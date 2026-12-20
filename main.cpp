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

int main(int argc, char **argv) {
    const char *pkg = (argc > 1) ? argv[1] : "com.tencent.uc";
    paradise_driver drv;
    pid_t pid = drv.get_pid(pkg);
    LOGI("pid=%d", pid);
    if (pid <= 0) return 1;
    drv.initialize(pid);

    uintptr_t xb = map_first(pid, "libil2cpp.so", 'x');
    uintptr_t target = xb + 0xb95bf84ULL;   /* KFEngine.get_Current  RVA */
    LOGI("xbase=%p target=%p", (void*)xb, (void*)target);

    paradise_bp_point_config pt = {};
    pt.address = target;
    pt.type = PARADISE_BP_EXECUTE;
    pt.length = 4;
    pt.scope = PARADISE_BP_ALL_THREADS;
    pt.reserved = 0;

    errno = 0;
    bool ok = drv.hwbp_set(&pt, 1);
    LOGI("hwbp_set -> %d errno=%d", (int)ok, errno);
    if (!ok) return 2;

    /* 给 0 号记录配 mask：命中时保存 x0 和 lr */
    paradise_bp_record rec = {};
    PARADISE_BP_SET_MASK(&rec, PARADISE_REG_X0, PARADISE_BP_OP_READ);
    PARADISE_BP_SET_MASK(&rec, PARADISE_REG_LR, PARADISE_BP_OP_READ);
    bool sr = drv.hwbp_set_record(0, 0, &rec);
    LOGI("hwbp_set_record -> %d", (int)sr);

    usleep(1500000);

    paradise_bp_record recs[8] = {};
    uint32_t cnt = 0;
    bool g = drv.hwbp_get_records(0, 0, recs, 8, &cnt);
    LOGI("hwbp_get_records -> %d cnt=%u", (int)g, cnt);
    for (uint32_t i = 0; i < cnt && i < 4; i++) {
        LOGI("rec[%u] pc=%llx x0=%llx lr=%llx hits=%llu", i,
             (unsigned long long)recs[i].pc,
             (unsigned long long)recs[i].x0,
             (unsigned long long)recs[i].lr,
             (unsigned long long)recs[i].hit_count);
    }

    drv.hwbp_remove();
    return 0;
}
