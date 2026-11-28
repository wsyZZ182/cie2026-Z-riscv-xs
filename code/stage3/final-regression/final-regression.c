#include <am.h>
#include <klib.h>
#include <stdint.h>

static const int16_t a16[] = {1, -2, 3, -4, 16, -32, 64, -128};
static const int16_t b16[] = {2, 3, -4, 5, -2, 3, -4, 5};
static const int16_t c16[] = {-9, 8, -7, 6, -5, 4, -3, 2};
static const int8_t a8[] = {-8, -7, -6, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 7};
static const int8_t b8[] = {2, -3, 2, -3, 2, -3, 2, -3, 2, -3, 2, -3, 2, -3, 2, -3};
static const int32_t seed2[] = {17, 19, 23, 29};
static const int32_t seed4[] = {-41, 31, 37, 43};

#define INIT "vsetivli zero, 4, e32, m1, tu, mu\n" \
             "vle32.v v2, (%[seed2])\n" "vle32.v v4, (%[seed4])\n"
#define READ "vsetivli zero, 4, e32, m1, tu, mu\n" \
             "vse32.v v2, (%[r2])\n" "vse32.v v4, (%[r4])\n"
#define SEEDS [seed2] "r"(seed2), [seed4] "r"(seed4)
#define RESULTS [r2] "r"(r2), [r4] "r"(r4)
#define DOT2 ".word 0x1211b157\n" /* v2, v1, v3, unmasked */
#define DOT4 ".word 0x1251b257\n" /* v4, v5, v3, unmasked */
#define DOT2_MASKED ".word 0x1011b157\n" /* v2, v1, v3, v0.t */

static int32_t ref16(const int16_t *a, const int16_t *b, int32_t acc,
                     unsigned vl, unsigned mask) {
  for (unsigned i = 0; i < vl; ++i)
    if ((mask >> i) & 1u)
      acc += (int32_t)a[i] * b[i];
  return acc;
}

static void check(const char *name, const int32_t result[4], int32_t expected,
                  const int32_t seed[4]) {
  const int pass = result[0] == expected &&
                   result[1] == seed[1] && result[2] == seed[2] && result[3] == seed[3];
  printf("%s %s got=%d expected=%d upper=%x/%x/%x\n",
         pass ? "PASS" : "FAIL", name, result[0], expected,
         (unsigned)result[1], (unsigned)result[2], (unsigned)result[3]);
  if (!pass)
    _halt(1);
}

int main(void) {
  int32_t r2[4], r4[4];
  asm volatile("csrs mstatus, %0" :: "r"(0x600L));

  asm volatile(INIT
               "vsetivli zero, 8, e16, m1, tu, mu\n"
               "vle16.v v1, (%[a])\n" "vle16.v v3, (%[b])\n"
               "vle16.v v5, (%[c])\n"
               DOT2 DOT4 READ
               :: SEEDS, RESULTS, [a] "r"(a16), [b] "r"(b16), [c] "r"(c16)
               : "memory");
  check("E16->E16 vd=v2", r2, ref16(a16, b16, seed2[0], 8, 0xff), seed2);
  check("E16->E16 vd=v4", r4, ref16(c16, b16, seed4[0], 8, 0xff), seed4);

  int32_t expected8 = seed4[0];
  for (unsigned i = 0; i < 16; ++i)
    expected8 += (int32_t)a8[i] * b8[i];
  asm volatile(INIT
               "vsetivli zero, 16, e8, m1, tu, mu\n"
               "vle8.v v5, (%[a8])\n" "vle8.v v6, (%[b8])\n"
               "vsetivli zero, 8, e16, m1, tu, mu\n"
               "vle16.v v1, (%[a])\n" "vle16.v v3, (%[b])\n"
               DOT2
               "vsetivli zero, 16, e8, m1, tu, mu\n"
               ".word 0x12533257\n" /* v4, v5, v6 */
               READ
               :: SEEDS, RESULTS, [a] "r"(a16), [b] "r"(b16),
                  [a8] "r"(a8), [b8] "r"(b8)
               : "memory");
  check("E16->E8 vd=v2", r2, ref16(a16, b16, seed2[0], 8, 0xff), seed2);
  check("E16->E8 vd=v4", r4, expected8, seed4);

  const unsigned lengths[] = {4, 5, 8};
  const uint8_t cross_mask = 0x92; /* lanes 1, 4, 7 */
  for (unsigned i = 0; i < 3; ++i) {
    unsigned vl = lengths[i];
    asm volatile(INIT
                 "vsetivli zero, 8, e16, m1, tu, mu\n"
                 "vle16.v v1, (%[a])\n" "vle16.v v3, (%[b])\n"
                 "vlm.v v0, (%[mask])\n"
                 "vsetvli zero, %[vl], e16, m1, tu, mu\n"
                 DOT2 DOT2_MASKED READ
                 :: SEEDS, RESULTS, [a] "r"(a16), [b] "r"(b16),
                    [mask] "r"(&cross_mask), [vl] "r"(vl)
                 : "memory");
    printf("E16 vl=%u\n", vl);
    const int32_t both = ref16(a16, b16, seed2[0], vl, 0xff);
    check("unmasked + cross-half mask accumulator", r2,
          ref16(a16, b16, both, vl, cross_mask), seed2);
  }
  return 0;
}
