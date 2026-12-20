#ifndef USB_LOGGER_H
#define USB_LOGGER_H

#include <cstdio>
#include <cstdarg>
#include <ctime>
#include <unistd.h>

class UsbLogger {
public:
    static void Log(const char* fmt, ...) {
        const char* usb_dirs[] = {"/media/usb0", "/media/usb1", "/mnt/usb"};
        char log_file[128] = {0};
        bool found = false;

        for (const char* dir : usb_dirs) {
            if (access(dir, F_OK) == 0) {
                snprintf(log_file, sizeof(log_file), "%s/carplay_hud_hook.log", dir);
                found = true;
                break;
            }
        }
        if (!found) return;

        FILE* fp = fopen(log_file, "a");
        if (!fp) return;

        time_t now = time(nullptr);
        struct tm* t = localtime(&now);
        if (t) {
            fprintf(fp, "[%02d:%02d:%02d] ", t->tm_hour, t->tm_min, t->tm_sec);
        }

        va_list args;
        va_start(args, fmt);
        vfprintf(fp, fmt, args);
        va_end(args);

        fprintf(fp, "\n");
        fflush(fp);
        fclose(fp);
    }
};

#endif // USB_LOGGER_H
