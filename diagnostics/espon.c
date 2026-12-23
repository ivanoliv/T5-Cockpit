/*
 * T5 / STC15L2K32S2 — ESP8266 bring-up + UART2 auto-detect bridge
 *
 * Confirmed by schematic research:
 *   - ESP power enable = P5.4, ACTIVE-LOW (P5.4=0 -> ESP ON).
 *   - ESP <-> STC link is on the STC's UART2 (RxD2/TxD2), either P1.0/P1.1
 *     (P_SW2 S2_S=0) or P4.6/P4.7 (S2_S=1). Stock ESP firmware = Ai-Thinker AT
 *     at (most likely) 115200 8N1.
 *
 * This firmware powers the ESP, then alternates UART2 between the two pin
 * mappings, power-cycling the ESP each time to catch its boot banner, and
 * forwards everything the ESP sends to UART1 (our 9600 debug terminal). It
 * also pokes "AT\r\n" mid-window. Whichever mapping shows bytes is the ESP
 * UART. A re-printed banner means the STC reset (brownout on ESP power-up).
 */
#include <8051.h>

/* UART1 / misc SFRs */
__sfr __at (0x8E) AUXR;
__sfr __at (0xA2) P_SW1;
__sfr __at (0xC0) P4;
__sfr __at (0xC8) P5;
/* UART2 SFRs (STC15) */
__sfr __at (0x9A) S2CON;
__sfr __at (0x9B) S2BUF;
__sfr __at (0xBA) P_SW2;
__sfr __at (0xD6) T2H;
__sfr __at (0xD7) T2L;

#define FOSC   22118400UL
#define BAUD1  9600UL
#define BAUD2  115200UL

#define S2RI   0x01
#define S2TI   0x02
#define S2REN  0x10

/* ---- UART1 (debug, P3.0/P3.1, 9600) ---- */
static void uart1_init(void){
    P_SW1 &= 0x3F; SCON = 0x50; PCON &= 0x7F;
    TMOD &= 0x0F; TMOD |= 0x20; AUXR |= 0x40; AUXR &= ~0x01;
    TH1 = TL1 = (unsigned char)(256UL - FOSC/(32UL*BAUD1)); TR1=1; TI=1;
}
static void u1_putc(char c){ while(!TI){} TI=0; SBUF=c; }
static void u1_puts(const char *s){ while(*s) u1_putc(*s++); }
static void u1_dec(unsigned int v){ char b[5]; signed char i=0; if(!v){u1_putc('0');return;} while(v){b[i++]='0'+v%10;v/=10;} while(i--) u1_putc(b[i]); }

/* ---- UART2 (ESP link, 115200) : baud from Timer2 (1T) ---- */
static void uart2_init(unsigned char use_p4_67){
    if(use_p4_67) P_SW2 |= 0x01;  else P_SW2 &= ~0x01;   /* S2_S: 1=P4.6/7, 0=P1.0/1 */
    S2CON = S2REN;                 /* 8-bit UART, receive enable */
    /* Timer2 reload = 65536 - FOSC/(4*baud); 1T mode */
    {
        unsigned int reload = (unsigned int)(65536UL - FOSC/(4UL*BAUD2));
        T2L = (unsigned char)(reload & 0xFF);
        T2H = (unsigned char)(reload >> 8);
    }
    AUXR &= ~0x08;   /* T2 in timer mode (C/T=0) */
    AUXR |=  0x04;   /* T2x12 = 1T              */
    AUXR |=  0x10;   /* T2R = run Timer2        */
}
static void u2_putc(char c){ S2BUF=c; while(!(S2CON & S2TI)){} S2CON &= ~S2TI; }
static void u2_puts(const char *s){ while(*s) u2_putc(*s++); }

static void delay_ms(unsigned int ms){ unsigned int i,j; for(i=0;i<ms;i++) for(j=0;j<1850;j++) __asm nop __endasm; }

/* P5.4 = ESP power enable (active low) */
static void esp_on(void){ P5 = 0xEF; }     /* P5.4=0 -> ON, others high */
static void esp_off(void){ P5 = 0xFF; }    /* P5.4=1 -> OFF */

static void safe_pins(void){
    P0 = 0x00;      /* nothing known here; keep low */
    P1 = 0xFF;      /* buttons/user header as inputs high */
    P2 = 0x1F;      /* LEDs P2.5/6/7 OFF */
    P3 = 0x03;      /* UART1 hi, relay P3.3 OFF, buzzer P3.4 OFF, DHT idle */
    P4 = 0xFF;      /* UART2 alt pins idle high */
}

static unsigned int bridge_window(unsigned int ms){
    unsigned int i, n = 0;
    for(i=0;i<ms;i++){
        if(S2CON & S2RI){ char c = S2BUF; S2CON &= ~S2RI; u1_putc(c); n++; }
        if(i == (ms/3)) u2_puts("AT\r\n");   /* poke the AT firmware */
        delay_ms(1);
    }
    return n;
}

void main(void)
{
    unsigned char m;
    unsigned int n;

    safe_pins();
    esp_on();
    uart1_init();

    u1_puts("\r\n=== ESP8266 BRIDGE / UART2 autodetect @115200 ===\r\n");
    u1_puts("(a repeated banner here = STC reset = brownout on ESP power)\r\n");

    for(;;){
        for(m=0;m<2;m++){
            uart2_init(m);                 /* m=0 -> P1.0/1, m=1 -> P4.6/7 */
            u1_puts("\r\n-- UART2 on ");
            u1_puts(m ? "P4.6/P4.7" : "P1.0/P1.1");
            u1_puts(" : power-cycling ESP, listening 1.2s --\r\n");

            esp_off(); delay_ms(250);
            esp_on();  delay_ms(5);

            n = bridge_window(1200);
            u1_puts("   bytes from ESP = "); u1_dec(n); u1_puts("\r\n");
        }
    }
}
