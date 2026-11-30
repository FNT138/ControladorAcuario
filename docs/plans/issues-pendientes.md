# Issues de Vertical Slices — `ControladorPeceraDistancia` (`FNT138/ControladorAcuario`)

> **Generado por:** Agente `gestor-issues`

| Issue | Vertical Slice | Estado | Conventional Commit Asignado |
| :---: | :--- | :---: | :--- |
| **#1** | `SLICE-01`: Detección No Bloqueante de Corte/Retorno 220V | Publicada | `feat(energia): detectar corte y retorno de 220v con retardo de estabilizacion (Closes #1)` |
| **#2** | `SLICE-02`: Fotoperíodo Diario (`RTC DS3231`) y Decisión Post-Corte | Publicada | `feat(fotoperiodo): evaluar ventana horaria rtc y decidir estado de luz post-corte (Closes #2)` |
| **#3** | `SLICE-03`: Secuenciador Infrarrojo (`IR TX`) y Clonador (`IR RX`) | Publicada | `feat(control-ir): implementar secuenciador ir no bloqueante y clonado de control (Closes #3)` |
| **#4** | `SLICE-04`: Cola Circular Offline (*Store-and-Forward*) y Telegram | Publicada | `feat(telemetria-cola): encolar eventos sin conexion y despachar a telegram al reconectar (Closes #4)` |
| **#5** | `SLICE-05`: Dosificador No Bloqueante de Emergencia en `ms` (~3 Pellets) | Publicada | `feat(alimentador): implementar dosificador no bloqueante en ms con cooldown y seguridad (Closes #5)` |
| **#6** | `SLICE-06`: Comandos Remotos `/alimentar`, `/alimentar_forzar` y `/calibrar_ms` | Publicada | `feat(alimentador-cmd): agregar comandos /alimentar y /calibrar_ms con telemetria (Closes #6)` |
| **#7** | `SLICE-07`: Medición de Voltaje y Porcentaje de Batería `18650` (`ADC` + `/bateria`) | Publicada | `feat(bateria): medir voltaje de celda 18650 y reportar porcentaje en /estado y /bateria (Closes #7)` |
| **#8** | `SLICE-08`: Refactor de Mensajes Telegram con Emojis, Formato Limpio y Menú Completo | Publicada | `refactor(mensajes): mejorar formato de alertas y respuestas telegram con emojis y cobertura total (Closes #8)` |
| **#9** | `SLICE-09`: Auto-Reconexión Wi-Fi No Bloqueante y Sincronización NTP Segura Post-Apagón | Publicada | `fix(conectividad): reconectar wifi automaticamente y proteger fotoperiodo hasta sincronizar ntp (Closes #9)` |
| **#10** | `SLICE-10`: Hardware Watchdog (`esp_task_wdt`), Comando `/reiniciar` y Motivo de Reset | Publicada | `feat(estabilidad): activar watchdog hardware 30s, comando /reiniciar y reporte de motivo de reset (Closes #10)` |
| **#11** | `SLICE-11`: Eliminación de Conflicto I2C (`GPIO 8/9`) y Cierre Seguro del Servo al Arrancar | Publicada | `fix(hardware): quitar conflicto i2c en gpio 8 y cerrar servo de forma segura al arrancar (Closes #11)` |
| **#12** | `SLICE-12`: Persistencia de Calibración en Flash (`NVS / Preferences`) | Publicada | `feat(persistencia): guardar horario, calibracion de servo y cam_ip en memoria flash nvs (Closes #12)` |
| **#13** | `SLICE-13`: Robustez de Telegram, Memoria Heap y Cámara (`/cmd@bot`, `sendPhoto`, `/foto_flash`) | Publicada | `fix(telegram-cam): soportar comandos @bot, validar escritura sendPhoto y asegurar apagado de flash (Closes #13)` |
