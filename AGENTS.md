# OpenModular

OpenModular es un instrumento modular basado en microcontroladores Raspberry Pi
Pico. El objetivo es migrar del RP2040 (Pico) al RP2350 (Pico 2), soportando
algoritmos de CV, envolventes y formas de onda/audio inspirados en módulos
clásicos (ej. *Ornament & Crime*, *Plaits*, *Braids*).

## Plataforma y desarrollo

- PlatformIO (`maxgerhardt/platform-raspberrypi`) con el framework Arduino de `earlephilhower` (`arduino-pico`).
- Código C++17. En esta rama experimental, MIDI USB nativo usa `build_flags = -std=gnu++17 -DNO_USB_SERIAL -DDISABLE_USB_SERIAL`; Earle Philhower 1.60400.0 reconoce `DISABLE_USB_SERIAL` para omitir CDC. No agregar `-DUSE_TINYUSB` ni `board_build.usb_stack = adafruit_tinyusb`.
- Los entornos configurados son `pico` (RP2040) y `pico2` (RP2350).
- MIDI USB class-compliant está habilitado experimentalmente con la API nativa `<MIDIUSB.h>` de `arduino-pico`; `NO_USB_SERIAL` evita la interfaz CDC. MIDI DIN por UART0 permanece activo en paralelo.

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

- **DAC8551 (validado en protoboard):** `VREF = 2.5 V` externa, Pin 3 (`VFB`) puenteado a Pin 4 (`VOUT`), `SPI_MODE1`, `MSBFIRST`, byte de control `0x00`. Escribir por SPI únicamente cuando cambie el valor `uint16_t` para evitar ruido digital y saturación del bus.
- **MIDI DIN/TRS (validado en protoboard):** `UART0` hardware (`Serial1`, `RX=GP1` a 31250 bps) con optoacoplador 6N137 (`pull-up` a `3.3 V`), soportando *running status* y filtrando mensajes *System Real-Time* (`0xF8–0xFF`).
- **Etapa de salida prevista:** acondicionamiento analógico bipolar `±5 V` (topología estilo *Ornament & Crime* desde los `0–2.5 V` del DAC) y calibración multipunto por software.

## Arquitectura y restricciones de tiempo real

- Core 1 se reserva para el procesamiento de tiempo real (DSP / CV / DAC / `GATE_OUT`) y consume mensajes MIDI.
- Core 0 gestiona la interfaz de usuario (OLED, encoder, botones, potenciómetros) y recibe MIDI UART y USB.
- **Arranque seguro en Windows:** esperar ~1500 ms no bloqueantes (`millis() < 1500`) antes de iniciar el tráfico SPI/UART de tiempo real, permitiendo que Windows enumere el dispositivo MIDI USB.
- **Comunicación entre cores (RP2040 Cortex-M0+):** `std::atomic<uint32_t>::is_always_lock_free` es `false`; para colas SPSC lock-free usar índices `volatile std::size_t` con barreras `__dmb()` (`<hardware/sync.h>`).
- MIDI USB se registra con `MIDIUSB.begin()` durante `setup()`; no llamar manualmente a `initVariant()`, `TinyUSBDevice.detach()` ni `TinyUSBDevice.attach()`.
- **Evitar herencia virtual en RP2040:** en `framework-arduinopico 1.60400` el enlace de tablas virtuales (`virtual` / `vtable`) en motores C++ provoca bloqueos en el arranque; usar polimorfismo estático o punteros a función.
- **Sin FPU en RP2040:** priorizar punto fijo o multiplicar por constantes precalculadas en lugar de divisiones `float` en tiempo real hasta migrar al RP2350.
- Prohibido usar `delay()`, `malloc`, `new`, `std::vector` o `String` en `src/engines/` ni en el lazo de tiempo real.

Mantén la separación estricta entre HAL (`src/hal`), motores (`src/engines`) y aplicación (`src/app`). No añadas drivers ni motores hasta que se soliciten.

## Verificación

- Compilar en Windows con el ejecutable de PlatformIO de `%USERPROFILE%`:
  ```powershell
  & "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e pico
  & "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e pico2
  ```
- **Flujo Git:** experimentar y probar en ramas (`exp/...` o `feat/...`); fusionar a `main` únicamente cuando el código haya sido validado físicamente en la protoboard.
- **MIDI USB (validado en protoboard, Class-Compliant `PicoMIDI`):** usar `<MIDIUSB.h>` nativo de `arduino-pico` junto con `-DNO_USB_SERIAL` en `build_flags` (evita el conflicto de descriptor compuesto `CDC+MIDI` en Windows) y esperar ~1500 ms antes de iniciar el tráfico de tiempo real.
- **Flags USB serial:** `NO_USB_SERIAL` y `DISABLE_USB_SERIAL` se mantienen por compatibilidad con el código y el framework 1.60400.0. `DISABLE_USB_SERIAL` es reconocido por el framework; `NO_USB_SERIAL` se conserva como guard del proyecto. No sustituirlos por `USE_TINYUSB`.
- **Motor Braids (validado en protoboard):** librerías `STMLIB` y `BRAIDS` (`poetaster/arduinoMI`) en punto fijo a 48 kHz sobre RP2040 (`-O2`, `200 MHz`), enviando bloques de 32 muestras al `DAC8551` a `8 MHz` SPI (salida centrada en `1.25 V`, requiere condensador de desacoplo DC en serie para audio).