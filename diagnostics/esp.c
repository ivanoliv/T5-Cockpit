/*
 * T5 / STC15L2K32S2 — ESP8266 link discovery
 *
 * Finds (1) the GPIO that powers the ESP8266 (MOSFET enable) and (2) the pin
 * where the ESP's TX arrives (= STC's UART2 RxD). Method: drive each candidate
 * enable pin (both polarities), then watch every other input pin for UART
 * activity. On power-up the ESP ROM bootloader always emits a serial banner,
 * so the pin carrying the ESP TX starts toggling — that identifies both pins.
 *
 * Reports over UART1 (9600 8N1, P3.0/P3.1 = RGT header).
 */
#include <8051.h>

__sfr __at (0x8E) AUXR;
__sfr __at (0xA2) P_SW1;
__sfr __at (0xC0) P4;
__sfr __at (0xC8) P5;

#define FOSC 22118400UL
#define BAUD 9600UL
#define SAMPLES 300      /* 300 x 1ms = 300ms listen window */
#define THRESH  10       /* >10 level-changes => active UART line */

static void uart_init(void){
    P_SW1 &= 0x3F; SCON = 0x50; PCON &= 0x7F;
    TMOD &= 0x0F; TMOD |= 0x20; AUXR |= 0x40; AUXR &= ~0x01;
    TH1 = TL1 = (unsigned char)(256UL - FOSC/(32UL*BAUD)); TR1=1; TI=1;
}
static void uart_putc(char c){ while(!TI){} TI=0; SBUF=c; }
static void uart_puts(const char *s){ while(*s) uart_putc(*s++); }
static void uart_dec(unsigned char v){ char b[3]; signed char i=0; if(!v){uart_putc('0');return;} while(v){b[i++]='0'+v%10;v/=10;} while(i--) uart_putc(b[i]); }
static void delay_ms(unsigned int ms){ unsigned int i,j; for(i=0;i<ms;i++) for(j=0;j<1850;j++) __asm nop __endasm; }

/* safe latch base per port (outputs off, inputs high) */
static const unsigned char base[6]  = { 0xFF, 0xFF, 0x1F, 0xE7, 0xFF, 0xFF };
/* which bits are safe to watch for ESP TX (exclude LEDs/relay/buzzer/UART/buttons/DHT) */
static const unsigned char watch[6] = { 0xFF, 0xE7, 0x1F, 0xC4, 0xFF, 0xFF };

static unsigned char rport(unsigned char p){
    switch(p){case 0:return P0;case 1:return P1;case 2:return P2;case 3:return P3;case 4:return P4;default:return P5;}
}
static void wport(unsigned char p, unsigned char v){
    switch(p){case 0:P0=v;break;case 1:P1=v;break;case 2:P2=v;break;case 3:P3=v;break;case 4:P4=v;break;case 5:P5=v;break;}
}

/* candidate ENABLE pins (unused outputs; P5.4/5.5 excluded to avoid reset) */
static const unsigned char en[][2] = {
    {1,0},{1,1},{1,2},{1,5},{1,6},{1,7},
    {3,2},{3,6},{3,7},
    {0,0},{0,1},{0,2},{0,3},{0,4},{0,5},{0,6},{0,7},
    {2,0},{2,1},{2,2},{2,3},{2,4}
};
#define NEN (sizeof(en)/sizeof(en[0]))

static unsigned char cnt[6][8];

/* listen window; returns 1 if any watched pin (other than ep/eb) was active */
static unsigned char listen(unsigned char ep, unsigned char eb)
{
    unsigned char p, b, prev[6], cur, d, found = 0;
    unsigned int s;

    for(p=0;p<6;p++){ for(b=0;b<8;b++) cnt[p][b]=0; prev[p]=rport(p)&watch[p]; }

    for(s=0;s<SAMPLES;s++){
        for(p=0;p<6;p++){
            cur = rport(p) & watch[p];
            d = cur ^ prev[p];
            if(d){ for(b=0;b<8;b++) if((d&(1u<<b)) && cnt[p][b]<255) cnt[p][b]++; prev[p]=cur; }
        }
        delay_ms(1);
    }

    for(p=0;p<6;p++) for(b=0;b<8;b++){
        if(p==ep && b==eb) continue;
        if(cnt[p][b] > THRESH){
            uart_puts("    activity on P"); uart_dec(p); uart_putc('.'); uart_dec(b);
            uart_puts(" (changes="); uart_dec(cnt[p][b]); uart_puts(")\r\n");
            found = 1;
        }
    }
    return found;
}

static void safe_all(void){ P0=base[0];P1=base[1];P2=base[2];P3=base[3];P4=base[4];P5=base[5]; }

void main(void)
{
    unsigned char k, p, b, mask;

    safe_all();
    uart_init();
    uart_puts("\r\n=== ESP8266 LINK DISCOVERY ===\r\n");

    for(;;){
        for(k=0;k<NEN;k++){
            p = en[k][0]; b = en[k][1]; mask = (unsigned char)(1u<<b);

            /* try ENABLE = HIGH */
            safe_all();
            wport(p, base[p] | mask);
            delay_ms(10);
            if(listen(p,b)){
                uart_puts(">> ESP enable candidate P"); uart_dec(p); uart_putc('.'); uart_dec(b);
                uart_puts(" = HIGH\r\n"); delay_ms(400);
            }

            /* power ESP off, try ENABLE = LOW */
            safe_all(); delay_ms(120);
            wport(p, base[p] & ~mask);
            delay_ms(10);
            if(listen(p,b)){
                uart_puts(">> ESP enable candidate P"); uart_dec(p); uart_putc('.'); uart_dec(b);
                uart_puts(" = LOW\r\n"); delay_ms(400);
            }
            safe_all(); delay_ms(120);
        }
        uart_puts("--- sweep done ---\r\n");
        delay_ms(1500);
    }
}
