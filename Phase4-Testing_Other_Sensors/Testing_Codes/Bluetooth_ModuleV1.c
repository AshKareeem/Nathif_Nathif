const unsigned char seg[6] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D};

volatile unsigned char rx_state = 0;

void interrupt() {
    unsigned char framing_error;
    unsigned char received;

    framing_error = RCSTA & 0x04;             // FERR must be read before RCREG
    received = RCREG;                         // reading RCREG clears the interrupt flag

    if (framing_error) {
        rx_state = 6;                         // error
    } else if (received >= '1' && received <= '5') {
        rx_state = received - '0';
    } else if (received != '\n') {            // the Pi ends every command with '\n'
        rx_state = 6;                         // error
    }
}

void uart_init() {
    SPBRG  = 51;                              // 9600 baud at 8 MHz (use 12 for 38400)
    TXSTA  = 0x04;                            // asynchronous, BRGH = 1, transmitter off
    RCSTA  = 0x90;                            // serial port on, continuous receive
    PIE1   = 0x20;                            // RCIE: interrupt on received byte
    INTCON = 0xC0;                            // GIE + PEIE
}

void show4(unsigned char d3, unsigned char d2, unsigned char d1, unsigned char d0) {
    PORTA = 0x00; PORTD = d0; PORTA = 0x01; Delay_ms(5);
    PORTA = 0x00; PORTD = d1; PORTA = 0x02; Delay_ms(5);
    PORTA = 0x00; PORTD = d2; PORTA = 0x04; Delay_ms(5);
    PORTA = 0x00; PORTD = d3; PORTA = 0x08; Delay_ms(5);
}

void show_state(unsigned char state) {
    if (state == 0) {
        show4(0x40, 0x40, 0x40, 0x40);        // "----"
    } else if (state == 6) {
        show4(0x00, 0x79, 0x50, 0x50);        // " Err"
    } else {
        show4(0x00, 0x00, 0x00, seg[state]);  // command number, other digits blank
    }
}

void main() {
    ADCON1 = 0x06;                            // PORTA all digital
    PORTA  = 0x00;
    PORTD  = 0x00;
    TRISA  = 0x00;                            // digit selects
    TRISD  = 0x00;                            // segments
    TRISC  = 0xFF;                            // RC7 = RX; nothing on PORTC is driven

    uart_init();

    while (1) {
        show_state(rx_state);
    }
}
