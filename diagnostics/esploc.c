/*
 * T5 / STC15L2K32S2 — ESP TX pin locator (soft-start + all-pin activity scan)
 *
 * With soft-start keeping the STC alive, power the ESP and then sample EVERY
 * readable pin for toggling activity. The ESP's boot banner (~74880 baud) makes
 * its TX line toggle hundreds of times; that pin = where ESP TX is wired. We
 * exclude the ESP power pin (P5.4) and the debug UART1 pins (P3.0/P3.1).
 *
 * Reports per-pin change counts over UART1 (9600) so we can see which pin lights
 * up when the ESP boots.
 */
#include <8051.h>

__sfr __at (0x8E) AUXR;
__sfr __at (0xA2) P_SW1;
__sfr __at (0xC0) P4;
__sfr __at (0xC8) P5;

#define FOSC 22118400UL
#define BAUD1 9600UL
#define P5_ESP_ON 0xEF
#define P5_ESP_OFF 0xFF
#define THRESH 20

static void uart1_init(void){
    P_SW1 &= 0x3F; SCON=0x50; PCON&=0x7F;
    TMOD&=0x0F; TMOD|=0x20; AUXR|=0x40; AUXR&=~0x01;
    TH1=TL1=(unsigned char)(256UL-FOSC/(32UL*BAUD1)); TR1=1; TI=1;
}
static void u1_putc(char c){ while(!TI){} TI=0; SBUF=c; }
static void u1_puts(const char *s){ while(*s) u1_putc(*s++); }
static void u1_dec(unsigned int v){ char b[5]; signed char i=0; if(!v){u1_putc('0');return;} while(v){b[i++]='0'+v%10;v/=10;} while(i--) u1_putc(b[i]); }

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

static unsigned char rport(unsigned char p){
    switch(p){case 0:return P0;case 1:return P1;case 2:return P2;case 3:return P3;case 4:return P4;default:return P5;}
}
/* which bits to watch per port: exclude UART1 P3.0/3.1 and ESP power P5.4 */
static const unsigned char watch[6] = { 0xFF, 0xFF, 0xFF, 0xFC, 0xFF, 0xEF };

static unsigned int cnt[6][8];

void main(void)
{
    unsigned char p, b, prev[6], cur, d;
    unsigned int s;

    P0=0x00; P1=0xFF; P2=0x1F; P3=0x03; P4=0xFF; esp_off();
    uart1_init();
    u1_puts("\r\n\r\n#### ESP TX PIN LOCATOR ####\r\n");

    for(;;){
        u1_puts("\r\nSoft-starting ESP, then sampling all pins 800ms...\r\n");
        esp_off(); delay_ms(300);
        esp_soft_on();

        for(p=0;p<6;p++){ for(b=0;b<8;b++) cnt[p][b]=0; prev[p]=rport(p)&watch[p]; }
        for(s=0;s<8000;s++){            /* ~800ms of tight sampling */
            for(p=0;p<6;p++){
                cur = rport(p) & watch[p];
                d = cur ^ prev[p];
                if(d){ for(b=0;b<8;b++) if((d&(1u<<b)) && cnt[p][b]<60000) cnt[p][b]++; prev[p]=cur; }
            }
        }

        {
            unsigned char any=0;
            for(p=0;p<6;p++) for(b=0;b<8;b++){
                if(cnt[p][b] > THRESH){
                    u1_puts("  ACTIVITY P"); u1_dec(p); u1_putc('.'); u1_dec(b);
                    u1_puts("  changes="); u1_dec(cnt[p][b]); u1_puts("\r\n");
                    any=1;
                }
            }
            if(!any) u1_puts("  (no toggling on any pin — ESP not transmitting)\r\n");
        }
        esp_off();
        delay_ms(1500);
    }
}
