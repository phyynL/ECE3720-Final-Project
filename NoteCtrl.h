#ifndef NOTECTRL_H
#define NOTECTRL_H

void initialize(void);
void setnote(unsigned int period);
void speakerun(void);
void delay_ms(unsigned int ms);
void play(unsigned int note, unsigned int length);
void demo(void);
void speaker_off(void);

#define NotelowC    45866
#define NoteCs      43293
#define NoteD       40864
#define NoteDs      38569
#define NoteE       36404
#define NoteF       34361
#define NoteFs      32433
#define NoteG       30612
#define NoteGs      28895
#define NoteA       27273
#define NoteAs      25742
#define NoteB       24297
#define NotehighC   22934
#define rest        0

#endif