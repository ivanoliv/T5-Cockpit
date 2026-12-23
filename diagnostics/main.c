/*
 * T5 / AI-Thinker Black Board — STC15L2K32S2 firmware
 * Stage 1: "hello" — proves flashing + UART work and silences the
 * original always-on buzzer (by simply not driving it).
 *
 * UART1: 9600 8N1 on P3.0 (RxD) / P3.1 (TxD) — the same RGT header used
 * for ISP programming. Clock assumed ~22.1184 MHz (STC internal RC as
 * reported by stcgal: 22.099 MHz, close enough at 9600).
 *
 * Build with SDCC:  sdcc -mmcs51 main.c
 * Flash with stcgal (cold-boot handshake).
 */

#include <8051.h>

/* ── STC15 extra SFRs not in the generic 8051 header ──────────────── */
__sfr __at (0x8E) AUXR;      /* Timer control: T0x12,T1x12,UART_M0x6,… */
__sfr __at (0xA2) P_SW1;     /* Peripheral pin select 1 (UART1 pins)   */
__sfr __at (0xC0) P4;        /* STC15 Port 4 */
__sfr __at (0xC8) P5;        /* STC15 Port 5 */

/* AUXR bits */
#define AUXR_T1x12  0x40     /* Timer1 in 1T mode (no /12 prescale)    */
#define AUXR_S1ST2  0x01     /* UART1 baud source = Timer2 (we want 0) */

#define FOSC        22118400UL
#define BAUD        9600UL

static void uart_init(void)
{
    /* Force UART1 onto the default P3.0(RxD)/P3.1(TxD) pins. The BSL may
     * have left P_SW1[7:6] selecting an alternate pin group (P3.6/P3.7 or
     * P1.6/P1.7), which would make our TxD come out on the wrong pin. */
    P_SW1 &= 0x3F;           /* S1_S1:S1_S0 = 00 -> P3.0/P3.1 */

    /* UART1 mode 1 (8-bit, variable baud), receiver enabled. */
    SCON = 0x50;             /* mode 1, REN=1 */
    PCON &= 0x7F;            /* SMOD = 0 (baud /32, not /16)  */

    /* Baud from Timer1, 8-bit auto-reload, 1T mode:
     *   baud = FOSC / (32 * (256 - TH1))
     *   TH1  = 256 - FOSC / (32 * baud) = 256 - 72 = 184 (0xB8) */
    TMOD &= 0x0F;            /* clear Timer1 bits            */
    TMOD |= 0x20;            /* Timer1 mode 2 (8-bit reload) */
    AUXR |= AUXR_T1x12;      /* Timer1 = 1T (full speed)     */
    AUXR &= ~AUXR_S1ST2;     /* UART1 baud source = Timer1   */
    TH1 = TL1 = (unsigned char)(256UL - FOSC / (32UL * BAUD));
    TR1 = 1;                 /* start Timer1                 */
    TI  = 1;                 /* ready to transmit            */
}

static void uart_putc(char c)
{
    while (!TI) { /* wait for prev char */ }
    TI = 0;
    SBUF = c;
}

static void uart_puts(const char *s)
{
    while (*s) uart_putc(*s++);
}

static void delay_ms(unsigned int ms)
{
    unsigned int i, j;
    for (i = 0; i < ms; i++)
        for (j = 0; j < 1850; j++)   /* ~1 ms at 22 MHz / 1T */
            __asm nop __endasm;
}

void main(void)
{
    /* Silence the buzzer: STC15 pins power up HIGH (quasi-bidirectional),
     * so an active-HIGH buzzer screams until a pin is driven LOW. We don't
     * yet know which pin the buzzer is on, so drive every port LOW. P3.0/P3.1
     * are kept HIGH for the UART (RxD idle / TxD idle = HIGH). */
    P0 = 0x00;
    P1 = 0x00;
    P2 = 0x00;
    P3 = 0x03;   /* keep bit0 (RxD) + bit1 (TxD) HIGH, rest LOW */
    P4 = 0x00;
    P5 = 0x00;

    uart_init();

    uart_puts("\r\n=== T5 STC15L2K32S2 — Bimmer Studio firmware ===\r\n");
    uart_puts("Stage 1 alive. All pins driven LOW — buzzer should be silent.\r\n");

    for (;;) {
        uart_puts("STC ALIVE\r\n");
        delay_ms(1000);
    }
}
