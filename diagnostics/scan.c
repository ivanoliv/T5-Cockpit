/*
 * T5 / AI-Thinker Black Board — STC15L2K32S2 PIN SCANNER
 *
 * Toggles ONE pin at a time (~4 Hz square wave for 2.5 s) while announcing
 * it over UART1 (9600 8N1 on P3.0/P3.1). Watch the board and note which
 * physical thing reacts to each announced pin:
 *   - relay  -> audible click / chatter
 *   - LED    -> visible blink
 *   - buzzer -> buzzing tone
 *
 * All other pins are held LOW so the (active-HIGH) buzzer stays quiet except
 * when its own pin is under test. P3.0/P3.1 are skipped (UART) and kept HIGH.
 *
 * Build: sdcc -mmcs51 scan.c && packihx scan.ihx > scan.hex
 */

#include <8051.h>

__sfr __at (0x8E) AUXR;
__sfr __at (0xA2) P_SW1;
__sfr __at (0xC0) P4;
__sfr __at (0xC8) P5;

#define AUXR_T1x12  0x40
#define AUXR_S1ST2  0x01
#define FOSC        22118400UL
#define BAUD        9600UL

static void uart_init(void)
{
    P_SW1 &= 0x3F;            /* UART1 -> P3.0/P3.1 */
    SCON = 0x50;             /* mode 1, REN=1 */
    PCON &= 0x7F;            /* SMOD=0 */
    TMOD &= 0x0F;
    TMOD |= 0x20;            /* Timer1 mode 2 */
    AUXR |= AUXR_T1x12;
    AUXR &= ~AUXR_S1ST2;
    TH1 = TL1 = (unsigned char)(256UL - FOSC / (32UL * BAUD));
    TR1 = 1;
    TI  = 1;
}

static void uart_putc(char c)
{
    while (!TI) { }
    TI = 0;
    SBUF = c;
}

static void uart_puts(const char *s)
{
    while (*s) uart_putc(*s++);
}

static void uart_dec(unsigned char v)   /* print 0..255 */
{
    char b[3]; signed char i = 0;
    if (v == 0) { uart_putc('0'); return; }
    while (v) { b[i++] = '0' + (v % 10); v /= 10; }
    while (i--) uart_putc(b[i]);
}

static void delay_ms(unsigned int ms)
{
    unsigned int i, j;
    for (i = 0; i < ms; i++)
        for (j = 0; j < 1850; j++)
            __asm nop __endasm;
}

/* base value for a port = all LOW, except P3 keeps UART pins HIGH */
static unsigned char port_base(unsigned char pid)
{
    return (pid == 3) ? 0x03 : 0x00;
}

static void port_write(unsigned char pid, unsigned char val)
{
    switch (pid) {
        case 0: P0 = val; break;
        case 1: P1 = val; break;
        case 2: P2 = val; break;
        case 3: P3 = val; break;
        case 4: P4 = val; break;
        case 5: P5 = val; break;
    }
}

static void all_low(void)
{
    P0 = 0x00; P1 = 0x00; P2 = 0x00; P3 = 0x03; P4 = 0x00; P5 = 0x00;
}

/* blink one pin as a ~4 Hz square wave for ~2.5 s */
static void test_pin(unsigned char pid, unsigned char bit)
{
    unsigned char base = port_base(pid);
    unsigned char mask = (unsigned char)(1u << bit);
    unsigned char k;

    uart_puts("\r\n>> Testing P");
    uart_dec(pid);
    uart_putc('.');
    uart_dec(bit);
    uart_puts("  (watch relay/LED/buzzer)\r\n");

    for (k = 0; k < 10; k++) {         /* 10 cycles * 250 ms = 2.5 s */
        port_write(pid, base | mask);
        delay_ms(125);
        port_write(pid, base);
        delay_ms(125);
    }
    port_write(pid, base);
    delay_ms(700);                     /* gap before next pin */
}

void main(void)
{
    unsigned char pid, bit;

    all_low();
    uart_init();

    uart_puts("\r\n=== T5 STC15L2K32S2 — PIN SCANNER ===\r\n");
    uart_puts("Each pin blinks ~2.5s. Note which pin drives relay/LED/buzzer.\r\n");

    for (;;) {
        for (pid = 0; pid <= 5; pid++) {
            for (bit = 0; bit < 8; bit++) {
                /* skip UART pins P3.0 / P3.1 */
                if (pid == 3 && (bit == 0 || bit == 1)) continue;
                test_pin(pid, bit);
            }
        }
        uart_puts("\r\n--- sweep complete, restarting ---\r\n");
        delay_ms(1500);
    }
}
