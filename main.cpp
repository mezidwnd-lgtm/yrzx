#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cerrno>
#include <cstdlib>
#include <unistd.h>
#include <fcntl.h>
#include <elf.h>
#include <android/log.h>
#include "paradise_api.h"

static FILE *g_log = nullptr;
#define LOGI(...) do { \
    __android_log_print(ANDROID_LOG_INFO, "yrzx_kt", __VA_ARGS__); \
    if (!g_log) g_log = fopen("/data/local/tmp/yrzx_kt.log", "a"); \
    if (g_log) { fprintf(g_log, __VA_ARGS__); fputc('\n', g_log); fflush(g_log); } \
} while (0)

static int maps_find(pid_t pid, const char *needle, unsigned long want_off,
                     uintptr_t *addr_out, char *path_out, size_t path_sz) {
    char p[64]; snprintf(p, sizeof p, "/proc/%d/maps", pid);
    FILE *f = fopen(p, "r"); if (!f) return 0;
    char line[512]; int found = 0;
    while (fgets(line, sizeof line, f)) {
        if (!strstr(line, needle)) continue;
        unsigned long s, en, off, ino; char perms[8], dev[16], path[256] = {0};
        if (sscanf(line, "%lx-%lx %7s %lx %15s %lu %255[^\n]",
                   &s, &en, perms, &off, dev, &ino, path) < 6) continue;
        if (want_off != ~0UL && off != want_off) continue;
        if (addr_out) *addr_out = s;
        if (path_out) {
            char *q = path; while (*q == ' ') q++;
            strncpy(path_out, q, path_sz - 1); path_out[path_sz - 1] = 0;
        }
        found = 1; break;
    }
    fclose(f); return found;
}

int main(int argc, char **argv) {
    const char *pkg = (argc > 1) ? argv[1] : "com.tencent.uc";
    paradise_driver drv;
    pid_t pid = drv.get_pid(pkg);
    LOGI("pid=%d", pid);
    if (pid <= 0) return 1;
    drv.initialize(pid);

    char il2path[256] = {0}; uintptr_t first = 0;
    if (!maps_find(pid, "libil2cpp.so", ~0UL, &first, il2path, sizeof il2path)) {
        LOGI("libil2cpp not in maps"); return 3;
    }
    LOGI("path=%s first_map=%p", il2path, (void*)first);

    int fd = open(il2path, O_RDONLY);
    if (fd < 0) { LOGI("open elf errno=%d", errno); return 4; }

    Elf64_Ehdr eh;
    if (pread(fd, &eh, sizeof eh, 0) != sizeof eh) { LOGI("pread ehdr fail"); close(fd); return 5; }
    LOGI("ehdr type=%d phnum=%d", eh.e_type, eh.e_phnum);

    uintptr_t bias = 0; int got = 0;
    for (int i = 0; i < eh.e_phnum; i++) {
        Elf64_Phdr ph;
        if (pread(fd, &ph, sizeof ph, eh.e_phoff + (off_t)i * eh.e_phentsize) != sizeof ph) break;
        if (ph.p_type != PT_LOAD) continue;
        LOGI("LOAD off=0x%llx va=0x%llx fsz=0x%llx fl=%d",
             (unsigned long long)ph.p_offset, (unsigned long long)ph.p_vaddr,
             (unsigned long long)ph.p_filesz, (int)ph.p_flags);
        uintptr_t ms = 0;
        if (maps_find(pid, "libil2cpp.so", (unsigned long)ph.p_offset, &ms, nullptr, 0)) {
            uintptr_t b = ms - (uintptr_t)ph.p_vaddr;
            LOGI("  map@%p off=0x%llx -> bias=0x%llx", (void*)ms,
                 (unsigned long long)ph.p_offset, (unsigned long long)b);
            if (!got && (ph.p_flags & PF_X)) { bias = b; got = 1; }
        } else {
            LOGI("  no map for off 0x%llx", (unsigned long long)ph.p_offset);
        }
    }
    close(fd);
    LOGI("bias=0x%llx got=%d", (unsigned long long)bias, got);
    if (!got) return 6;

    uintptr_t rvas[3] = { 0xb931554ULL, 0xb95bf84ULL, 0xb873a88ULL };
    const char *names[3] = { "get_Transform", "get_Current", "get_PlayerModel" };
    paradise_bp_point_config pts[3] = {};
    for (int i = 0; i < 3; i++) {
        pts[i].address = bias + rvas[i];
        pts[i].type = PARADISE_BP_EXECUTE;
        pts[i].length = 4;
        pts[i].scope = PARADISE_BP_ALL_THREADS;
        LOGI("pt%d %s = %p", i, names[i], (void*)pts[i].address);
    }

    bool ok = drv.hwbp_set(pts, 3);
    LOGI("hwbp_set -> %d errno=%d", (int)ok, errno);
    if (!ok) return 7;

    paradise_bp_record rec = {};
    PARADISE_BP_SET_MASK(&rec, PARADISE_REG_X0, PARADISE_BP_OP_READ);
    PARADISE_BP_SET_MASK(&rec, PARADISE_REG_LR, PARADISE_BP_OP_READ);
    for (int i = 0; i < 3; i++) drv.hwbp_set_record(i, 0, &rec);

    sleep(4);
    for (int i = 0; i < 3; i++) {
        paradise_bp_record recs[8] = {};
        uint32_t cnt = 0;
        drv.hwbp_get_records(i, 0, recs, 8, &cnt);
        LOGI("pt%d(%s) cnt=%u", i, names[i], cnt);
        for (uint32_t j = 0; j < cnt && j < 2; j++)
            LOGI("  rec[%u] pc=%llx x0=%llx lr=%llx hits=%llu", j,
                 (unsigned long long)recs[j].pc, (unsigned long long)recs[j].x0,
                 (unsigned long long)recs[j].lr, (unsigned long long)recs[j].hit_count);
    }
    drv.hwbp_remove();
    return 0;
}
