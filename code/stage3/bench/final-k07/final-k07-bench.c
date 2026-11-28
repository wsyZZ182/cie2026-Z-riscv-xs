#include <am.h>
#include <klib.h>
#include <stdint.h>

static const int8_t a8[] = {-8, -7, -6, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 7};
static const int8_t b8[] = {2, -3, 2, -3, 2, -3, 2, -3, 2, -3, 2, -3, 2, -3, 2, -3};
static const int16_t a16[] = {1, -2, 3, -4, 16, -32, 64, -128};
static const int16_t b16[] = {2, 3, -4, 5, -2, 3, -4, 5};
static const int32_t seeds[] = {17, -41, 59, -83};

#define VTYPE8 "vsetivli zero, 16, e8, m1, tu, mu\n"
#define VTYPE16 "vsetivli zero, 8, e16, m1, tu, mu\n"
#define VTYPE32 "vsetivli zero, 4, e32, m1, tu, mu\n"
#define PROD8 "vsetivli zero, 16, e16, m2, tu, mu\n"
#define PROD16 "vsetivli zero, 8, e32, m2, tu, mu\n"
#define VDOT2 ".word 0x1211b157\n"
#define VDOT4 ".word 0x1211b257\n"
#define VDOT5 ".word 0x1211b2d7\n"
#define VDOT6 ".word 0x1211b357\n"
#define MUL8 "vwmul.vv v8, v1, v3\n"
#define MUL4 MUL8 "vwmul.vv v10, v1, v3\n" "vwmul.vv v12, v1, v3\n" "vwmul.vv v14, v1, v3\n"
#define REDUCE(op, dst, src) op ".vs " dst ", " src ", " dst "\n"
#define RVV_LAT(input, product, op) MUL8 product REDUCE(op, "v2", "v8") input
#define RVV_THR(input, product, op) MUL4 product \
  REDUCE(op, "v2", "v8") REDUCE(op, "v4", "v10") \
  REDUCE(op, "v5", "v12") REDUCE(op, "v6", "v14") input

// One loop iteration updates four destinations or advances one destination four times.
// Input loads and seed initialization precede the timed window in all eight kernels.
#define KERNEL(name, width, input, work) \
static uint64_t name(unsigned blocks, int32_t result[4]) { \
  uint64_t start, end; \
  asm volatile(VTYPE32 \
    "vmv.s.x v2, %[s0]\n" "vmv.s.x v4, %[s1]\n" \
    "vmv.s.x v5, %[s2]\n" "vmv.s.x v6, %[s3]\n" input \
    "vle" #width ".v v1, (%[a])\n" "vle" #width ".v v3, (%[b])\n" \
    "rdcycle %[start]\n" \
    "1:\n" work "addi %[blocks], %[blocks], -1\n" "bnez %[blocks], 1b\n" \
    VTYPE32 \
    "vmv.x.s %[r0], v2\n" "vmv.x.s %[r1], v4\n" \
    "vmv.x.s %[r2], v5\n" "vmv.x.s %[r3], v6\n" "rdcycle %[end]\n" \
    : [start] "=&r"(start), [end] "=&r"(end), [blocks] "+&r"(blocks), \
      [r0] "=&r"(result[0]), [r1] "=&r"(result[1]), [r2] "=&r"(result[2]), [r3] "=&r"(result[3]) \
    : [a] "r"(a##width), [b] "r"(b##width), [s0] "r"(seeds[0]), [s1] "r"(seeds[1]), \
      [s2] "r"(seeds[2]), [s3] "r"(seeds[3]) : "memory"); \
  return end - start; \
}

#define REPEAT4(op) op op op op
KERNEL(e8_k07_lat, 8, VTYPE8, REPEAT4(VDOT2))
KERNEL(e8_rvv_lat, 8, VTYPE8, REPEAT4(RVV_LAT(VTYPE8, PROD8, "vwredsum")))
KERNEL(e8_k07_thr, 8, VTYPE8, VDOT2 VDOT4 VDOT5 VDOT6)
KERNEL(e8_rvv_thr, 8, VTYPE8, RVV_THR(VTYPE8, PROD8, "vwredsum"))
KERNEL(e16_k07_lat, 16, VTYPE16, REPEAT4(VDOT2))
KERNEL(e16_rvv_lat, 16, VTYPE16, REPEAT4(RVV_LAT(VTYPE16, PROD16, "vredsum")))
KERNEL(e16_k07_thr, 16, VTYPE16, VDOT2 VDOT4 VDOT5 VDOT6)
KERNEL(e16_rvv_thr, 16, VTYPE16, RVV_THR(VTYPE16, PROD16, "vredsum"))

struct benchmark {
  const char *name;
  uint64_t (*run)(unsigned, int32_t *);
  unsigned sew;
  int independent;
};

static const struct benchmark cases[] = {
  {"E8,K07,lat", e8_k07_lat, 8, 0}, {"E8,RVV,lat", e8_rvv_lat, 8, 0},
  {"E8,K07,thr", e8_k07_thr, 8, 1}, {"E8,RVV,thr", e8_rvv_thr, 8, 1},
  {"E16,K07,lat", e16_k07_lat, 16, 0}, {"E16,RVV,lat", e16_rvv_lat, 16, 0},
  {"E16,K07,thr", e16_k07_thr, 16, 1}, {"E16,RVV,thr", e16_rvv_thr, 16, 1},
};

static int32_t dot(unsigned sew) {
  int32_t result = 0;
  for (unsigned lane = 0; lane < 128 / sew; ++lane)
    result += sew == 8 ? (int32_t)a8[lane] * b8[lane] : (int32_t)a16[lane] * b16[lane];
  return result;
}

int main(const char *args) {
  asm volatile("csrs mstatus, %0" :: "r"(0x600L));
  printf("sew,path,test,updates,trial,cycles,vd2,vd4,vd5,vd6\n");
  for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
    const struct benchmark *bench = &cases[i];
    if (args && args[0] == '8' && bench->sew != 8)
      continue;
    for (unsigned blocks = 16; blocks <= 64; blocks *= 4) {
      for (unsigned trial = 0; trial < 3; ++trial) {
        int32_t result[4];
        uint64_t cycles = bench->run(blocks, result);
        for (unsigned dest = 0; dest < 4; ++dest) {
          unsigned updates = bench->independent ? blocks : (dest == 0 ? blocks * 4 : 0);
          int32_t expected = seeds[dest] + (int32_t)updates * dot(bench->sew);
          if (result[dest] != expected) {
            printf("FAIL %s dest=%u got=%d expected=%d\n", bench->name, dest, result[dest], expected);
            _halt(1);
          }
        }
        printf("%s,%u,%u,%lu,%d,%d,%d,%d\n", bench->name, blocks * 4, trial,
               (unsigned long)cycles, result[0], result[1], result[2], result[3]);
      }
    }
  }
  return 0;
}
