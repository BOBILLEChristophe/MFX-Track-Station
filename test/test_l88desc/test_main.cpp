/*
  Unit tests of L88Desc, run on a PC:  pio test -e native
  Frames recorded on a real Link S88 60883 (UID 53388A8A, firmware 1.0).
*/

#include <unity.h>
#include <string.h>
#include "L88Desc.h"

using namespace L88Desc;

static const uint32_t UID = 0x53388A8AUL;
static const uint16_t L88_HASH = 0xCF32;

static int gAsks;
static uint8_t gLastIndex;

static void onAsk(uint32_t uid, uint8_t index, void *)
{
    TEST_ASSERT_EQUAL_HEX32(UID, uid);
    gAsks++;
    gLastIndex = index;
}

static void packet(Reader &r, uint8_t n, const uint8_t (&d)[8], uint32_t now = 0)
{
    r.onFrame((uint16_t)(0x0300 + n), 8, d, now);
}

static void end(Reader &r, uint8_t index, uint8_t count, uint32_t now = 0)
{
    const uint8_t d[6] = {0x53, 0x38, 0x8A, 0x8A, index, count};
    r.onFrame(L88_HASH, 6, d, now);
}

// Description 0 with 'settings' settings instead of 12 (shorter tests)
static void description0(Reader &r, uint8_t settings)
{
    const uint8_t p1[8] = {0x00, settings, 0, 0, 0, 0, 0x52, 0x8A};
    const uint8_t p2[8] = {'6', '0', '8', '8', '3', 0, 0, 0};
    const uint8_t p3[8] = {'L', 'i', 'n', 'k', ' ', 'S', '8', '8'};
    const uint8_t p4[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    packet(r, 1, p1);
    packet(r, 2, p2);
    packet(r, 3, p3);
    packet(r, 4, p4);
    end(r, 0, 4);
}

static const uint8_t D1[7][8] = {
    {0x01, 0x01, 0x02, 0x00, 0, 0, 0, 0},
    {0x41, 0x75, 0x73, 0x77, 0x65, 0x72, 0x74, 0x75}, // "Auswertu"
    {0x6E, 0x67, 0x20, 0x31, 0x20, 0x2D, 0x20, 0x31}, // "ng 1 - 1"
    {0x36, 0x00, 0x45, 0x69, 0x6E, 0x7A, 0x65, 0x6C}, // "6", "Einzel"
    {0x6E, 0x00, 0x54, 0x61, 0x73, 0x74, 0x61, 0x74}, // "n", "Tastat"
    {0x75, 0x72, 0x6D, 0x61, 0x74, 0x72, 0x69, 0x78}, // "urmatrix"
    {0, 0, 0, 0, 0, 0, 0, 0}};

static void description1(Reader &r)
{
    for (uint8_t n = 0; n < 7; n++)
        packet(r, n + 1, D1[n]);
    end(r, 1, 7);
}

// "Länge Bus 2 (RJ45-2)", 0..31, value 0: as index 2 here
static const uint8_t D2[5][8] = {
    {0x03, 0x02, 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00},
    {0x4C, 0xC3, 0xA4, 0x6E, 0x67, 0x65, 0x20, 0x42}, // "Länge B"
    {0x75, 0x73, 0x20, 0x32, 0x20, 0x28, 0x52, 0x4A}, // "us 2 (RJ"
    {0x34, 0x35, 0x2D, 0x32, 0x29, 0x00, 0x30, 0x00}, // "45-2)", "0"
    {0x33, 0x31, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}}; // "31"

static void description2(Reader &r, bool shifted = false)
{
    for (uint8_t n = 0; n < 5; n++)
    {
        if (shifted && n == 2)
        {
            // The byte seen on the bench: last byte of the packet first
            const uint8_t s[8] = {0x4A, 0x75, 0x73, 0x20, 0x32, 0x20, 0x28, 0x52};
            packet(r, 3, s);
        }
        else
            packet(r, n + 1, D2[n]);
    }
    end(r, 2, 5);
}

void setUp() { gAsks = 0; gLastIndex = 0xFF; }
void tearDown() {}

void test_reads_every_description_twice()
{
    Reader r(onAsk, nullptr);
    r.start(UID, 0);
    TEST_ASSERT_EQUAL_INT(1, gAsks);
    TEST_ASSERT_EQUAL_UINT8(0, gLastIndex);

    description0(r, 2);
    TEST_ASSERT_EQUAL_UINT8(0, gLastIndex); // the second copy
    TEST_ASSERT_EQUAL_UINT32(0, r.info().serial);
    description0(r, 2);
    TEST_ASSERT_EQUAL_UINT32(0x528A, r.info().serial);
    TEST_ASSERT_EQUAL_STRING("60883", r.info().article);
    TEST_ASSERT_EQUAL_STRING("Link S88", r.info().name);
    TEST_ASSERT_EQUAL_UINT8(3, r.descriptions());
    TEST_ASSERT_EQUAL_UINT8(1, gLastIndex);

    description1(r);
    description1(r);
    description2(r);
    TEST_ASSERT_FALSE(r.done());
    description2(r);
    TEST_ASSERT_TRUE(r.done());
    TEST_ASSERT_EQUAL_INT(6, gAsks);

    TEST_ASSERT_EQUAL_UINT8(2, r.channelCount());
    const Channel &mode = r.channel(0);
    TEST_ASSERT_EQUAL_UINT8(1, mode.number);
    TEST_ASSERT_EQUAL_UINT8(1, mode.type);
    TEST_ASSERT_EQUAL_UINT16(1, mode.high);
    TEST_ASSERT_EQUAL_STRING("Auswertung 1 - 16", mode.label);
    TEST_ASSERT_EQUAL_STRING("Einzeln", mode.choice[0]);
    TEST_ASSERT_EQUAL_STRING("Tastaturmatrix", mode.choice[1]);
    const Channel *bus2 = r.findChannel(3);
    TEST_ASSERT_NOT_NULL(bus2);
    TEST_ASSERT_EQUAL_UINT8(2, bus2->type);
    TEST_ASSERT_EQUAL_UINT16(0, bus2->low);
    TEST_ASSERT_EQUAL_UINT16(31, bus2->high);
    TEST_ASSERT_EQUAL_UINT16(0, bus2->value);
    TEST_ASSERT_EQUAL_STRING("L\xC3\xA4nge Bus 2 (RJ45-2)", bus2->label);
}

void test_shifted_byte_missing_packet_and_late_answer()
{
    Reader r(onAsk, nullptr);
    r.start(UID, 0);
    description0(r, 2);
    description0(r, 2);
    description1(r);
    description1(r); // asks description 2

    // A late copy of description 1: forgotten at its end frame
    description1(r);
    TEST_ASSERT_EQUAL_UINT8(2, gLastIndex);
    // Shifted byte, then a right copy: different, not kept yet
    description2(r, true);
    description2(r);
    TEST_ASSERT_FALSE(r.done());
    // A packet missing: asked again
    const int before = gAsks;
    packet(r, 1, D2[0]);
    packet(r, 2, D2[1]);
    packet(r, 4, D2[3]);
    packet(r, 5, D2[4]);
    end(r, 2, 5);
    TEST_ASSERT_EQUAL_INT(before + 1, gAsks);
    TEST_ASSERT_FALSE(r.done());
    // Packets out of order, same as the right copy: kept
    for (int n = 4; n >= 0; n--)
        packet(r, (uint8_t)(n + 1), D2[n]);
    end(r, 2, 5);
    TEST_ASSERT_TRUE(r.done());
    TEST_ASSERT_EQUAL_STRING("L\xC3\xA4nge Bus 2 (RJ45-2)", r.findChannel(3)->label);
}

void test_timeouts_then_failure()
{
    Reader r(onAsk, nullptr);
    r.start(UID, 1000);
    r.poll(1000 + Reader::ANSWER_MS - 1);
    TEST_ASSERT_EQUAL_INT(1, gAsks);
    r.poll(1000 + Reader::ANSWER_MS);
    TEST_ASSERT_EQUAL_INT(2, gAsks);
    r.poll(1000 + 2 * Reader::ANSWER_MS);
    TEST_ASSERT_EQUAL_INT(3, gAsks);
    r.poll(1000 + 3 * Reader::ANSWER_MS);
    TEST_ASSERT_TRUE(r.failed());
    TEST_ASSERT_EQUAL_INT(3, gAsks);
}

void test_end_frame_of_another_device_is_ignored()
{
    Reader r(onAsk, nullptr);
    r.start(UID, 0);
    const uint8_t other[6] = {0x47, 0xDF, 0x8F, 0x98, 0x00, 0x04};
    r.onFrame(0x4347, 6, other, 0);
    TEST_ASSERT_EQUAL_INT(1, gAsks);
    TEST_ASSERT_TRUE(r.reading());
}

void test_slider_with_unit()
{
    // Description 8 of the L88: "Bitzeit S88", 100..1000, value 167, "µs"
    const uint8_t d[] = {0x08, 0x02, 0x00, 0x64, 0x03, 0xE8, 0x00, 0xA7,
                         'B', 'i', 't', 'z', 'e', 'i', 't', ' ',
                         'S', '8', '8', 0, '1', '0', '0', 0,
                         '1', '0', '0', '0', 0, 0xC2, 0xB5, 's',
                         0, 0, 0, 0, 0, 0, 0, 0};
    Channel c;
    TEST_ASSERT_TRUE(decodeChannel(d, sizeof(d), c));
    TEST_ASSERT_EQUAL_UINT8(8, c.number);
    TEST_ASSERT_EQUAL_UINT16(100, c.low);
    TEST_ASSERT_EQUAL_UINT16(1000, c.high);
    TEST_ASSERT_EQUAL_UINT16(167, c.value);
    TEST_ASSERT_EQUAL_STRING("Bitzeit S88", c.label);
    TEST_ASSERT_EQUAL_STRING("\xC2\xB5s", c.unit);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_reads_every_description_twice);
    RUN_TEST(test_shifted_byte_missing_packet_and_late_answer);
    RUN_TEST(test_timeouts_then_failure);
    RUN_TEST(test_end_frame_of_another_device_is_ignored);
    RUN_TEST(test_slider_with_unit);
    return UNITY_END();
}
