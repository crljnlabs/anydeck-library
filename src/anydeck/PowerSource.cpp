#include "PowerSource.h"

#include <Wire.h>

#include "PowerBudget.h"

namespace anydeck {

namespace {

// INA219 registers. The shunt voltage needs no calibration: 10 µV a step,
// signed. The bus voltage - what the LEDs get - is bits 15..3, 4 mV a step.
constexpr uint8_t kInaFirstAddress = 0x40;
constexpr uint8_t kInaLastAddress = 0x4F;
constexpr uint8_t kInaConfiguration = 0x00;
constexpr uint8_t kInaShuntVoltage = 0x01;
constexpr uint8_t kInaBusVoltage = 0x02;

}  // namespace

uint16_t PowerSource::chipMilliamps() {
#if CONFIG_IDF_TARGET_ESP32S3
  return 80;  // both cores at 240 MHz, no radio: about 50 to 60 mA, and USB
#elif CONFIG_IDF_TARGET_ESP32S2
  return 60;  // one core at 240 MHz, no radio: about 30 to 40 mA, and USB
#else
  return 100;
#endif
}

uint16_t PowerSource::ledMilliamps(uint32_t displayMilliamps) const {
  return detail::ledShare(milliamps(), boardMilliamps() + config_.otherMilliamps + displayMilliamps);
}

void PowerSource::begin() {
  if (config_.voltagePin >= 0) {
    pinMode(config_.voltagePin, INPUT);
    analogSetPinAttenuation(config_.voltagePin, ADC_11db);  // up to about 3.1 V at the pin
  }
  if (config_.ina219Sda < 0 || config_.ina219Scl < 0) {
    return;
  }
  Wire.begin(config_.ina219Sda, config_.ina219Scl);
  // Whichever address its A0 and A1 pins give it: the first that answers and
  // has a configuration register.
  for (uint8_t address = kInaFirstAddress; address <= kInaLastAddress; ++address) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() != 0) {
      continue;
    }
    inaAddress_ = address;
    int16_t configuration = 0;
    if (readRegister(kInaConfiguration, configuration)) {
      return;
    }
    inaAddress_ = 0;
  }
}

bool PowerSource::readRegister(uint8_t reg, int16_t& value) {
  Wire.beginTransmission(inaAddress_);
  Wire.write(reg);
  if (Wire.endTransmission() != 0 || Wire.requestFrom(inaAddress_, static_cast<uint8_t>(2)) != 2) {
    return false;
  }
  const uint8_t high = Wire.read();
  const uint8_t low = Wire.read();
  value = static_cast<int16_t>((high << 8) | low);
  return true;
}

uint16_t PowerSource::readMillivolts() {
  if (config_.voltagePin >= 0 && config_.dividerBottomOhms > 0) {
    const uint32_t atPin = analogReadMilliVolts(config_.voltagePin);
    return static_cast<uint16_t>(atPin * (config_.dividerTopOhms + config_.dividerBottomOhms) /
                                 config_.dividerBottomOhms);
  }
  int16_t bus = 0;
  if (inaAddress_ != 0 && readRegister(kInaBusVoltage, bus)) {
    return static_cast<uint16_t>((static_cast<uint16_t>(bus) >> 3) * 4);
  }
  return 0;
}

int32_t PowerSource::readMilliamps() {
  int16_t shunt = 0;
  if (inaAddress_ == 0 || config_.ina219ShuntMilliohms == 0 || !readRegister(kInaShuntVoltage, shunt)) {
    return -1;
  }
  // 10 µV a step over the shunt's mΩ: mA.
  const int32_t milliamps = static_cast<int32_t>(shunt) * 10 / config_.ina219ShuntMilliohms;
  return milliamps < 0 ? -milliamps : milliamps;
}

}  // namespace anydeck
