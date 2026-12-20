#include "rts_lin.h"
#include "unity.h"

#include <string.h>

static uint32_t fake_tick_ms;
static uint8_t break_count;
static uint8_t callback_count;
static bool tx_empty_enabled;

uint32_t rts_lin_port_get_tick_ms(void)
{
    return fake_tick_ms;
}

void rts_lin_port_send_break(void)
{
    break_count++;
}

void rts_lin_port_tx_empty_interrupt_enable(bool en)
{
    tx_empty_enabled = en;
}

static void slave_publish(uint8_t *data, uint8_t len)
{
    for(uint8_t i = 0; i < len; i++)
    {
        data[i] = (uint8_t)(0x80 + i);
    }
    callback_count++;
}

static void subscriber(uint8_t *data, uint8_t len)
{
    (void)data;
    (void)len;
}

static const rts_lin_frame_t slave_frames[] = {
    {.role = RTS_LIN_ROLE_PUBLISH, .id = 0x03, .len = 2, .callback = slave_publish},
    {.role = RTS_LIN_ROLE_SUBSCRIBE, .id = 0x04, .len = 2, .callback = subscriber},
};

void setUp(void)
{
    fake_tick_ms = 0;
    callback_count = 0;
    break_count = 0;
    tx_empty_enabled = false;
    rts_lin_init(NULL, 0);
}

void tearDown(void)
{
}

static void test_get_tx_byte_returns_error_when_empty(void)
{
    uint8_t byte = 0;

    TEST_ASSERT_EQUAL_UINT8(0, rts_lin_tx_pop_byte(&byte));
}

static void test_get_tx_byte_rejects_null_output(void)
{
    TEST_ASSERT_EQUAL_UINT8(0, rts_lin_tx_pop_byte(NULL));
}

static void test_invalid_frame_table_is_rejected(void)
{
    static const rts_lin_frame_t invalid_publish[] = {
        {.role = RTS_LIN_ROLE_PUBLISH, .id = 0x03, .len = 253, .callback = slave_publish},
    };

    TEST_ASSERT_FALSE(rts_lin_init(invalid_publish, 1));
    rts_lin_rx_byte(0x55);
    rts_lin_rx_byte(0x03);
    rts_lin_task();

    TEST_ASSERT_EQUAL_UINT8(0, callback_count);
}

static void test_valid_frame_table_is_accepted(void)
{
    TEST_ASSERT_TRUE(rts_lin_init(slave_frames, 2));
}

static void test_slave_publishes_response_after_matching_header(void)
{
    const uint8_t header[] = {0x55, 0x03};
    const uint8_t expected[] = {0x80, 0x81, 0xFA};
    uint8_t byte;

    rts_lin_init(slave_frames, 2);
    for(uint8_t i = 0; i < sizeof(header); i++)
    {
        rts_lin_rx_byte(header[i]);
    }
    rts_lin_task();

    TEST_ASSERT_EQUAL_UINT8(1, callback_count);
    TEST_ASSERT_EQUAL_UINT8(0, break_count);
    TEST_ASSERT_TRUE(tx_empty_enabled);
    for(uint8_t i = 0; i < sizeof(expected); i++)
    {
        TEST_ASSERT_EQUAL_UINT8(1, rts_lin_tx_pop_byte(&byte));
        TEST_ASSERT_EQUAL_HEX8(expected[i], byte);
    }
    TEST_ASSERT_EQUAL_UINT8(0, rts_lin_tx_pop_byte(&byte));
}

static void test_slave_ignores_invalid_pid(void)
{
    const uint8_t frame[] = {0x55, 0x43};

    rts_lin_init(slave_frames, 2);
    for(uint8_t i = 0; i < sizeof(frame); i++)
    {
        rts_lin_rx_byte(frame[i]);
    }
    rts_lin_task();

    TEST_ASSERT_EQUAL_UINT8(0, callback_count);
    TEST_ASSERT_EQUAL_UINT8(0, break_count);
}

static void test_rx_break_discards_partial_header(void)
{
    rts_lin_init(slave_frames, 2);
    rts_lin_rx_byte(0x55);
    rts_lin_rx_break();

    rts_lin_rx_byte(0x55);
    rts_lin_rx_byte(0x03);
    rts_lin_task();

    TEST_ASSERT_EQUAL_UINT8(1, callback_count);
    TEST_ASSERT_EQUAL_UINT8(0, break_count);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_get_tx_byte_returns_error_when_empty);
    RUN_TEST(test_get_tx_byte_rejects_null_output);
    RUN_TEST(test_invalid_frame_table_is_rejected);
    RUN_TEST(test_valid_frame_table_is_accepted);
    RUN_TEST(test_slave_publishes_response_after_matching_header);
    RUN_TEST(test_slave_ignores_invalid_pid);
    RUN_TEST(test_rx_break_discards_partial_header);
    return UNITY_END();
}
