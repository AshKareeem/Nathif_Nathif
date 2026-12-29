// 1 ms per count at 8 MHz
void delay_ms_custom(unsigned int ms) {
    unsigned int i, j;
    for (i = 0; i < ms; i++) {
        for (j = 0; j < 110; j++) {
        }
    }
}

// Part 2: Green LED (RD4), and Red LED (RD7)
void test_leds() {
    PORTD = PORTD | 0x10;      // Green LED ON (RD4)
    delay_ms_custom(1000);
    PORTD = PORTD & 0xEF;      // Green LED OFF
    delay_ms_custom(500);

    PORTD = PORTD | 0x80;      // Red LED ON (RD7)
    delay_ms_custom(1000);
    PORTD = PORTD & 0x7F;      // Red LED OFF
    delay_ms_custom(500);
}

//  DC Motors (RC1 = Enable, RD0-RD3 = IN1-IN4)
void test_motors() {
    PORTC = PORTC | 0x02;      // Enable L298N (RC1 = 1)

    // Forward: IN1=1, IN2=0, IN3=1, IN4=0 (0x05)
    PORTD = PORTD & 0xF0;
    PORTD = PORTD | 0x05;
    delay_ms_custom(2000);

    // Stop
    PORTD = PORTD & 0xF0;
    delay_ms_custom(1000);

    // Backward: IN1=0, IN2=1, IN3=0, IN4=1 (0x0A)
    PORTD = PORTD & 0xF0;
    PORTD = PORTD | 0x0A;
    delay_ms_custom(2000);

    // Stop and disable motor enable
    PORTD = PORTD & 0xF0;
    PORTC = PORTC & 0xFD;      // RC1 = 0
    delay_ms_custom(1000);
}

//  Servo Motor on RC2
void move_servo(unsigned int pulse_loops) {
    unsigned int p, k;
    for (p = 0; p < 100; p++) {
        PORTC = PORTC | 0x04;              // RC2 HIGH
        for (k = 0; k < pulse_loops; k++) {
        }
        PORTC = PORTC & 0xFB;              // RC2 LOW
        delay_ms_custom(18);
    }
}

void test_servo() {
    move_servo(110);   // Position 1 0 degree (1 ms)
    move_servo(220);   // Position 2 180 degree (2 ms)
    move_servo(110);   // Back to Position 1  0 degree
}

void main() {
    TRISD = 0x00;              // RD0-RD7 outputs
    PORTD = 0x00;

    TRISC = TRISC & 0xF9;      // RC1 and RC2 outputs
    PORTC = PORTC & 0xF9;

    while (1) {
        test_leds();
        test_motors();
        test_servo();
        delay_ms_custom(2000);
    }
}
