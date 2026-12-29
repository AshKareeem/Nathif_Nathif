void mymsDelay(unsigned int);
unsigned int readPot(void);

unsigned int tick;
unsigned char mysevenseg[11]={0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x00}; // index 10 = blank

void interrupt(void){
   if(INTCON&0x04){// TMR0 Overflow, every 1ms
      TMR0=248;
      tick++;
      INTCON = INTCON & 0xFB;// Clear the T0IF
   }
}

void main() {
   unsigned int value;
   unsigned char ones, tens, hundreds, thousands, frame;

   tick=0;
   frame=0;
   value=0;
   ones=0; tens=10; hundreds=10; thousands=10;

   ADCON1=0xC0;   // right justified, Fosc/16, AN0-AN7 analog
   TRISA=0x00;    // RA0-RA3 outputs (digit selects)
   TRISE=0x07;    // RE0-RE2 inputs (potentiometer on RE0)
   TRISD=0x00;    // PORTD output (segments)
   PORTA=0;
   PORTD=0;

   OPTION_REG=0x07;       // internal clock, prescaler 256 -> 128uS per count
   TMR0=248;              // 8 counts = 1ms
   INTCON = INTCON | 0xA0;// GIE, T0IE

   while(1){
      if(frame==0){                   // new reading every 10 frames (~200 ms)
         value=readPot();             // 0 - 1023
         ones=value%10;
         tens=(value/10)%10;
         hundreds=(value/100)%10;
         thousands=value/1000;
         if(value<1000) thousands=10; // blank leading zeros
         if(value<100)  hundreds=10;
         if(value<10)   tens=10;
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
      PORTA=0x08;                     // DIS3 (thousands)
      PORTD=mysevenseg[thousands];
      mymsDelay(5);
   }
}

unsigned int readPot(void){
   PORTA=0x00;                    // display off while reading
   ADCON0=0x69;                   // Fosc/16, channel AN5 (RE0), ADC on
   Delay_us(20);                  // acquisition time
   ADCON0=ADCON0|0x04;            // start conversion (GO)
   while(ADCON0&0x04);            // wait for conversion
   return ((unsigned int)ADRESH<<8)|ADRESL;
}

void mymsDelay(unsigned int msDELAY){
   tick=0;
   while(tick<msDELAY);
}
