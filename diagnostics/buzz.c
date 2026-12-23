/*
 * T5 / STC15L2K32S2 — BUZZER disambiguation (P3.4 vs P3.5)
 * Drives ONLY P3.4 for 3s, silence 2s, then ONLY P3.5 for 3s, silence 2s.
 * Announces over UART1 (9600 8N1). Listen for which one buzzes.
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
static void delay_ms(unsigned int ms){ unsigned int i,j; for(i=0;i<ms;i++) for(j=0;j<1850;j++) __asm nop __endasm; }

void main(void)
{
    P0=0x00; P1=0x00; P2=0x00; P3=0x03; P4=0x00; P5=0x00;
    uart_init();
    uart_puts("\r\n=== BUZZER TEST: P3.4 vs P3.5 ===\r\n");

    for(;;){
        uart_puts("\r\n>> P3.4 HIGH (should it buzz?) 3s\r\n");
        P3 = 0x03 | 0x10;          /* P3.4 high, keep UART */
        delay_ms(3000);
        P3 = 0x03;
        uart_puts("   silence 2s\r\n");
        delay_ms(2000);

        uart_puts("\r\n>> P3.5 HIGH (should it buzz?) 3s\r\n");
        P3 = 0x03 | 0x20;          /* P3.5 high, keep UART */
        delay_ms(3000);
        P3 = 0x03;
        uart_puts("   silence 2s\r\n");
        delay_ms(2000);
    }
}
