#include "gasview/protocol.h"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace esphome::gasview;

static void check(const uint8_t (&frame)[10], uint32_t grams) {
  Measurement value{};
  assert(decode_measurement(frame, sizeof(frame), value));
  assert(value.gross_grams == grams);
  assert(value.raw_status == 50);
  assert(value.battery_raw == 86);
}

int main() {
  // Captured responses from the iOS trace and independent macOS BLE tests.
  const uint8_t a[] = {0xAA,0x06,0x83,0xBD,0x34,0,0,0x32,0x56,0x02};
  const uint8_t b[] = {0xAA,0x06,0x83,0xA2,0x34,0,0,0x32,0x56,0xE7};
  const uint8_t c[] = {0xAA,0x06,0x83,0x18,0x35,0,0,0x32,0x56,0x5E};
  const uint8_t d[] = {0xAA,0x06,0x83,0x37,0x35,0,0,0x32,0x56,0x7D};
  const uint8_t e[] = {0xAA,0x06,0x83,0x20,0x35,0,0,0x32,0x56,0x66};
  const uint8_t f[] = {0xAA,0x06,0x83,0x0C,0x35,0,0,0x32,0x56,0x52};
  const uint8_t g[] = {0xAA,0x06,0x83,0x1C,0x35,0,0,0x32,0x56,0x62};
  const uint8_t h[] = {0xAA,0x06,0x83,0x26,0x35,0,0,0x32,0x56,0x6C};
  const uint8_t i[] = {0xAA,0x06,0x83,0x2D,0x35,0,0,0x32,0x56,0x73};
  const uint8_t j[] = {0xAA,0x06,0x83,0x3B,0x35,0,0,0x32,0x56,0x81};
  const uint8_t k[] = {0xAA,0x06,0x83,0x38,0x35,0,0,0x32,0x56,0x7E};
  check(a,13501); check(b,13474); check(c,13592); check(d,13623);
  check(e,13600); check(f,13580); check(g,13596); check(h,13606);
  check(i,13613); check(j,13627); check(k,13624);

  Measurement value{123, 4, 5};
  assert(!decode_measurement(nullptr, 10, value));
  assert(!decode_measurement(a, 0, value));
  assert(!decode_measurement(a, 9, value));
  const uint8_t long_frame[11] = {};
  assert(!decode_measurement(long_frame, sizeof(long_frame), value));
  const uint8_t request[] = {0xAA,0x00,0x03,0x03};
  assert(!decode_measurement(request,sizeof(request),value));
  assert(sum8(request+1, 2) == request[3]);
  const uint8_t status[] = {'A','T','+','P','W','R','M','0',13,10};
  assert(!decode_measurement(status,sizeof(status),value));
  uint8_t corrupt[] = {0xAA,0x06,0x83,0xBD,0x34,0,0,0x32,0x56,0x03};
  assert(!decode_measurement(corrupt,sizeof(corrupt),value));
  corrupt[0] = 0xAB; corrupt[9] = 0x02;
  assert(!decode_measurement(corrupt,sizeof(corrupt),value));
  corrupt[0] = 0xAA; corrupt[1] = 0x05;
  corrupt[9] = sum8(corrupt+1,8);
  assert(!decode_measurement(corrupt,sizeof(corrupt),value));
  corrupt[1] = 0x06; corrupt[2] = 0x82;
  corrupt[9] = sum8(corrupt+1,8);
  assert(!decode_measurement(corrupt,sizeof(corrupt),value));
  assert(value.gross_grams == 123 && value.raw_status == 4 && value.battery_raw == 5);

  // Synthetic edge case tests the provisional 32-bit implementation,
  // not a claim about the actual hardware's weight range.
  uint8_t high[] = {0xAA,0x06,0x83,0x12,0x34,0x56,0x78,0,0,0};
  high[9] = sum8(high+1,8);
  assert(decode_measurement(high,sizeof(high),value));
  assert(value.gross_grams == 0x78563412u);
  const float gas = gas_remaining(13.624f,9.3f);
  assert(std::fabs(gas-4.324f) < 0.001f);
  assert(std::fabs(fill_percent(gas,8.0f)-54.05f) < 0.01f);
  assert(gas_remaining(2,3) == 0);
  assert(fill_percent(12,8) == 100);
  assert(fill_percent(0,8) == 0);
  assert(fill_percent(1,0) == 0);
  std::cout << "All GasView protocol tests passed\n";
}
