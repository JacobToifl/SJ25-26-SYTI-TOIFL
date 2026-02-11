#define F_CPU 16000000UL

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

#define OCR_1SEC 15624
#define OCR_4SEC 62499


volatile bool tick = false;
float currentTemp;
float currentHumidity;
int8_t errorStatus;

volatile int16_t sequenceNumber = 1;
volatile int8_t snSentCount = 0;
volatile bool allowSending = true;
const int8_t maxSentAmount = 3;

void init_uart(void) {
    uart_init(UART_BAUD_SELECT(UART_BAUD_RATE, F_CPU));
}

void init_led(void) {
    DDRD |= (1 << LED_PIN);
    PORTD &= ~(1 << LED_PIN);
}

void send_values_uart(int8_t temp, int8_t hum) {
    char buffer[48];
    sprintf(buffer, "DATE%02d|HU%02d|SN%d", temp, hum, sequenceNumber);

    uart_putc(STX);
    uart_puts(buffer);
    uart_putc(ETX);

    snSentCount++;
}

void send_error(void) {
    uart_puts("DHT Error\r\n");
}

void init_timer(void) {
    TCCR1A = 0;
    TCCR1B = 0;
    OCR1A  = OCR_4SEC;
    TCCR1B |= (1 << WGM12) | (1 << CS12) | (1 << CS10);
    TIMSK1 |= (1 << OCIE1A);
}

void read_dht11(void) {
    errorStatus = dht_gettemperaturehumidity(&currentTemp, &currentHumidity);
}

void check_uart_input(void) {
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
}

int main(void) {
    cli();
    init_led();
    init_timer();
    init_uart();
    sei();

    while (1) {
        check_uart_input();

        if (tick) {
            tick = false;

            if (snSentCount >= maxSentAmount) {
                allowSending = false;
                PORTD |= (1 << LED_PIN);
            }

            if (allowSending) {
                read_dht11();
                if (errorStatus == 0) {
                    send_values_uart((int8_t)currentTemp, (int8_t)currentHumidity);
                } else {
                    send_error();
                }
            }
        }
    }
}

ISR(TIMER1_COMPA_vect) {
    tick = true;
}