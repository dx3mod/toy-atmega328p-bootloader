#include <stdbool.h>
#include <stdint.h>

#include <avr/boot.h>
#include <avr/io.h>
#include <avr/wdt.h>

#include <util/atomic.h>
#include <util/delay.h>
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
    // Messages
    STK500_RESP_OK = 0x10,
    STK500_RESP_INSYNC = 0x14,
    STK500_RESP_NOSYNC = 0x15,
    STK500_CRC_EOP = 0x20,
    STK500_GET_SYNC = 0x30,
    // Commands
    STK500_SET_DEVICE = 0x42,
    STK500_ENTER_PROG_MODE = 0x50,
    STK500_LEAVE_PROG_MODE = 0x51,
    STK500_LOAD_ADDRESS = 0x55,
    STK500_PROG_PAGE = 0x64,
};

///////////////////////////////////////////////////////////////////////
// Function declarations

/// Read a byte from UART.
uint8_t uart_getc(void);

/// Read and ignore n bytes from UART.
void uart_ignore_n(uint8_t n);

/// Read n bytes intro destination buffer.
void uart_read(uint8_t* dst, uint16_t n);

/// Write a byte to UART.
void uart_putchar(const uint8_t);

/// Entering to main firmware (user code) from bootloader section.
_Noreturn void enter_to_user_code(void);

/// Write to FLASH memory by pages.
void write_flush_page(const uint16_t addr, const uint8_t* data, const uint16_t length);

/// Verify that the read byte is STK500_CRC_EOP. Otherwise, fall into an "unsync" endless
/// loop.
void verify_crc_eop(void);

///////////////////////////////////////////////////////////////////////
// Entry point to bootloader (section start at 0x7800)

int main()
{
    ///////////////////////////////////////////////////////////////////////
    // Application start reason

    if (bit_is_clear(MCUSR, EXTRF) || MCUSR == 0)
        enter_to_user_code();

    ///////////////////////////////////////////////////////////////////////
    // Critical section

    MCUCR = _BV(IVCE); // Enable interrupt vector change
    MCUCR = _BV(IVSEL); // Move vectors to bootloader section

    wdt_disable(); // Disable watchdog timer
    cli(); // Disable all interrupts

    ///////////////////////////////////////////////////////////////////////
    // UART initialization stage

    // Set baud rate using macros from util/setbaud.h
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
    // Incoming commands handling stage

    uint16_t page_load_address;
    uint8_t page_buffer[SPM_PAGESIZE];

    while (1) {
        const uint8_t rx_byte = uart_getc();

        if (rx_byte == STK500_GET_SYNC) {
            // Cmnd_STK_GET_SYNC, Sync_CRC_EOP

            verify_crc_eop();
        } else if (rx_byte == STK500_SET_DEVICE) {
            // Cmnd_STK_LOAD_ADDRESS, ignore 20, Sync_CRC_EOP

            uart_ignore_n(20); // ignore
            verify_crc_eop();
        } else if (rx_byte == STK500_LOAD_ADDRESS) {
            // Cmnd_STK_LOAD_ADDRESS, addr_low, addr_high, Sync_CRC_EOP

            page_load_address = uart_getc();
            page_load_address |= uart_getc() << 8;
            page_load_address *= FLASH_WORD_SIZE;

            verify_crc_eop();
        } else if (rx_byte == STK500_PROG_PAGE) {
            // Cmnd_STK_PROG_PAGE, bytes_high, bytes_low, memtype, data, Sync_CRC_EOP

            uint16_t incoming_data_length = uart_getc() << 8;
            incoming_data_length |= uart_getc();

            const uint8_t memtype __attribute__((unused)) = uart_getc();

            uart_read(page_buffer, incoming_data_length);
            verify_crc_eop();

            write_flush_page(page_load_address, page_buffer, incoming_data_length);
        } else if (rx_byte == STK500_LEAVE_PROG_MODE) {
            // Cmnd_STK_LEAVE_PROGMODE, Sync_CRC_EOP

            verify_crc_eop();
            uart_putchar(STK500_RESP_OK);

            break;
        } else {
            // Ingore unsupported commands.

            verify_crc_eop();
        }

        uart_putchar(STK500_RESP_OK);
    }

    enter_to_user_code();
}

void verify_crc_eop(void)
{
    if (uart_getc() != STK500_CRC_EOP) {
        // Fall the execution process into an endless loop,
        // waiting for a reset.

        uart_putchar(STK500_RESP_NOSYNC);

        while (1)
            ;
    }

    uart_putchar(STK500_RESP_INSYNC);
}

///////////////////////////////////////////////////////////////////////
// UART functions

uint8_t uart_getc(void)
{
    while (bit_is_clear(UCSR0A, RXC0))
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
    UDR0 = tx_byte;

    while (bit_is_clear(UCSR0A, UDRE0))
        ;
}

void uart_read(uint8_t* dst, uint16_t n)
{
    for (uint16_t i = 0; i < n; i++)
        dst[i] = uart_getc();
}

///////////////////////////////////////////////////////////////////////
// Flash memory writing functions

/// Checks the alignment of the page by its address.
inline bool is_valid_page_alignment(const uint16_t addr)
{
    return (addr % SPM_PAGESIZE) == 0;
}

void write_flush_page(const uint16_t addr, const uint8_t* data, const uint16_t length)
{
    if (!is_valid_page_alignment(addr))
        return;

    eeprom_busy_wait();

    ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
    {
        for (uint16_t offset = 0; offset < SPM_PAGESIZE; offset += FLASH_WORD_SIZE) {
            uint16_t flash_word = FLASH_EMPTY_WORD;

            // Read one word (two bytes) in little-endian format from the data.
            if (offset < length) {
                const uint8_t low_byte = data[offset];
                const uint8_t high_byte
                    = (offset + 1 < SPM_PAGESIZE) ? data[offset + 1] : 0xFF;

                flash_word = (uint16_t)low_byte | ((uint16_t)high_byte << 8);
            }

            // Fill the temporary page buffer with flash_word data.
            boot_page_fill_safe(addr + offset, flash_word);
        }

        // Write the bootloader temporary page buffer to FLASH page.
        boot_page_erase_safe(addr);
        boot_page_write_safe(addr);
    }
}

///////////////////////////////////////////////////////////////////////
// Low-level jumping to user application (firmware) and panic.

_Noreturn void enter_to_user_code(void)
{
    // Reenable RWW-section again. We need this if we want to jump back
    // to the application after bootloading.
    boot_rww_enable_safe();

    // Move interrupt vectors back to application section
    MCUCR = _BV(IVCE); // Enable interrupt vector change
    MCUCR = 0; // Move vectors to application section (0x0000)

    UCSR0B = 0; // Disable UART

    __asm__ __volatile__("clr r1\n\t"
                         "jmp %0"
        :
        : "i"(0x0000));

    __builtin_unreachable();
}
