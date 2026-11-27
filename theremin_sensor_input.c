/*
 * theremin_sensor_input.c
 * reads two VL53L0X distance sensors on the Dragon12
 * Outputs: pitch_mm (sensor 0) and octave_mm (sensor 1), in millimeters.
 *          0xFFFF (NO_HAND) means no hand in range.
 *
 * Wiring: SDA -> PJ6, SCL -> PJ7 (both sensors share these),
 *         XSHUT of sensor 0 -> PB0, XSHUT of sensor 1 -> PB1
 * Assumes a 24 MHz bus clock.
 */

#include <hidef.h>
#include "derivative.h"

#define NO_HAND       0xFFFF

#define ADDR_DEFAULT  0x29
#define ADDR_S0       0x30
#define ADDR_S1       0x31

/* IBCR bits */
#define IBEN   0x80
#define MSSL   0x20
#define TXRX   0x10
#define TXAK   0x08

/* IBSR bits */
#define IBB    0x20
#define IBIF   0x02
#define RXAK   0x01

unsigned char i2c_error;
unsigned char stop_var0;
unsigned char stop_var1;
unsigned int  pitch_mm;
unsigned int  octave_mm;
unsigned int  last0 = NO_HAND;
unsigned int  last1 = NO_HAND;

/* delay */
void delay_ms(unsigned int ms)
{
    unsigned int i;
    unsigned int j;
    for (i = 0; i < ms; i++)
    {
        for (j = 0; j < 4000; j++)
        {
        }
    }
}

/* I2C basics */
void i2c_init(void)
{
    IBFD = 0x1F;   /* about 100 kHz at 24 MHz */
    IBCR = IBEN;
    IBSR = IBIF;
}

/* wait until one byte is done */
void i2c_wait(void)
{
    unsigned int count = 0;
    while ((IBSR & IBIF) == 0)
    {
        count++;
        if (count > 60000)
        {
            i2c_error = 1;
            return;
        }
    }
    IBSR = IBIF;
}

/* send START and the address. rw: 0 = write, 1 = read */
void i2c_start(unsigned char addr, unsigned char rw)
{
    unsigned int count = 0;
    while ((IBSR & IBB) && (count < 60000))
    {
        count++;
    }
    IBCR = IBCR | MSSL | TXRX;
    IBDR = (addr << 1) | rw;
    i2c_wait();
    if (IBSR & RXAK)        /* no answer from sensor */
    {
        i2c_error = 1;
    }
}

void i2c_stop(void)
{
    unsigned int count = 0;
    IBCR = IBCR & ~(MSSL | TXRX | TXAK);
    while ((IBSR & IBB) && (count < 60000))
    {
        count++;
    }
}

/* sensor registers */
void write_reg(unsigned char addr, unsigned char reg, unsigned char value)
{
    i2c_start(addr, 0);
    IBDR = reg;
    i2c_wait();
    IBDR = value;
    i2c_wait();
    i2c_stop();
}

unsigned char read_reg(unsigned char addr, unsigned char reg)
{
    unsigned char data;
    unsigned char dummy;

    /* choose the register */
    i2c_start(addr, 0);
    IBDR = reg;
    i2c_wait();
    i2c_stop();

    /* read one byte */
    i2c_start(addr, 1);
    IBCR = IBCR & ~TXRX;
    IBCR = IBCR | TXAK;
    dummy = IBDR;          /* dummy read starts the transfer */
    i2c_wait();
    i2c_stop();    /* stop before reading the data */
    data = IBDR;
    return data;
}

/* high byte at reg, low byte at reg + 1 */
unsigned int read_reg16(unsigned char addr, unsigned char reg)
{
    unsigned int high;
    unsigned int low;
    high = read_reg(addr, reg);
    low  = read_reg(addr, reg + 1);
    return (high << 8) | low;
}

/* sensor setup */
/* sets up one sensor and starts continuous measuring */
unsigned char setup_sensor(unsigned char addr)
{
    unsigned char temp;
    unsigned char stopv;

    temp = read_reg(addr, 0x89);
    write_reg(addr, 0x89, temp | 0x01);
    write_reg(addr, 0x88, 0x00);

    write_reg(addr, 0x80, 0x01);
    write_reg(addr, 0xFF, 0x01);
    write_reg(addr, 0x00, 0x00);
    stopv = read_reg(addr, 0x91);
    write_reg(addr, 0x00, 0x01);
    write_reg(addr, 0xFF, 0x00);
    write_reg(addr, 0x80, 0x00);

    temp = read_reg(addr, 0x60);
    write_reg(addr, 0x60, temp | 0x12);

    write_reg(addr, 0x44, 0x00);
    write_reg(addr, 0x45, 0x20);
    write_reg(addr, 0x01, 0xFF);

    write_reg(addr, 0x80, 0x01);
    write_reg(addr, 0xFF, 0x01);
    write_reg(addr, 0x00, 0x00);
    write_reg(addr, 0x91, stopv);
    write_reg(addr, 0x00, 0x01);
    write_reg(addr, 0xFF, 0x00);
    write_reg(addr, 0x80, 0x00);
    write_reg(addr, 0x00, 0x02); /* start measuring */

    return stopv;
}

/* call once at the start of main */
void tof_init(void)
{
    unsigned char id;

    i2c_error = 0;
    i2c_init();

    /* hold both sensors in reset */
    PORTB = PORTB & ~0x03;
    DDRB  = DDRB | 0x03;
    delay_ms(10);

    /* wake sensor 0 and give it a new address */
    DDRB = DDRB & ~0x01;
    delay_ms(10);
    write_reg(ADDR_DEFAULT, 0x8A, ADDR_S0);

    /* wake sensor 1 and give it a new address */
    DDRB = DDRB & ~0x02;
    delay_ms(10);
    write_reg(ADDR_DEFAULT, 0x8A, ADDR_S1);

    /* each sensor should answer 0xEE */
    id = read_reg(ADDR_S0, 0xC0);
    if (id != 0xEE) { i2c_error = 1; }
    id = read_reg(ADDR_S1, 0xC0);
    if (id != 0xEE) { i2c_error = 1; }

    stop_var0 = setup_sensor(ADDR_S0);
    stop_var1 = setup_sensor(ADDR_S1);
}

/* reading distance */
/* returns distance in mm for sensor 0 or 1, or NO_HAND */
unsigned int tof_read_mm(unsigned char sensor)
{
    unsigned char addr;
    unsigned char status;
    unsigned int  mm;

    if (sensor == 0) { addr = ADDR_S0; }
    else             { addr = ADDR_S1; }

    status = read_reg(addr, 0x13);
    if ((status & 0x07) == 0)       /* no new measurement yet */
    {
        if (sensor == 0) { return last0; }
        else             { return last1; }
    }

    mm = read_reg16(addr, 0x1E);
    write_reg(addr, 0x0B, 0x01);

    if (mm > 1200)
    {
        mm = NO_HAND;
    }

    if (sensor == 0) { last0 = mm; }
    else             { last1 = mm; }

    return mm;
}


void main(void)
{
    tof_init();

    for (;;)
    {
        pitch_mm  = tof_read_mm(0);
        octave_mm = tof_read_mm(1);

        /* partner's note/octave code goes here */
    }
}