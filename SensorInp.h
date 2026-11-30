#ifndef SENSORINP_H
#define SENSORINP_H

#define NO_HAND 0xFFFF

extern unsigned int  pitch_mm;
extern unsigned int  octave_mm;
extern unsigned char i2c_error;

void tof_init(void);
unsigned int tof_read_mm(unsigned char sensor);

#endif