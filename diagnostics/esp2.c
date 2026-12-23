/*
 * T5 / STC15L2K32S2 — ESP8266 link discovery v2
 *
 * The ESP8266 usually needs several lines asserted together (VCC-enable,
 * CH_PD, GPIO0 high) before it will boot. So instead of one pin at a time we
 * drive ALL candidate GPIOs HIGH at once, pulse them (low->high) to force a
 * fresh boot, then listen on every input pin for the ESP ROM boot banner.
 * A quasi-bidirectional pin we drive HIGH is only a weak pull-up, so if the
 * ESP's push-pull TX sits on that pin its toggling still dominates and is
 * detected. The pin that toggles = ESP TX (STC UART2 RxD).
 *
 * Relay/buzzer/LEDs are kept OFF. Reports over UART1 (9600 8N1).
 */
#include <8051.h>

__sfr __at (0x8E) AUXR;
__sfr __at (0xA2) P_SW1;
__sfr __at (0xC0) P4;
__sfr __at (0xC8) P5;

#define FOSC 22118400UL
#define BAUD 9600UL
#define SAMPLES 500
#define THRESH  10

static void uart_init(void){
    P_SW1 &= 0x3F; SCON = 0x50; PCON &= 0x7F;
    TMOD &= 0x0F; TMOD |= 0x20; AUXR |= 0x40; AUXR &= ~0x01;
    TH1 = TL1 = (unsigned char)(256UL - FOSC/(32UL*BAUD)); TR1=1; TI=1;
}
static void uart_putc(char c){ while(!TI){} TI=0; SBUF=c; }
static void uart_puts(const char *s){ while(*s) uart_putc(*s++); }
static void uart_dec(unsigned char v){ char b[3]; signed char i=0; if(!v){uart_putc('0');return;} while(v){b[i++]='0'+v%10;v/=10;} while(i--) uart_putc(b[i]); }
static void delay_ms(unsigned int ms){ unsigned int i,j; for(i=0;i<ms;i++) for(j=0;j<1850;j++) __asm nop __endasm; }

static unsigned char rport(unsigned char p){
    switch(p){case 0:return P0;case 1:return P1;case 2:return P2;case 3:return P3;case 4:return P4;default:return P5;}
}
static void wport(unsigned char p, unsigned char v){
    switch(p){case 0:P0=v;break;case 1:P1=v;break;case 2:P2=v;break;case 3:P3=v;break;case 4:P4=v;break;case 5:P5=v;break;}
}

/* bits we are allowed to DRIVE (candidate control/power lines): everything
 * except UART(P3.0/3.1), LEDs(P2.5-7), relay(P3.3), buzzer(P3.4), buttons
 * (P1.3/1.4), DHT(P3.5) and ALL of port 5 (P5.4 is the RST pin!). */
static const unsigned char drive_mask[6] = { 0xFF, 0xE7, 0x1F, 0x84, 0xFF, 0x00 };
/* bits we WATCH for ESP TX activity (same safe set, port5 off) */
static const unsigned char watch[6]      = { 0xFF, 0xE7, 0x1F, 0x84, 0xFF, 0x00 };
/* value for the non-driven bits of each port (keep peripherals safe, UART hi) */
static const unsigned char keep[6]        = { 0x00, 0x18, 0x00, 0x03, 0x00, 0x00 };

static unsigned char cnt[6][8];

static void drive_all(unsigned char level){   /* level: 1=high,0=low on driven bits */
    unsigned char p, v;
    for(p=0;p<5;p++){                          /* never touch port 5 (RST) */
        v = keep[p] | (level ? drive_mask[p] : 0x00);
        wport(p, v);
    }
}

void main(void)
{
    unsigned char p, b, prev[6], cur, d;
    unsigned int s;

    drive_all(1);
    uart_init();
    uart_puts("\r\n=== ESP8266 DISCOVERY v2 (all lines) ===\r\n");

    for(;;){
        uart_puts("\r\nPulsing all control lines LOW->HIGH, listening 500ms...\r\n");

        /* force a fresh ESP boot */
        drive_all(0);
        delay_ms(400);
        drive_all(1);
        delay_ms(8);

        for(p=0;p<6;p++){ for(b=0;b<8;b++) cnt[p][b]=0; prev[p]=rport(p)&watch[p]; }
        for(s=0;s<SAMPLES;s++){
            for(p=0;p<6;p++){
                cur = rport(p) & watch[p];
                d = cur ^ prev[p];
                if(d){ for(b=0;b<8;b++) if((d&(1u<<b)) && cnt[p][b]<255) cnt[p][b]++; prev[p]=cur; }
            }
            delay_ms(1);
        }

        {
            unsigned char any = 0;
            for(p=0;p<6;p++) for(b=0;b<8;b++){
                if(cnt[p][b] > THRESH){
                    uart_puts("  >> ACTIVITY on P"); uart_dec(p); uart_putc('.'); uart_dec(b);
                    uart_puts("  (changes="); uart_dec(cnt[p][b]); uart_puts(")  <- likely ESP TX\r\n");
                    any = 1;
                }
            }
            if(!any) uart_puts("  (no activity — ESP still not talking)\r\n");
        }

        delay_ms(1200);
    }
}
