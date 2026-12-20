#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

__asm__(".symver dlsym,dlsym@GLIBC_2.4");
__asm__(".symver pthread_mutex_lock,pthread_mutex_lock@GLIBC_2.4");
__asm__(".symver pthread_mutex_unlock,pthread_mutex_unlock@GLIBC_2.4");

#include <dlfcn.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <csignal>
#include <pthread.h>

#include "usb_logger.h"
#include "mazda_hud_rmt.h"
#include "iap2_nav_parser.h"

static pthread_mutex_t g_iap2_mutex = PTHREAD_MUTEX_INITIALIZER;
static MazdaHudController g_hud_ctrl;
static Iap2NavParser g_iap2_parser;
static bool g_is_target_process = false;
static bool g_hud_inited = false;

static bool CheckIsTargetProcess() {
    FILE* fp = fopen("/proc/self/comm", "r");
    if (!fp) return false;
    char comm[64] = {0};
    if (fgets(comm, sizeof(comm), fp)) {
        comm[strcspn(comm, "\r\n")] = '\0';
        if (strcmp(comm, "ipodservice") == 0) {
            fclose(fp);
            return true;
        }
    }
    fclose(fp);
    return false;
}

static void CrashSignalHandler(int sig) {
    UsbLogger::Log("CRITICAL: Caught signal %d in ipodservice HUD hook!", sig);
    signal(sig, SIG_DFL);
    raise(sig);
}

__attribute__((constructor))
static void OnLibraryLoad() {
    g_is_target_process = CheckIsTargetProcess();
    if (!g_is_target_process) return;

    signal(SIGSEGV, CrashSignalHandler);
    signal(SIGABRT, CrashSignalHandler);
    UsbLogger::Log("=== libiap2_hud_hook.so 已注入 ipodservice (PID: %d) ===", getpid());
}

static void EnsureHudReady() {
    if (!g_hud_inited) {
        g_hud_inited = g_hud_ctrl.Init();
        UsbLogger::Log("SVPRmtAdapter 初始化结果: %d", g_hud_inited);
    }
}

extern "C" int MsgTab_PutIdentifers(uint8_t* dst_buf, uint16_t param_id, void* msg_table) {
    typedef int (*FnOrigPutIds)(uint8_t*, uint16_t, void*);
    static FnOrigPutIds orig_fn = nullptr;
    if (!orig_fn) {
        orig_fn = (FnOrigPutIds)dlsym(RTLD_NEXT, "MsgTab_PutIdentifers");
    }

    int written = orig_fn ? orig_fn(dst_buf, param_id, msg_table) : 0;

    if (g_is_target_process && param_id == 1 && dst_buf && written >= 4) {
        bool exists = false;
        for (int i = 4; i + 1 < written; i += 2) {
            if (dst_buf[i] == 0x80 && dst_buf[i + 1] == 0x58) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            dst_buf[written]     = 0x80;
            dst_buf[written + 1] = 0x58;
            dst_buf[written + 2] = 0x80;
            dst_buf[written + 3] = 0x59;
            written += 4;

            uint16_t new_tlv_len = static_cast<uint16_t>(written);
            dst_buf[0] = static_cast<uint8_t>((new_tlv_len >> 8) & 0xFF);
            dst_buf[1] = static_cast<uint8_t>(new_tlv_len & 0xFF);

            UsbLogger::Log("MsgTab_PutIdentifers 已安全注入 0x8058/0x8059，新TLV长度: %d", written);
        }
    }
    return written;
}

extern "C" ssize_t read(int fd, void* buf, size_t count) {
    typedef ssize_t (*FnOrigRead)(int, void*, size_t);
    static FnOrigRead orig_read = nullptr;
    if (!orig_read) {
        orig_read = (FnOrigRead)dlsym(RTLD_NEXT, "read");
    }

    ssize_t n = orig_read ? orig_read(fd, buf, count) : -1;
    if (g_is_target_process && n >= 10 && buf) {
        const uint8_t* bytes = static_cast<const uint8_t*>(buf);
        for (ssize_t i = 0; i + 5 < n; ++i) {
            if (bytes[i] == 0x40 && bytes[i + 1] == 0x40 && bytes[i + 4] == 0x80 &&
                (bytes[i + 5] == 0x58 || bytes[i + 5] == 0x59))
            {
                pthread_mutex_lock(&g_iap2_mutex);
                EnsureHudReady();
                g_iap2_parser.ParseIncomingData(bytes, static_cast<size_t>(n), g_hud_ctrl);
                pthread_mutex_unlock(&g_iap2_mutex);
                break;
            }
        }
    }
    return n;
}

// 兼容层：将 libstdc++.a 内部引用的 GLIBC_2.38 __isoc23_sscanf 桥接到老车机的 sscanf@GLIBC_2.4
#include <cstdarg>
__asm__(".symver old_vsscanf,vsscanf@GLIBC_2.4");
extern "C" int old_vsscanf(const char* str, const char* format, va_list ap);

extern "C" int __isoc23_sscanf(const char* str, const char* format, ...) {
    va_list args;
    va_start(args, format);
    int ret = old_vsscanf(str, format, args);
    va_end(args);
    return ret;
}

// 兼容层：将静态库引用的 __isoc23_strtoul@GLIBC_2.38 转发到老车机的 strtoul@GLIBC_2.4
__asm__(".symver old_strtoul,strtoul@GLIBC_2.4");
extern "C" unsigned long old_strtoul(const char* nptr, char** endptr, int base);

extern "C" unsigned long __isoc23_strtoul(const char* nptr, char** endptr, int base) {
    return old_strtoul(nptr, endptr, base);
}
