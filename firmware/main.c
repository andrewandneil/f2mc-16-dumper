// f2mc-16-dumper Pico firmware (preliminary, untested on hardware).
//
// Core 1 is the MB90549G's "external memory": it watches ALE and /RD and
// serves the reset vector, the mode data and the dumper program. Core 0
// controls reset, receives the dumper's UART stream on GP17, checks each
// block and prints it on USB serial as text. host/dump.py drives it.
//
// USB serial commands (single characters):
//   r  reset the MCU, run the dumper, stream the dump
//   l  print the bus log of the last run
//   h  hold the MCU in reset
//   s  status
//
// Output lines:
//   # text                    information
//   B <addr> <512 hex> ok|bad a 256-byte block; ok if its sum matched
//   E                         the dumper's end marker
//   ! text                    an error

#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/stdio_usb.h"
#include "hardware/gpio.h"
#include "hardware/uart.h"
#include "hardware/sync.h"

#include "dumper_image.h"

// Pin map (see the README).
#define PIN_D0      0       // GP0-GP7: AD00-AD07
#define PIN_OE      8       // 74HCT245 /OE: low drives the MCU's bus
#define PIN_ALE     9
#define PIN_RD      10      // /RD
#define PIN_A08     11
#define PIN_A09     12
#define PIN_A16     13
#define PIN_A23     14
#define PIN_STATUS  15      // P40, the dumper's STATUS LED
#define PIN_SOT1    17      // UART0 RX
#define PIN_RESET   18      // Q1 gate: high holds /RST low

#define MASK_D      (0xFFu << PIN_D0)
#define BIT(p)      (1u << (p))

// Mode data served at FFFFDF: internal ROM, external bus, 8-bit bus.
#define MODE_DATA   0x40
// Reset vector: 800000, where the dumper program is served.
static const uint8_t vector[4] = { 0x00, 0x00, 0x80, MODE_DATA };

// ---------------------------------------------------------------------------
// Bus responder (core 1)

// Program image, padded to 1 KB with FF (A08/A09 + AD give 10 bits).
static uint8_t program[1024];

// Bus log: the first LOG_SIZE cycles after reset.
//   bits 0-7 AD (address low byte), 8 A08, 9 A09, 10 A16, 11 A23,
//   bits 16-23 data served, bit 24 a read, bit 25 served by us
#define LOG_SIZE 4096
static uint32_t bus_log[LOG_SIZE];
static volatile uint32_t log_count;     // entries written
static volatile uint32_t cycle_count;   // all ALE cycles seen
static volatile uint32_t read_count;    // cycles with /RD low

#define LOG_READ    (1u << 24)
#define LOG_SERVED  (1u << 25)

static inline uint32_t addr_bits(uint32_t pins) {
    return (pins & 0xFF)
         | ((pins >> PIN_A08) & 1) << 8
         | ((pins >> PIN_A09) & 1) << 9
         | ((pins >> PIN_A16) & 1) << 10
         | ((pins >> PIN_A23) & 1) << 11;
}

// Decode with the address lines we have: A0-A9, A16 and A23.
//   A23 = 1, A16 = 1, A8/A9 = 1, low byte DC-DF: the vector fetch at FFFFDC
//   A23 = 1, A16 = 0: the program at 800000 (1 KB, repeated)
//   anything else: FF, not driven
static inline int decode(uint32_t a, uint8_t *data) {
    uint32_t lo = a & 0xFF;
    int a8 = (a >> 8) & 1, a9 = (a >> 9) & 1, a16 = (a >> 10) & 1, a23 = (a >> 11) & 1;
    if (a23 && a16 && a8 && a9 && lo >= 0xDC) {
        *data = vector[lo - 0xDC];
        return 1;
    }
    if (a23 && !a16) {
        *data = program[a & 0x3FF];
        return 1;
    }
    return 0;
}

static void __not_in_flash_func(bus_responder)(void) {
    uint32_t pins, latched;
    for (;;) {
        // Wait for ALE high, then follow it to its falling edge: the
        // address is the last sample taken while ALE was high.
        do { pins = gpio_get_all(); } while (!(pins & BIT(PIN_ALE)));
        do { latched = pins; pins = gpio_get_all(); } while (pins & BIT(PIN_ALE));
        uint32_t a = addr_bits(latched);
        cycle_count++;

        // Wait for /RD low (a read), or ALE high again (not a read).
        for (;;) {
            pins = gpio_get_all();
            if (!(pins & BIT(PIN_RD))) break;
            if (pins & BIT(PIN_ALE)) goto not_read;
        }
        read_count++;
        uint8_t data = 0xFF;
        int served = decode(a, &data);
        if (served) {
            gpio_put_masked(MASK_D, (uint32_t)data << PIN_D0);
            gpio_set_dir_out_masked(MASK_D);
            gpio_put(PIN_OE, 0);
        }
        while (!(gpio_get_all() & BIT(PIN_RD)))
            ;
        if (served) {
            gpio_put(PIN_OE, 1);
            gpio_set_dir_in_masked(MASK_D);
        }
        if (log_count < LOG_SIZE)
            bus_log[log_count++] = a | (uint32_t)data << 16 | LOG_READ | (served ? LOG_SERVED : 0);
        continue;
    not_read:
        if (log_count < LOG_SIZE)
            bus_log[log_count++] = a;
    }
}

// ---------------------------------------------------------------------------
// Core 0: reset, UART, USB

static void hold_reset(bool hold) {
    gpio_put(PIN_RESET, hold);
}

static void pins_init(void) {
    for (int p = PIN_D0; p < PIN_D0 + 8; p++) {
        gpio_init(p);
        gpio_disable_pulls(p);
    }
    gpio_init(PIN_OE);
    gpio_put(PIN_OE, 1);
    gpio_set_dir(PIN_OE, GPIO_OUT);
    const int inputs[] = { PIN_ALE, PIN_RD, PIN_A08, PIN_A09, PIN_A16, PIN_A23, PIN_STATUS, PIN_SOT1 };
    for (unsigned i = 0; i < count_of(inputs); i++) {
        gpio_init(inputs[i]);
        gpio_disable_pulls(inputs[i]);
    }
    gpio_init(PIN_RESET);
    gpio_put(PIN_RESET, 1);
    gpio_set_dir(PIN_RESET, GPIO_OUT);
}

// Measure the dumper's baud rate from its 0x55 preamble on GP17 (still a
// GPIO): every bit of 0x55 8N1, start and stop bits included, alternates,
// so edges are one bit time apart. Returns 0 on timeout.
static uint32_t autobaud(uint32_t timeout_ms) {
    enum { N = 40 };
    uint32_t t[N + 1];
    absolute_time_t end = make_timeout_time_ms(timeout_ms);
    while (gpio_get(PIN_SOT1))                      // idle high: wait for a start bit
        if (time_reached(end)) return 0;
    t[0] = time_us_32();
    bool level = false;
    for (int i = 1; i <= N; i++) {
        while (gpio_get(PIN_SOT1) == level)
            if (time_reached(end)) return 0;
        level = !level;
        t[i] = time_us_32();
    }
    // Median interval, then the mean of the intervals near it (gaps between
    // bytes, if any, are longer and left out).
    uint32_t d[N];
    for (int i = 0; i < N; i++) d[i] = t[i + 1] - t[i];
    uint32_t s[N];
    memcpy(s, d, sizeof s);
    for (int i = 1; i < N; i++)
        for (int j = i; j > 0 && s[j - 1] > s[j]; j--) { uint32_t x = s[j]; s[j] = s[j - 1]; s[j - 1] = x; }
    uint32_t m = s[N / 2], sum = 0, n = 0;
    for (int i = 0; i < N; i++)
        if (d[i] * 4 > m * 3 && d[i] * 4 < m * 5) { sum += d[i]; n++; }
    if (!n || !sum) return 0;
    return (uint32_t)((uint64_t)1000000 * n / sum);
}

static int uart_getc_timeout(uint32_t us) {
    if (!uart_is_readable_within_us(uart0, us)) return -1;
    return uart_getc(uart0);
}

static void put_hex(const uint8_t *p, int n) {
    static const char h[] = "0123456789abcdef";
    for (int i = 0; i < n; i++) {
        putchar_raw(h[p[i] >> 4]);
        putchar_raw(h[p[i] & 15]);
    }
}

// Reset the MCU, run the dumper and relay its blocks.
static void run(void) {
    hold_reset(true);
    uart_deinit(uart0);
    gpio_set_function(PIN_SOT1, GPIO_FUNC_SIO);
    gpio_set_dir(PIN_SOT1, GPIO_IN);
    sleep_ms(50);
    log_count = cycle_count = read_count = 0;
    printf("# reset released\n");
    hold_reset(false);

    uint32_t baud = autobaud(2000);
    if (!baud) {
        printf("! no preamble on SOT1 within 2 s; %lu bus cycles, %lu reads (see 'l')\n",
               (unsigned long)cycle_count, (unsigned long)read_count);
        return;
    }
    uint32_t actual = uart_init(uart0, baud);
    gpio_set_function(PIN_SOT1, GPIO_FUNC_UART);
    printf("# baud measured %lu, set %lu\n", (unsigned long)baud, (unsigned long)actual);

    uint8_t block[256];
    uint32_t blocks = 0, bad = 0;
    for (;;) {
        int c;
        do { c = uart_getc_timeout(1000000); } while (c == 0x55);
        if (c < 0) { printf("! UART timeout after %lu blocks\n", (unsigned long)blocks); break; }
        if (c == 'E') { printf("E\n"); break; }
        if (c != 'B') { printf("! unexpected byte %02x\n", c); continue; }
        int bank = uart_getc_timeout(100000), hi = uart_getc_timeout(100000);
        if (bank < 0 || hi < 0) { printf("! truncated header\n"); continue; }
        uint16_t sum = 0;
        int i;
        for (i = 0; i < 256; i++) {
            int v = uart_getc_timeout(100000);
            if (v < 0) break;
            block[i] = (uint8_t)v;
            sum += (uint8_t)v;
        }
        int lo = uart_getc_timeout(100000), hs = uart_getc_timeout(100000);
        if (i < 256 || lo < 0 || hs < 0) { printf("! truncated block %02x%02x00\n", bank, hi); bad++; continue; }
        bool ok = sum == (uint16_t)(lo | hs << 8);
        printf("B %02x%02x00 ", bank, hi);
        put_hex(block, 256);
        printf(" %s\n", ok ? "ok" : "bad");
        blocks++;
        if (!ok) bad++;
    }
    printf("# %lu blocks, %lu bad, STATUS %d\n", (unsigned long)blocks, (unsigned long)bad, gpio_get(PIN_STATUS));
}

static void print_log(void) {
    uint32_t n = log_count;
    printf("# %lu bus cycles, %lu reads, %lu logged\n",
           (unsigned long)cycle_count, (unsigned long)read_count, (unsigned long)n);
    printf("# columns: entry, A23 A16 A09 A08 (bits), AD = address bits 7-0, cycle type, data served\n");
    for (uint32_t i = 0; i < n; i++) {
        uint32_t e = bus_log[i];
        printf("%4lu %c %c %c %c %02lx %s", (unsigned long)i,
               e & (1u << 11) ? '1' : '0', e & (1u << 10) ? '1' : '0',
               e & (1u << 9) ? '1' : '0', e & (1u << 8) ? '1' : '0',
               (unsigned long)(e & 0xFF),
               e & LOG_READ ? "read" : "other");
        if (e & LOG_SERVED) printf(" -> %02lx", (unsigned long)((e >> 16) & 0xFF));
        printf("\n");
    }
}

int main(void) {
    pins_init();            // first: hold the MCU in reset, buffer off
    memset(program, 0xFF, sizeof program);
    memcpy(program, dumper_image, sizeof dumper_image);

    stdio_init_all();
    stdio_set_translate_crlf(&stdio_usb, false);
    multicore_launch_core1(bus_responder);

    for (;;) {
        int c = getchar_timeout_us(100000);
        switch (c) {
        case 'r': run(); break;
        case 'l': print_log(); break;
        case 'h': hold_reset(true); printf("# MCU held in reset\n"); break;
        case 's':
            printf("# f2mc-16-dumper; reset %s; STATUS %d; %lu bus cycles, %lu reads\n",
                   gpio_get_out_level(PIN_RESET) ? "held" : "released", gpio_get(PIN_STATUS),
                   (unsigned long)cycle_count, (unsigned long)read_count);
            break;
        default: break;
        }
    }
}
