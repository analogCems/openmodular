# OpenModular

**OpenModular** es un instrumento y módulo Eurorack híbrido de arquitectura abierta basado en **Raspberry Pi Pico (`RP2040`)** y portable a **Pico 2 (`RP2350`)**, diseñado para combinar síntesis digital de alto rendimiento y control CV con etapas analógicas dedicadas.

---

## Estado Actual del Proyecto (Validado en Protoboard)

- [x] **Conversión Digital-Analógica (16-bit):** Driver SPI0 (`8 MHz`) para **DAC8551** con referencia externa de `2.5 V`.
- [x] **MIDI Dual Simultáneo:**
  - **MIDI DIN/TRS (Hardware):** `UART0` (`31250 bps`) con optoacoplador `6N137`.
  - **MIDI USB Class-Compliant (`PicoMIDI`):** Plug-and-play sin drivers externos.
- [x] **Motores Implementados:**
  - `MidiToCvEngine`: Conversión MIDI a voltaje (`1V/Oct`) + salida `Gate Out`.
  - `BraidsEngine`: Port en punto fijo a `48 kHz` de los 47 algoritmos de Mutable Instruments *Braids*.
- [x] **Portabilidad:** Compilación verificada para `pico` (`RP2040` @ 200 MHz) y `pico2` (`RP2350`).
- [x] **Control en vivo de Braids:** Selección de algoritmos (`0–46`), `Timbre` y `Color` mediante MIDI CC dedicados.
- [ ] **Interfaz de usuario:** Pantalla OLED `128×64` (`SSD1306`) + Encoder rotatorio.
- [ ] **Hardware PCB definitivo:** Etapa analógica bipolar `±5 V` (`DAC8552` + `MCP3202`) y bloques analógicos (`VCO`, `VCF`, `ADSR`, `VCA`) con jacks normalizados.

---

## MIDI CC de Braids

El motor Braids usa CC no estándar para evitar conflictos con controles estándar de volumen y pan:

| CC | Control |
| :---: | :--- |
| `20` | Forma / algoritmo (`0–46`) |
| `21` | Timbre (`0–32767`) |
| `22` | Color (`0–32767`) |
| `23` | Decaimiento del envolvente |
| `24` | Modulación de Timbre |
| `25` | Modulación de Color |
| `26` | Transposición de octava |
| `120` | All Sound Off: limpia notas, Gate y envolvente sin cambiar pitch bend ni parámetros |
| `123` | All Notes Off: limpia solo las notas activas y Gate |

El canal MIDI es **Omni por defecto**. Para limitar el motor a un canal MIDI concreto se puede configurar con `BraidsEngine::setMidiChannel(1..16)`; `0` conserva Omni.

---

## Selección estática del motor

El firmware selecciona el motor en tiempo de compilación sin herencia virtual:

- `#define ENGINE_BRAIDS` activa el síntesis Braids a `48 kHz` (predeterminado).
- `#define ENGINE_MIDI_CV` activa `MidiToCvEngine` y ejecuta `processSample()` a `1 kHz`.
- Activar los dos nombres produce un error de compilación.
- Entornos preparados: `pico-midi-cv` y `pico2-midi-cv`.

`MidiToCvEngine` parte de una salida CV con ganancia externa aproximada de **×2**:

- Nota `36` corresponde a `0 V` antes del acondicionamiento externo.
- La escala interna predeterminada es `13107 cuentas por voltio`, calculada sobre `VREF = 2.5 V`.
- La conversión cuenta con redondeo al entero más cercano antes de limitar al rango `0–65535`.
- `Pitch Bend` conserva su offset cuando ya no quedan notas activas.
- CC `123` limpia notas activas y Gate sin ejecutar `init()` ni reiniciar pitch bend u otros parámetros.

---

## Arquitectura de Software (Dual-Core)

El firmware está escrito en **C++17** bajo PlatformIO (`arduino-pico`) separando estrictamente el hardware (`src/hal`), los algoritmos (`src/engines`) y la lógica de aplicación (`src/app`):

- **Core 1 (Tiempo Real):** Procesamiento de audio a `48 kHz` / CV, escritura SPI al DAC y disparo de `Gate Out`, libre de bloqueos o asignaciones dinámicas.
- **Core 0 (Control e Interfaz):** Recepción MIDI (`UART` + `USB`), lectura de controles físicos y gestión de pantalla/menú, comunicándose con Core 1 mediante colas SPSC *lock-free* (`__dmb()`).

---

## Mapa de Conexiones (Pinout Actual)

| Módulo / Periférico | Interfaz | Pines Raspberry Pi Pico / Pico 2 | Notas de Hardware |
| :--- | :--- | :--- | :--- |
| **DAC8551** | `SPI0` | `SCK=GP18`, `MOSI=GP19`, `CS=GP17` | `SPI_MODE1`, `8 MHz`, `VREF=2.5 V` ext. |
| **MIDI DIN / TRS** | `UART0` | `TX=GP0`, `RX=GP1` | `31250 bps`, optoacoplador `6N137` (`pull-up` 3.3 V) |
| **Gate / Trigger** | Digital | `GATE_IN=GP14`, `GATE_OUT=GP15` | Salida `3.3 V` (acondicionar para rack) |
| **OLED SSD1306** | `I2C0` | `SDA=GP4`, `SCL=GP5` | `128×64` monocromática (en integración) |
| **Controles Analógicos** | `ADC` | `CV_IN=GP26`, `POT_A=GP27`, `POT_B=GP28` | Rango `0–3.3 V` acondicionado |
| **Encoder y Botones** | Digital | `CLK=GP6`, `DT=GP7`, `SW=GP8`, `BTN=GP9/GP10` | `INPUT_PULLUP` |

---

## Compilación y Carga

1. Clonar el repositorio e instalar **PlatformIO** en VS Code.
2. Compilar para **Raspberry Pi Pico (`RP2040`)**:
   ```bash
   & "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e pico
   ```
   *(O para **Pico 2 (`RP2350`)**: `& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e pico2`)*.
3. Mantener presionado **BOOTSEL** al conectar la placa por USB y copiar `.pio/build/pico/firmware.uf2` en la unidad `RPI-RP2`.

---

## Pendientes de hardware

- Añadir filtro RC o RC/antialiasing después del DAC8551 si hace falta medir la salida sin ruido digital.
- Acondicionar `GATE_OUT` de `3.3 V` a la tensión de gate del rack.
- Añadir etapa externa de ganancia aproximada `×2` para el rango MIDI/CV documentado.
- Añadir etapa bipolar `±5 V` y calibración multipunto antes de declarar nivel Eurorack final.
- Verificar el condensador DC de desacople para salida Braids de audio.

---

## Créditos y Referencias

- Algoritmos DSP basados en los ports de **Mutable Instruments** (*Braids* / `stmlib`) de [poetaster/arduinoMI](https://github.com/poetaster/arduinoMI) (Licencia MIT).
- Inspiración de arquitectura híbrida y salida bipolar en *Ornament & Crime*.
- Este proyecto está distribuido bajo licencia MIT. Los ports `STMLIB` y `BRAIDS` usados por `poetaster/arduinoMI` también son MIT; no se incorpora código GPL.
