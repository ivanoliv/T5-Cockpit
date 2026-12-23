/*
 * T5 — UART2 TX spammer (find the TxD2 pin on CON8 definitively)
 *
 * Continuously transmits "TXD2-P11\r\n" on UART2 (P1.1 @115200) as fast as
 * possible, and blinks the BLUE LED so you know it's alive. Keeps the ESP
 * powered. Probe each CON8 pin with the FTDI RX (GND on CON8 pin5): the pin
 * that streams "TXD2-P11" is the STC TxD2 — wire ESP WIFI_RX there, and wire
 * ESP WIFI_TX to the adjacent RxD2 (P1.0) pin.
 */
#include <8051.h>

__sfr __at (0x8E) AUXR;
__sfr __at (0xA2) P_SW1;
__sfr __at (0xC0) P4;
__sfr __at (0xC8) P5;
__sfr __at (0x9A) S2CON;
__sfr __at (0x9B) S2BUF;
__sfr __at (0xBA) P_SW2;
__sfr __at (0xD6) T2H;
__sfr __at (0xD7) T2L;

#define FOSC 22118400UL
#define BAUD2 115200UL
#define S2TI 0x02
#define S2REN 0x10
#define P5_ESP_ON 0xEF
#define P5_ESP_OFF 0xFF
#define LED_BLUE 0x40

static void uart2_init(void){
    unsigned int r;
    P_SW2 &= ~0x01;             /* P1.0/P1.1 */
    S2CON = S2REN;
    r=(unsigned int)(65536UL-FOSC/(4UL*BAUD2));
    T2L=(unsigned char)(r&0xFF); T2H=(unsigned char)(r>>8);
    AUXR&=~0x08; AUXR|=0x04; AUXR|=0x10;
}
static void e_putc(char c){ S2BUF=c; while(!(S2CON&S2TI)){} S2CON&=~S2TI; }
static void e_puts(const char *s){ while(*s) e_putc(*s++); }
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
    unsigned int n=0;
    P0=0x00; P1=0xFF; P2=0x1F; P3=0x03; P4=0xFF; P5=P5_ESP_OFF;
    delay_ms(200);
    esp_soft_on();
    uart2_init();

    for(;;){
        e_puts("TXD2-P11\r\n");
        if((++n & 0x3F)==0){ P2 ^= LED_BLUE; }   /* blink blue slowly */
        delay_ms(20);
    }
}
