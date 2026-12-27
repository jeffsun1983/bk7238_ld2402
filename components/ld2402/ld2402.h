#pragma once
#include "esphome/core/component.h"
#include "esphome/components/uart/uart.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/network/util.h"
#include "esphome/components/web_server/web_server.h"

#include <vector>
#include <deque>
#include <memory>
#include <functional>
#include <string>
#include <cmath>

namespace esphome {
namespace ld2402 {

static constexpr uint8_t CMD_HEADER[4]  = {0xFD, 0xFC, 0xFB, 0xFA};
static constexpr uint8_t CMD_FOOTER[4]  = {0x04, 0x03, 0x02, 0x01};
static constexpr uint8_t DATA_HEADER[4] = {0xF4, 0xF3, 0xF2, 0xF1};
static constexpr uint8_t DATA_FOOTER[4] = {0xF8, 0xF7, 0xF6, 0xF5};

static constexpr uint16_t CMD_READ_FW        = 0x0000;
static constexpr uint16_t CMD_ENABLE_CONFIG  = 0x00FF;
static constexpr uint16_t CMD_END_CONFIG     = 0x00FE;
static constexpr uint16_t CMD_SAVE_PARAMS    = 0x00FD;
static constexpr uint16_t CMD_READ_SN_STR   = 0x0011;
static constexpr uint16_t CMD_READ_PARAMS    = 0x0008;
static constexpr uint16_t CMD_WRITE_PARAMS   = 0x0007;
static constexpr uint16_t CMD_SET_MODE       = 0x0012;
static constexpr uint16_t CMD_AUTO_THRESHOLD = 0x0009;
static constexpr uint16_t CMD_AUTO_PROGRESS  = 0x000A;
static constexpr uint16_t CMD_AUTO_GAIN      = 0x00EE;

static constexpr uint32_t MODE_NORMAL   = 0x00000064;
static constexpr uint32_t MODE_ENGINEER = 0x00000004;
static constexpr uint8_t NUM_GATES = 16;

struct CmdQueueItem {
    uint16_t cmd_word{0};
    std::vector<uint8_t> payload;
    std::function<void(const std::vector<uint8_t> &)> callback;
    std::function<void()> on_timeout;
    bool    is_config_cmd{false};
    uint8_t retry_count{0};
    uint32_t timeout_ms{1000};
};

class LD2402Component : public Component, public uart::UARTDevice {
public:
    void setup() override;
    void loop() override;
    float get_setup_priority() const override { return setup_priority::LATE; }

    void set_presence_sensor(binary_sensor::BinarySensor *s)      { presence_sensor_ = s; }
    void set_distance_sensor(sensor::Sensor *s)                    { distance_sensor_ = s; }
    void set_firmware_sensor(text_sensor::TextSensor *s)           { firmware_sensor_ = s; }
    void set_work_mode_sensor(text_sensor::TextSensor *s)          { work_mode_sensor_ = s; }

    void cmd_read_firmware(std::function<void(const std::string&)> cb);
    void cmd_read_sn(std::function<void(const std::string&)> cb);
    void cmd_set_engineer_mode(bool enable, std::function<void(bool)> cb);
    void cmd_read_gate_thresholds(bool micro,
                                  std::function<void(const std::vector<uint32_t>&)> cb);
    void cmd_write_gate_threshold(bool micro, uint8_t gate, uint32_t raw_val,
                                  std::function<void(bool)> cb);
    void cmd_write_params_batch(const std::vector<std::pair<uint16_t,uint32_t>> &params,
                                std::function<void(bool)> cb);
    void cmd_save_params(std::function<void(bool)> cb);
    void cmd_auto_threshold(uint16_t trig, uint16_t hold, uint16_t micro_coeff,
                            std::function<void(bool)> cb);
    void cmd_auto_progress(std::function<void(int)> cb);
    void cmd_auto_gain(std::function<void(bool)> cb);
    void cmd_read_param(uint16_t id, std::function<void(uint32_t)> cb);
    void enqueue_cmd_(CmdQueueItem item);

    const uint32_t* motion_energy()  const { return motion_energy_; }
    const uint32_t* micro_energy()   const { return micro_energy_; }
    uint8_t  detection_result()      const { return detection_result_; }
    uint16_t target_distance_cm()    const { return target_distance_; }
    bool     is_engineer_mode()      const { return engineer_mode_; }
    uint32_t get_max_distance_gates() const { return max_distance_gates_; }
    uint32_t get_absence_timeout()    const { return absence_timeout_; }

private:
    void register_web_routes_();

    void send_raw_(const std::vector<uint8_t> &frame);
    void process_rx_();
    enum class ParseState {
        IDLE,
        CMD_HEADER, CMD_LENGTH, CMD_DATA, CMD_FOOTER,
        DAT_HEADER, DAT_LENGTH, DAT_DATA, DAT_FOOTER
    };
    void parse_byte_(uint8_t b);
    void dispatch_cmd_frame_(const std::vector<uint8_t> &data);
    void dispatch_data_frame_(const std::vector<uint8_t> &data);
    void parse_normal_line_(const std::string &line);

    void pump_cmd_queue_();
    void send_cmd_frame_(const CmdQueueItem &item);
    void on_ack_(const std::vector<uint8_t> &data);

    binary_sensor::BinarySensor *presence_sensor_{nullptr};
    sensor::Sensor               *distance_sensor_{nullptr};
    text_sensor::TextSensor       *firmware_sensor_{nullptr};
    text_sensor::TextSensor       *work_mode_sensor_{nullptr};

    ParseState parse_state_{ParseState::IDLE};
    uint8_t  hdr_idx_{0};
    uint16_t frame_len_{0};
    uint16_t frame_recv_{0};
    std::vector<uint8_t> frame_buf_;
    std::string line_buf_;

    bool     engineer_mode_{false};
    uint8_t  detection_result_{0};
    uint16_t target_distance_{0};
    uint32_t motion_energy_[NUM_GATES]{};
    uint32_t micro_energy_[NUM_GATES]{};

    std::deque<CmdQueueItem>          cmd_queue_;
    std::unique_ptr<CmdQueueItem>     cmd_in_flight_;
    uint32_t cmd_sent_ms_{0};

    std::string firmware_ver_{"unknown"};
    std::string sn_str_{"unknown"};
    uint32_t max_distance_gates_{12};
    uint32_t absence_timeout_{30};
    uint32_t motion_thresholds_[NUM_GATES]{};
    uint32_t micro_thresholds_[NUM_GATES]{};

    bool web_routes_registered_{false};
};

inline double raw_to_db(uint32_t raw) {
    if (raw == 0) return 0.0;
    return 10.0 * std::log10((double)raw);
}
inline uint32_t db_to_raw(double db) {
    return (uint32_t)std::round(std::pow(10.0, db / 10.0));
}

}  // namespace ld2402
}  // namespace esphome
