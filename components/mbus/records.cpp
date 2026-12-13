#include "mbus.h"
#include "records_codec.h"
#include "vif_table.h"

#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

#include <cstdio>
#include <string>
#include <vector>

namespace esphome::mbus {

static const char *const TAG = "mbus";

// Compatibility helpers for ESPHome 2026.11.
template<typename... Args>
static std::string mbus_sprintf(const char *format, Args... args) {
  int size = std::snprintf(nullptr, 0, format, args...);
  if (size <= 0) return {};
  std::vector<char> buffer(static_cast<size_t>(size) + 1);
  std::snprintf(buffer.data(), buffer.size(), format, args...);
  return std::string(buffer.data(), static_cast<size_t>(size));
}

static std::string mbus_format_hex(const uint8_t *data, size_t length) {
  static const char digits[] = "0123456789ABCDEF";
  std::string result;
  result.reserve(length * 3);
  for (size_t i = 0; i < length; i++) {
    if (i > 0) result += '.';
    result += digits[data[i] >> 4];
    result += digits[data[i] & 0x0F];
  }
  return result;
}

static MBusRecordFunction dif_function_from_dif(uint8_t dif) {
  switch ((dif >> 4) & 0x03) {
    case 0:
      return MBusRecordFunction::INSTANTANEOUS;
    case 1:
      return MBusRecordFunction::MAXIMUM;
    case 2:
      return MBusRecordFunction::MINIMUM;
    case 3:
      return MBusRecordFunction::VALUE_DURING_ERROR;
    default:
      return MBusRecordFunction::INSTANTANEOUS;
  }
}

static const char *record_function_to_string(MBusRecordFunction function) {
  return mbus_record_function_to_string(static_cast<uint8_t>(function));
}

static std::string format_double(double value) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%.12g", value);
  return buffer;
}

static std::string format_hex_list(const std::vector<uint8_t> &data) {
  if (data.empty()) {
    return "[]";
  }
  std::string out = "[";
  for (size_t i = 0; i < data.size(); i++) {
    char item[8];
    std::snprintf(item, sizeof(item), "0x%02X", data[i]);
    if (i > 0) {
      out += ",";
    }
    out += item;
  }
  out += "]";
  return out;
}

static void log_record(const MBusRecord &record) {
  std::string message =
      mbus_sprintf("Record: dif=0x%02X vif=0x%02X storage=%u tariff=%u subunit=%u function=%s pos=%u vif_raw=0x%02X",
                  record.dif, record.vif, static_cast<unsigned>(record.storage), static_cast<unsigned>(record.tariff),
                  static_cast<unsigned>(record.subunit), record_function_to_string(record.function),
                  static_cast<unsigned>(record.pos), record.vif_raw);
  if (record.has_vif_ext) {
    message += mbus_sprintf(" vif_ext=0x%04X", static_cast<unsigned>(record.vif_ext));
  }
  message += mbus_sprintf(" dife=%s vife=%s data_type=%s raw=%s", format_hex_list(record.dife).c_str(),
                         format_hex_list(record.vife).c_str(), record.data_type, record.raw.c_str());
  if (!record.custom_vif.empty()) {
    message += " custom_vif=";
    message += record.custom_vif;
  }
  if (!record.flags.empty()) {
    message += " flags=";