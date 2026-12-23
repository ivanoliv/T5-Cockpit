/*
 * T5 / STC15L2K32S2 — ESP soft-start power-on (anti-brownout, no hardware)
 *
 * The ESP power enable (P5.4, active-low P-MOSFET) is normally switched hard
 * ON, causing a big inrush that collapses the shared 3.3V rail and resets the
 * STC. Here we instead PWM the MOSFET gate with a ramping duty cycle so the
 * ESP's input capacitor charges GRADUALLY (soft-start), limiting inrush.
 *
 * Phase A: ESP OFF, heartbeat (proves STC alive).
 * Phase B: soft-start ramp on P5.4 over ~300ms, then hold ON and monitor
 *          heartbeat + UART2 (P1.0/P1.1 @115200) for ESP boot bytes.
 *
 * UART1 debug = 9600 (P3.0/P3.1).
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

#define P5_ESP_ON   0xEF   /* P5.4 = 0 -> MOSFET on  -> ESP powered */
#define P5_ESP_OFF  0xFF   /* P5.4 = 1 -> MOSFET off -> ESP off     */

static void uart1_init(void){
    P_SW1 &= 0x3F; SCON=0x50; PCON&=0x7F;
    TMOD&=0x0F; TMOD|=0x20; AUXR|=0x40; AUXR&=~0x01;
    TH1=TL1=(unsigned char)(256UL-FOSC/(32UL*BAUD1)); TR1=1; TI=1;
}
static void u1_putc(char c){ while(!TI){} TI=0; SBUF=c; }
static void u1_puts(const char *s){ while(*s) u1_putc(*s++); }
static void u1_dec(unsigned int v){ char b[5]; signed char i=0; if(!v){u1_putc('0');return;} while(v){b[i++]='0'+v%10;v/=10;} while(i--) u1_putc(b[i]); }

static void uart2_init(void){
    P_SW2 &= ~0x01;
    S2CON = S2REN;
    { unsigned int r=(unsigned int)(65536UL-FOSC/(4UL*BAUD2)); T2L=(unsigned char)(r&0xFF); T2H=(unsigned char)(r>>8); }
    AUXR &= ~0x08; AUXR |= 0x04; AUXR |= 0x10;
}

static void delay_ms(unsigned int ms){ unsigned int i,j; for(i=0;i<ms;i++) for(j=0;j<1850;j++) __asm nop __endasm; }
static void ucount(unsigned char n){ volatile unsigned char k; while(n--){ for(k=0;k<3;k++){ __asm nop __endasm; } } }

/* Soft-start: ramp the MOSFET gate duty from ~0% ON to 100% ON.
 * One PWM period ~ (on+off) ucount units. We sweep 'on' from 0..STEPMAX while
 * off = STEPMAX-on, over several passes to stretch the ramp (~300ms). */
static void esp_soft_on(void)
{
    unsigned int pass;
    unsigned char on;
    for(pass=0; pass<6; pass++){
        for(on=0; on<=200; on++){
            unsigned char off = (unsigned char)(200 - on);
            P5 = P5_ESP_ON;  ucount(on);
            P5 = P5_ESP_OFF; ucount(off);
        }
    }
    P5 = P5_ESP_ON;   /* fully on, hold */
}

void main(void)
{
    unsigned int t, nrx;

    P0=0x00; P1=0xFF; P2=0x1F; P3=0x03; P4=0xFF;
    P5 = P5_ESP_OFF;
    uart1_init();
    uart2_init();

    u1_puts("\r\n\r\n#### SOFT-START PROBE ####\r\n");
    u1_puts("Phase A: ESP OFF, heartbeat...\r\n");
    for(t=0;t<15;t++){ u1_puts("A hb "); u1_dec(t); u1_puts("\r\n"); delay_ms(100); }

    u1_puts("\r\nPhase B: SOFT-START ramp on P5.4 (gradual ESP power)...\r\n");
    esp_soft_on();
    u1_puts("Ramp done, ESP held ON. Monitoring...\r\n");

    nrx = 0;
    for(t=0;t<50;t++){
        { unsigned char g; for(g=0; g<220; g++){ if(S2CON & S2RI){ char c=S2BUF; S2CON&=~S2RI; u1_putc(c); if(nrx<65000) nrx++; } } }
        u1_puts("  B tick "); u1_dec(t); u1_puts(" espRx="); u1_dec(nrx); u1_puts("\r\n");
        delay_ms(100);
    }

    u1_puts("\r\n>>> SURVIVED soft-start, no brownout! <<<\r\n");
    for(;;){ }
}
