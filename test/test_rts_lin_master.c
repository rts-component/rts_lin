#include "rts_lin.h"
#include "unity.h"

#include <string.h>

static uint32_t fake_tick_ms;
static uint8_t break_count;
static uint8_t callback_count;
static uint8_t received_data[8];
static uint8_t received_len;

uint32_t rts_lin_port_get_tick_ms(void)
{
    return fake_tick_ms;
}

void rts_lin_port_send_break(void)
{
    break_count++;
}

static void master_publish(uint8_t *data, uint8_t len)
{
    for(uint8_t i = 0; i < len; i++)
    {
        data[i] = (uint8_t)(0x12 + i * 0x22);
    }
    callback_count++;
}

static void subscriber(uint8_t *data, uint8_t len)
{
    memcpy(received_data, data, len);
    received_len = len;
    callback_count++;
}

static const rts_lin_frame_t master_frames[] = {
    {.role = RTS_LIN_ROLE_SUBSCRIBE, .id = 0x03, .len = 2, .callback = subscriber},
    {.role = RTS_LIN_ROLE_PUBLISH, .id = 0x04, .len = 2, .callback = master_publish},
};

void setUp(void)
{
    fake_tick_ms = 0;
    callback_count = 0;
    break_count = 0;
    received_len = 0;
    memset(received_data, 0, sizeof(received_data));
    rts_lin_init(NULL, 0);
}

void tearDown(void)
{
}

static void advance_schedule(void)
{
    fake_tick_ms += CONFIG_RTS_LIN_MASTER_SCHEDULE_INTERVAL_MS;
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
        {.role = RTS_LIN_ROLE_PUBLISH, .id = 0x04, .len = 2, .callback = NULL},
    };

    TEST_ASSERT_FALSE(rts_lin_init(invalid_publish, 1));
    advance_schedule();
    rts_lin_task();

    TEST_ASSERT_EQUAL_UINT8(0, break_count);
}

static void test_valid_frame_table_is_accepted(void)
{
    TEST_ASSERT_TRUE(rts_lin_init(master_frames, 2));
}

static void test_master_schedules_publish_frame_with_enhanced_checksum(void)
{
    uint8_t byte;
    const uint8_t expected[] = {0x55, 0xC4, 0x12, 0x34, 0xF4};

    rts_lin_init(master_frames + 1, 1);
    advance_schedule();
    rts_lin_task();

    TEST_ASSERT_EQUAL_UINT8(1, callback_count);
    TEST_ASSERT_EQUAL_UINT8(1, break_count);
    for(uint8_t i = 0; i < sizeof(expected); i++)
    {
        TEST_ASSERT_EQUAL_UINT8(1, rts_lin_tx_pop_byte(&byte));
        TEST_ASSERT_EQUAL_HEX8(expected[i], byte);
    }
    TEST_ASSERT_EQUAL_UINT8(0, rts_lin_tx_pop_byte(&byte));
}

static void test_master_waits_for_pending_transmission(void)
{
    uint8_t byte;

    rts_lin_init(master_frames + 1, 1);
    advance_schedule();
    rts_lin_task();
    advance_schedule();
    rts_lin_task();
    TEST_ASSERT_EQUAL_UINT8(1, break_count);

    while(rts_lin_tx_pop_byte(&byte))
    {
    }
    advance_schedule();
    rts_lin_task();
    TEST_ASSERT_EQUAL_UINT8(2, break_count);
}

static void test_subscriber_receives_data_with_valid_checksum(void)
{
    const uint8_t response[] = {0x55, 0x03, 0x11, 0x22, 0xC9};

    rts_lin_init(master_frames, 2);
    for(uint8_t i = 0; i < sizeof(response); i++)
    {
        rts_lin_rx_byte(response[i]);
    }
    rts_lin_task();

    TEST_ASSERT_EQUAL_UINT8(1, callback_count);
    TEST_ASSERT_EQUAL_UINT8(2, received_len);
    TEST_ASSERT_EQUAL_HEX8(0x11, received_data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x22, received_data[1]);
}

static void test_subscriber_ignores_invalid_checksum(void)
{
    const uint8_t response[] = {0x55, 0x03, 0x11, 0x22, 0x00};

    rts_lin_init(master_frames, 2);
    for(uint8_t i = 0; i < sizeof(response); i++)
    {
        rts_lin_rx_byte(response[i]);
    }
    rts_lin_task();

    TEST_ASSERT_EQUAL_UINT8(0, callback_count);
}

static void test_rx_break_discards_partial_frame(void)
{
    const uint8_t response[] = {0x55, 0x03, 0x11, 0x22, 0xC9};

    rts_lin_init(master_frames, 2);
    rts_lin_rx_byte(0x55);
    rts_lin_rx_byte(0x03);
    rts_lin_rx_break();

    for(uint8_t i = 0; i < sizeof(response); i++)
    {
        rts_lin_rx_byte(response[i]);
    }
    rts_lin_task();

    TEST_ASSERT_EQUAL_UINT8(1, callback_count);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_get_tx_byte_returns_error_when_empty);
    RUN_TEST(test_get_tx_byte_rejects_null_output);
    RUN_TEST(test_invalid_frame_table_is_rejected);
    RUN_TEST(test_valid_frame_table_is_accepted);
    RUN_TEST(test_master_schedules_publish_frame_with_enhanced_checksum);
    RUN_TEST(test_master_waits_for_pending_transmission);
    RUN_TEST(test_subscriber_receives_data_with_valid_checksum);
    RUN_TEST(test_subscriber_ignores_invalid_checksum);
    RUN_TEST(test_rx_break_discards_partial_frame);
    return UNITY_END();
}
