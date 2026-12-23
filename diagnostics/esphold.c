/*
 * T5 / STC15L2K32S2 — "ESP hold" helper
 *
 * Does ONE job: soft-start the ESP8266 (P5.4 active-low, anti-brownout ramp)
 * and hold it powered forever, so you can talk to the ESP directly via the
 * WIFI_TX / WIFI_RX / WIFI_GND header with a USB-TTL adapter.
 *
 * The blue LED (P2.6) blinks ~1 Hz to show the STC is alive and holding power.
 * The STC does NOT touch UART2, so it won't interfere with your probing.
 *
 * Probe the ESP: FTDI RX <- WIFI_TX, FTDI TX -> WIFI_RX, GND <-> WIFI_GND.
 *   - Read boot ROM banner at 74880 8N1 (power-cycle the board to see it).
 *   - Then try 115200 8N1 and type "AT" + Enter -> expect "OK".
 */
#include <8051.h>

__sfr __at (0x8E) AUXR;
__sfr __at (0xA2) P_SW1;
__sfr __at (0xC0) P4;
__sfr __at (0xC8) P5;

#define P5_ESP_ON  0xEF
#define P5_ESP_OFF 0xFF
#define LED_BLUE   0x40   /* P2.6 */

static void delay_ms(unsigned int ms){ unsigned int i,j; for(i=0;i<ms;i++) for(j=0;j<1850;j++) __asm nop __endasm; }
static void ucount(unsigned char n){ volatile unsigned char k; while(n--){ for(k=0;k<3;k++){ __asm nop __endasm; } } }

static void esp_soft_on(void){
    unsigned int pass; unsigned char on;
    for(pass=0; pass<6; pass++)
        for(on=0; on<=200; on++){ unsigned char off=(unsigned char)(200-on);
            P5=P5_ESP_ON; ucount(on); P5=P5_ESP_OFF; ucount(off); }
    P5 = P5_ESP_ON;
}

void main(void)
{
    /* keep all peripherals safe/off: relay off, buzzer off, LEDs off */
    P0=0x00; P1=0xFF; P2=0x1F; P3=0x03; P4=0xFF; P5=P5_ESP_OFF;

    delay_ms(200);
    esp_soft_on();        /* power the ESP and hold */

    for(;;){
        P2 = 0x1F | LED_BLUE;   /* blue on */
        delay_ms(500);
        P2 = 0x1F;              /* blue off */
        delay_ms(500);
        P5 = P5_ESP_ON;         /* re-assert ESP power each loop */
    }
}
