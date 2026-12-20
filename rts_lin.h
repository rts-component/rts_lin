/*
 * Copyright (c) 2026, rts-component
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef _RTS_LIN_H_
#define _RTS_LIN_H_
#if defined(KCONFIG_HEADER_FILE)
#if defined(__C51__) || defined(__ARMCC_VERSION)
#define _RTS_MACRO_TO_STR_IMPL(s) #s
#define _RTS_MACRO_TO_STR(s)      _RTS_MACRO_TO_STR_IMPL(s)
#include _RTS_MACRO_TO_STR(KCONFIG_HEADER_FILE)
#undef _RTS_MACRO_TO_STR
#undef _RTS_MACRO_TO_STR_IMPL
#else
#include KCONFIG_HEADER_FILE
#endif
#endif

#if (CONFIG_RTS_LIN_ENABLE)
#include <stdbool.h>
#include <stdint.h>

#define RTS_LIN_VERSION_MAJOR  (1)
#define RTS_LIN_VERSION_MINOR  (0)
#define RTS_LIN_VERSION_PATCH  (0)
#define RTS_LIN_VERSION        ((RTS_LIN_VERSION_MAJOR << 16) | (RTS_LIN_VERSION_MINOR << 8) | (RTS_LIN_VERSION_PATCH))

typedef enum
{
    RTS_LIN_ROLE_PUBLISH   = 0,
    RTS_LIN_ROLE_SUBSCRIBE = 1,
} rts_lin_role_t;

typedef struct
{
    rts_lin_role_t role;
    uint8_t id;
    uint8_t len;
    void (*callback)(uint8_t *data, uint8_t len);
} rts_lin_frame_t;

bool rts_lin_init(const rts_lin_frame_t *frames, uint8_t num_frames);

uint32_t rts_lin_port_get_tick_ms(void);
void rts_lin_port_send_break(void);
void rts_lin_port_tx_empty_interrupt_enable(bool en);

uint8_t rts_lin_tx_pop_byte(uint8_t *data);

void rts_lin_rx_break(void);
void rts_lin_rx_byte(uint8_t byte);

void rts_lin_task(void);

#endif // CONFIG_RTS_LIN_ENABLE
#endif // _RTS_LIN_H_