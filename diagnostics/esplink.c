/*
 * T5 / STC15L2K32S2 — ESP link finder (soft-start + pin/baud sweep)
 *
 * Energy problem solved via soft-start on P5.4. Now find HOW the ESP talks:
 * sweeps UART2 over {P1.0/P1.1, P4.6/P4.7} x {74880,115200,57600,38400,9600},
 * powering the ESP (soft-start) once per pin-pair, poking "AT\r\n", and
 * echoing whatever arrives to the UART1 debug console (9600). The combo that
 * yields readable "ready"/"OK"/boot text is the ESP's real UART + baud.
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
#define BAUD1 9600UL
#define S2RI 0x01
#define S2TI 0x02
#define S2REN 0x10
#define P5_ESP_ON 0xEF
#define P5_ESP_OFF 0xFF

static void uart1_init(void){
    P_SW1 &= 0x3F; SCON=0x50; PCON&=0x7F;
    TMOD&=0x0F; TMOD|=0x20; AUXR|=0x40; AUXR&=~0x01;
    TH1=TL1=(unsigned char)(256UL-FOSC/(32UL*BAUD1)); TR1=1; TI=1;
}
static void u1_putc(char c){ while(!TI){} TI=0; SBUF=c; }
static void u1_puts(const char *s){ while(*s) u1_putc(*s++); }
static void u1_dec(unsigned int v){ char b[5]; signed char i=0; if(!v){u1_putc('0');return;} while(v){b[i++]='0'+v%10;v/=10;} while(i--) u1_putc(b[i]); }

/* configure UART2: pins (0=P1.0/1, 1=P4.6/7) and baud via Timer2 (1T) */
static void uart2_set(unsigned char alt_pins, unsigned long baud){
    unsigned int reload;
    if(alt_pins) P_SW2 |= 0x01; else P_SW2 &= ~0x01;
    S2CON = S2REN;
    reload = (unsigned int)(65536UL - FOSC/(4UL*baud));
    T2L = (unsigned char)(reload & 0xFF);
    T2H = (unsigned char)(reload >> 8);
    AUXR &= ~0x08; AUXR |= 0x04; AUXR |= 0x10;
}
static void u2_putc(char c){ S2BUF=c; while(!(S2CON & S2TI)){} S2CON &= ~S2TI; }
static void u2_puts(const char *s){ while(*s) u2_putc(*s++); }

static void delay_ms(unsigned int ms){ unsigned int i,j; for(i=0;i<ms;i++) for(j=0;j<1850;j++) __asm nop __endasm; }
static void ucount(unsigned char n){ volatile unsigned char k; while(n--){ for(k=0;k<3;k++){ __asm nop __endasm; } } }

static void esp_soft_on(void){
    unsigned int pass; unsigned char on;
    for(pass=0; pass<6; pass++)
        for(on=0; on<=200; on++){ unsigned char off=(unsigned char)(200-on);
            P5=P5_ESP_ON; ucount(on); P5=P5_ESP_OFF; ucount(off); }
    P5 = P5_ESP_ON;
}
static void esp_off(void){ P5 = P5_ESP_OFF; }

static const unsigned long bauds[5] = { 74880UL, 115200UL, 57600UL, 38400UL, 9600UL };
static const char *baudnames[5] = { "74880", "115200", "57600", "38400", "9600" };

/* listen window: echo bytes to UART1, poke AT midway, return byte count */
static unsigned int listen(unsigned int ms, unsigned char poke){
    unsigned int i, n=0;
    for(i=0;i<ms;i++){
        unsigned char g;
        for(g=0; g<60; g++){ if(S2CON & S2RI){ char c=S2BUF; S2CON&=~S2RI; u1_putc(c); if(n<65000)n++; } }
        if(poke && i==(ms/3)) u2_puts("AT\r\n");
        delay_ms(1);
    }
    return n;
}

void main(void)
{
    unsigned char pins, bi;
    unsigned int n;

    P0=0x00; P1=0xFF; P2=0x1F; P3=0x03; P4=0xFF; esp_off();
    uart1_init();
    u1_puts("\r\n\r\n#### ESP LINK FINDER ####\r\n");

    for(;;){
        for(pins=0; pins<2; pins++){
            u1_puts("\r\n==== UART2 pins = ");
            u1_puts(pins ? "P4.6/P4.7" : "P1.0/P1.1");
            u1_puts(" : soft-starting ESP ====\r\n");

            esp_off(); delay_ms(300);
            /* catch ROM boot: set 74880 first, then soft-start */
            uart2_set(pins, 74880UL);
            esp_soft_on();
            u1_puts("-- boot @74880 (300ms) --\r\n");
            n = listen(300, 0);
            u1_puts("   bytes="); u1_dec(n); u1_puts("\r\n");

            for(bi=0; bi<5; bi++){
                uart2_set(pins, bauds[bi]);
                u1_puts("-- @"); u1_puts(baudnames[bi]); u1_puts(" +AT (350ms) --\r\n");
                n = listen(350, 1);
                u1_puts("   bytes="); u1_dec(n); u1_puts("\r\n");
            }
            esp_off(); delay_ms(200);
        }
        u1_puts("\r\n==== sweep complete ====\r\n");
        delay_ms(1500);
    }
}
