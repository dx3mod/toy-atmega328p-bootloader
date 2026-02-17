# toy-atmega328p-bootloader

It's a toy STK500v1 compatible bootloader for the ATmega328P microcontroller. It's not for production use, but rather for research purposes.

**References**

- [m3y54m/simple-avr-bootloader] the main resource of learning the topic 
- [Optiboot/optiboot] also useful really code of this

## Build

Connect your microcontroller via USBasp and run it.
```console
$ make burn
```

For load firmware you can use (for example) [dx3mod/stk500.ml].

[m3y54m/simple-avr-bootloader]: https://github.com/m3y54m/simple-avr-bootloader
[Optiboot/optiboot]: https://github.com/Optiboot/optiboot
[dx3mod/stk500.ml]: https://github.com/dx3mod/stk500.ml
