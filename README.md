# rts_lin
`rts_lin` is a lightweight LIN communication component for MCUs. It supports master and slave operation for unconditional frames. Event-triggered, sporadic, and diagnostic frames are not implemented. Master/slave behavior is selected at compile time with `CONFIG_RTS_LIN_NODE_MASTER` or `CONFIG_RTS_LIN_NODE_SLAVE`.

## 1. Hardware Circuit

The master and node MCUs share a single LIN data line. On each MCU, connect TX through a diode and join it with RX to form one local signal line; connect that line to the LIN bus. The diode's cathode faces TX and its anode faces the joined TX/RX line. A pull-up resistor connects the middle of the bus to VCC. The ellipsis indicates that additional node MCUs can be connected.

![LIN single-wire hardware connection diagram](docs/hardware-circuit.svg)

The diagram shows the connection concept only; choose the pull-up resistor and supply voltage to suit the MCU and hardware design.

## 2. LIN Frame Structure

A LIN frame consists of a **Header**, transmitted by the master, and a **Response**, transmitted by the frame's publisher. The publisher can be either the master or a slave.

![LIN frame structure, from left to right](docs/lin-frame-structure.svg)

| Field | Description |
| --- | --- |
| Break | The Break field consists of a dominant level lasting at least 13 bit times, followed by a recessive delimiter lasting at least 1 bit time. |
| Sync | Fixed at `0x55`; receivers use it to synchronize their baud rate. |
| PID | Protected Identifier: the lower 6 bits contain the frame ID, and the upper 2 bits are parity bits. |
| Data | 1–8 bytes in a standard LIN frame, sent by the frame's publisher. |
| Checksum | 1 byte used to validate the response data. |

The PID parity bits are calculated from the 6-bit frame ID (`ID0` is the least significant bit):

```text
P0 = ID0 XOR ID1 XOR ID2 XOR ID4
P1 = NOT (ID1 XOR ID3 XOR ID4 XOR ID5)
PID = ID0..ID5, P0, P1
```

LIN 2.1 supports **Classic checksum**, calculated over the Data field only, and **Enhanced checksum**, calculated over the PID and Data fields. Diagnostic frame IDs `0x3C` and `0x3D` use the Classic checksum.

`rts_lin` generates and checks the Enhanced checksum. Classic checksum frames, including diagnostic IDs `0x3C` and `0x3D`, are not supported.

## 3. LIN Data Flow and Frame Types

In LIN, **publisher** and **subscriber** describe a frame's data roles, not fixed node types. A publisher may be the master or a slave; subscribers receive the response. The master always sends the Header, while the configured publisher sends the Response.

![LIN data flow for master and slave publishers](docs/lin-data-flow.svg)

| Frame type | Publisher and data flow | Behavior | Supported |
| --- | --- | --- | --- |
| Unconditional | One configured publisher (master or slave) sends the Response to its subscribers. | The master cycles through its configured frame array in order, scheduling one frame every `CONFIG_RTS_LIN_MASTER_SCHEDULE_INTERVAL_MS`. A slave responds to a matching, valid master header when its configured role is `RTS_LIN_ROLE_PUBLISH`. | Yes |
| Event-triggered | One or more configured slave nodes may publish a response. | Standard LIN behavior: a node responds when its data has changed; collisions are resolved using associated unconditional frames. | No |
| Sporadic | The master is the publisher; subscribers receive the Response. | The master sends the frame when associated signals have changed. | No |
| Diagnostic | Master publishes the request on ID `0x3C`; the addressed slave publishes the response on ID `0x3D`. | Used for diagnostics and node configuration; uses the Classic checksum. | No |

## 4. API and Platform Integration

Include `rts_lin.h` and define the frame table for the node. `id` is the 6-bit frame ID (`0x00`–`0x3F`); `len` is the payload length. The standard LIN payload is at most 8 bytes. The buffer limit is configurable, but values above 8 are not standard LIN frames. `callback` is the frame callback: publishers fill the payload buffer, and subscribers consume the received payload.

```c
uint32_t rts_lin_port_get_tick_ms(void)
{
    // todo:
    return time_tick_ms;
}

void rts_lin_port_send_break(void)
{
    // todo: send lin break
}

void rts_lin_port_tx_empty_interrupt_enable(bool en)
{
    // todo: tx empty isr enable
}

static void publish_data(uint8_t *data, uint8_t len)
{
    for (uint8_t i = 0; i < len; ++i) {
        data[i] = 0;
    }
}

static void subscribe_data(uint8_t *data, uint8_t len)
{
    /* Process the subscribe payload. */
    (void)data;
    (void)len;
}

static const rts_lin_frame_t frames[] = {
    {.role = RTS_LIN_ROLE_PUBLISH, .id = 0x04, .len = 2, .callback = publish_data},
    {.role = RTS_LIN_ROLE_SUBSCRIBE, .id = 0x05, .len = 2, .callback = subscribe_data},
};

int main(void)
{
    if(!rts_lin_init(frames, sizeof(frames) / sizeof(frames[0]))) {
        /* Handle invalid frame table. */
    }
    // todo: init uart

    while(1)
    {
        rts_lin_task();
    }
}
```

The application supplies the platform functions declared in the header:

- `rts_lin_port_get_tick_ms()` returns a monotonically increasing millisecond tick; the master uses it for frame scheduling.
- `rts_lin_port_send_break()` transmits a LIN break. The application/UART driver must then drain bytes using `rts_lin_tx_pop_byte()` and transmit them.
- `rts_lin_port_tx_empty_interrupt_enable(bool en)` enables or disables the UART transmit-empty interrupt. A slave calls it with `true` after preparing a response; in the TX-empty ISR, send bytes returned by `rts_lin_tx_pop_byte()` and disable the interrupt when it returns `0`.
- Pass received bytes to `rts_lin_rx_byte()`. Notify the component of a received break with `rts_lin_rx_break()`.
- Call `rts_lin_task()` regularly to process received frames and, in master mode, schedule outgoing frames.

The component keeps one internal node instance. Call `rts_lin_init()` once with the node's frame table before using the other APIs. Set `CONFIG_RTS_LIN_ENABLE=1`; select `CONFIG_RTS_LIN_NODE_SLAVE=1` to build as a slave, or `CONFIG_RTS_LIN_NODE_MASTER=1` to build as a master.

`rts_lin_init()` clears existing component state and rejects frame tables containing a null
pointer or zero frame count, invalid roles or IDs, unsupported payload lengths, duplicate
IDs, or publish frames without a callback. Invalid initialization disables scheduling and
clears receive and transmit buffers until a valid frame table is supplied. The function
returns `true` after successful initialization and `false` for every validation failure.

## 5. Configuration

The Kconfig options are:

| Option | Default | Description |
| --- | --- | --- |
| `CONFIG_RTS_LIN_ENABLE` | `n` | Enables the component. |
| `CONFIG_RTS_LIN_NODE_MASTER` | `y` | Builds the component in master mode. |
| `CONFIG_RTS_LIN_NODE_SLAVE` | `n` | Builds the component in slave mode. |
| `CONFIG_RTS_LIN_MAX_PAYLOAD_LEN` | `8` | Maximum receive/transmit buffer payload length; Kconfig range is 1–252. For standard LIN frames, use no more than 8. |
| `CONFIG_RTS_LIN_MASTER_SCHEDULE_INTERVAL_MS` | `25` | Master scheduling interval in milliseconds. It must exceed the calculated maximum frame transmission time for the configured payload size and baud rate. |
| `CONFIG_RTS_LIN_BAUDRATE` | `19200` | Baud rate used to calculate the maximum frame transmission time. |
| `CONFIG_RTS_LIN_DEBUG_ENABLE` | `n` | Enables debug output through `printf`. |

## 6. Running Unit Tests

The unit tests use CMake, CTest, and Unity. Configure and run them from this component directory:

```sh
cmake -S test -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

CTest runs the master and slave unit-test executables (`test_lin_master` and `test_lin_slave`). They test each mode separately; they do not simulate a complete master-to-slave bus exchange.
