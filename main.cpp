#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cerrno>
#include <cstdlib>
#include <unistd.h>
#include <android/log.h>
#include "paradise_api.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "yrzx_kt", __VA_ARGS__)

static uintptr_t map_start(pid_t pid, const char *needle, char want) {
    char path[64];
    snprintf(path, sizeof path, "/proc/%d/maps", pid);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[512];
    uintptr_t ret = 0;
    while (fgets(line, sizeof line, f)) {
        if (!strstr(line, needle)) continue;
        if (want && !strchr(line, want)) continue;
        ret = (uintptr_t)strtoul(line, nullptr, 16);
        break;
    }
    fclose(f);
    return ret;
}

static void tryread(paradise_driver &drv, uintptr_t addr, const char *tag) {
    uint32_t v = 0; errno = 0;
    bool ok = drv.read(addr, &v, 4);
    LOGI("%s read(%p) -> %d errno=%d v=0x%08x", tag, (void*)addr, (int)ok, errno, v);
}

int main(int argc, char **argv) {
    const char *pkg = (argc > 1) ? argv[1] : "com.tencent.uc";
    paradise_driver drv;
    pid_t pid = drv.get_pid(pkg);
    LOGI("pid=%d", pid);
    if (pid <= 0) return 1;
    drv.initialize(pid);

    uintptr_t r_base = map_start(pid, "libil2cpp.so", 0);
    uintptr_t x_base = map_start(pid, "libil2cpp.so", 'x');
    uintptr_t lbase  = map_start(pid, "libc.so", 0);
    LOGI("maps il2cpp_r=0x%llx il2cpp_x=0x%llx libc=0x%llx",
         (unsigned long long)r_base, (unsigned long long)x_base, (unsigned long long)lbase);

    tryread(drv, r_base, "il2cpp_r");
    tryread(drv, x_base, "il2cpp_x");
    tryread(drv, lbase,  "libc_r");

    paradise_ipi_regs regs{};
    bool okr = drv.ipi_read_regs(pid, &regs);
    LOGI("ipi -> %d valid=%u pc=0x%llx sp=0x%llx", (int)okr, regs.valid,
         (unsigned long long)regs.pc, (unsigned long long)regs.sp);
    if (okr && regs.pc) tryread(drv, regs.pc & ~0xfffULL, "pc_page");
    if (okr && regs.sp) tryread(drv, regs.sp & ~0xfffULL, "sp_page");
    return 0;
}
