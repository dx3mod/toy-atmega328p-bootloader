#define F_CPU 16000000UL
#define BAUD 9600

#include <alloca.h>
#include <stdbool.h>
#include <stdint.h>

#include <avr/boot.h>
#include <avr/io.h>
#include <avr/wdt.h>

#include <util/atomic.h>
#include <util/setbaud.h>

///////////////////////////////////////////////////////////////////////
/// Constants

#define FLASH_WORD_SIZE 2
#define FLASH_EMPTY_WORD 0xFFFFU

///////////////////////////////////////////////////////////////////////
/// STK500v1 protocol definition
///
/// It's a simple binary protocol for serial interfaces, such as UART.
/// The main element of the protocol is the command. A command is a
/// sequence of bytes, starting with a message type byte and ending
/// with a CRC EOP byte.
///
/// On every command, we expect a response. Usually, the response is
/// STK500_INSYNC and STK500_OK.

enum {
    STK500_OK = 0x10,
    STK500_INSYNC = 0x14,
    STK500_CRC_EOP = 0x20,
    STK500_GETSYNC = 0x30,
    STK500_SET_DEVICE = 0x42,
    STK500_ENTER_PROG_MODE = 0x50,
    STK500_LEAVE_PROG_MODE = 0x51,
    STK500_LOAD_ADDRESS = 0x55,
    STK500_PROG_PAGE = 0x64,
};

///////////////////////////////////////////////////////////////////////
/// Function declarations

uint8_t uart_getc();
void uart_ignore_n(uint8_t n);
void uart_read(uint8_t* dst, uint16_t n);
void uart_putchar(const uint8_t);

static void __attribute__((noreturn)) enter_to_user_code(void);

void write_flush_page(const uint16_t addr, const uint8_t* data, const uint16_t length);

void verify_crc_eop();

///////////////////////////////////////////////////////////////////////
/// Entry point to bootloader (section start at 0x7800)

int main()
{
    ///////////////////////////////////////////////////////////////////////
    /// Application start reason

    if (bit_is_clear(MCUSR, EXTRF) || MCUSR == 0)
        enter_to_user_code();

    ///////////////////////////////////////////////////////////////////////
    /// UART initialization stage

    UBRR0H = UBRRH_VALUE;
    UBRR0L = UBRRL_VALUE;

#if USE_2X
    UCSR0A |= _BV(U2X0);
#else
    UCSR0A &= ~_BV(U2X0);
#endif

    // Enable receiver, transmitter
    UCSR0B = _BV(RXEN0) | _BV(TXEN0);
    // Frame format: 8 data bits, 1 stop bit, no parity (8N1)
    UCSR0C = _BV(UCSZ01) | _BV(UCSZ00);

    ///////////////////////////////////////////////////////////////////////
    /// Incoming commands handling stage

    uint16_t page_load_address;
    uint8_t* page_buffer = alloca(SPM_PAGESIZE);

    while (1) {
        const uint8_t rx_byte = uart_getc();

        if (rx_byte == STK500_GETSYNC) {
            verify_crc_eop();
        } else if (rx_byte == STK500_SET_DEVICE) {
            uart_ignore_n(20); // ignore
        } else if (rx_byte == STK500_LOAD_ADDRESS) {
            page_load_address = uart_getc();
            page_load_address |= uart_getc() << 8;

            verify_crc_eop();
        } else if (rx_byte == STK500_PROG_PAGE) {
            uint16_t incoming_data_length = uart_getc() << 8;
            incoming_data_length |= uart_getc();

            uart_getc(); // ignore memtype

            uart_read(page_buffer, incoming_data_length);

            verify_crc_eop();

            write_flush_page(page_load_address, page_buffer, incoming_data_length);
        } else {
            verify_crc_eop();
        }

        uart_putchar(STK500_OK);
    }
}

void verify_crc_eop()
{
    if (uart_getc() != STK500_CRC_EOP) {
        wdt_reset();
        while (1) { }
    }

    uart_putchar(STK500_INSYNC);
}

///////////////////////////////////////////////////////////////////////
/// UART functions

uint8_t uart_getc()
{
    while (!(UCSR0A & (1 << RXC0)))
        ;

    return UDR0;
}

void uart_ignore_n(uint8_t n)
{
    do
        uart_getc();
    while (--n);
}

void uart_putchar(const uint8_t tx_byte)
{
    while (!(UCSR0A & _BV(UDRE0)))
        ;
    UDR0 = tx_byte;
}

void uart_read(uint8_t* dst, uint16_t n)
{
    for (uint16_t i = 0; i < n; i++)
        dst[i] = uart_getc();
}

///////////////////////////////////////////////////////////////////////
/// Write user code to FLASH memory by pages

inline bool is_valid_page_alignment(const uint16_t addr)
{
    return (addr % SPM_PAGESIZE) == 0;
}

void write_flush_page(const uint16_t addr, const uint8_t* data, const uint16_t length)
{
    if (!is_valid_page_alignment(addr))
        return;

    ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
    {
        eeprom_busy_wait();

        for (uint16_t offset = 0; offset < SPM_PAGESIZE; offset += FLASH_WORD_SIZE) {
            uint16_t flash_word = FLASH_EMPTY_WORD;

            if (offset < length) {
                const uint8_t low_byte = data[offset];
                const uint8_t high_byte
                    = (offset + 1 < SPM_PAGESIZE) ? data[offset + 1] : 0xFF;

                flash_word = (uint16_t)low_byte | ((uint16_t)high_byte << 8);
            }

            boot_page_fill_safe(addr + offset, flash_word);
        }

        boot_page_erase_safe(addr);
        boot_page_write_safe(addr);

        boot_rww_enable();
    }
}

///////////////////////////////////////////////////////////////////////
/// Low-level jumping to user application (firmware)

static void __attribute__((noreturn)) enter_to_user_code(void)
{
    wdt_disable();

    MCUCR = _BV(IVCE);
    MCUCR = 0;

    UCSR0B = 0;

    __asm__ __volatile__("clr r1\n\t"
                         "jmp %0"
        :
        : "i"(0x0000));

    __builtin_unreachable();
}