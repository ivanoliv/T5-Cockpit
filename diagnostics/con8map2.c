/*
 * T5 — CON8 mapper v2 (color-coded, no blink counting)
 *
 * Alternates between driving P1.0 and P1.1 LOW, using a solid colored LED to
 * say which is active. Probe CON8 (black on CON8 pin5 = GND) and note which
 * CON8 pin reads ~0 V under each color:
 *
 *   RED  LED solid (P2.5)  -> P1.0 is LOW  => that CON8 pin = P1.0 (RxD2, gets ESP WIFI_TX)
 *   GREEN LED solid (P2.7) -> P1.1 is LOW  => that CON8 pin = P1.1 (TxD2, gets ESP WIFI_RX)
 *
 * Each phase lasts ~6 s. ESP stays powered so the dashboard remains up.
 */
#include <8051.h>

__sfr __at (0x8E) AUXR;
__sfr __at (0xA2) P_SW1;
__sfr __at (0xC0) P4;
__sfr __at (0xC8) P5;

#define P5_ESP_ON  0xEF
#define P5_ESP_OFF 0xFF
#define LED_RED    0x20   /* P2.5 */
#define LED_GREEN  0x80   /* P2.7 */

#define M_P10 0x01
#define M_P11 0x02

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
    P0=0x00; P1=0xFF; P2=0x1F; P3=0x03; P4=0xFF; P5=P5_ESP_OFF;
    delay_ms(200);
    esp_soft_on();

    for(;;){
        /* RED = P1.0 low */
        P2 = 0x1F | LED_RED;
        P1 = (unsigned char)(0xFF & ~M_P10);
        delay_ms(6000);

        /* brief all-high gap, LEDs off */
        P2 = 0x1F; P1 = 0xFF;
        delay_ms(800);

        /* GREEN = P1.1 low */
        P2 = 0x1F | LED_GREEN;
        P1 = (unsigned char)(0xFF & ~M_P11);
        delay_ms(6000);

        P2 = 0x1F; P1 = 0xFF;
        delay_ms(800);
    }
}
