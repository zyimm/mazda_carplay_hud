#ifndef MAZDA_HUD_RMT_H
#define MAZDA_HUD_RMT_H

#include <cstdint>
#include <cstring>

class SVPRmtParameter {
public:
    SVPRmtParameter() : length(0) {
        memset(data, 0, sizeof(data));
    }
    virtual ~SVPRmtParameter() {}

    uint8_t length;
    uint8_t data[256];
};

class SVPRmtAdapter {
private:
    uint8_t opaque_[64];
public:
    SVPRmtAdapter();
    ~SVPRmtAdapter();
    int Init(unsigned int id);
    int Exit();
    int SendCommand(unsigned short cmd_id, SVPRmtParameter* param);
};

constexpr uint16_t CMD_HUD_ARRAW    = 0x725C;
constexpr uint16_t CMD_HUD_LANE     = 0x725D;
constexpr uint16_t CMD_HUD_DISTANCE = 0x725E;
constexpr uint16_t CMD_HUD_INIT     = 0x7262;

class MazdaHudController {
private:
    SVPRmtAdapter* adapter_ = nullptr;
    uint8_t last_arrow_ = 0xFF;
    uint16_t last_dist_ = 0xFFFF;

public:
    bool Init() {
        if (adapter_) return true;
        adapter_ = new SVPRmtAdapter();
        if (!adapter_) return false;

        adapter_->Init(0x18000);

        SVPRmtParameter param;
        param.length = 1;
        param.data[0] = 0x00;
        adapter_->SendCommand(CMD_HUD_INIT, &param);
        return true;
    }

    void DrawHud(uint8_t arrow_id, uint16_t distance_meters) {
        if (!adapter_) return;
        if (arrow_id == last_arrow_ && distance_meters == last_dist_) return;

        last_arrow_ = arrow_id;
        last_dist_ = distance_meters;

        SVPRmtParameter p_arrow;
        p_arrow.length = 1;
        p_arrow.data[0] = arrow_id;
        adapter_->SendCommand(CMD_HUD_ARRAW, &p_arrow);

        SVPRmtParameter p_dist;
        p_dist.length = 2;
        p_dist.data[0] = static_cast<uint8_t>(distance_meters & 0xFF);
        p_dist.data[1] = static_cast<uint8_t>((distance_meters >> 8) & 0xFF);
        adapter_->SendCommand(CMD_HUD_DISTANCE, &p_dist);
    }

    void HideHud() {
        if (!adapter_) return;
        DrawHud(0, 0);

        SVPRmtParameter p_lane;
        p_lane.length = 8;
        adapter_->SendCommand(CMD_HUD_LANE, &p_lane);
    }
};

#endif // MAZDA_HUD_RMT_H
