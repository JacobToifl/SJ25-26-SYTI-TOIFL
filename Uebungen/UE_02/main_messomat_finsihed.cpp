//#define F_CPU 16000000UL

#include <Arduino.h>
#include <avr/interrupt.h>
#include <stdio.h>
#include "../include/dht.h"
#include "../include/lcd_definitions.h"
#include "../include/lcd.h"
#include "../include/uart.h"

#define UART_BAUD_RATE 9600
#define STX 0x02
#define ETX 0x03
#define ACK 0x06
#define LED_PIN PD6
#define AC_PIN PD5
#define OCR_1SEC 15624
#define OCR_4SEC 62499

// ----- Variablen -----

volatile bool tick = false;
float currentTemp;
float currentHumidity;
int8_t errorStatus;

volatile int16_t sequenceNumber = 1;
volatile int8_t snSentCount = 0;
volatile bool allowSending = true;
const int8_t maxSentAmount = 3;

bool status = false;
bool ac_flag = false;
bool ac_status_flag = false;
int current_ac_status = 0;

// ----- init -----

void init_uart() {
    uart_init(UART_BAUD_SELECT(UART_BAUD_RATE, F_CPU));
}

void init_led() {
    DDRD |= (1 << LED_PIN);
    PORTD &= ~(1 << LED_PIN);
}

void init_ac() {
    DDRD |= (1 << AC_PIN);
    PORTD &= ~(1 << AC_PIN);
}

void init_timer() {
    TCCR1A = 0;
    TCCR1B = 0;
    OCR1A  = OCR_4SEC;
    TCCR1B |= (1 << WGM12) | (1 << CS12) | (1 << CS10);
    TIMSK1 |= (1 << OCIE1A);
}

// ----- PRINT - USART - Functions -----

void send_values_uart(int8_t temp, int8_t hum) {
    char buffer[48];
    sprintf(buffer, "DATE%02d|HU%02d|SN%d", temp, hum, sequenceNumber);
    uart_putc(STX);
    uart_puts(buffer);
    uart_putc(ETX);
    snSentCount++;
}

void send_ac_status() {
    char buffer[20];
    sprintf(buffer, "ST|FN:%d", current_ac_status);
    uart_putc(STX);
    uart_puts(buffer);
    uart_putc(ETX);
}

void print_values(const int8_t temp, const int8_t hum) {
    char buffer[17];
    lcd_gotoxy(0, 0);
    sprintf(buffer, "T:%02dC H:%02d%%   ", temp, hum);
    lcd_puts(buffer);
}

void print_ac_status(void) {
    lcd_gotoxy(0, 1);
    if (current_ac_status == 1) {
        lcd_puts("AC:1 ");
    } else {
        lcd_puts("AC:0");
    }
}

// ----- DHT11 -----

void read_dht11() {
    errorStatus = dht_gettemperaturehumidity(&currentTemp, &currentHumidity);
}

void send_error() {
    uart_puts("DHT Error\r\n");
}

// ----- UART Input -----

void check_uart_input() {
    unsigned int c = uart_getc();
    if (c & UART_NO_DATA) return;

    unsigned char data = (unsigned char)c;

    if (data == ACK) {
        sequenceNumber++;
        snSentCount = 0;
        allowSending = true;
        PORTD &= ~(1 << LED_PIN);
    }
    else if (data == 'r') {
        snSentCount = 0;
        allowSending = true;
        PORTD &= ~(1 << LED_PIN);
    }
    else if (data == '1') {
        OCR1A = OCR_1SEC;
        TCNT1 = 0;
    }
    else if (data == '4') {
        OCR1A = OCR_4SEC;
        TCNT1 = 0;
    }
    else if (data == 'd') {
        status = true;
    }
    else if (data == 'q') {
        status = false;
        allowSending = true;
        snSentCount = 0;
        PORTD &= ~(1 << LED_PIN); 
    }
    else if (data == 'e') {
        current_ac_status = 1;
        ac_flag = true;
    }
    else if (data == 'a') {
        current_ac_status = 0;
        ac_flag = false;
        PORTD &= ~(1 << AC_PIN);
    }
    else if (data == 's') {
        ac_status_flag = true;
    }
}

// ----- MAIN -----

int main() {
    cli();
    lcd_init(LCD_DISP_ON);
    init_led();
    init_timer();
    init_uart();
    init_ac();
    sei();

    while (1) {

        check_uart_input();

        if (ac_flag) {
            PORTD |= (1 << AC_PIN);
        } else {
            PORTD &= ~(1 << AC_PIN);
        }

        if (ac_status_flag) {
            ac_status_flag = false;
            send_ac_status();
        }

        print_ac_status();

        if (tick) {
            tick = false;

            if (status) {
                if (snSentCount >= maxSentAmount) {
                    allowSending = false;
                    PORTD |= (1 << LED_PIN);
                }

                if (allowSending) {
                    read_dht11();
                    if (errorStatus == 0) {
                        print_values((int8_t)currentTemp, (int8_t)currentHumidity);
                        send_values_uart((int8_t)currentTemp, (int8_t)currentHumidity);
                    } else {
                        send_error();
                    }
                }
            }
        }
    }
}

// ----- Interrupt Service Routines -----

ISR(TIMER1_COMPA_vect) {
    tick = true;
}

// ----- OUTPUT - Protocol -----
// <STX>DATExx|HUxx|SNxx<ETX>
// <STX>DA|FS:x<ETX>