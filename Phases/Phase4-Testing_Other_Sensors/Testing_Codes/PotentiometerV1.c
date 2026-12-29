unsigned char seg[11] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x00}; // 10 = blank

void ATD_init(void) {
   ADCON1 = 0xC0;   // right-justified, ADCS2=1, AN0-AN7 analog (needed for AN5/RE0)
   ADCON0 = 0x69;   // Fosc/16 (500 kHz), channel AN5 (RE0), ADC ON
   TRISE  = 0x07;   // RE0-RE2 inputs
}

unsigned int ATD_read(void) {
   PORTA = 0x00;                       // displays off to reduce noise
   Delay_us(20);                       // acquisition time
   ADCON0 = ADCON0 | 0x04;             // start conversion (GO = 1)
   while (ADCON0 & 0x04);              // wait until GO/DONE clears
   return ((unsigned int)ADRESH << 8) | ADRESL;
}

void show4Digits(unsigned int val) {
   unsigned char ones      = val % 10;
   unsigned char tens      = (val / 10) % 10;
   unsigned char hundreds  = (val / 100) % 10;
   unsigned char thousands = val / 1000;

   if (val < 1000) thousands = 10;     // blank leading zeros
   if (val < 100)  hundreds  = 10;
   if (val < 10)   tens      = 10;

   PORTA = 0x00; PORTD = seg[ones];      PORTA = 0x01; Delay_ms(5); // DIS0
   PORTA = 0x00; PORTD = seg[tens];      PORTA = 0x02; Delay_ms(5); // DIS1
   PORTA = 0x00; PORTD = seg[hundreds];  PORTA = 0x04; Delay_ms(5); // DIS2
   PORTA = 0x00; PORTD = seg[thousands]; PORTA = 0x08; Delay_ms(5); // DIS3
}

void main() {
   unsigned int value;
   unsigned char i;

   TRISA = 0x00;    // RA0-RA3 outputs (digit selects)
   TRISD = 0x00;    // PORTD outputs (segments)
   PORTA = 0;
   PORTD = 0;
   ATD_init();

   while (1) {
      value = ATD_read();              // 0 - 1023
      for (i = 0; i < 10; i++) {       // hold reading for ~200 ms (10 x 20 ms)
         show4Digits(value);
      }
   }
}
