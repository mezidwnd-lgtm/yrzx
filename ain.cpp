#include <cstdio>
#include <cstdint>
#include <unistd.h>
#include <android/log.h>
#include "paradise_api.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "yrzx_kt", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "yrzx_kt", __VA_ARGS__)

int main(int argc, char **argv) {
    const char *pkg = (argc > 1) ? argv[1] : "com.tencent.uc";

    paradise_driver drv;

    pid_t pid = drv.get_pid(pkg);
    LOGI("get_pid(%s) -> %d", pkg, pid);
    if (pid <= 0) { LOGE("拿不到 pid，驱动没连上？"); return 1; }

    drv.initialize(pid);

    uintptr_t base = drv.get_module_base("libil2cpp.so");
    LOGI("libil2cpp base = 0x%llx", (unsigned long long)base);
    if (!base) { LOGE("get_module_base 失败"); return 1; }

    uint32_t hdr = 0;
    bool ok = drv.read(base, &hdr, 4);
    LOGI("read -> %d, hdr=0x%08x %s", (int)ok, hdr,
         ok ? (hdr == 0x464c457f ? "(ELF 头，读内存成功)" : "(非 ELF，奇怪)") : "");

    // 再读一个 lua: 屏幕尺寸 + touch 初始化
    return ok ? 0 : 2;
}
