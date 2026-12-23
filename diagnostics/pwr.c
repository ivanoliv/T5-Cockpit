/*
 * T5 / STC15L2K32S2 — ESP power/brownout probe
 *
 * Phase A: ESP OFF, print banner + heartbeat for 3s over UART1 (proves the
 *          STC runs fine and the debug UART works with the ESP unpowered).
 * Phase B: turn ESP ON (P5.4=0) and immediately stream a heartbeat counter.
 *          If the STC browns out, the counter restarts from 0 / banner
 *          reappears => power supply can't hold the ESP's inrush.
 *          If it keeps counting past boot (~300ms) and we see ESP bytes on
 *          UART2, the rail is fine.
 *
 * UART1 debug = 9600 on P3.0/P3.1. UART2 (ESP) = 115200, tries P1.0/P1.1.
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
#define BAUD2 115200UL
#define S2RI 0x01
#define S2TI 0x02
#define S2REN 0x10

static void uart1_init(void){
    P_SW1 &= 0x3F; SCON=0x50; PCON&=0x7F;
    TMOD&=0x0F; TMOD|=0x20; AUXR|=0x40; AUXR&=~0x01;
    TH1=TL1=(unsigned char)(256UL-FOSC/(32UL*BAUD1)); TR1=1; TI=1;
}
static void u1_putc(char c){ while(!TI){} TI=0; SBUF=c; }
static void u1_puts(const char *s){ while(*s) u1_putc(*s++); }
static void u1_dec(unsigned int v){ char b[5]; signed char i=0; if(!v){u1_putc('0');return;} while(v){b[i++]='0'+v%10;v/=10;} while(i--) u1_putc(b[i]); }

static void uart2_init(void){
    P_SW2 &= ~0x01;            /* P1.0/P1.1 */
    S2CON = S2REN;
    { unsigned int r=(unsigned int)(65536UL-FOSC/(4UL*BAUD2)); T2L=(unsigned char)(r&0xFF); T2H=(unsigned char)(r>>8); }
    AUXR &= ~0x08; AUXR |= 0x04; AUXR |= 0x10;
}

static void delay_ms(unsigned int ms){ unsigned int i,j; for(i=0;i<ms;i++) for(j=0;j<1850;j++) __asm nop __endasm; }

static void esp_on(void){ P5 = 0xEF; }
static void esp_off(void){ P5 = 0xFF; }

void main(void)
{
    unsigned int t, nrx;

    P0=0x00; P1=0xFF; P2=0x1F; P3=0x03; P4=0xFF;
    esp_off();                 /* keep ESP OFF at start */
    uart1_init();
    uart2_init();

    /* Phase A: prove STC + UART run with ESP OFF */
    u1_puts("\r\n\r\n#### POWER PROBE boot ####\r\n");
    u1_puts("Phase A: ESP OFF, heartbeat 3s (should count 0..~30 smoothly)\r\n");
    for(t=0; t<30; t++){ u1_puts("A heartbeat "); u1_dec(t); u1_puts("\r\n"); delay_ms(100); }

    /* Phase B: turn ESP ON and watch */
    u1_puts("\r\nPhase B: ESP ON now (P5.4=0). Watching rail + UART2...\r\n");
    esp_on();
    nrx = 0;
    for(t=0; t<40; t++){
        /* drain any ESP bytes */
        { unsigned char g; for(g=0; g<200; g++){ if(S2CON & S2RI){ char c=S2BUF; S2CON&=~S2RI; u1_putc(c); if(nrx<65000) nrx++; } } }
        u1_puts("  B tick "); u1_dec(t); u1_puts("  espRx="); u1_dec(nrx); u1_puts("\r\n");
        delay_ms(100);
    }

    u1_puts("\r\nPhase B done. If you see this line, NO brownout occurred.\r\n");
    u1_puts("Idle. (reset board to repeat)\r\n");
    esp_off();
    for(;;){ }
}
