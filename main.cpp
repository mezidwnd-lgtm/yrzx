#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cerrno>
#include <unistd.h>
#include <android/log.h>
#include "paradise_api.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "yrzx_kt", __VA_ARGS__)

static void tryread(paradise_driver &drv, uintptr_t addr, const char *tag) {
    uint32_t v = 0; errno = 0;
    bool ok = drv.read(addr, &v, 4);
    LOGI("%s read(%p) -> %d errno=%d (%s) v=0x%08x",
         tag, (void*)addr, (int)ok, errno, strerror(errno), v);
}

int main(int argc, char **argv) {
    const char *pkg = (argc > 1) ? argv[1] : "com.tencent.uc";
    paradise_driver drv;

    pid_t pid = drv.get_pid(pkg);
    LOGI("pid=%d", pid);
    if (pid <= 0) return 1;
    drv.initialize(pid);

    int alive = -1;
    bool oka = drv.is_process_alive(pid, &alive);
    LOGI("is_process_alive -> %d alive=%d", (int)oka, alive);

    uintptr_t base  = drv.get_module_base("libil2cpp.so");
    uintptr_t lbase = drv.get_module_base("libc.so");
    LOGI("il2cpp base=0x%llx  libc base=0x%llx",
         (unsigned long long)base, (unsigned long long)lbase);

    uintptr_t tpidr = drv.get_main_thread_elf0(pid);
    LOGI("tpidr_el0=0x%llx", (unsigned long long)tpidr);

    tryread(drv, base,          "il2cpp+0");
    tryread(drv, base + 0x1000, "il2cpp+0x1000");
    tryread(drv, base + 0x10000,"il2cpp+0x10000");
    tryread(drv, lbase,         "libc+0");
    if (tpidr) tryread(drv, tpidr, "tpidr");
    return 0;
}
