#include <hidef.h>      /* common defines and macros */
#include "derivative.h"      /* derivative-specific definitions */
#include "SensorInp.h"
#include "NoteCtrl.h"

#define notecount 13
#define notemin 100
#define notemax 400
#define noteseg ((notemax-notemin)/notecount)

#define octcount 3
#define octmin 50
#define octmax 350
#define octseg ((octmax-octmin)/octcount)

const unsigned int notes[notecount] = {
  NotelowC,NoteCs,NoteD,NoteDs,NoteE,NoteF,NoteFs,NoteG,NoteGs,NoteA,NoteAs,NoteB,NotehighC
};


void main(void) {
  /* put your own code here */
  unsigned char index;
  unsigned char oc;
  unsigned char shift=0; //0=c4-c5, 1=c5-c6, 2=c6-c7
  unsigned int period;
  unsigned int curperiod=0;
  unsigned int notemm;//note distance
  unsigned int octmm; //octave distance
  
  
  initialize();


	EnableInterrupts;
	
	tof_init();
	//play(NotelowC, whole); check tune
  demo();
  for(;;) {
    notemm = tof_read_mm(0);
    octmm = tof_read_mm(1);

//octave
    if(octmm!=NO_HAND&&octmm<=octmax) {
      if (octmm<octmin) { 
        oc=0; 
      }
      else { 
        oc=(unsigned char)(octmm-octmin)/octseg; 
      }
      if (oc>octcount-1) { 
      oc = octcount-1; 
      }
      shift = (octcount-1)-oc;     //closer=higher octave
    }

//note
    if (notemm==NO_HAND||notemm>notemax) {
      if (curperiod!=0) {
        speaker_off();
        curperiod = 0;
          

      }
    }
    else {
      if (notemm<notemin) { 
        notemm = notemin; 
      }
      index = (unsigned char)((notemm-notemin)/noteseg);
      if (index > notecount - 1) { 
        index = notecount-1; 
      }
      index = (unsigned char)(notecount-1)-index;    //closer=higher note

      period = notes[index]>>shift;

      if (period!=curperiod) {
        setnote(period);
        curperiod = period;
      }
    } 
  
    speakerun();
    _FEED_COP(); /* feeds the dog */
  } /* loop forever */
  /* please make sure that you never leave main */
}
