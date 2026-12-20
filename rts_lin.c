/*
 * Copyright (c) 2026, rts-component
 *
 * SPDX-License-Identifier: MIT
 */

#include "rts_lin.h"
#if (CONFIG_RTS_LIN_ENABLE)
#include <stddef.h>


#if(CONFIG_RTS_LIN_DEBUG_ENABLE)
#include <stdio.h>
#define TAG               "[rts_lin] "
#define local_printf(...) printf(__VA_ARGS__)
#else
#define local_printf(...) ((void)0)
#endif

#define RTS_LIN_BREAK          0x00
#define RTS_LIN_SYNC           0x55
#define RTS_LIN_PID_MASK       0x3F

#ifndef CONFIG_RTS_LIN_MAX_PAYLOAD_LEN
#define CONFIG_RTS_LIN_MAX_PAYLOAD_LEN 8
#endif
_Static_assert(CONFIG_RTS_LIN_MAX_PAYLOAD_LEN <= 252,
               "RTS_LIN_MAX_PAYLOAD_LEN must be less than or equal to 252");
#define RTS_LIN_PACKET_LEN_MAX (CONFIG_RTS_LIN_MAX_PAYLOAD_LEN + 3)

#ifndef CONFIG_RTS_LIN_BAUDRATE
#define CONFIG_RTS_LIN_BAUDRATE 19200
#endif
#define RTS_LIN_FRAME_TIME_MAX_MS \
    (((RTS_LIN_PACKET_LEN_MAX + 1) * 10000 + CONFIG_RTS_LIN_BAUDRATE - 1) / CONFIG_RTS_LIN_BAUDRATE) // in ms, +1 for break

#ifndef CONFIG_RTS_LIN_MASTER_SCHEDULE_INTERVAL_MS
#define CONFIG_RTS_LIN_MASTER_SCHEDULE_INTERVAL_MS 25
#endif
_Static_assert(CONFIG_RTS_LIN_MASTER_SCHEDULE_INTERVAL_MS > RTS_LIN_FRAME_TIME_MAX_MS,
               "LIN scheduling time must be greater than or equal to the maximum frame time");

typedef struct
{
    volatile uint8_t read_index;
    volatile uint8_t write_index;
    uint8_t buffer[RTS_LIN_PACKET_LEN_MAX];
} rts_lin_buffer_t;

typedef struct
{
    #if (CONFIG_RTS_LIN_NODE_MASTER)
    uint32_t last_schedule_time;
    uint8_t current_frame_index;
    #endif

    const rts_lin_frame_t *frames;
    uint8_t num_frames;
    rts_lin_buffer_t tx_buffer;
    rts_lin_buffer_t rx_buffer;
} rts_lin_t;

static rts_lin_t lin;

static uint8_t id_to_pid(uint8_t id)
{
    id &= RTS_LIN_PID_MASK;

    uint8_t p0 = (uint8_t)((id ^ (id >> 1) ^ (id >> 2) ^ (id >> 4)) & 1u);
    uint8_t p1 = (uint8_t)(1u ^ ((id >> 1 ^ id >> 3 ^ id >> 4 ^ id >> 5) & 1u));

    return (uint8_t)(id | (p0 << 6) | (p1 << 7));
}

static bool pid_is_valid(uint8_t pid)
{
    return id_to_pid(pid) == pid;
}

static const rts_lin_frame_t *get_frame(uint8_t pid)
{
    for(uint8_t i = 0; i < lin.num_frames; i++)
    {
        if(lin.frames[i].id == (pid & RTS_LIN_PID_MASK))
        {
            return &lin.frames[i];
        }
    }
    return NULL;
}

static uint8_t enhanced_checksum(uint8_t pid, const uint8_t *data, uint8_t len)
{
    uint16_t sum = pid;

    for(uint8_t i = 0; i < len; i++)
    {
        sum += data[i];
        sum = (sum & 0xFFu) + (sum >> 8);
    }

    return (uint8_t)~sum;
}

bool rts_lin_init(const rts_lin_frame_t *frames, uint8_t num_frames)
{
    lin.frames                = NULL;
    lin.num_frames            = 0;
    lin.tx_buffer.read_index  = 0;
    lin.tx_buffer.write_index = 0;
    lin.rx_buffer.read_index  = 0;
    lin.rx_buffer.write_index = 0;
    #if(CONFIG_RTS_LIN_NODE_MASTER)
    lin.last_schedule_time = 0;
    lin.current_frame_index = 0;
    #endif

    if(frames == NULL || num_frames == 0)
    {
        local_printf("Error: Invalid frames or num_frames\n");
        return false;
    }

    for(uint8_t i = 0; i < num_frames; i++)
    {
        const rts_lin_frame_t *frame = &frames[i];

        if(frame->role > RTS_LIN_ROLE_SUBSCRIBE)
        {
            local_printf("Error: Invalid frame role at index %u\n", (unsigned)i);
            return false;
        }
        if(frame->id > RTS_LIN_PID_MASK)
        {
            local_printf("Error: Invalid frame ID 0x%02X\n", frame->id);
            return false;
        }
        if((frame->len == 0) || (frame->len > CONFIG_RTS_LIN_MAX_PAYLOAD_LEN))
        {
            local_printf("Error: Invalid frame length %u\n", (unsigned)frame->len);
            return false;
        }
        if((frame->role == RTS_LIN_ROLE_PUBLISH) && (frame->callback == NULL))
        {
            local_printf("Error: Publish frame 0x%02X has no callback\n", frame->id);
            return false;
        }
        for(uint8_t j = 0; j < i; j++)
        {
            if(frames[j].id == frame->id)
            {
                local_printf("Error: Duplicate frame ID 0x%02X\n", frame->id);
                return false;
            }
        }
    }

    lin.frames     = frames;
    lin.num_frames = num_frames;

    #if(CONFIG_RTS_LIN_NODE_MASTER)
    lin.last_schedule_time = rts_lin_port_get_tick_ms();
    lin.current_frame_index = 0;
    #endif
    return true;
}

void rts_lin_rx_break(void)
{
    local_printf("Break received\n");
    lin.rx_buffer.read_index  = 0;
    lin.rx_buffer.write_index = 0;
}

#if (CONFIG_RTS_LIN_NODE_SLAVE)
static void rts_lin_slave_response(const rts_lin_frame_t *frame)
{
    rts_lin_buffer_t *tx_buffer = &lin.tx_buffer;
    uint8_t pid                 = id_to_pid(frame->id);

    if(frame->role == RTS_LIN_ROLE_PUBLISH)
    {
        frame->callback(tx_buffer->buffer, frame->len);
        tx_buffer->buffer[frame->len] = enhanced_checksum(pid, tx_buffer->buffer, frame->len);
        tx_buffer->write_index        = frame->len + 1;
        tx_buffer->read_index         = 0;
        local_printf("slave respnse PID:0x%02X\n", pid);
        rts_lin_port_tx_empty_interrupt_enable(true);
    }
}
#else
static void rts_lin_master_send(const rts_lin_frame_t *frame)
{
    rts_lin_buffer_t *tx_buffer = &lin.tx_buffer;
    uint8_t pid                 = id_to_pid(frame->id);

    tx_buffer->buffer[0] = RTS_LIN_SYNC; // Sync
    tx_buffer->buffer[1] = pid;          // PID

    if(frame->role == RTS_LIN_ROLE_PUBLISH)
    {
        frame->callback(tx_buffer->buffer + 2, frame->len);
        tx_buffer->buffer[frame->len + 2] = enhanced_checksum(pid, tx_buffer->buffer + 2, frame->len);

        tx_buffer->write_index = frame->len + 3; // Sync + PID + Data + Checksum
        tx_buffer->read_index  = 0;
        local_printf("Master sending frame with PID: 0x%02X, Data: ", tx_buffer->buffer[1]);
    }
    else
    {
        tx_buffer->write_index = 2; // Sync + PID
        tx_buffer->read_index  = 0;
        local_printf("\nMaster requesting frame with PID: 0x%02X\n", tx_buffer->buffer[1]);
    }
    rts_lin_port_send_break();

}
#endif

uint8_t rts_lin_tx_pop_byte(uint8_t *data)
{
    if(data == NULL)
    {
        return 0;
    }
    if(lin.tx_buffer.read_index < lin.tx_buffer.write_index)
    {
        *data = lin.tx_buffer.buffer[lin.tx_buffer.read_index++];
        return 1;
    }
    return 0;
}

void rts_lin_rx_byte(uint8_t byte)
{
    if(lin.rx_buffer.write_index < (RTS_LIN_PACKET_LEN_MAX))
    {
        if((lin.rx_buffer.write_index == 0) && (byte != RTS_LIN_SYNC))
        {
            return; // Ignore bytes until Sync is received
        }
        lin.rx_buffer.buffer[lin.rx_buffer.write_index++] = byte;
        local_printf("%02X ", byte);
    }
    else
    {
        // Handle buffer overflow
        local_printf("Receive buffer overflow. Byte 0x%02X discarded.\n", byte);
    }
}

void rts_lin_task(void)
{
    rts_lin_buffer_t *rx_buffer = &lin.rx_buffer;
    while(rx_buffer->read_index < rx_buffer->write_index)
    {
        uint8_t byte     = rx_buffer->buffer[rx_buffer->read_index++];
        uint8_t byte_num = rx_buffer->read_index;
        if((byte_num == 1) && (byte != RTS_LIN_SYNC))
        {
            local_printf("Error: Expected Sync byte, got 0x%02X\n", byte);
            rx_buffer->read_index  = 0;
            rx_buffer->write_index = 0;
            return;
        }
        else if(byte_num == 2)
        {
            if(pid_is_valid(byte))
            {
                #if (CONFIG_RTS_LIN_NODE_SLAVE)
                uint8_t pid                  = byte;
                const rts_lin_frame_t *frame = get_frame(pid);
                if(frame && (frame->role == RTS_LIN_ROLE_PUBLISH))
                {
                    rts_lin_slave_response(frame);
                }
                #endif
            }
            else
            {
                local_printf("Error: Invalid PID 0x%02X\n", byte);
                rx_buffer->read_index  = 0;
                rx_buffer->write_index = 0;
                return;
            }
        }
        else if(byte_num > 2)
        {
            uint8_t pid                  = rx_buffer->buffer[1];
            const rts_lin_frame_t *frame = get_frame(pid);
            if((!frame) || (frame->len == 0))
            {
                local_printf("Error: PID 0x%02X\n", pid);
                rx_buffer->read_index  = 0;
                rx_buffer->write_index = 0;
                return;
            }
            else if(byte_num == (frame->len + 3)) // Data + Checksum
            {
                uint8_t checksum = enhanced_checksum(pid, rx_buffer->buffer + 2, frame->len);
                if(checksum != byte)
                {
                    local_printf("Error: Checksum mismatch. Expected 0x%02X, got 0x%02X\n", checksum, byte);
                }
                else if((frame->role == RTS_LIN_ROLE_SUBSCRIBE) && (frame->callback != NULL))
                {
                    frame->callback(rx_buffer->buffer + 2, frame->len);
                }
                rx_buffer->read_index  = 0;
                rx_buffer->write_index = 0;
                return;
            }
        }
    }

    #if (CONFIG_RTS_LIN_NODE_MASTER)
    // Previous tx_buffer send out no done, Skip schedule new send.
    if(lin.tx_buffer.read_index != lin.tx_buffer.write_index)
    {
        return;
    }
    if((lin.frames == NULL) || (lin.num_frames == 0))
    {
        return;
    }

    // Schedule next task based on CONFIG_RTS_LIN_MASTER_SCHEDULE_INTERVAL_MS
    if((rts_lin_port_get_tick_ms() - lin.last_schedule_time) >= CONFIG_RTS_LIN_MASTER_SCHEDULE_INTERVAL_MS)
    {
        lin.last_schedule_time = rts_lin_port_get_tick_ms();
        rts_lin_master_send(&lin.frames[lin.current_frame_index]);

        lin.current_frame_index++;
        if(lin.current_frame_index >= lin.num_frames) lin.current_frame_index = 0;
    }
    #endif
}

#endif // CONFIG_RTS_LIN_ENABLE
