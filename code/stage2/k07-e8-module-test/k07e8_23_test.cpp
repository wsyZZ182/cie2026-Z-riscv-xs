// K07E8NextTop functional test for competition items 2.3.1 / 2.3.2 / 2.3.3.
//
// DUT: K07E8NextTop (narrow E8, 16 lanes, signed x signed, fixed, no vl/mask ports)
// Reference: independent C++ signed-8-bit dot-product model, result modulo 2^32.
//
// Scope note: this module exposes no vl / mask / sew / vxsat port. Lane masking and
// vl trimming are performed upstream in VDotFu's active-lane muxes, so they are out
// of scope here and are NOT claimed as tested.

#include "VK07E8NextTop.h"
#include "verilated.h"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace {

struct Case {
  std::string group;    // "2.3.1" / "2.3.2" / "2.3.3"
  std::string name;
  std::array<int8_t, 16> a{};
  std::array<int8_t, 16> b{};
  uint32_t vdOld = 0;
};

void packInto(const std::array<int8_t, 16>& v, uint32_t out[4]) {
  out[0] = out[1] = out[2] = out[3] = 0;
  for (int i = 0; i < 16; ++i) {
    out[i / 4] |= uint32_t(uint8_t(v[i])) << (8 * (i % 4));
  }
}

uint32_t model(const Case& c) {
  uint64_t acc = uint32_t(c.vdOld);
  for (int i = 0; i < 16; ++i) {
    acc += uint64_t(int32_t(c.a[i]) * int32_t(c.b[i]));
  }
  return uint32_t(acc);
}

}  // namespace

int main(int argc, char** argv) {
  Verilated::commandArgs(argc, argv);
  const uint64_t seed = (argc > 1) ? std::stoull(argv[1]) : 1;
  std::mt19937_64 rng(seed);

  std::vector<Case> cases;

  // ---------------- 2.3.1 positive dot product (all operands >= 0) -------------
  {
    Case c; c.group = "2.3.1"; c.name = "P1 e8 1..16 x 1 (=136, same vector as XiangShan case 1)";
    for (int i = 0; i < 16; ++i) { c.a[i] = int8_t(i + 1); c.b[i] = 1; }
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.1"; c.name = "P2 e8 127 x 127 x16 (=258064)";
    for (int i = 0; i < 16; ++i) { c.a[i] = 127; c.b[i] = 127; }
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.1"; c.name = "P3 e8 (1..16) x (16..1) (=816)";
    for (int i = 0; i < 16; ++i) { c.a[i] = int8_t(i + 1); c.b[i] = int8_t(16 - i); }
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.1"; c.name = "P4 e8 all +1 x all +1 (=16)";
    for (int i = 0; i < 16; ++i) { c.a[i] = 1; c.b[i] = 1; }
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.1"; c.name = "P5 e8 random positive x random positive";
    for (int i = 0; i < 16; ++i) { c.a[i] = int8_t(rng() % 128); c.b[i] = int8_t(rng() % 128); }
    cases.push_back(c);
  }

  // ---------------- 2.3.2 negative / mixed-sign dot product --------------------
  {
    Case c; c.group = "2.3.2"; c.name = "N1 e8 (-1..-16) x 1 (=-136, same vector as XiangShan case 2)";
    for (int i = 0; i < 16; ++i) { c.a[i] = int8_t(-(i + 1)); c.b[i] = 1; }
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.2"; c.name = "N2 e8 (1..16) x (-1) (=-136)";
    for (int i = 0; i < 16; ++i) { c.a[i] = int8_t(i + 1); c.b[i] = -1; }
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.2"; c.name = "N3 e8 (-1..-16) x (-1) (=+136)";
    for (int i = 0; i < 16; ++i) { c.a[i] = int8_t(-(i + 1)); c.b[i] = -1; }
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.2"; c.name = "N4 e8 alternating sign x 1 (=-8)";
    for (int i = 0; i < 16; ++i) { c.a[i] = int8_t((i % 2) ? -(i + 1) : (i + 1)); c.b[i] = 1; }
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.2"; c.name = "N5 e8 all -1 x all -1 (=+16)";
    for (int i = 0; i < 16; ++i) { c.a[i] = -1; c.b[i] = -1; }
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.2"; c.name = "N6 e8 random mixed-sign x random mixed-sign";
    for (int i = 0; i < 16; ++i) {
      c.a[i] = int8_t(int32_t(rng() % 256) - 128);
      c.b[i] = int8_t(int32_t(rng() % 256) - 128);
    }
    cases.push_back(c);
  }

  // ---------------- 2.3.3 boundary values --------------------------------------
  {
    Case c; c.group = "2.3.3"; c.name = "B1 e8 127 x 1 x16 (=2032, XiangShan case 3)";
    for (int i = 0; i < 16; ++i) { c.a[i] = 127; c.b[i] = 1; }
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.3"; c.name = "B2 e8 -128 x 1 x16 (=-2048, XiangShan case 9)";
    for (int i = 0; i < 16; ++i) { c.a[i] = -128; c.b[i] = 1; }
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.3"; c.name = "B3 e8 -128 x -128 x16 (=+262144, max magnitude)";
    for (int i = 0; i < 16; ++i) { c.a[i] = -128; c.b[i] = -128; }
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.3"; c.name = "B4 e8 all zero x all zero, vdOld=0 (=0)";
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.3"; c.name = "B5 e8 zero dot, vdOld=0x7FFFFFFF (max int32 passthrough)";
    c.vdOld = 0x7FFFFFFFu;
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.3"; c.name = "B6 e8 dot=1, vdOld=0x7FFFFFFF (wrap to 0x80000000, XiangShan case 13)";
    c.a[0] = 1; c.b[0] = 1;
    c.vdOld = 0x7FFFFFFFu;
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.3"; c.name = "B7 e8 dot=1, vdOld=0xFFFFFFFF (wrap to 0)";
    c.a[0] = 1; c.b[0] = 1;
    c.vdOld = 0xFFFFFFFFu;
    cases.push_back(c);
  }
  {
    Case c; c.group = "2.3.3"; c.name = "B8 e8 127x127x16 + vdOld=0x7FFFFFFF (overflow wrap)";
    for (int i = 0; i < 16; ++i) { c.a[i] = 127; c.b[i] = 127; }
    c.vdOld = 0x7FFFFFFFu;
    cases.push_back(c);
  }

  VK07E8NextTop dut;
  dut.clock = 0;
  dut.reset = 1;
  dut.io_in_valid = 0;
  for (int i = 0; i < 4; ++i) {
    dut.io_in_bits_vs1[i] = 0;
    dut.io_in_bits_vs2[i] = 0;
  }
  dut.io_in_bits_vdOld = 0;

  auto tick = [&]() {
    dut.clock = 0; dut.eval();
    dut.clock = 1; dut.eval();
  };

  for (int i = 0; i < 4; ++i) tick();
  dut.reset = 0;
  for (int i = 0; i < 2; ++i) tick();

  int pass = 0, fail = 0;
  for (const auto& c : cases) {
    uint32_t w1[4], w2[4];
    packInto(c.a, w1);
    packInto(c.b, w2);
    dut.io_in_valid = 1;
    // Verilator exposes the 128-bit ports as VlWide<4>; assign limb by limb.
    dut.io_in_bits_vs1[0] = w1[0]; dut.io_in_bits_vs1[1] = w1[1];
    dut.io_in_bits_vs1[2] = w1[2]; dut.io_in_bits_vs1[3] = w1[3];
    dut.io_in_bits_vs2[0] = w2[0]; dut.io_in_bits_vs2[1] = w2[1];
    dut.io_in_bits_vs2[2] = w2[2]; dut.io_in_bits_vs2[3] = w2[3];
    dut.io_in_bits_vdOld = c.vdOld;

    uint32_t got = 0;
    bool valid = false;
    for (int k = 0; k < 8 && !valid; ++k) {
      tick();
      if (dut.io_out_valid) { got = uint32_t(dut.io_out_bits_result); valid = true; }
    }
    dut.io_in_valid = 0;
    for (int k = 0; k < 2; ++k) tick();

    const uint32_t exp = model(c);
    const bool ok = valid && (got == exp);
    if (ok) ++pass; else ++fail;
    std::printf("%-7s %-4s %-72s exp=0x%08X got=0x%08X valid=%d %s\n",
                c.group.c_str(), ok ? "PASS" : "FAIL", c.name.c_str(),
                exp, got, int(valid), ok ? "" : "  <-- MISMATCH");
  }

  std::printf("\nSUMMARY seed=%llu cases=%zu pass=%d fail=%d\n",
              (unsigned long long)seed, cases.size(), pass, fail);
  return fail == 0 ? 0 : 1;
}
