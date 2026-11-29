// Prueba / calibracion de servo 180 - ESP32-C3 SuperMini - Senal en GPIO 1
// PWM 50 Hz por hardware (LEDC). Rango SEGURO 800..2200 us.
// Monitor Serie 115200, "Nueva linea". Comandos:
//   i = izquierda (1000us)   c = centro (1500us)   d = derecha (2000us)
//   + / - = mover 25us       1350 (numero) = ir a ese pulso exacto
//   a = marcar ABIERTO       z = marcar CERRADO    p = probar dosis (abrir 350ms, cerrar, soltar)
//   s = soltar (sin senal, deja de zumbar)

const uint8_t PIN_SERVO = 1;
uint16_t gUs = 1500, gOpenUs = 1900, gClosedUs = 1100;

void writeUs(uint16_t us) {
  ledcWrite(PIN_SERVO, static_cast<uint32_t>(us) * 16384UL / 20000UL);
}

void go(uint16_t us) {
  gUs = constrain(us, 800, 2200);
  writeUs(gUs);
  Serial.print(F("-> Pulso: ")); Serial.print(gUs); Serial.println(F(" us"));
}

void setup() {
  Serial.begin(115200);
  ledcAttach(PIN_SERVO, 50, 14);
  writeUs(0);
  delay(1500);
  Serial.println(F("[SERVO-CAL] i/c/d, +/-, numero, a=abierto z=cerrado p=probar s=soltar"));
}

void loop() {
  if (!Serial.available()) return;
  char c = Serial.peek();
  if (c >= '0' && c <= '9') { go(Serial.parseInt()); return; }
  c = Serial.read();
  switch (c) {
    case 'i': go(1000); break;
    case 'c': go(1500); break;
    case 'd': go(2000); break;
    case '+': go(gUs + 25); break;
    case '-': go(gUs - 25); break;
    case 's': writeUs(0); Serial.println(F("-> Suelto (sin senal)")); break;
    case 'a': gOpenUs = gUs;   Serial.print(F("ABIERTO = "));  Serial.println(gOpenUs); break;
    case 'z': gClosedUs = gUs; Serial.print(F("CERRADO = ")); Serial.println(gClosedUs); break;
    case 'p':
      Serial.println(F("-> Dosis de prueba"));
      writeUs(gOpenUs); delay(350);
      writeUs(gClosedUs); delay(500);
      writeUs(0);
      Serial.print(F("Usar en Telegram: /servo_abierto ")); Serial.print(gOpenUs);
      Serial.print(F("  /servo_cerrado ")); Serial.println(gClosedUs);
      break;
  }
}
