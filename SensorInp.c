 

/*
 * Results (global variables your partner can read):
 *     pitch_mm   = distance of hand 1 in millimeters  (sensor 0)
 *     octave_mm  = distance of hand 2 in millimeters  (sensor 1)
 *     A value of 0xFFFF (NO_HAND) means "no hand in range".
 *
 * Wiring:
 *     VIN -> 5V, GND -> GND (both sensors)
 *     SDA -> PJ6, SCL -> PJ7 (both sensors share these two wires)
 *     XSHUT of sensor 0 -> PB0, XSHUT of sensor 1 -> PB1
 *
 * Why XSHUT: both sensors start at I2C address 0x29. We keep both in reset, wake
 * one, change its address, then wake the other and change its address too.
 *
 * Assumes 24 MHz bus clock.
 */

#include <hidef.h>
#include "derivative.h"
#include "SensorInp.h"
#include "NoteCtrl.h"
//#define NO_HAND       0xFFFF

#define ADDR_DEFAULT  0x29
#define ADDR_S0       0x30       /* new address for sensor 0 */
#define ADDR_S1       0x31       /* new address for sensor 1 */

/* IBCR bits */
#define IBEN   0x80
#define MSSL   0x20              /* 1 = master (START), 0 = slave (STOP) */
#define TXRX   0x10              /* 1 = transmit, 0 = receive */
#define TXAK   0x08              /* 1 = send NACK after next byte */

/* IBSR bits */
#define IBB    0x20              /* bus busy */
#define IBIF   0x02              /* one byte finished */
#define RXAK   0x01              /* 1 = no acknowledge received */

/* Global variables */
unsigned char i2c_error;         /* becomes 1 if an I2C step fails */
unsigned char stop_var0;         /* a value read from each sensor during startup */
unsigned char stop_var1;
unsigned int  pitch_mm;
unsigned int  octave_mm;
unsigned int  last0 = NO_HAND;
unsigned int  last1 = NO_HAND;

/* delay */
void tof_delay_ms(unsigned int ms)
{
    volatile unsigned int j;
    unsigned int i;
    for (i = 0; i < ms; i++)
    {
        for (j = 0; j < 4000; j++)   /* roughly 1 ms at 24 MHz; adjust if needed */
        {
        }
    }
}

/* I2C basics */
void i2c_init(void)
{
    IBFD = 0x1F;                 /* 24 MHz bus -> about 100 kHz I2C clock */
    IBCR = IBEN;                 /* turn on the IIC module */
    IBSR = IBIF;                 /* clear flag by writing a 1 */
}

/* wait until one byte has been sent/received */
void i2c_wait(void)
{
    unsigned int count = 0;
    while ((IBSR & IBIF) == 0)
    {
        speakerun();
        count++;
        if (count > 60000)
        {
            i2c_error = 1;       /* timed out */
            return;
        }
    }
    IBSR = IBIF;                 /* clear flag */
}

/* send START and the address byte. rw = 0 for write, 1 for read */
void i2c_start(unsigned char addr, unsigned char rw)
{
    unsigned int count = 0;
    while ((IBSR & IBB) && (count < 60000))   /* wait for bus to be free */
    {
        count++;
    }
    IBCR = IBCR | MSSL | TXRX;               /* START, transmit mode */
    IBDR = (addr << 1) | rw;
    i2c_wait();
    if (IBSR & RXAK)                          /* sensor did not answer */
    {
        i2c_error = 1;
    }
}

/* send STOP */
void i2c_stop(void)
{
    unsigned int count = 0;
    IBCR = IBCR & ~(MSSL | TXRX | TXAK);
    while ((IBSR & IBB) && (count < 60000))   /* wait until bus is idle */
    {
        count++;
    }
}

/* sensor registers */
/* write one byte into a sensor register */
void write_reg(unsigned char addr, unsigned char reg, unsigned char value)
{
    i2c_start(addr, 0);
    IBDR = reg;
    i2c_wait();
    IBDR = value;
    i2c_wait();
    i2c_stop();
}

/* read one byte from a sensor register */
unsigned char read_reg(unsigned char addr, unsigned char reg)
{
    unsigned char data;
    unsigned char dummy;

    /* step 1: tell the sensor which register we want */
    i2c_start(addr, 0);
    IBDR = reg;
    i2c_wait();
    i2c_stop();

    /* step 2: read one byte back */
    i2c_start(addr, 1);
    IBCR = IBCR & ~TXRX;         /* receive mode */
    IBCR = IBCR | TXAK;          /* only one byte, so send NACK */
    dummy = IBDR;                /* dummy read starts the transfer */
    i2c_wait();
    i2c_stop();                  /* STOP before reading the data */
    data = IBDR;
    return data;
}

/* read a 16-bit value (high byte at reg, low byte at reg+1) */
unsigned int read_reg16(unsigned char addr, unsigned char reg)
{
    unsigned int high;
    unsigned int low;
    high = read_reg(addr, reg);
    low  = read_reg(addr, reg + 1);
    return (high << 8) | low;
}

/* sensor setup */
/* set up one sensor and start it measuring over and over.
   Returns the "stop variable" read from the sensor. */
unsigned char setup_sensor(unsigned char addr)
{
    unsigned char temp;
    unsigned char stopv;

    temp = read_reg(addr, 0x89);          /* use 2.8 V I/O mode */
    write_reg(addr, 0x89, temp | 0x01);
    write_reg(addr, 0x88, 0x00);

    /* read the stop variable (needed to start ranging) */
    write_reg(addr, 0x80, 0x01);
    write_reg(addr, 0xFF, 0x01);
    write_reg(addr, 0x00, 0x00);
    stopv = read_reg(addr, 0x91);
    write_reg(addr, 0x00, 0x01);
    write_reg(addr, 0xFF, 0x00);
    write_reg(addr, 0x80, 0x00);

    temp = read_reg(addr, 0x60);          /* turn off two limit checks */
    write_reg(addr, 0x60, temp | 0x12);

    write_reg(addr, 0x44, 0x00);          /* signal rate limit */
    write_reg(addr, 0x45, 0x20);
    write_reg(addr, 0x01, 0xFF);
     //enable new sample ready flag
    write_reg(addr, 0x0A, 0x04);          /* interrupt config: new sample ready */
    temp = read_reg(addr, 0x84);
    write_reg(addr, 0x84, temp & ~0x10);  /* interrupt active low */
    write_reg(addr, 0x0B, 0x01);          /* clear any pending interrupt */




    /* start continuous measuring */
    write_reg(addr, 0x80, 0x01);
    write_reg(addr, 0xFF, 0x01);
    write_reg(addr, 0x00, 0x00);
    write_reg(addr, 0x91, stopv);
    write_reg(addr, 0x00, 0x01);
    write_reg(addr, 0xFF, 0x00);
    write_reg(addr, 0x80, 0x00);
    write_reg(addr, 0x00, 0x02);          /* start ranging */

    return stopv;
}

/* call this once at the start of main */
void tof_init(void)
{
    unsigned char id;

    i2c_error = 0;
    i2c_init();

    /* put both sensors in reset (XSHUT low) */
    PORTB = PORTB & ~0x03;                /* PB0 and PB1 = 0 */
    DDRB  = DDRB | 0x03;                  /* PB0 and PB1 are outputs */
    delay_ms(10);

    /* wake sensor 0 by letting PB0 float (board pulls XSHUT high) */
    //DDRB = DDRB & ~0x01;    TEST REMOVE
    PORTB = PORTB | 0x01;
    delay_ms(10);
    write_reg(ADDR_DEFAULT, 0x8A, ADDR_S0);   /* give it a new address */

    /* wake sensor 1 */
    //DDRB = DDRB & ~0x02;      TEST REMOVE
    PORTB = PORTB | 0x02;
    delay_ms(10);
    write_reg(ADDR_DEFAULT, 0x8A, ADDR_S1);

    /* check that both sensors answer (ID register should be 0xEE) */
    id = read_reg(ADDR_S0, 0xC0);
    if (id != 0xEE) { i2c_error = 1; }
    id = read_reg(ADDR_S1, 0xC0);
    if (id != 0xEE) { i2c_error = 1; }

    stop_var0 = setup_sensor(ADDR_S0);
    stop_var1 = setup_sensor(ADDR_S1);
}

/* reading distance */
/* returns distance in mm for one sensor (sensor = 0 or 1), or NO_HAND */
unsigned int tof_read_mm(unsigned char sensor)
{
    unsigned char addr;
    unsigned char status;
    unsigned int  mm;

    if (sensor == 0) { addr = ADDR_S0; }
    else             { addr = ADDR_S1; }

    status = read_reg(addr, 0x13);        /* is a new measurement ready? */
    if ((status & 0x07) == 0)
    {
        /* not ready yet, so return the previous value */
        if (sensor == 0) { return last0; }
        else             { return last1; }
    }
    status = read_reg(addr, 0x14);
    mm = read_reg16(addr, 0x1E);          /* the distance */
    write_reg(addr, 0x0B, 0x01);          /* tell sensor we read it */

    if (((status >> 3) & 0x0F) != 11)     /* NEW: reject readings the sensor marks invalid */
    {
        mm = NO_HAND;
    }
    else if (mm > 1200)                   /* changed to filter out invalid readings */
    {
        mm = NO_HAND;
    }
    
    if (sensor == 0) { last0 = mm; }
    else             { last1 = mm; }

    return mm;
}

/* example main */
/*void main(void)
{
    tof_init();
    // if i2c_error == 1 here, turn on an LED or print a message 

    for (;;)
    {
        pitch_mm  = tof_read_mm(0);
        octave_mm = tof_read_mm(1);

        //pick a note from pitch_mm
           //and an octave from octave_mm 
    }
}  */
