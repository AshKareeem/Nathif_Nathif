// 1 ms per count at 8 MHz
void delay_ms_custom(unsigned int ms) {
    unsigned int i, j;
    for (i = 0; i < ms; i++) {
        for (j = 0; j < 110; j++) {
        }
    }
}

unsigned char leds_state = 0;                 //  LEDs are currently OFF or ON
unsigned char prev_btn = 0;

void check_led_button() {
    unsigned char curr_btn = (PORTB & 0x01);  // RB0 = 1 pressed, 0 when released

    if (curr_btn == 1 && prev_btn == 0) {     // Rising-edge check (0 -> 1)
        delay_ms_custom(30);                  // Wait 30 ms for debounce

        if ((PORTB & 0x01) == 1) {            // Confirm button is still pressed
            leds_state = !leds_state;         // Flip the saved LED state

            if (leds_state) {
                PORTD = PORTD | 0x10;         // Green LED ON (RD4)
                PORTD = PORTD | 0x80;         // Red LED ON (RD7)
            } else {
                PORTD = PORTD & 0xEF;         // Green LED OFF (RD4)
                PORTD = PORTD & 0x7F;         // Red LED OFF (RD7)
            }
        }
    }

    prev_btn = curr_btn;                      // Save current button state
}

void main() {
    TRISD = 0x00;              // RD0-RD7 outputs
    PORTD = 0x00;

    TRISC = TRISC & 0xF9;      // RC1 output
    PORTC = PORTC & 0xF9;      //RC2 output

    TRISB = TRISB | 0x01;      //  Set RB0 as an input

    while (1) {
        check_led_button();
    }
}
