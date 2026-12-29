// 7-segment patterns (0-9, index 10 = blank)
unsigned char seg[11] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x00};

// Phase 3 button states
unsigned char leds_state = 0;
unsigned char prev_btn   = 0;

// --- Shared Delay (1 ms per count at 8 MHz) ---
void delay_ms_custom(unsigned int ms) {
    unsigned int i, j;
    for (i = 0; i < ms; i++) {
        for (j = 0; j < 110; j++) {
        }
    }
}

// --- Phase 3: Active-high Button on RB0 toggles Green (RB5) & Red (RC5) LEDs ---
void check_led_button(void) {
    unsigned char curr_btn = (PORTB & 0x01);  // RB0 = 1 when pressed

    if (curr_btn == 1 && prev_btn == 0) {     // Rising-edge check (0 -> 1)
        delay_ms_custom(30);                  // 30 ms debounce

        if ((PORTB & 0x01) == 1) {            // Confirm still pressed
            leds_state = !leds_state;

            if (leds_state) {
                PORTB = PORTB | 0x20;         // Green LED ON (RB5)
                PORTC = PORTC | 0x20;         // Red LED ON (RC5)
            } else {
                PORTB = PORTB & 0xDF;         // Green LED OFF (RB5)
                PORTC = PORTC & 0xDF;         // Red LED OFF (RC5)
            }
        }
    }

    prev_btn = curr_btn;
}

void wait_ms_with_btn(unsigned int ms) {
    unsigned int t;
    for (t = 0; t < ms; t += 10) {
        check_led_button();
        delay_ms_custom(10);
    }
}

// --- Phase 2: LEDs (RB5, RC5), DC Motors (RC1, RB1-RB4), Servo (RC2) ---
void test_leds(void) {
    PORTB = PORTB | 0x20;      // Green LED ON (RB5)
    delay_ms_custom(1000);
    PORTB = PORTB & 0xDF;      // Green LED OFF
    delay_ms_custom(500);

    PORTC = PORTC | 0x20;      // Red LED ON (RC5)
    delay_ms_custom(1000);
    PORTC = PORTC & 0xDF;      // Red LED OFF
    delay_ms_custom(500);
}

void test_motors(void) {
    PORTC = PORTC | 0x02;                  // Enable L298N (RC1 = 1)

    // Forward: IN1=1 (RB1), IN2=0 (RB2), IN3=1 (RB3), IN4=0 (RB4) -> 0x0A
    PORTB = (PORTB & 0xE1) | 0x0A;
    wait_ms_with_btn(2000);

    // Stop (clear RB1-RB4 only)
    PORTB = PORTB & 0xE1;
    wait_ms_with_btn(1000);

    // Backward: IN1=0 (RB1), IN2=1 (RB2), IN3=0 (RB3), IN4=1 (RB4) -> 0x14
    PORTB = (PORTB & 0xE1) | 0x14;
    wait_ms_with_btn(2000);

    // Stop and disable L298N
    PORTB = PORTB & 0xE1;
    PORTC = PORTC & 0xFD;                  // RC1 = 0
    wait_ms_with_btn(1000);
}

void move_servo(unsigned int pulse_loops) {
    unsigned int p, k;
    for (p = 0; p < 100; p++) {
        PORTC = PORTC | 0x04;              // RC2 HIGH
        for (k = 0; k < pulse_loops; k++) {
        }
        PORTC = PORTC & 0xFB;              // RC2 LOW
        delay_ms_custom(18);
        check_led_button();
    }
}

void test_servo(void) {
    move_servo(110);   // Position 1: 0 deg (~1 ms)
    move_servo(220);   // Position 2: 180 deg (~2 ms)
    move_servo(110);   // Back to Position 1: 0 deg
}

// --- Phase 4: Potentiometer (RE0 / AN5) ---
void ATD_init(void) {
    ADCON1 = 0xC0;     // right-justified, ADCS2=1, AN0-AN7 analog (required for RE0/AN5)
    ADCON0 = 0x69;     // Fosc/16 (500 kHz at 8 MHz), channel AN5 (RE0), ADC ON
    TRISE  = 0x07;     // RE0-RE2 inputs
}

unsigned int ATD_read(void) {
    PORTA = 0x00;                          // displays off during conversion
    Delay_us(20);                          // acquisition time
    ADCON0 = ADCON0 | 0x04;                // start conversion (GO = 1)
    while (ADCON0 & 0x04);                 // wait until GO/DONE clears
    return ((unsigned int)ADRESH << 8) | ADRESL;
}

// --- Phase 4: Ultrasonic Sensor (Trig = RC4, Echo = RC3) ---
unsigned int readSonarCm(void) {
    unsigned int us;

    PORTA = 0x00;                          // displays off while measuring
    T1CON = 0x10;                          // Timer1 OFF, prescaler 1:2 (1 us/count at 8 MHz)
    TMR1H = 0;
    TMR1L = 0;

    PORTC = PORTC | 0x10;                  // 10 us trigger pulse on RC4
    Delay_us(10);
    PORTC = PORTC & 0xEF;

    T1CON = 0x11;                          // Timer1 ON: wait for Echo (RC3) HIGH
    while ((PORTC & 0x08) == 0) {
        if (TMR1H >= 0x14) { T1CON = 0x10; return 999; }   // ~5 ms timeout
    }

    T1CON = 0x10;                          // reset & restart Timer1 for echo width
    TMR1H = 0;
    TMR1L = 0;
    T1CON = 0x11;
    while (PORTC & 0x08) {
        if (TMR1H >= 0x5E) { T1CON = 0x10; return 999; }   // ~24 ms timeout (~4 m)
    }
    T1CON = 0x10;                          // Timer1 OFF

    us = ((unsigned int)TMR1H << 8) | TMR1L;
    return us / 58;                        // convert us to cm
}

// --- Phase 4: 4-Digit 7-Segment Display (PORTD + RA0-RA3) ---
void show4Raw(unsigned char d3, unsigned char d2, unsigned char d1, unsigned char d0) {
    PORTA = 0x00; PORTD = d0; PORTA = 0x01; Delay_ms(5);   // DIS0
    PORTA = 0x00; PORTD = d1; PORTA = 0x02; Delay_ms(5);   // DIS1
    PORTA = 0x00; PORTD = d2; PORTA = 0x04; Delay_ms(5);   // DIS2
    PORTA = 0x00; PORTD = d3; PORTA = 0x08; Delay_ms(5);   // DIS3
}

void show4Digits(unsigned int val) {
    unsigned char ones      = val % 10;
    unsigned char tens      = (val / 10) % 10;
    unsigned char hundreds  = (val / 100) % 10;
    unsigned char thousands = val / 1000;

    if (val < 1000) thousands = 10;        // blank leading zeros
    if (val < 100)  hundreds  = 10;
    if (val < 10)   tens      = 10;

    show4Raw(seg[thousands], seg[hundreds], seg[tens], seg[ones]);
}

void main() {
    unsigned int value;
    unsigned char r, i;

    TRISA = 0x00;      // RA0-RA3 outputs (7-seg digit selects)
    PORTA = 0x00;

    TRISB = 0xC1;      // RB0 input (button), RB1-RB5 outputs (IN1-IN4, Green LED), RB6-RB7 free
    PORTB = 0x00;

    TRISC = 0xC9;      // RC3 input (Echo), RC1/RC2/RC4/RC5 outputs (ENA, Servo, Trig, Red LED), RC6-RC7 free
    PORTC = 0x00;

    TRISD = 0x00;      // RD0-RD7 outputs (7-seg segments only)
    PORTD = 0x00;

    ATD_init();        // ADCON1 = 0xC0 stays set for RE0/AN5

    while (1) {
        // Phase 2: LEDs, Motors, Servo (RB0 button stays active during motors & servo)
        PORTA = 0x00;
        test_leds();
        leds_state = 0;

        test_motors();
        test_servo();
        wait_ms_with_btn(2000);

        // Phase 4: Potentiometer ("Pot " 0.5 s -> live 0-1023 ~2 s, RB0 active)
        for (i = 0; i < 25; i++) {
            show4Raw(0x73, 0x5C, 0x78, 0x00);
            check_led_button();
        }
        for (r = 0; r < 10; r++) {
            value = ATD_read();
            for (i = 0; i < 10; i++) {
                show4Digits(value);
                check_led_button();
            }
        }

        // Phase 4: Ultrasonic ("diSt" 0.5 s -> live cm ~2 s, 999 = no echo, RB0 active)
        for (i = 0; i < 25; i++) {
            show4Raw(0x5E, 0x04, 0x6D, 0x78);
            check_led_button();
        }
        for (r = 0; r < 10; r++) {
            value = readSonarCm();
            for (i = 0; i < 10; i++) {
                show4Digits(value);
                check_led_button();
            }
        }
    }
}
