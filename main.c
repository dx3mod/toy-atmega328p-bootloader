#define F_CPU 16000000UL
#define BAUD 9600

#include <avr/io.h>
#include <avr/wdt.h>
#include <stdint.h>
#include <util/setbaud.h>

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
void uart_getn(uint8_t n);
void uart_putchar(uint8_t);

static void __attribute__((noreturn)) enter_to_user_code(void);

///////////////////////////////////////////////////////////////////////
/// Entry point to bootloader (section start at 0x7800)

int main() {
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

  while (1) {
    const uint8_t rx_byte = uart_getc();

    uart_putchar(rx_byte);
  }
}

///////////////////////////////////////////////////////////////////////
/// UART functions

uint8_t uart_getc() {
  while (!(UCSR0A & (1 << RXC0)))
    ;

  return UDR0;
}

void uart_getn(uint8_t n) {
  do
    uart_getc();
  while (--n);
}

void uart_putchar(uint8_t tx_byte) {
  while (!(UCSR0A & _BV(UDRE0)))
    ;
  UDR0 = tx_byte;
}

///////////////////////////////////////////////////////////////////////
/// Low-level jumping to user application (firmware)

static void __attribute__((noreturn)) enter_to_user_code(void) {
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