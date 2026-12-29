void mymsDelay(unsigned int);
unsigned int read_sonar_front_raw(void);

unsigned int tick;
unsigned char mysevenseg[11]={0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x00}; // index 10 = blank

void interrupt(void){
   if(INTCON & 0x04){             // TMR0 overflow, every 1ms
      TMR0=248;
      tick++;
      INTCON = INTCON & 0xFB;     // clear T0IF
   }
}

void main() {
   unsigned int value;
   unsigned char ones, tens, hundreds, frame;

   tick=0;
   frame=0;
   value=0;
   ones=0; tens=10; hundreds=10;

   ADCON1=0x06;   // PORTA digital
   TRISA=0x00;    // RA0-RA3 outputs (digit selects)
   TRISC=0x08;    // RC3 input (echo), RC4 output (trig)
   TRISD=0x00;    // PORTD output (segments)
   PORTA=0;
   PORTC=0;
   PORTD=0;

   T1CON=0x10;            // Timer1 off, prescaler 1:2 -> 1us per count
   OPTION_REG=0x07;       // prescaler 256 -> 128uS per count
   TMR0=248;              // 8 counts = 1ms
   INTCON = INTCON | 0xA0;// GIE, T0IE

   while(1){
      if(frame==0){                   // new reading every 10 frames (~150 ms)
         value=read_sonar_front_raw();// distance in cm, 999 = no echo
         ones=value%10;
         tens=(value/10)%10;
         hundreds=value/100;
         if(value<100) hundreds=10;   // blank leading zeros
         if(value<10)  tens=10;
      }
      frame++;
      if(frame==10) frame=0;

      PORTA=0x01;                     // DIS0 (ones)
      PORTD=mysevenseg[ones];
      mymsDelay(5);
      PORTA=0x02;                     // DIS1 (tens)
      PORTD=mysevenseg[tens];
      mymsDelay(5);
      PORTA=0x04;                     // DIS2 (hundreds)
      PORTD=mysevenseg[hundreds];
      mymsDelay(5);
   }
}

unsigned int read_sonar_front_raw(void){  // trig RC4, echo RC3
   unsigned int us;

   PORTA=0x00;                    // display off while measuring
   T1CON=0x10;                    // Timer1 stopped, 1us per count
   TMR1H=0; TMR1L=0;

   PORTC = PORTC | 0x10;          // 10us trigger pulse
   Delay_us(10);
   PORTC = PORTC & 0xEF;

   T1CON=0x11;                    // start Timer1
   while((PORTC & 0x08)==0){      // wait for echo to go high
      if(TMR1H>=0x14){ T1CON=0x10; return 999; }  // ~5ms, no response
   }

   T1CON=0x10;                    // restart Timer1 from 0
   TMR1H=0; TMR1L=0;
   T1CON=0x11;
   while(PORTC & 0x08){           // measure echo width
      if(TMR1H>=0x5E){ T1CON=0x10; return 999; }  // ~24ms, over ~4m
   }
   T1CON=0x10;                    // stop Timer1

   us=((unsigned int)TMR1H<<8)|TMR1L;
   return us/58;                  // cm
}

void mymsDelay(unsigned int msDELAY){
   tick=0;
   while(tick<msDELAY);
}



---------------------------------------------


unsigned char seg[11] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x00}; // 10 = blank

unsigned int readSonarCm(void) {       // Trig = RC4, Echo = RC3
   unsigned int us;

   PORTA = 0x00;                       // optional: delete if display blinks on far objects
   T1CON = 0x10;                       // Timer1 OFF, prescaler 1:2 (1 us/count at 8 MHz)
   TMR1H = 0;
   TMR1L = 0;

   PORTC |= 0x10;                      // 10 us trigger pulse on RC4
   Delay_us(10);
   PORTC &= 0xEF;

   T1CON = 0x11;                       // Timer1 ON: wait for Echo (RC3) to go high
   while ((PORTC & 0x08) == 0) {
      if (TMR1H >= 0x14) { T1CON = 0x10; return 999; }   // ~5 ms timeout
   }

   T1CON = 0x10;                       // reset & restart Timer1 to measure echo width
   TMR1H = 0;
   TMR1L = 0;
   T1CON = 0x11;
   while (PORTC & 0x08) {
      if (TMR1H >= 0x5E) { T1CON = 0x10; return 999; }   // ~24 ms timeout (~4 m)
   }
   T1CON = 0x10;                       // Timer1 OFF

   us = ((unsigned int)TMR1H << 8) | TMR1L;
   return us / 58;                     // convert us to cm
}

void show3Digits(unsigned int val) {
   unsigned char ones     = val % 10;
   unsigned char tens     = (val / 10) % 10;
   unsigned char hundreds = val / 100;

   if (val < 100) hundreds = 10;       // blank leading zeros
   if (val < 10)  tens     = 10;

   PORTA = 0x00; PORTD = seg[ones];     PORTA = 0x01; Delay_ms(5); // DIS0
   PORTA = 0x00; PORTD = seg[tens];     PORTA = 0x02; Delay_ms(5); // DIS1
   PORTA = 0x00; PORTD = seg[hundreds]; PORTA = 0x04; Delay_ms(5); // DIS2
}

void main() {
   unsigned int distance;
   unsigned char i;

   ADCON1 = 0x06;   // all PORTA pins digital
   TRISA  = 0x00;   // RA0-RA3 outputs (digit selects)
   TRISC  = 0x08;   // RC3 input (echo), RC4 output (trig)
   TRISD  = 0x00;   // PORTD outputs (segments)
   PORTA  = 0;
   PORTC  = 0;
   PORTD  = 0;

   while (1) {
      distance = readSonarCm();        // distance in cm (999 = no echo)
      for (i = 0; i < 10; i++) {       // hold reading for ~150 ms (10 x 15 ms)
         show3Digits(distance);
      }
   }
}
