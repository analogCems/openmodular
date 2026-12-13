# OpenModular

OpenModular es un instrumento modular basado en microcontroladores Raspberry Pi
Pico. El objetivo es migrar del RP2040 (Pico) al RP2350 (Pico 2).

## Plataforma y desarrollo

- PlatformIO con el framework Arduino de `earlephilhower` (`arduino-pico`).
- Código C++17.
- Los entornos configurados son `pico` y `pico2`.
- USB MIDI usa TinyUSB.

## Hardware y pines

| Función | Conexión |
| --- | --- |
| DAC8551, SPI0 | SCK=GP18, MOSI=GP19, CS=GP17 |
| OLED SSD1306, I2C0 | SDA=GP4, SCL=GP5 |
| MIDI, UART0 | TX=GP0, RX=GP1; 31250 bps con optoacoplador 6N137 |
| Entrada CV | CV_IN=GP26, POT_A=GP27, POT_B=GP28 |
| Gate | GATE_IN=GP14, GATE_OUT=GP15 |
| Encoder | CLK=GP6, DT=GP7, SW=GP8 |
| Botones | GP9 y GP10 |
- DAC8551 (validado en protoboard): VREF=2.5V ext, Pin 3 (VFB) puenteado a Pin 4 (VOUT), SPI_MODE1, control 0x00.
- MIDI por UART0 hardware (`RX=GP1` a 31250 bps con optoacoplador 6N137). MIDI USB está desactivado temporalmente por errores de enumeración en Windows con `framework-arduinopico 1.60400`.

## Arquitectura y restricciones de tiempo real

- Core 1 se reserva para el procesamiento de tiempo real.
- Core 0 gestiona la interfaz de usuario y MIDI.
- La comunicación entre cores debe ser lock-free.
- No usar `delay()` ni `malloc` en el código de tiempo real.

Mantén la separación entre HAL (`src/hal`), motores (`src/engines`) y aplicación
(`src/app`). No añadas drivers ni motores hasta que se soliciten.
- En RP2040 (Cortex-M0+) `std::atomic<uint32_t>::is_always_lock_free` es `false`: para colas SPSC entre cores usar índices `volatile std::size_t` con `__dmb()` (`<hardware/sync.h>`).


## Verificación
- Compilar en Windows con: `C:\Users\cesve\.platformio\penv\Scripts\platformio.exe run -e pico` (y `-e pico2` para validar portabilidad).
