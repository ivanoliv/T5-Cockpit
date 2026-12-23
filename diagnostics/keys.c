/*
 * T5 / STC15L2K32S2 — INPUT MONITOR (map buttons K1/K2)
 *
 * Holds all candidate pins HIGH as inputs and reports over UART1 (9600 8N1)
 * whenever one is pulled LOW (button press) or released. Known outputs are
 * held safe: LEDs P2.5/6/7 LOW, relay P3.3 LOW, buzzer P3.4 LOW, UART P3.0/3.1.
 *
 * Press K1, then K2, and note which "PRESS Px.y" line appears for each.
 */
#include <8051.h>

__sfr __at (0x8E) AUXR;
__sfr __at (0xA2) P_SW1;
__sfr __at (0xC0) P4;
__sfr __at (0xC8) P5;

#define FOSC 22118400UL
#define BAUD 9600UL

static void uart_init(void)
{
    P_SW1 &= 0x3F;
    SCON = 0x50;
    PCON &= 0x7F;
    TMOD &= 0x0F; TMOD |= 0x20;
    AUXR |= 0x40; AUXR &= ~0x01;
    TH1 = TL1 = (unsigned char)(256UL - FOSC / (32UL * BAUD));
    TR1 = 1; TI = 1;
}
static void uart_putc(char c){ while(!TI){} TI=0; SBUF=c; }
static void uart_puts(const char *s){ while(*s) uart_putc(*s++); }
static void uart_dec(unsigned char v){ char b[3]; signed char i=0; if(!v){uart_putc('0');return;} while(v){b[i++]='0'+v%10;v/=10;} while(i--) uart_putc(b[i]); }
static void delay_ms(unsigned int ms){ unsigned int i,j; for(i=0;i<ms;i++) for(j=0;j<1850;j++) __asm nop __endasm; }

/* mask of bits to watch per port (1 = watch) */
static const unsigned char watch[6] = {
    0xFF, /* P0: all */
    0xFF, /* P1: all */
    0x1F, /* P2: bits0-4 (5,6,7 are LEDs) */
    0xE4, /* P3: bits2,5,6,7 (skip UART 0,1; relay 3; buzzer 4) */
    0xFF, /* P4 */
    0xFF  /* P5 */
};

static unsigned char rport(unsigned char p){
    switch(p){case 0:return P0;case 1:return P1;case 2:return P2;case 3:return P3;case 4:return P4;default:return P5;}
}

void main(void)
{
    unsigned char prev[6], cur, p, b, chg;

    /* set latches so watched pins are HIGH (inputs), outputs safe/low */
    P0 = 0xFF;
    P1 = 0xFF;
    P2 = 0x1F;          /* LEDs (5,6,7) low, rest high */
    P3 = 0xE7;          /* UART(0,1) high, relay(3)+buzzer(4) low, rest high */
    P4 = 0xFF;
    P5 = 0xFF;

    uart_init();
    uart_puts("\r\n=== INPUT MONITOR — press K1 then K2 ===\r\n");

    for(p=0;p<6;p++) prev[p] = rport(p) & watch[p];

    for(;;){
        for(p=0;p<6;p++){
            cur = rport(p) & watch[p];
            chg = cur ^ prev[p];
            if(chg){
                for(b=0;b<8;b++){
                    if(chg & (1u<<b)){
                        uart_puts((cur & (1u<<b)) ? "RELEASE P" : "PRESS   P");
                        uart_dec(p); uart_putc('.'); uart_dec(b);
                        uart_puts("\r\n");
                    }
                }
                prev[p] = cur;
            }
        }
        delay_ms(15);   /* debounce sample */
    }
}
