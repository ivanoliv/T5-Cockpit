/*
 * T5 Cockpit — STC15L2K32S2 controller firmware
 *
 * Peripheral brain that pairs with the ESP8266 WiFi front-end. Talks to the
 * ESP over UART1 remapped to P3.6=RxD_2 / P3.7=TxD_2 @115200 8N1. Powers the
 * ESP via P5.4 (active-low soft-start).
 *
 * Confirmed pin map (reverse-engineered on the bench):
 *   LED red P2.5 | LED blue P2.6 | LED green P2.7   (active LOW)
 *   Relay   P3.3 | Buzzer   P3.4                     (active HIGH)
 *   Button K1 P1.4 | K2 P1.3                          (active LOW)
 *   DHT11 data P3.5                                   (1-wire)
 *   ESP power P5.4                                    (active LOW)
 *
 * Protocol (ASCII lines \n):
 *   ESP->STC : RELAY=1|0 RED=1|0 GREEN=1|0 BLUE=1|0 BUZZ=1|0 STATUS?
 *   STC->ESP : TEMP=<c> HUM=<%> BTN=K1|K2 RELAY=.. RED=.. GREEN=.. BLUE=.. BUZZ=..
 *
 * Build: sdcc -mmcs51 stc_fw.c && packihx stc_fw.ihx > stc_fw.hex
 */
#include <8051.h>

/* ---- SFRs ---- */
__sfr __at (0x8E) AUXR;
__sfr __at (0xA2) P_SW1;
__sfr __at (0xAF) IE2;
__sfr __at (0xC0) P4;
__sfr __at (0xC8) P5;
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
#define ES2    0x01

/* ---- pin bit masks ---- */
#define M_RED   0x20   /* P2.5 */
#define M_BLUE  0x40   /* P2.6 */
#define M_GREEN 0x80   /* P2.7 */
#define M_RELAY 0x08   /* P3.3 */
#define M_BUZZ  0x10   /* P3.4 */
#define M_DHT   0x20   /* P3.5 */
#define M_K1    0x10   /* P1.4 */
#define M_K2    0x08   /* P1.3 */

#define P5_ESP_ON  0xEF
#define P5_ESP_OFF 0xFF

/* ---- output state ---- */
static unsigned char s_relay=0, s_red=0, s_green=0, s_blue=0, s_buzz=0;

/* ---- ESP link = UART1 switched to P3.6(RxD_2)/P3.7(TxD_2) @115200 ----
 * The board natively routes the ESP to UART1's alternate pins P3.6/P3.7
 * (per the STC15 datasheet "Recommend UART1 on [P3.6/RxD_2, P3.7/TxD_2]").
 * Interrupt-driven RX into an XRAM ring buffer; polled TX with ES gated. */
#define RBSZ 128
static volatile __xdata unsigned char rb[RBSZ];
static volatile unsigned char rb_head=0, rb_tail=0;

/* UART1 interrupt (vector 4): handle ONLY receive; never touch TI here. */
void uart1_isr(void) __interrupt(4)
{
    if (RI) {
        unsigned char c = SBUF;
        unsigned char n;
        RI = 0;
        n = (unsigned char)((rb_head+1) & (RBSZ-1));
        if (n != rb_tail) { rb[rb_head] = c; rb_head = n; }
    }
}

static int rb_get(void) {            /* returns -1 if empty */
    unsigned char c;
    if (rb_head == rb_tail) return -1;
    c = rb[rb_tail];
    rb_tail = (unsigned char)((rb_tail+1) & (RBSZ-1));
    return (int)c;
}

static void esp_uart_init(void){
    P_SW1 = (unsigned char)((P_SW1 & 0x3F) | 0x40);  /* UART1 -> P3.6/P3.7 */
    SCON = 0x50;                 /* mode 1 (8-bit), REN=1; TI=0,RI=0 */
    PCON &= 0x7F;                /* SMOD=0 */
    TMOD &= 0x0F; TMOD |= 0x20;  /* Timer1 mode 2 (8-bit auto-reload) */
    AUXR |= 0x40;                /* T1x12 = 1T */
    AUXR &= ~0x01;               /* S1ST2=0 -> UART1 baud from Timer1 */
    TH1 = TL1 = (unsigned char)(256UL - FOSC/(32UL*BAUD2));  /* 115200 */
    TR1 = 1;
    ES = 1;                      /* enable UART1 RX interrupt */
}
/* transmit one byte on UART1; gate ES during the poll to avoid a TI storm */
static void e_putc(char c){
    ES = 0;
    SBUF = c;
    while(!TI){}
    TI = 0;
    ES = 1;
}
static void e_puts(const char *s){ while(*s) e_putc(*s++); }
static void e_line_kv(const char *k, unsigned char v){
    e_puts(k);
    if (v>=100){ e_putc('0'+v/100); v%=100; e_putc('0'+v/10); e_putc('0'+v%10); }
    else if (v>=10){ e_putc('0'+v/10); e_putc('0'+v%10); }
    else e_putc('0'+v);
    e_putc('\n');
}

/* debug UART removed (dashboard temperature is the health indicator) */
static void d_puts(const char *s){ (void)s; }

static void delay_ms(unsigned int ms){ unsigned int i,j; for(i=0;i<ms;i++) for(j=0;j<1850;j++) __asm nop __endasm; }
static void ucount(unsigned char n){ volatile unsigned char k; while(n--){ for(k=0;k<3;k++){ __asm nop __endasm; } } }

/* ---- output latch refresh ---- */
static void refresh_outputs(void){
    /* LEDs P2.5/6/7 are ACTIVE-LOW (pin LOW = lit). Start all LED bits HIGH
     * (off) and clear the bit for each LED that should be on. */
    unsigned char led_on = (unsigned char)((s_red?M_RED:0) | (s_blue?M_BLUE:0) | (s_green?M_GREEN:0));
    P2 = (unsigned char)(0xE0 & ~led_on);
    /* P3: keep P3.6/P3.7 HIGH (UART1 alt RxD/TxD), P3.0/P3.1 hi, relay, buzzer
     * (both active-high); DHT idle high */
    P3 = (unsigned char)(0xC0 | 0x03 | (s_relay?M_RELAY:0) | (s_buzz?M_BUZZ:0) | M_DHT);
}

/* ---- ESP soft-start power ---- */
static void esp_soft_on(void){
    unsigned int pass; unsigned char on;
    for(pass=0; pass<6; pass++)
        for(on=0; on<=200; on++){ unsigned char off=(unsigned char)(200-on);
            P5=P5_ESP_ON; ucount(on); P5=P5_ESP_OFF; ucount(off); }
    P5 = P5_ESP_ON;
}

/* ---- DHT11 on P3.5 ---- */
#define TMO 4000
static unsigned char dht_hum, dht_temp;
static unsigned char p3_base(void){
    /* keep P3.6/P3.7 (UART1 alt pins) HIGH so TX/RX survive DHT bit-banging */
    return (unsigned char)(0xC0 | 0x03 | (s_relay?M_RELAY:0) | (s_buzz?M_BUZZ:0));
}
static unsigned int wait_lvl(unsigned char want){
    unsigned int t=TMO;
    while(t){ unsigned char lv=(P3&M_DHT)?1:0; if(lv==want) break; t--; }
    return t;
}
static unsigned int count_hi(void){
    unsigned int c=0;
    while(c<TMO){ if(!(P3&M_DHT)) break; c++; }
    return c;
}
static unsigned char dht_read(void){
    unsigned char base=p3_base();
    unsigned char bytes[5]; unsigned char i,n; unsigned int ref,c;
    P3 = base;                 /* DHT low */
    delay_ms(20);
    P3 = base | M_DHT;         /* release high */
    if(!wait_lvl(0)) return 0;
    if(!wait_lvl(1)) return 0;
    ref = count_hi();
    if(ref<4) return 0;
    for(i=0;i<5;i++) bytes[i]=0;
    for(i=0;i<40;i++){
        if(!wait_lvl(1)) return 0;
        c=count_hi();
        n=i>>3; bytes[n]<<=1;
        if(c>(ref>>1)) bytes[n]|=1;
    }
    if(((unsigned char)(bytes[0]+bytes[1]+bytes[2]+bytes[3]))!=bytes[4]) return 0;
    dht_hum=bytes[0]; dht_temp=bytes[2];
    return 1;
}

/* ---- command line parser (from ESP) ---- */
static char line[32];
static unsigned char linelen=0;

static unsigned char val_after_eq(const char *s){
    while(*s && *s!='=') s++;
    if(*s!='=') return 0;
    s++;
    return (unsigned char)((*s=='1')?1:0);
}

static void send_snapshot(void){
    e_line_kv("RELAY=", s_relay);
    e_line_kv("RED=",   s_red);
    e_line_kv("GREEN=", s_green);
    e_line_kv("BLUE=",  s_blue);
    e_line_kv("BUZZ=",  s_buzz);
    if(dht_temp||dht_hum){ e_line_kv("TEMP=",dht_temp); e_line_kv("HUM=",dht_hum); }
}

static void handle_line(void){
    /* compare prefixes */
    if(line[0]=='R'&&line[1]=='E'&&line[2]=='L'){ s_relay=val_after_eq(line); refresh_outputs(); e_line_kv("RELAY=",s_relay); d_puts("relay\r\n"); }
    else if(line[0]=='R'&&line[1]=='E'&&line[2]=='D'){ s_red=val_after_eq(line); refresh_outputs(); e_line_kv("RED=",s_red); }
    else if(line[0]=='G'){ s_green=val_after_eq(line); refresh_outputs(); e_line_kv("GREEN=",s_green); }
    else if(line[0]=='B'&&line[1]=='L'){ s_blue=val_after_eq(line); refresh_outputs(); e_line_kv("BLUE=",s_blue); }
    else if(line[0]=='B'&&line[1]=='U'){ s_buzz=val_after_eq(line); refresh_outputs(); e_line_kv("BUZZ=",s_buzz); }
    else if(line[0]=='S'&&line[1]=='T'){ send_snapshot(); }
}

static void pump_cmd(void){
    int c;
    while((c=rb_get())!=-1){
        if(c=='\n'||c=='\r'){
            if(linelen){ line[linelen]=0; handle_line(); linelen=0; }
        } else if(c>=32 && c<=126 && linelen<31){
            line[linelen++]=(char)c;
        }
    }
}

void main(void)
{
    unsigned char k1_prev=1, k2_prev=1, k1, k2;
    unsigned int tick=0;

    /* safe init: everything off, ESP off */
    P0=0x00; P1=0xFF; P2=0x00; P3=0x03; P4=0xFF; P5=P5_ESP_OFF;
    refresh_outputs();

    esp_uart_init();           /* ESP link on UART1 @ P3.6/P3.7, 115200 */
    EA = 1;                    /* enable interrupts (UART1 RX) */

    delay_ms(200);
    esp_soft_on();             /* bring up the ESP */

    for(;;){
        pump_cmd();

        /* buttons (active low), debounce via sampling */
        k1 = (P1 & M_K1)?1:0;
        k2 = (P1 & M_K2)?1:0;
        if(k1==0 && k1_prev==1){ e_puts("BTN=K1\n"); s_relay^=1; refresh_outputs(); e_line_kv("RELAY=",s_relay); d_puts("K1\r\n"); }
        if(k2==0 && k2_prev==1){ e_puts("BTN=K2\n"); s_red^=1; refresh_outputs(); e_line_kv("RED=",s_red); d_puts("K2\r\n"); }
        k1_prev=k1; k2_prev=k2;

        delay_ms(5);
        tick++;

        /* every ~2s: read DHT and push telemetry */
        if(tick>=400){
            tick=0;
            if(dht_read()){
                e_line_kv("TEMP=",dht_temp);
                e_line_kv("HUM=",dht_hum);
                d_puts("dht ok\r\n");
            } else {
                d_puts("dht fail\r\n");
            }
            refresh_outputs();
        }
    }
}
