// Where the device's power comes from, and what of it the LEDs may draw.
//
// Without one the device takes USB, 500 mA. The LEDs get what the source
// gives less what the rest of the device takes: the board, the displays at
// their brightness of the moment, and whatever else is declared. Each is
// estimated unless declared (boardMilliamps, otherMilliamps here, a
// display's milliamps). When the LEDs would draw more than they get, every
// LED of the device is dimmed evenly, as little as needed, and anydeck is told
// (input report 0x12). anydeck may raise or lift the limit (packet 0x12) until
// the device starts again - it remembers nothing.
//
// The current is estimated from the colours shown (20 mA per colour at full),
// which is good to about 20 %. Measuring makes it safer:
//   - a voltage divider from the LEDs' supply to an ADC pin: the LEDs dim
//     while the voltage sinks below lowMillivolts, before the processor
//     browns out;
//   - an INA219 current sensor in the LEDs' supply line, on I2C: the LEDs dim
//     while they draw more than the limit. Its address (0x40 to 0x4F) is
//     found on its own.

#pragma once

#include <Arduino.h>

namespace anydeck {

namespace detail {
class LedHub;
}

enum class PowerKind : uint8_t {
  kUsb,      // a computer's USB port: 500 mA unless said otherwise
  kSupply,   // a power supply of its own
  kBattery,  // a battery
};

struct PowerConfig {
  PowerKind kind = PowerKind::kUsb;
  // What the source gives, mA. 0 takes USB's 500.
  uint16_t milliamps = 0;
  // What the board takes itself - processor, USB, voltage regulator - mA.
  // 0: what the chip is known for (boardMilliampsFor()). Displays and LEDs
  // are not part of it; they count on their own.
  uint16_t boardMilliamps = 0;
  // Anything else on the same supply that the library does not know of -
  // sensors, a buzzer, a fan - mA.
  uint16_t otherMilliamps = 0;

  // A voltage divider from the LEDs' supply to an ADC pin: top from the
  // supply to the pin, bottom from the pin to GND. -1: none.
  int8_t voltagePin = -1;
  uint32_t dividerTopOhms = 10000;
  uint32_t dividerBottomOhms = 10000;
  // Below this the LEDs dim; 4.5 V keeps a 5 V supply's LEDs true in colour
  // and the processor well above its brownout.
  uint16_t lowMillivolts = 4500;

  // An INA219 on these I2C pins, -1: none. Its shunt, 0.1 Ω on the usual
  // modules (R100).
  int8_t ina219Sda = -1;
  int8_t ina219Scl = -1;
  uint16_t ina219ShuntMilliohms = 100;
};

class PowerSource {
 public:
  explicit PowerSource(const PowerConfig& config) : config_(config) {}
  PowerSource() : PowerSource(PowerConfig{}) {}

  const PowerConfig& config() const { return config_; }

  // What the source gives, mA.
  uint16_t milliamps() const { return config_.milliamps > 0 ? config_.milliamps : 500; }
  // What the board takes: declared, or what its chip is known for.
  uint16_t boardMilliamps() const { return config_.boardMilliamps > 0 ? config_.boardMilliamps : chipMilliamps(); }
  // What the LEDs may draw of the source while the displays take
  // `displayMilliamps`, mA.
  uint16_t ledMilliamps(uint32_t displayMilliamps) const;

  // What a board with this chip takes, rough figures from the data sheets with
  // room to spare: an ESP32-S3 80 mA, an ESP32-S2 60 mA, any other 100 mA.
  static uint16_t chipMilliamps();

  // After begin(): what is measured. An INA219 that did not answer counts as
  // none.
  bool measuresVoltage() const { return config_.voltagePin >= 0 || inaAddress_ != 0; }
  bool measuresCurrent() const { return inaAddress_ != 0; }
  uint8_t ina219Address() const { return inaAddress_; }

 private:
  friend class detail::LedHub;

  void begin();
  // The LEDs' supply in mV, 0 when not measured.
  uint16_t readMillivolts();
  // The LEDs' current in mA, -1 when not measured.
  int32_t readMilliamps();

  bool readRegister(uint8_t reg, int16_t& value);

  PowerConfig config_;
  uint8_t inaAddress_ = 0;
};

}  // namespace anydeck
