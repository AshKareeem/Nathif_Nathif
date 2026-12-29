unsigned char leds_enabled = 1;    // RB0 toggles LEDs ON/OFF
unsigned char prev_btn     = 0;
unsigned char blink_state  = 1;

// 1 ms per count at 8 MHz
void delay_ms_custom(unsigned int ms) {
    unsigned int i, j;
    for (i = 0; i < ms; i++) {
        for (j = 0; j < 110; j++) {
        }
    }
}

// --- Phase 3: Active-high Button on RB0 ---
void check_led_button(void) {
    unsigned char curr_btn = (PORTB & 0x01);  // RB0 = 1 pressed, 0 released

    if (curr_btn == 1 && prev_btn == 0) {     // Rising edge (0 -> 1)
        delay_ms_custom(30);                  // 30 ms debounce
        if ((PORTB & 0x01) == 1) {
            leds_enabled = !leds_enabled;
        }
    }
    prev_btn = curr_btn;
}

// --- Phase 4: Potentiometer (RE0 / AN5) ---
void ATD_init(void) {
    ADCON1 = 0xC0;   // right-justified, ADCS2=1, AN0-AN7 analog (needed for RE0/AN5)
    ADCON0 = 0x69;   // Fosc/16 (500 kHz at 8 MHz), channel AN5 (RE0), ADC ON
    TRISE  = 0x07;   // RE0-RE2 inputs
}

unsigned int ATD_read(void) {
    Delay_us(20);
    ADCON0 = ADCON0 | 0x04;                   // Start conversion (GO = 1)
    while (ADCON0 & 0x04);                    // Wait until done
    return ((unsigned int)ADRESH << 8) | ADRESL;
}

// --- Phase 4: Ultrasonic Sensor (Trig = RC4, Echo = RC3) ---
unsigned int readSonarCm(void) {
    unsigned int us;

    T1CON = 0x10;                             // Timer1 OFF, prescaler 1:2 (1 us/count)
    TMR1H = 0;
    TMR1L = 0;

    PORTC = PORTC | 0x10;                     // 10 us trigger pulse on RC4
    Delay_us(10);
    PORTC = PORTC & 0xEF;

    T1CON = 0x11;                             // Timer1 ON: wait for Echo HIGH
    while ((PORTC & 0x08) == 0) {
        if (TMR1H >= 0x14) { T1CON = 0x10; return 999; }   // ~5 ms timeout
    }

    T1CON = 0x10;                             // Restart Timer1 to measure echo width
    TMR1H = 0;
    TMR1L = 0;
    T1CON = 0x11;
    while (PORTC & 0x08) {
        if (TMR1H >= 0x5E) { T1CON = 0x10; return 999; }   // ~24 ms timeout
    }
    T1CON = 0x10;

    us = ((unsigned int)TMR1H << 8) | TMR1L;
    return us / 58;                           // cm
}

// --- Update Green (RD4) & Red (RD7) LEDs ---
void update_leds(void) {
    unsigned int dist_cm;
    unsigned int pot_val;

    if (!leds_enabled) {
        PORTD = PORTD & 0xEF;                 // Green OFF (RD4)
        PORTD = PORTD & 0x7F;                 // Red OFF (RD7)
        return;
    }

    dist_cm = readSonarCm();
    pot_val = ATD_read();

    // Potentiometer < 512: solid ON | >= 512: blink the active LED
    if (pot_val < 512) {
        blink_state = 1;
    } else {
        blink_state = !blink_state;
    }

    if (dist_cm <= 20) {
        PORTD = PORTD & 0xEF;                 // Green OFF (RD4)
        if (blink_state)
            PORTD = PORTD | 0x80;             // Red ON (RD7)
        else
            PORTD = PORTD & 0x7F;             // Red OFF (RD7)
    } else {
        PORTD = PORTD & 0x7F;                 // Red OFF (RD7)
        if (blink_state)
            PORTD = PORTD | 0x10;             // Green ON (RD4)
        else
            PORTD = PORTD & 0xEF;             // Green OFF (RD4)
    }
}

// Wait helper that keeps reading button, ultrasonic, and potentiometer
void wait_and_update(unsigned int ms) {
    unsigned int t;
    for (t = 0; t < ms; t += 150) {
        check_led_button();
        update_leds();
        delay_ms_custom(150);
    }
}

// --- Phase 2: DC Motors (RC1 = Enable, RD0-RD3 = IN1-IN4) ---
void test_motors(void) {
    PORTC = PORTC | 0x02;                     // Enable L298N (RC1 = 1)

    // Forward: IN1=1, IN2=0, IN3=1, IN4=0 (0x05)
    PORTD = (PORTD & 0xF0) | 0x05;
    wait_and_update(2000);

    // Stop (clears RD0-RD3 only, leaves RD4/RD7 LEDs untouched)
    PORTD = PORTD & 0xF0;
    wait_and_update(1000);

    // Backward: IN1=0, IN2=1, IN3=0, IN4=1 (0x0A)
    PORTD = (PORTD & 0xF0) | 0x0A;
    wait_and_update(2000);

    // Stop and disable L298N
    PORTD = PORTD & 0xF0;
    PORTC = PORTC & 0xFD;                     // RC1 = 0
    wait_and_update(1000);
}

// --- Phase 2: Servo Motor on RC2 ---
void move_servo(unsigned int pulse_loops) {
    unsigned int p, k;
    for (p = 0; p < 100; p++) {
        PORTC = PORTC | 0x04;                 // RC2 HIGH
        for (k = 0; k < pulse_loops; k++) {
        }
        PORTC = PORTC & 0xFB;                 // RC2 LOW
        delay_ms_custom(18);
        check_led_button();
    }
}

void test_servo(void) {
    move_servo(110);   // 0 deg (~1 ms)
    move_servo(220);   // 180 deg (~2 ms)
    move_servo(110);   // back to 0 deg
}

void main() {
    TRISD = 0x00;      // RD0-RD3 motors, RD4 Green LED, RD7 Red LED
    PORTD = 0x00;

    TRISC = 0x08;      // RC3 input (Echo); RC1, RC2, RC4 outputs
    PORTC = 0x00;

    TRISB = 0x01;      // RB0 input (button)
    PORTB = 0x00;

    ATD_init();        // RE0/AN5 analog for potentiometer

    while (1) {
        test_motors();
        test_servo();
        wait_and_update(2000);
    }
}
