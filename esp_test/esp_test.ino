/*
 * Minimal NO-WIFI test — isolates brownout(WiFi) vs flash/power issues.
 * Prints a heartbeat on Serial at 74880 (same as ROM boot, easy to read).
 * If this runs stable (clean incrementing counter, no resets), the ESP and
 * power are fine and the boot-loop is specifically the WiFi radio inrush.
 */
void setup() {
  Serial.begin(74880);
  delay(100);
  Serial.println();
  Serial.println("=== ESP NOWIFI TEST: if you see a clean counter, power is OK ===");
}

unsigned long n = 0;
void loop() {
  Serial.print("HELLO ");
  Serial.println(n++);
  delay(500);
}
