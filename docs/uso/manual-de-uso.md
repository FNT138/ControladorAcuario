# Manual de Uso y Funcionalidades — Controlador de Pecera a Distancia

> **Mantenido exclusivamente por:** Agente `documentador`

---

## 1. Funcionalidades Actuales

### Base
- **Control por Umbral No Bloqueante (`evaluateThreshold`):** Muestrea el sensor analógico usando `millis()` y activa la salida digital si la lectura iguala o supera el umbral configurado.

### SLICE-01: Detección No Bloqueante de Corte/Retorno 220V y Respaldo a Batería (Issue #1)
Implementado en [`include/controller.h`](../../include/controller.h) mediante `AppLogic::updateMainsPower()` y la máquina de estados `AppLogic::MainsStatus`:
- **Antirrebote de corte/retorno (`DEFAULT_MAINS_DEBOUNCE_MS = 500 ms`):**
  - Ignora microcortes de tensión menores a `500 ms`.
  - Si el pin `MAINS_SENSE` permanece en `LOW` durante `>= 500 ms`, pasa de `MAINS_OK` $\rightarrow$ `MAINS_DEBOUNCE_LOST` $\rightarrow$ `MAINS_LOST` y activa `onBatteryBackup = true`.
  - Cuando vuelve la energía `220V` (`HIGH`) durante `>= 500 ms`, pasa por `MAINS_DEBOUNCE_RESTORED` $\rightarrow$ `MAINS_RESTORING_WAIT` y desactiva `onBatteryBackup = false`.
- **Estabilización de lámpara post-corte (`DEFAULT_LAMP_BOOT_SETTLE_MS = 3000 ms`):**
  - Al retornar los `220V`, mantiene el estado `MAINS_RESTORING_WAIT` durante `3000 ms` sin bloquear el `loop()`, dando tiempo a que el receptor IR interno de la lámpara LED de la pecera inicialice.
  - Cumplidos los `3000 ms`, pasa a `MAINS_OK` y activa `postRestoreActionPending = true` para que los módulos de control horario/IR corrijan el estado de la lámpara.

### SLICE-02: Fotoperíodo Diario (`RTC DS3231`) y Decisión Automática Post-Corte (Issue #2)
Implementado en [`include/controller.h`](../../include/controller.h) mediante `isMinuteInWindow()`, `setPhotoperiodSchedule()` y `evaluatePhotoperiod()`:
- **Ventana horaria configurable (`0..1439` min desde medianoche):**
  - Horario por defecto: **`10:00` (`600`) a `18:00` (`1080`)**.
  - Soporta tanto ventanas **diurnas** (`startMin < endMin`, ej. `10:00–18:00`) como ventanas **nocturnas** que cruzan la medianoche (`startMin > endMin`, ej. `22:00–06:00`).
- **Resolución automática post-corte (`postRestoreActionPending == true`):**
  - Cuando vuelve la electricidad (`220V`) y finaliza el retardo de `3000 ms`, consulta la hora actual del `RTC DS3231` sin depender de Wi-Fi:
    - **Retorno diurno (dentro del fotoperíodo, ej. `14:30`):** decide `targetLampMode = LAMP_WHITE` para sacar la lámpara del modo multicolor automático tras el corte y fijarla en luz blanca.
    - **Retorno nocturno (fuera del fotoperíodo, ej. `03:00`):** decide `targetLampMode = LAMP_OFF` para apagar la lámpara inmediatamente.
- **Transiciones horarias diarias (`MAINS_OK`, `POLICY_AUTO_RTC`):**
  - Al cruzar la hora de inicio (ej. `09:59` $\rightarrow$ `10:00`) solicita `LAMP_WHITE`; al cruzar la hora de fin (ej. `17:59` $\rightarrow$ `18:00`) solicita `LAMP_OFF`.

### SLICE-03: Secuenciador Infrarrojo (`IR TX`) No Bloqueante y Clonador (`IR RX`) (Issue #3)
Implementado en [`include/controller.h`](../../include/controller.h) mediante `requestLampTransition()`, `stepIrSequencer()`, `startIrClone()` y `applyCapturedIrCode()`:
- **Secuencia no bloqueante de pulsos (`DEFAULT_IR_INTER_CMD_DELAY_MS = 250 ms`):**
  - Al solicitar **`LAMP_WHITE`**:
    1. `t = 0 ms`: emite `IR_CMD_ON` (`irCodes.codeOn`).
    2. `t = +250 ms`: emite `IR_CMD_WHITE` (`irCodes.codeWhite`).
    3. `t = +500 ms`: re-emite `IR_CMD_WHITE` por seguridad y actualiza `appliedLampMode = LAMP_WHITE`.
  - Al solicitar **`LAMP_OFF`**:
    1. `t = 0 ms`: emite `IR_CMD_OFF` (`irCodes.codeOff`).
    2. `t = +250 ms`: re-emite `IR_CMD_OFF` por seguridad y actualiza `appliedLampMode = LAMP_OFF`.
- **Clonador de Control Remoto Original (`IrCloneSlot`):**
  - Permite capturar los 3 botones del control original de la pecera (`ON`, `BLANCO`, `OFF`) desde el receptor `KY-022` y almacenarlos en `irCodes` (`codeOn`, `codeWhite`, `codeOff`) para su persistencia en `EEPROM` / `NVS`.

### SLICE-04: Cola Circular Offline (*Store-and-Forward*), Captura de Cámara y Envío a Telegram (Issue #4)
Implementado en [`include/controller.h`](../../include/controller.h) mediante `pushOfflineEvent()`, `popOfflineEvent()`, `dispatchNextQueuedEvent()` y `processRemoteCommand()`:
- **Cola Circular Estática (`OFFLINE_QUEUE_CAPACITY = 16` eventos en RAM fija):**
  - Almacena en orden cronológico los eventos (`EVT_POWER_LOST`, `EVT_POWER_RESTORED`, `EVT_LAMP_WHITE_APPLIED`, `EVT_LAMP_OFF_APPLIED`, `EVT_SCHEDULE_ON`, `EVT_SCHEDULE_OFF`, `EVT_PHOTO_REQUESTED`) junto con su marca horaria exacta del `RTC DS3231` (`timestampMinutes` `0..1439`), el modo de lámpara (`lampMode`) y la solicitud de fotografía (`photoRequested`).
  - **Sin pérdida durante cortes de luz o sin Wi-Fi:** Mientras `internetAvailable == false` (o `onBatteryBackup == true`), `dispatchNextQueuedEvent()` retiene los eventos en memoria. Si se superan los `16` eventos acumulados, el buffer circular sobrescribe el registro más antiguo e incrementa `queueOverwrites`.
  - **Despacho FIFO diferido:** Apenas vuelve el Wi-Fi doméstico y los `220V` están estables (`internetAvailable == true`), extrae y envía un evento por ciclo en orden FIFO (`TELEMETRY_DISPATCH_MS = 500 ms` en [`src/main.cpp`](../../src/main.cpp)) hacia el puente/Bot de Telegram.
- **Disparo de Cámara y Procesamiento de Comandos:**
  - Ante eventos relevantes o comandos `/foto`, activa `localCameraTriggerPending` para capturar una imagen local de la pecera (termómetro, filtro e iluminación) y procesa comandos de texto plano (`char[]`, `0 bytes` de `heap`) vía Telegram o Monitor Serie.

### SLICE-05: Dosificador de Emergencia por Tolva Calibrada en ms (`~3 pellets`) y Códigos IR Pre-cargados (Issue #5)
Implementado en [`include/controller.h`](../../include/controller.h) mediante `setFeederPulseDuration()`, `triggerEmergencyFeed()`, `stepFeeder()` y la máquina de estados `FeederStatus` (`FEEDER_IDLE` $\rightarrow$ `FEEDER_DISPENSING` $\rightarrow$ `FEEDER_COOLDOWN`):
- **Calibración no bloqueante en milisegundos (`DEFAULT_FEEDER_PULSE_MS = 350 ms`):**
  - Acciona el servomotor o motor DC de la tolva durante un pulso exacto con `millis()` (sin `delay()`). Al completar el pulso, incrementa `feedDispensedCount` y encola `EVT_FEED_DISPENSED` con `photoRequested = true` para confirmar visualmente la caída de los pellets.
- **3 Protecciones de Seguridad del Dosificador:**
  1. **Rango seguro (`50..2000 ms`):** `setFeederPulseDuration()` solo acepta pulsos entre `MIN_FEEDER_PULSE_MS (50 ms)` y `MAX_FEEDER_PULSE_MS (2000 ms)`.
  2. **Bloqueo automático en batería (`onBatteryBackup` / `MAINS_LOST`):** Si se corta la luz (`220V`), `triggerEmergencyFeed()` impide el disparo y `stepFeeder()` corta inmediatamente `feederOutputActive = false` para no drenar la celda `Sanyo UR18650ZT`.
  3. **Cooldown anti-doble disparo (`DEFAULT_FEEDER_COOLDOWN_MS = 60000 ms`):** Tras dispensar una ración, permanece `60 s` en `FEEDER_COOLDOWN` bloqueando reintentos accidentales (salvo anulación explícita con `forceIgnoreCooldown = true`).
- **Códigos IR NEC de 24 teclas pre-cargados:**
  - `initState()` carga por defecto los códigos universales del control de 24 teclas (`ON = 0xF7C03F`, `WHITE = 0xF7E01F`, `OFF = 0xF740BF`), listos para usar con LED IR reciclado + transistor `8050SS` sin necesidad de clonar primero.

### SLICE-06: Comandos Remotos de Alimentación y Calibración con Telemetría (Issue #6)
Implementado en [`src/controller.cpp`](../../src/controller.cpp) dentro de `AppLogic::processRemoteCommand()`:
- **Comandos de tolva desde Telegram / Serial:**
  - `/calibrar_ms <50..2000>`: ajusta la duración del pulso de dosificación (`feederPulseMs`).
  - `/alimentar`: dispara una ración respetando el bloqueo en batería y el cooldown de `60 s`.
  - `/alimentar_forzar`: dispara una ración ignorando el cooldown de `60 s` (mantiene el bloqueo obligatorio en batería) para pruebas rápidas de calibración en casa.
- **Telemetría ampliada en `/estado`:**
  - Añade `FEED_MS=<ms>` (duración calibrada actual) y `DOSIS=<N>` (`feedDispensedCount`, total de raciones entregadas).

### SLICE-07: Telemetría de Batería 18650 por ADC (`GPIO 0`) (Issue #7)
Implementado en [`include/controller.h`](../../include/controller.h) y [`src/controller.cpp`](../../src/controller.cpp) mediante `computeBatteryPercent()` y `updateBatteryReading()`:
- **Medición de tensión (`GPIO 0`, ADC1):** lee la celda `Sanyo UR18650ZT` (`TP4056 OUT+`) a través de un divisor resistivo simétrico (`2x 22kΩ`) y convierte la lectura a porcentaje (`3.00V = 0%` a `4.20V = 100%`).
- **Comando `/bateria` y telemetría en `/estado`:** muestra porcentaje, voltaje real y alerta si la carga cae por debajo de `20%`.

### SLICE-08: Refactor de Mensajes Telegram con Emojis, Tarjetas Multilínea y Cobertura Total de Comandos (Issue #8)
Implementado en [`src/controller.cpp`](../../src/controller.cpp) y [`src/main.cpp`](../../src/main.cpp):
- **Tarjetas multilínea claras para celular:** todas las alertas (arranque `[PECERA ONLINE]`, corte/retorno `220V`, eventos de luz, fotoperíodo, tolva, cámara y batería) y todas las respuestas de comandos se muestran con emojis semánticos, líneas cortas y sin tablas rotas ni códigos técnicos crudos.
- **Buffers UTF-8 ampliados y escape JSON seguro:** en ESP32-C3 el buffer de respuesta soporta `360 bytes` (`escaped[480]` / `payload[560]` en `sendTelegramMessage()`) con escape de `\n` y `"` para evitar mensajes truncados o errores JSON.
- **Cobertura completa de comandos:** `/estado`, `/bateria`, `/eventos`, `/cola`, `/foto`, `/foto_flash`, `/live`, `/cam_ip`, `/luz_on`, `/luz_blanca`, `/luz_off`, `/auto`, `/horario`, `/alimentar`, `/alimentar_forzar`, `/calibrar_ms`, `/servo_abierto`, `/servo_cerrado`, `/clonar_ir`, `/help` / `/ayuda`.

### SLICE-09: Auto-Reconexión Wi-Fi No Bloqueante y Sincronización NTP Segura (Issue #9)
Implementado en [`include/controller.h`](../../include/controller.h), [`src/controller.cpp`](../../src/controller.cpp) y [`src/main.cpp`](../../src/main.cpp):
- **Auto-reconexión Wi-Fi en `loop()`:** si se pierde la red o el ESP32 arranca antes que el router tras un apagón total, reintenta automáticamente sin bloquear (`30 s` con `220V`, `120 s` en batería para proteger la celda `18650`). Al reconectar avisa con `🟢 WI-FI RECONECTADO` y despacha la cola offline.
- **Protección de reloj (`clockSynced`):** si el ESP32 arranca de `0V` sin hora real (año `< 2024`), no dispara el fotoperíodo automático con la hora fallback `10:00 AM`; apenas sincroniza NTP, evalúa inmediatamente el horario real. Si solo se corta el Wi-Fi (con energía), el RTC interno mantiene la hora exacta sin interrupción.

### SLICE-10: Hardware Watchdog (`esp_task_wdt`), Comando `/reiniciar` y Motivo de Reset (Issue #10)
Implementado en [`src/controller.cpp`](../../src/controller.cpp) y [`src/main.cpp`](../../src/main.cpp):
- **Hardware Watchdog (`30 s`):** si el ESP32-C3 queda colgado por más de `30 s` en cualquier rutina de red/TLS, se reinicia automáticamente.
- **Comando `/reiniciar`:** permite forzar un reinicio limpio a distancia desde Telegram (`🔄 Reiniciando controlador de pecera...`).
- **Diagnóstico de arranque:** `🟢 PECERA EN LINEA` informa el motivo del último inicio (`Power-On`, `Watchdog`, `Brownout`, `/reiniciar`, `Boton RST`).

### SLICE-11: Eliminación de Conflicto I2C (`GPIO 8/9`) y Cierre Seguro del Servo al Arrancar (Issue #11)
Implementado en [`src/main.cpp`](../../src/main.cpp):
- **Sin conflicto I2C en ESP32-C3:** `Wire.begin()` y el polling de `DS3231` quedan restringidos a placas sin NTP (Arduino Nano), liberando por completo `GPIO 8` (LED onboard) y `GPIO 9` (botón `BOOT`).
- **Cierre seguro de tolva en `setup()`:** al iniciar o reiniciarse el ESP32, posiciona el servo en `servoClosedUs` durante `700 ms` y luego suelta la señal (`0`), evitando que el tubo de vitaminas pueda quedar boca abajo si hubo un reinicio en medio de una dosis.

### SLICE-12: Persistencia de Calibración en Flash (`NVS / Preferences`) (Issue #12)
Implementado en [`src/main.cpp`](../../src/main.cpp):
- **Memoria no volátil (`Preferences` namespace `"pecera"`):** guarda automáticamente en la Flash interna del ESP32 cada vez que se modifican por Telegram o Serial:
  - `/horario HH:MM HH:MM` (`scheduleStartMin`, `scheduleEndMin`)
  - `/calibrar_ms <50..2000>` (`feederPulseMs`)
  - `/servo_abierto <us>` y `/servo_cerrado <us>` (`servoOpenUs`, `servoClosedUs`)
  - `/cam_ip <ip>` (`gCamBaseUrl`)
- Al reiniciar o volver de un corte de energía, restaura automáticamente todos los valores antes de ejecutar el cierre seguro del servo.

### SLICE-13: Robustez de Telegram, Memoria y Cámara (`/cmd@bot`, `sendPhoto`, `/foto_flash`) (Issue #13)
Implementado en [`src/controller.cpp`](../../src/controller.cpp) y [`src/main.cpp`](../../src/main.cpp):
- **Comandos con `@NombreBot`:** normaliza automáticamente `/comando@MiBot` (y con argumentos, ej. `/horario@MiBot 09:00 19:00`) sin usar `heap` en la lógica pura.
- **Subida segura en `sendPhoto`:** valida el retorno de `client.write()` para abortar limpio si el socket se corta, alimentando el watchdog durante la transferencia.
- **Apagado garantizado del flash (`/foto_flash`):** reintenta hasta 3 veces `/disabletorch` para evitar dejar encendida la linterna del celular cámara.

---

## 2. Tabla de Pines por Placa (`SLICE-01` a `SLICE-06`)

| Señal / Función | ESP32-C3 SuperMini | ESP32 Clásico (NodeMCU-32S / DevKit) | Arduino Nano V3 | Notas Eléctricas |
| :--- | :---: | :---: | :---: | :--- |
| **`PIN_FEEDER`** (Tolva Servo / Motor DC) | **`GPIO 1`** | **`GPIO 25`** | **`D5`** | Excita servo o transistor NPN `8050SS`; potencia `+5V` tomada **antes de `D1` (`1N4007`)** |
| **`PIN_MAINS_SENSE`** (Detección 220V) | **`GPIO 3`** | **`GPIO 34`** *(solo entrada)* | **`D2`** *(INT0)* | Conectado al punto medio del divisor `10kΩ / 20kΩ` (`HIGH` ~`3.3V` = 220V OK, `LOW` `0V` = Corte) |
| **`RTC DS3231` — `SDA`** (Bus I2C `0x68`) | **`GPIO 6`** | **`GPIO 21`** | **`A4`** | Línea de datos I2C hacia el módulo `RTC DS3231` (`ZS-042` con pila `CR2032`) |
| **`RTC DS3231` — `SCL`** (Bus I2C `0x68`) | **`GPIO 7`** | **`GPIO 22`** | **`A5`** | Línea de reloj I2C hacia el módulo `RTC DS3231` |
| **Emisor IR `KY-005` (`TX` vía `2N2222`)** | **`GPIO 4`** | **`GPIO 4`** | **`D3`** *(PWM)* | A base del transistor `2N2222` con `R = 1kΩ`; LED IR a `5V` con `R = 100Ω` en colector |
| **Receptor IR `KY-022` (`RX` `38 kHz`)** | **`GPIO 5`** | **`GPIO 15`** | **`D4`** | Pin de datos (`DAT`/`S`) del receptor `VS1838B`; `VCC` a `3.3V` (ESP32) / `5V` (Nano) |
| **Alimentación `RTC DS3231` (`VCC`)** | `3.3V` | `3.3V` | `5V` | Alimentación lógica compatible con los niveles I2C de cada placa |
| **Alimentación principal `5V`** | Pin `5V` | Pin `5V` / `VIN` | Pin `5V` | Recibe `~4.7V–4.8V` desde los cátodos unidos de `D1` (USB 220V) y `D2` (Respaldo batería) |
| **Masa común (`GND`)** | `GND` | `GND` | `GND` | Compartida entre cargador 5V, `TP4056`, `MT3608`, divisor resistivo, `RTC`, etapa IR y placa |

---

## 3. Conexionado del Respaldo Híbrido (UR18650ZT + TP4056 + MT3608 + Diodos 1N5819/1N5822)

### A. Prueba Previa de Celdas `UR18650ZT`
1. Medir tensión en vacío con multímetro:
   - **$< 2.0\text{V}$:** Descartar (descarga profunda). Como alternativa sin litio, usar portapilas **`3x AA/AAA` (`4.5V`)** conectado directo al ánodo de `D2`.
   - **$2.5\text{V} - 4.2\text{V}$:** Recuperable. Cargar en el `TP4056` hasta que el LED indique carga completa (`4.20V`, sin calentarse) y verificar tras **24 horas** en reposo que conserve **$\ge 4.05\text{V}$**.

### B. Conexión Paso a Paso de la Etapa de Energía
1. **Cargador USB `5V` (220V) $\rightarrow$ Diodo `D1` y `TP4056`:**
   - Conectar `+5V` del cargador al **ánodo de `D1`** (`1N5819` para Nano, o `1N5822` de `3A` para ESP32). El **cátodo de `D1`** va al bus `5V` del microcontrolador.
   - En paralelo (tomado **antes** de `D1`), conectar `+5V` al terminal **`IN+`** del módulo `TP4056` (versión de **6 terminales** con chip de protección `DW01A`) y `GND` a **`IN-`**.
2. **Celda `UR18650ZT` $\rightarrow$ `TP4056` (`B+` / `B-`):**
   - Conectar el polo positivo de la celda (o celdas en paralelo) a **`B+`** y el negativo a **`B-`** del `TP4056`, respetando estrictamente la polaridad.
3. **Elevador `MT3608` $\rightarrow$ `TP4056` (`OUT+` / `OUT-`) y Diodo `D2`:**
   - Conectar **`OUT+`** del `TP4056` al terminal **`IN+`** del step-up `MT3608`, y **`OUT-`** del `TP4056` a **`IN-`** del `MT3608`.
   - **Calibración previa:** Antes de conectar el microcontrolador, ajustar el potenciómetro del `MT3608` midiendo con multímetro hasta fijar **`4.8V`** estables en su salida (`VOUT+`/`VOUT-`).
   - Conectar `VOUT+` del `MT3608` al **ánodo de `D2`** (`1N5819` o `1N5822` para ESP32). Unir el **cátodo de `D2`** con el **cátodo de `D1`** en el pin `5V` de la placa.
   - *(Recomendado en ESP32)*: Colocar un capacitor electrolítico de **`470µF`** entre `5V` y `GND` del microcontrolador para absorber picos de transmisión Wi-Fi.
4. **Detector de Corte 220V (Divisor Resistivo):**
   - Tomar el nodo de `+5V` **antes del ánodo de `D1`** (así `D1` impide que la batería retroalimente el sensor durante un corte).
   - Conectar **`R1 = 10kΩ`** entre ese nodo `+5V` y `PIN_MAINS_SENSE` (`GPIO 3` / `GPIO 34` / `D2`).
   - Conectar **`R2 = 20kΩ`** entre `PIN_MAINS_SENSE` y `GND`. Esto reduce los `5.0V` a **`~3.33V`** seguros para las entradas de `3.3V` del ESP32 y suficientes como `HIGH` lógico en Arduino Nano.

```text
[Cargador USB 220V (5V)] ──┬──► [Ánodo D1 (1N5819/1N5822)] ──► [Cátodo D1] ──┬──► Pin 5V Placa (+ Cap 470µF en ESP32)
                           │                                                 │
                           ├──► [R1 10kΩ] ──┬──► PIN_MAINS_SENSE             │
                           │                └──► [R2 20kΩ] ──► GND           │
                           │                                                 │
                           └──► [IN+ TP4056] (6 pines)                       │
                                 │        │                                  │
                     [Celda UR18650ZT]  [OUT+/OUT- TP4056]                   │
                      (en B+ / B-)        │                                  │
                                     [MT3608 (4.8V)] ──► [Ánodo D2] ─────────┘
```

---

## 4. Etapa Infrarroja (`KY-005` + `2N2222` y `KY-022`) y Clonado de Control Remoto

### A. Conexionado del Emisor IR `KY-005` con Transistor `2N2222` (Amplificador de Alcance)
Para triplicar el alcance hacia el receptor de la pecera y proteger el pin GPIO:
1. Conectar el pin de salida IR (`GPIO 4` en ESP32-C3 / ESP32 o `D3` en Arduino Nano) a una **resistencia de base `R_B = 1kΩ`**, y el otro extremo a la **Base (`B`)** del transistor NPN **`2N2222`**.
2. Conectar el **Emisor (`E`)** del `2N2222` directamente a **`GND`**.
3. Conectar el terminal positivo (`+` / ánodo) del LED emisor `KY-005` (`940nm`) a **`5V`** a través de una **resistencia limitadora de colector `R_C = 100Ω`**.
4. Conectar el terminal negativo (`-` / cátodo) del `KY-005` al **Colector (`C`)** del `2N2222`.

```text
[Pin IR TX: GPIO 4 / D3] ──► [R_B 1kΩ] ──► Base (2N2222)
                                              │
[Pin 5V] ──► [R_C 100Ω] ──► [Ánodo KY-005] ──► [Cátodo KY-005] ──► Colector (2N2222)
                                                                       │
                                                                   Emisor ──► GND
```

### B. Conexionado del Receptor IR `KY-022` (`VS1838B 38 kHz`)
1. `VCC` del `KY-022` $\rightarrow$ **`3.3V`** (ESP32-C3 / ESP32) o **`5V`** (Arduino Nano).
2. `GND` del `KY-022` $\rightarrow$ **`GND`**.
3. `DAT` / `S` del `KY-022` $\rightarrow$ **`GPIO 5`** (ESP32-C3 SuperMini), **`GPIO 15`** (ESP32 Clásico) o **`D4`** (Arduino Nano).

### C. Secuencia de Pulsos IR TX y Procedimiento de Clonado de los 3 Botones
- **Secuencia automática no bloqueante (`250 ms` entre pulsos):**
  - **Modo `LAMP_WHITE`:** emite `IR_CMD_ON` (`t = 0 ms`) $\rightarrow$ `IR_CMD_WHITE` (`t = +250 ms`) $\rightarrow$ `IR_CMD_WHITE` (`t = +500 ms`) para garantizar que la lámpara salga del modo multicolor y quede fija en luz blanca.
  - **Modo `LAMP_OFF`:** emite doble pulso `IR_CMD_OFF` (`t = 0 ms` y `t = +250 ms`) para asegurar el apagado completo.
- **Cómo clonar los 3 botones del control remoto original:**
  1. **Botón `ON`:** Activar el slot `CLONE_WAIT_ON` mediante `startIrClone(state, CLONE_WAIT_ON)`, apuntar el control original de la pecera a `~10 cm` del receptor `KY-022` y presionar **`ON`**. Al recibirse un código válido (`!= 0`), `applyCapturedIrCode()` lo guarda en `irCodes.codeOn` y vuelve a `CLONE_NONE`.
  2. **Botón `WHITE` (Luz Blanca):** Activar `CLONE_WAIT_WHITE` y presionar el botón de **luz blanca (`WHITE`)** en el control original; se almacena en `irCodes.codeWhite`.
  3. **Botón `OFF`:** Activar `CLONE_WAIT_OFF` y presionar **`OFF`** en el control original; se almacena en `irCodes.codeOff`.
  4. Una vez capturados los 3 códigos, quedan guardados en memoria no volátil (`EEPROM` en Nano / `NVS` en ESP32) para sobrevivir a cortes de energía.

---

## 5. Cola Offline (*Store-and-Forward*) y Comandos Remotos (Telegram / Serial)

### A. Funcionamiento de la Cola Circular (`16` Eventos en RAM Estática)
- Ante un corte de `220V`, el router Wi-Fi doméstico se apaga y el sistema queda sin salida a internet (`internetAvailable == false`).
- Todos los sucesos (`EVT_POWER_LOST`, `EVT_POWER_RESTORED`, `EVT_LAMP_WHITE_APPLIED`, `EVT_LAMP_OFF_APPLIED`, `EVT_SCHEDULE_ON`, `EVT_SCHEDULE_OFF`, `EVT_PHOTO_REQUESTED`) se encolan en `eventQueue` con la hora exacta (`0..1439` min) del `RTC DS3231`.
- Al regresar los `220V` y restablecerse el Wi-Fi (`internetAvailable == true`), `dispatchNextQueuedEvent()` vacía la cola en orden cronológico **FIFO** (un evento cada `500 ms` por el puerto serie/puente `[TELEGRAM-TX]`) sin perder el historial ocurrido durante el apagón.

### B. Tabla de Comandos Remotos (Bot de Telegram / Monitor Serie a `115200 baudios`)

| Comando | Origen | Acción en el Controlador | Respuesta / Efecto |
| :--- | :---: | :--- | :--- |
| **`/estado`** | Telegram / Serial | Consulta estado general y telemetría de tolva | Devuelve `220V:OK\|CORTE LUZ:BLANCA\|OFF COLA:<N> FEED_MS=<ms> DOSIS=<N>` |
| **`/cola`** | Telegram / Serial | Consulta la cola *Store-and-Forward* | Devuelve `PENDIENTES:<N> OVERWRITES:<M>` |
| **`/foto`** | Telegram / Serial | Encola `EVT_PHOTO_REQUESTED` con hora RTC | Activa `localCameraTriggerPending` (`[CAM-TRIGGER]`) y responde `OK: Foto solicitada` |
| **`/calibrar_ms <50..2000>`** | Telegram / Serial | Ajusta duración del pulso del dosificador (`feederPulseMs`) | Responde `OK: Pulso alimentador calibrado` (o `ERR: Rango permitido 50..2000 ms`) |
| **`/alimentar`** | Telegram / Serial | Dispara una ración respetando bloqueo en batería y cooldown `60 s` | Responde `OK: Alimentando (~3 pellets)` (o `ERR: Alimentador bloqueado (bateria/cooldown)`) |
| **`/alimentar_forzar`** | Telegram / Serial | Dispara una ración ignorando el cooldown `60 s` (mantiene bloqueo en batería) | Responde `OK: Alimentacion forzada (~3 pellets)` (ideal para calibración en casa) |
| **`/luz_blanca`** | Telegram / Serial | Pasa a `POLICY_MANUAL_OVERRIDE` y solicita `LAMP_WHITE` | Dispara la secuencia IR `ON -> WHITE -> WHITE` (`250 ms`) |
| **`/luz_off`** | Telegram / Serial | Pasa a `POLICY_MANUAL_OVERRIDE` y solicita `LAMP_OFF` | Dispara la secuencia IR doble `OFF -> OFF` (`250 ms`) |
| **`/auto`** | Telegram / Serial | Restaura `POLICY_AUTO_RTC` y evalúa el `RTC DS3231` | Ajusta automáticamente la lámpara según la ventana horaria configurada |
| **`/horario HH:MM HH:MM`** | Telegram / Serial | Configura inicio y fin del fotoperíodo (ej. `/horario 09:30 19:00`) | Actualiza `scheduleStartMin` / `scheduleEndMin` y responde `OK: Horario actualizado` |
| **`/clonar_ir`** | Telegram / Serial | Inicia el asistente de captura IR (`CLONE_WAIT_ON`) | Espera los botones `ON`, `WHITE` y `OFF` en el receptor `KY-022` |
| **`/net_on`** | Serial / Puente | Habilita el estado de conectividad (`gBridgeInternetReady = true`) | Reanuda el despacho FIFO de eventos acumulados hacia Telegram |
| **`/net_off`** | Serial / Puente | Indica pérdida de salida a internet (`gBridgeInternetReady = false`) | Activa retención *Store-and-Forward* sin descartar eventos |

---

## 6. Vínculo con Celular Android sin SIM (*IP Webcam* + Hotspot Local + Telegram)

El sistema aprovecha un **celular Android sin tarjeta SIM** enchufado permanentemente a su cargador original, apuntando a la pecera para supervisar visualmente el **termómetro analógico, el chorro del filtro y el color real de la lámpara**:

1. **Operación normal (con `220V` y Wi-Fi doméstico):**
   - El celular corre la app ***IP Webcam*** conectada al Wi-Fi de la casa (`http://<ip>:8080/shot.jpg`).
   - El controlador (vía **ESP32 Wi-Fi** o **Arduino Nano** + puente/Bluetooth `HC-05`) solicita capturas ante cada evento o comando `/foto` y envía las notificaciones e imágenes en tiempo real al Bot de Telegram.
2. **Durante un corte de luz (`220V` caídos, sin router doméstico):**
   - El controlador continúa funcionando con la celda `UR18650ZT` + `TP4056` + `MT3608` y registra cada cambio en la cola circular con su timestamp del `RTC DS3231`.
   - El celular (respaldado por su propia batería interna) habilita su **Hotspot Wi-Fi local (sin internet)** o vínculo directo con el controlador, permitiendo disparar y guardar localmente las fotografías (`[CAM-TRIGGER]`) durante el apagón.
3. **Retorno de `220V` y reconexión del Wi-Fi doméstico:**
   - Tras los `3000 ms` de estabilización de la lámpara, el controlador la fija en `LAMP_WHITE` (si es de día) o `LAMP_OFF` (si es de noche), captura la foto de verificación y, al detectarse nuevamente internet (`internetAvailable == true`), despacha en orden FIFO todos los eventos almacenados y sus fotos hacia **Telegram**.

---

## 7. Dosificador de Emergencia (`SLICE-05`) y Etapa IR con Componentes Reciclados

### A. Conexionado del Alimentador (Servomotor 3 Cables o Motor DC 2 Cables)
**Regla crítica de energía:** La alimentación positiva (`+5V`) del alimentador se toma **siempre antes del diodo `D1` (`1N4007`)**, directo desde la salida del cargador USB `220V`. De este modo, si se corta la luz, la tolva nunca consume energía de la celda `Sanyo UR18650ZT`.

- **Opción 1 — Servomotor de 3 cables (ej. SG90 / MG90S):**
  - **Señal (naranja/amarillo):** al pin `PIN_FEEDER` (`GPIO 1` en ESP32-C3 SuperMini, `GPIO 25` en ESP32 clásico o `D5` en Arduino Nano).
  - **VCC (rojo):** al nodo `+5V` **antes del diodo `D1` (`1N4007`)**.
  - **GND (marrón/negro):** a **`GND`** común.
- **Opción 2 — Motor DC de 2 cables + Transistor NPN `8050SS`:**
  - `PIN_FEEDER` (`GPIO 1` / `GPIO 25` / `D5`) $\rightarrow$ resistencia de base (ej. `1kΩ` o `4.5kΩ`) $\rightarrow$ **Base** del **`8050SS`**.
  - **Emisor** del `8050SS` $\rightarrow$ **`GND`**.
  - **Motor DC:** un terminal al nodo `+5V` **antes del diodo `D1` (`1N4007`)** y el otro al **Colector** del `8050SS`, colocando un diodo **`1N4007` en antiparalelo** (cátodo a `+5V`, ánodo al colector) como protección contra picos inductivos.

```text
[+5V Cargador 220V (ANTES de D1 1N4007)] ──┬──► [Ánodo D1 1N4007] ──► Bus 5V Placa
                                           │
   Opción Servo (3 cables): VCC (Rojo) ◄───┤   Señal ◄── PIN_FEEDER (GPIO 1 / GPIO 25 / D5)
                                           │
   Opción Motor DC + 8050SS:               └──► [+ Motor DC] ──► [- Motor DC] ──► Colector (8050SS)
                                                (con 1N4007 en antiparalelo)          ▲
                                                PIN_FEEDER ──► [R base] ──► Base ─────┘ (Emisor ──► GND)
```

### B. Las 3 Protecciones de Seguridad del Dosificador
1. **Rango de pulso calibrado (`50..2000 ms`, default `350 ms`):** `setFeederPulseDuration()` rechaza valores fuera de `50..2000 ms` para evitar sobrealimentar la pecera (`~3 pellets` por pulso en `350 ms`).
2. **Bloqueo automático en batería (`onBatteryBackup` / `MAINS_LOST`):** `triggerEmergencyFeed()` rechaza el disparo y `stepFeeder()` desactiva `feederOutputActive` si hay corte de `220V`, protegiendo la celda `Sanyo UR18650ZT`.
3. **Cooldown anti-doble disparo (`60 s`):** Tras completar el pulso (`EVT_FEED_DISPENSED`), el sistema entra `60000 ms` en `FEEDER_COOLDOWN` ignorando disparos repetidos accidentales (salvo `forceIgnoreCooldown = true`).

### C. Etapa IR con LED Reciclado + `8050SS` + `22kΩ`/`4.5kΩ` + `1N4007` y Códigos Pre-cargados
- **Códigos NEC universales pre-cargados (control remoto de 24 teclas):**
  - **`ON`:** `0xF7C03F` (`0x00F7C03F`)
  - **`WHITE`:** `0xF7E01F` (`0x00F7E01F`)
  - **`OFF`:** `0xF740BF` (`0x00F740BF`)
- **Variante económica con componentes reciclados:**
  - En lugar del módulo `KY-005` + `2N2222`, puede usarse un **LED IR reciclado** accionado por un transistor **`8050SS`** desde `GPIO 4` / `D3`, junto con resistencias disponibles de **`22kΩ` / `4.5kΩ`** (para adaptación de base/divisor de entrada) y diodos **`1N4007`** en la etapa de aislamiento de alimentación.

### D. Procedimiento de Calibración en Casa con un Platito (~3 Pellets de Fondo)
Antes de instalar el dosificador sobre la pecera, calibrar la cantidad exacta de alimento sobre una superficie limpia:
1. **Preparación:** Cargar la tolva con los **pellets de fondo** y colocar un **platito seco** debajo de la boca de salida del servomotor o motor DC (con el cargador `220V` conectado).
2. **Primer ensayo con el valor por defecto (`350 ms`):** Enviar **`/alimentar_forzar`** por Telegram o Monitor Serie (`115200 baudios`) para probar la caída sin esperar los `60 s` de cooldown y contar cuántos pellets cayeron en el platito.
3. **Ajuste fino con `/calibrar_ms <50..2000>`:**
   - Si cayeron **menos de 3 pellets** (o ninguno), subir el pulso, por ejemplo: `/calibrar_ms 450`.
   - Si cayeron **más de 3 pellets**, bajar el pulso, por ejemplo: `/calibrar_ms 250`.
4. **Repetición hasta lograr 3 pellets exactos:** Volver a enviar **`/alimentar_forzar`** (vaciando el platito entre intentos) y ajustar con `/calibrar_ms` en pasos de `25–50 ms` hasta que caigan **exactamente 3 pellets de fondo** de forma consistente.
5. **Verificación final de telemetría:** Enviar **`/estado`** para confirmar que `FEED_MS=<ms>` muestra el tiempo calibrado final y `DOSIS=<N>` refleja los disparos realizados; a partir de ese momento usar siempre **`/alimentar`** para respetar la protección de cooldown de `60 s`.

---

## 8. Puesta en Marcha y Verificación
1. Verificar con multímetro que sin cargador USB (`220V` desconectado) el pin `MAINS_SENSE` marque `0V`, el alimentador (`+5V` antes de `D1`) quede sin tensión y la placa siga encendida desde la batería (`TP4056` + `MT3608` + `D2`).
2. Abrir el monitor serie a **`115200 baudios`** para verificar `[BOOT] ControladorPeceraDistancia - SLICE-05 Inicializado`, la hora del `RTC DS3231` y las transiciones IR/energía/tolva.
3. Probar la cola offline enviando `/net_off`, ejecutando `/foto` y desconectando/reconectando el cargador `5V`, y luego enviar `/net_on` para observar el despacho FIFO por `[TELEGRAM-TX]`.

