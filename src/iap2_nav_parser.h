#ifndef IAP2_NAV_PARSER_H
#define IAP2_NAV_PARSER_H

#include <cstdint>
#include <cstring>
#include "usb_logger.h"
#include "mazda_hud_rmt.h"

constexpr uint16_t IAP2_MSG_START       = 0x4040;
constexpr uint16_t IAP2_MSG_RG_UPDATE   = 0x8058; // 路线引导状态 (含剩余距离)
constexpr uint16_t IAP2_MSG_RG_MANEUVER = 0x8059; // 转向机动动作 (含图标枚举)

class Iap2NavParser {
private:
    uint8_t current_arrow_ = 0;
    uint16_t current_dist_ = 0;
    bool guidance_active_ = false;

    // 苹果 maneuverType 枚举到马自达原厂 HUD 图标编号映射
    uint8_t MapAppleManeuverToMazda(uint8_t apple_maneuver) {
        switch (apple_maneuver) {
            case 0:  return 1;  // 直行
            case 1:  return 7;  // 左转
            case 2:  return 3;  // 右转
            case 3:  return 1;  // 直行
            case 4:  return 5;  // 掉头
            case 5:  return 1;  // 沿当前道路行驶(直行)
            case 6:  return 9;  // 进入环岛
            case 7:  return 9;  // 驶出环岛
            case 8:  return 2;  // 驶出匝道(右前方)
            case 9:  return 8;  // 驶入匝道(左前方)
            case 10: return 10; // 到达目的地
            case 11: return 8;  // 开始导航
            case 12: return 10; // 到达目的地
            case 13: return 8;  // 靠左行驶
            case 14: return 2;  // 靠右行驶
            case 20: return 6;  // 左后转
            case 21: return 4;  // 右后转
            case 22: return 8;  // 左前方
            case 23: return 2;  // 右前方
            case 26: return 5;  // 掉头
            default: return 1;
        }
    }

    static uint16_t ReadBE16(const uint8_t* p) {
        return (static_cast<uint16_t>(p[0]) << 8) | p[1];
    }

    static uint32_t ReadBE32(const uint8_t* p) {
        return (static_cast<uint32_t>(p[0]) << 24) |
               (static_cast<uint32_t>(p[1]) << 16) |
               (static_cast<uint32_t>(p[2]) << 8)  | p[3];
    }

public:
    void ParseIncomingData(const uint8_t* buf, size_t len, MazdaHudController& hud) {
        if (!buf || len < 10) return;

        for (size_t offset = 0; offset + 6 <= len; ++offset) {
            if (ReadBE16(buf + offset) != IAP2_MSG_START) continue;

            uint16_t msg_len = ReadBE16(buf + offset + 2);
            uint16_t msg_id  = ReadBE16(buf + offset + 4);
            if (msg_len < 6 || offset + msg_len > len) continue;

            // 解析 0x8058: RouteGuidanceUpdate
            if (msg_id == IAP2_MSG_RG_UPDATE) {
                size_t p_pos = offset + 6;
                size_t msg_end = offset + msg_len;
                while (p_pos + 4 <= msg_end) {
                    uint16_t p_len = ReadBE16(buf + p_pos);
                    uint16_t p_id  = ReadBE16(buf + p_pos + 2);
                    if (p_len < 4 || p_pos + p_len > msg_end) break;

                    if (p_id == 0x0001 && p_len >= 5) { // RouteGuidanceState
                        uint8_t state = buf[p_pos + 4];
                        if (state == 0 && guidance_active_) {
                            guidance_active_ = false;
                            hud.HideHud();
                            UsbLogger::Log("iAP2 导航结束 (State=0)，清除 HUD");
                        } else if (state == 1) {
                            guidance_active_ = true;
                        }
                    } else if (p_id == 0x0004 && p_len >= 8) { // DistanceToNextManeuver (米)
                        uint32_t dist_m = ReadBE32(buf + p_pos + 4);
                        current_dist_ = (dist_m > 65535) ? 65535 : static_cast<uint16_t>(dist_m);
                        if (guidance_active_ && current_arrow_ != 0) {
                            hud.DrawHud(current_arrow_, current_dist_);
                        }
                    }
                    p_pos += p_len;
                }
            }
            // 解析 0x8059: RouteGuidanceManeuverUpdate
            else if (msg_id == IAP2_MSG_RG_MANEUVER) {
                size_t p_pos = offset + 6;
                size_t msg_end = offset + msg_len;
                while (p_pos + 4 <= msg_end) {
                    uint16_t p_len = ReadBE16(buf + p_pos);
                    uint16_t p_id  = ReadBE16(buf + p_pos + 2);
                    if (p_len < 4 || p_pos + p_len > msg_end) break;

                    if (p_id == 0x0002 && p_len >= 5) { // ManeuverType
                        uint8_t apple_type = buf[p_pos + 4];
                        current_arrow_ = MapAppleManeuverToMazda(apple_type);
                        guidance_active_ = true;
                        hud.DrawHud(current_arrow_, current_dist_);
                        UsbLogger::Log("iAP2 转向更新 -> AppleType:%u -> MazdaIcon:%u, Dist:%um",
                                       apple_type, current_arrow_, current_dist_);
                    }
                    p_pos += p_len;
                }
            }
        }
    }
};

#endif // IAP2_NAV_PARSER_H
