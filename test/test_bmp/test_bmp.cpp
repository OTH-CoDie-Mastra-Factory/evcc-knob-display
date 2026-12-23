#include <unity.h>

#include "bmp.h"

void setUp() {}
void tearDown() {}

static uint32_t get32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static void test_rows_are_padded_to_four_bytes() {
  TEST_ASSERT_EQUAL(1440, bmpRowSize(480));
  TEST_ASSERT_EQUAL(1080, bmpRowSize(360));
  TEST_ASSERT_EQUAL(12, bmpRowSize(3));  // 9 bytes -> 12
}

static void test_header_describes_a_top_down_24_bit_image() {
  uint8_t h[BMP_HEADER_SIZE];
  bmpHeader(360, 360, h);
  TEST_ASSERT_EQUAL('B', h[0]);
  TEST_ASSERT_EQUAL('M', h[1]);
  TEST_ASSERT_EQUAL_UINT32(54 + 1080 * 360, get32(h + 2));
  TEST_ASSERT_EQUAL_UINT32(54, get32(h + 10));
  TEST_ASSERT_EQUAL_UINT32(360, get32(h + 18));
  TEST_ASSERT_EQUAL_INT32(-360, (int32_t)get32(h + 22));
  TEST_ASSERT_EQUAL(24, h[28]);
}

static void test_top_layer_blends_over_the_screen_by_its_alpha() {
  // pixels: B G R A
  const uint8_t screen[] = {0, 200, 0, 255, 10, 20, 30, 255, 0, 0, 0, 255};
  const uint8_t top[] = {255, 255, 255, 0, 255, 255, 255, 255, 0, 0, 0, 128};
  uint8_t out[12];
  bmpRow(screen, top, 3, out);
  TEST_ASSERT_EQUAL(0, out[0]);  // transparent top: the screen's green
  TEST_ASSERT_EQUAL(200, out[1]);
  TEST_ASSERT_EQUAL(255, out[3]);  // opaque top: white
  TEST_ASSERT_EQUAL(0, out[6]);    // half black over black stays black
  TEST_ASSERT_EQUAL(0, out[9]);    // padding
}

static void test_without_a_top_layer_the_screen_is_copied() {
  const uint8_t screen[] = {1, 2, 3, 255};
  uint8_t out[4];
  bmpRow(screen, nullptr, 1, out);
  TEST_ASSERT_EQUAL(1, out[0]);
  TEST_ASSERT_EQUAL(2, out[1]);
  TEST_ASSERT_EQUAL(3, out[2]);
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_rows_are_padded_to_four_bytes);
  RUN_TEST(test_header_describes_a_top_down_24_bit_image);
  RUN_TEST(test_top_layer_blends_over_the_screen_by_its_alpha);
  RUN_TEST(test_without_a_top_layer_the_screen_is_copied);
  return UNITY_END();
}
