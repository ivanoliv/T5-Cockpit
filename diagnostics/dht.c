/*
 * T5 / STC15L2K32S2 — DHT11 auto-detect
 *
 * Tries the DHT11 single-wire handshake on each candidate pin and reports
 * over UART1 (9600 8N1) which pin answers with a valid checksum, plus the
 * temperature/humidity it read. Known-used pins are skipped.
 *
 * Self-calibrating bit decode: measures the ~80us response-high pulse as a
 * reference, then each data bit's high time is compared to ref/2, so it is
 * tolerant of the exact clock frequency.
 */
#include <8051.h>

__sfr __at (0x8E) AUXR;
__sfr __at (0xA2) P_SW1;
__sfr __at (0xC0) P4;
__sfr __at (0xC8) P5;

#define FOSC 22118400UL
#define BAUD 9600UL
#define TMO  4000      /* poll timeout iterations (~ >1ms) */

static void uart_init(void)
{
    P_SW1 &= 0x3F;
    SCON = 0x50; PCON &= 0x7F;
    TMOD &= 0x0F; TMOD |= 0x20;
    AUXR |= 0x40; AUXR &= ~0x01;
    TH1 = TL1 = (unsigned char)(256UL - FOSC / (32UL * BAUD));
    TR1 = 1; TI = 1;
}
static void uart_putc(char c){ while(!TI){} TI=0; SBUF=c; }
static void uart_puts(const char *s){ while(*s) uart_putc(*s++); }
static void uart_dec(unsigned char v){ char b[3]; signed char i=0; if(!v){uart_putc('0');return;} while(v){b[i++]='0'+v%10;v/=10;} while(i--) uart_putc(b[i]); }
static void delay_ms(unsigned int ms){ unsigned int i,j; for(i=0;i<ms;i++) for(j=0;j<1850;j++) __asm nop __endasm; }

/* safe latch base per port (probe bit will be overlaid) */
static const unsigned char base[6] = { 0xFF, 0xFF, 0x1F, 0xE7, 0xFF, 0xFF };

static unsigned char rport(unsigned char p){
    switch(p){case 0:return P0;case 1:return P1;case 2:return P2;case 3:return P3;case 4:return P4;default:return P5;}
}
static void wport(unsigned char p, unsigned char v){
    switch(p){case 0:P0=v;break;case 1:P1=v;break;case 2:P2=v;break;case 3:P3=v;break;case 4:P4=v;break;case 5:P5=v;break;}
}

/* wait until pin level == want; return remaining budget (0 = timeout) */
static unsigned int wait_lvl(unsigned char p, unsigned char mask, unsigned char want){
    unsigned int t = TMO;
    while(t){ unsigned char lv = (rport(p) & mask) ? 1 : 0; if(lv==want) break; t--; }
    return t;
}
/* count iterations while pin stays at level; capped */
static unsigned int count_lvl(unsigned char p, unsigned char mask, unsigned char level){
    unsigned int c = 0;
    while(c < TMO){ unsigned char lv = (rport(p) & mask) ? 1 : 0; if(lv!=level) break; c++; }
    return c;
}

static unsigned char g_hum, g_temp;

/* returns 1 on valid DHT read */
static unsigned char dht_try(unsigned char p, unsigned char b)
{
    unsigned char mask = (unsigned char)(1u << b);
    unsigned char bb = base[p];
    unsigned char bytes[5]; unsigned char i, n;
    unsigned int ref, c;

    /* start: drive low ~20ms, then release high */
    wport(p, bb & ~mask);
    delay_ms(20);
    wport(p, bb | mask);          /* release -> pull-up high */

    /* response: line goes low (~80us) then high (~80us) */
    if(!wait_lvl(p, mask, 0)) return 0;   /* must pull low */
    if(!wait_lvl(p, mask, 1)) return 0;   /* then rise */
    ref = count_lvl(p, mask, 1);          /* measure resp-high as reference */
    if(ref < 4) return 0;

    for(i=0;i<5;i++) bytes[i]=0;
    for(i=0;i<40;i++){
        if(!wait_lvl(p, mask, 1)) return 0;   /* skip 50us low, reach high */
        c = count_lvl(p, mask, 1);            /* high duration */
        n = i >> 3;
        bytes[n] <<= 1;
        if(c > (ref >> 1)) bytes[n] |= 1;     /* long high => bit 1 */
    }

    if(((unsigned char)(bytes[0]+bytes[1]+bytes[2]+bytes[3])) != bytes[4]) return 0;
    g_hum  = bytes[0];
    g_temp = bytes[2];
    return 1;
}

/* candidate pins: {port,bit} — skip LEDs P2.5/6/7, relay P3.3, buzzer P3.4,
 * UART P3.0/3.1, buttons P1.3/1.4 */
static const unsigned char cand[][2] = {
    {1,0},{1,1},{1,2},{1,5},{1,6},{1,7},
    {3,2},{3,5},{3,6},{3,7},
    {0,0},{0,1},{0,2},{0,3},{0,4},{0,5},{0,6},{0,7},
    {2,0},{2,1},{2,2},{2,3},{2,4},
    {5,4},{5,5}
};
#define NCAND (sizeof(cand)/sizeof(cand[0]))

void main(void)
{
    unsigned char k;

    P0=0xFF; P1=0xFF; P2=0x1F; P3=0xE7; P4=0xFF; P5=0xFF;
    uart_init();
    uart_puts("\r\n=== DHT11 AUTO-DETECT ===\r\n");

    for(;;){
        for(k=0;k<NCAND;k++){
            unsigned char p = cand[k][0], b = cand[k][1];
            if(dht_try(p, b)){
                uart_puts("FOUND DHT on P");
                uart_dec(p); uart_putc('.'); uart_dec(b);
                uart_puts("  H="); uart_dec(g_hum);
                uart_puts("% T="); uart_dec(g_temp);
                uart_puts("C\r\n");
            }
            /* restore pin high before next */
            wport(p, base[p]);
            delay_ms(60);
        }
        uart_puts("--- pass done ---\r\n");
        delay_ms(1500);
    }
}
