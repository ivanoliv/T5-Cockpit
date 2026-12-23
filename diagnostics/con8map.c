/*
 * T5 — CON8 pin mapper
 *
 * Identifies which physical CON8 pin is P1.0 / P1.1 / P1.2 / P1.5, without
 * relying on the serial. Keeps the ESP powered (so the dashboard stays up) and
 * uses the BLUE LED (P2.6) as a blink-count code to announce which P1 pin is
 * being driven LOW. During each phase, exactly ONE P1 pin is driven LOW and all
 * others are HIGH — probe CON8 with a multimeter (black on known GND / CON8
 * pin5) and note which CON8 pin reads ~0 V during each phase:
 *
 *   1 blink  -> P1.0  (this is RxD2 — ESP WIFI_TX goes here)
 *   2 blinks -> P1.1  (this is TxD2 — ESP WIFI_RX goes here)
 *   3 blinks -> P1.2
 *   4 blinks -> P1.5
 *
 * After the blinks, the chosen pin is held LOW ~5 s (measurement window), then
 * the cycle advances to the next pin and repeats forever.
 */
#include <8051.h>

__sfr __at (0x8E) AUXR;
__sfr __at (0xA2) P_SW1;
__sfr __at (0xC0) P4;
__sfr __at (0xC8) P5;

#define P5_ESP_ON  0xEF
#define P5_ESP_OFF 0xFF
#define LED_BLUE   0x40   /* P2.6 */

#define M_P10 0x01
#define M_P11 0x02
#define M_P12 0x04
#define M_P15 0x20

static void delay_ms(unsigned int ms){ unsigned int i,j; for(i=0;i<ms;i++) for(j=0;j<1850;j++) __asm nop __endasm; }
static void ucount(unsigned char n){ volatile unsigned char k; while(n--){ for(k=0;k<3;k++){ __asm nop __endasm; } } }

static void esp_soft_on(void){
    unsigned int pass; unsigned char on;
    for(pass=0; pass<6; pass++)
        for(on=0; on<=200; on++){ unsigned char off=(unsigned char)(200-on);
            P5=P5_ESP_ON; ucount(on); P5=P5_ESP_OFF; ucount(off); }
    P5 = P5_ESP_ON;
}

/* blink blue LED n times (approx 250ms on / 250ms off) */
static void blink(unsigned char n){
    while(n--){
        P2 = 0x1F | LED_BLUE; delay_ms(250);
        P2 = 0x1F;            delay_ms(250);
    }
    delay_ms(400);   /* gap before the measurement window */
}

/* drive one P1 pin low (rest of P1 high), hold ~5s */
static void phase(unsigned char mask){
    P1 = (unsigned char)(0xFF & ~mask);
    delay_ms(5000);
    P1 = 0xFF;
    delay_ms(600);
}

void main(void)
{
    P0=0x00; P1=0xFF; P2=0x1F; P3=0x03; P4=0xFF; P5=P5_ESP_OFF;
    delay_ms(200);
    esp_soft_on();          /* keep ESP powered: dashboard stays up */

    for(;;){
        blink(1); phase(M_P10);   /* 1 blink => P1.0 (RxD2) */
        blink(2); phase(M_P11);   /* 2 blinks => P1.1 (TxD2) */
        blink(3); phase(M_P12);   /* 3 blinks => P1.2 */
        blink(4); phase(M_P15);   /* 4 blinks => P1.5 */
    }
}
